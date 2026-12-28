// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Lets groups of units fight on an empty field, one duel after the other, and counts what single types do in whole
// battles. Used for measurements by ironsignal/tests/duels.py and "balance.py --usage".

#include "function.h"
#include "unitlab.h"

#include <map>
#include <string>

enum
{
    FIELD_WIDTH = 46,
    FIELD_HEIGHT = 26,
    FRONT_HEIGHT = 12, // Cells that a group is wide.
    PAUSE = 30,        // Frames between two duels.
    LIMIT = 5 * TICKS_PER_MINUTE,
    STANDSTILL = TICKS_PER_MINUTE,
};

struct GroupType
{
    TechnoTypeClass const* Type;
    int Count;
};

struct SideType
{
    GroupType Groups[4];
    int GroupCount;
    HouseClass* House;
    long Cost;
};

static FILE* List = NULL;
static bool IsStarted = false;
static bool IsSea = false;
static bool IsCrushing = false;
static char Name[64];
static SideType Sides[2];
static int StartFrame = -1;
static int LastChange = 0;
static long LastSum = 0;
static int NextStart = 0;

bool Unit_Lab_Is_Busy(void)
{
    static bool const is_busy = getenv("IRONSIGNAL_DUELS") != NULL;
    return (is_busy);
}

static TechnoTypeClass const* Find_Type(char const* name)
{
    UnitType unit = UnitTypeClass::From_Name(name);
    if (unit != UNIT_NONE) {
        return (&UnitTypeClass::As_Reference(unit));
    }
    InfantryType infantry = InfantryTypeClass::From_Name(name);
    if (infantry != INFANTRY_NONE) {
        return (&InfantryTypeClass::As_Reference(infantry));
    }
    VesselType vessel = VesselTypeClass::From_Name(name);
    if (vessel != VESSEL_NONE) {
        return (&VesselTypeClass::As_Reference(vessel));
    }
    AircraftType aircraft = AircraftTypeClass::From_Name(name);
    if (aircraft != AIRCRAFT_NONE) {
        return (&AircraftTypeClass::As_Reference(aircraft));
    }
    StructType building = BuildingTypeClass::From_Name(name);
    return (building != STRUCT_NONE ? &BuildingTypeClass::As_Reference(building) : NULL);
}

static int Left(void)
{
    return (Map.MapCellX + (Map.MapCellWidth - FIELD_WIDTH) / 2);
}

static int Top(void)
{
    return (Map.MapCellY + (Map.MapCellHeight - FIELD_HEIGHT) / 2);
}

template <class T> static void Delete_All(T& heap)
{
    for (int index = heap.Count() - 1; index >= 0; index--) {
        delete heap.Ptr(index);
    }
}

static void Clear_Field(void)
{
    Delete_All(Bullets);
    Delete_All(Aircraft);
    Delete_All(Units);
    Delete_All(Infantry);
    Delete_All(Vessels);
    Delete_All(Buildings);
    Delete_All(Terrains);
    Delete_All(Anims);
    for (int cell = 0; cell < MAP_CELL_TOTAL; cell++) {
        CellClass& place = Map[(CELL)cell];
        int const x = Cell_X((CELL)cell) - Left(), y = Cell_Y((CELL)cell) - Top();
        place.IsMapped = place.IsVisible = true;
        place.Overlay = OVERLAY_NONE;
        place.OverlayData = 0;
        place.Smudge = SMUDGE_NONE;
        if (Map.In_Radar((CELL)cell)) {
            // The bases stand on land beyond the field, also in a duel of ships.
            bool const is_field = x >= 0 && x < FIELD_WIDTH && y >= 0 && y < FIELD_HEIGHT;
            place.TType = IsSea && is_field ? TEMPLATE_WATER : TEMPLATE_NONE;
            place.TIcon = 0;
        }
        place.Recalc_Attributes();
    }
    Map.Zone_Reset(MZONEF_ALL);
}

static bool Place(HouseClass* house, TechnoTypeClass const* type, CELL cell, DirType facing)
{
    TechnoClass* const object = (TechnoClass*)type->Create_One_Of(house);
    if (object == NULL) {
        return (false);
    }
    COORDINATE coord = Cell_Coord(cell);
    if (type->What_Am_I() == RTTI_INFANTRYTYPE) {
        coord = Map[cell].Closest_Free_Spot(coord);
    }
    ScenarioInit++;
    bool const is_placed = coord != 0 && object->Unlimbo(coord, facing);
    ScenarioInit--;
    if (!is_placed) {
        delete object;
        return (false);
    }
    object->IsALoaner = false;
    if (type->What_Am_I() == RTTI_BUILDINGTYPE) {
        ((BuildingClass*)object)->IsALemon = false;
    }
    return (true);
}

// The first type stands in front. side is 0 in the west and 1 in the east.
static void Place_Side(SideType& side, int index, int distance)
{
    int const direction = index == 0 ? -1 : 1;
    int const front = Left() + FIELD_WIDTH / 2 + (index == 0 ? -((distance + 1) / 2) : distance / 2);
    DirType const facing = index == 0 ? DIR_E : DIR_W;
    int const middle = Top() + FIELD_HEIGHT / 2;
    int row = 0;
    side.Cost = 0;

    // Away from the field: power for towers and a place for aircraft to reload.
    int const back = Left() + (index == 0 ? 0 : FIELD_WIDTH);
    for (int number = 0; number < 6; number++) {
        Place(side.House, &BuildingTypeClass::As_Reference(STRUCT_ADVANCED_POWER), XY_Cell(back + direction * (number % 2 ? 4 : 8) - (index == 0 ? 0 : 3), Top() + number / 2 * 4), DIR_N);
    }
    for (int group = 0; group < side.GroupCount; group++) {
        TechnoTypeClass const* const type = side.Groups[group].Type;
        ((TechnoTypeClass*)type)->IsCrew = false; // Survivors would change the sums.
        bool const is_soldier = type->What_Am_I() == RTTI_INFANTRYTYPE;
        bool const is_building = type->What_Am_I() == RTTI_BUILDINGTYPE;
        bool const is_flying = type->What_Am_I() == RTTI_AIRCRAFTTYPE;
        int const deep = is_soldier ? 4 : 1, step = is_building ? 2 : 1;
        int left = side.Groups[group].Count;
        side.Cost += (long)left * type->Cost;
        if (is_flying) {
            bool const is_plane = ((AircraftTypeClass const*)type)->IsFixedWing;
            for (int number = 0; number < left; number++) {
                CELL const pad = XY_Cell(back + direction * (3 + number / 7 * 4) - 1, Top() + 12 + number % 7 * 3);
                Place(side.House, &BuildingTypeClass::As_Reference(is_plane ? STRUCT_AIRSTRIP : STRUCT_HELIPAD), pad, DIR_N);
                for (int other = Aircraft.Count() - 1; other >= number; other--) {
                    if (index == 0 || Aircraft.Ptr(other)->Owner() == side.House->Class->House) {
                        delete Aircraft.Ptr(other); // The one that comes with the pad.
                    }
                }
                if (!Place(side.House, type, pad, facing)) {
                    fprintf(stderr, "UNITLAB no place for %s\n", type->IniName);
                }
            }
            continue;
        }
        while (left > 0 && row < 14) {
            // Full rows, the last one in the middle.
            int const places = FRONT_HEIGHT / step;
            int const used = min(places, (left + deep - 1) / deep);
            for (int number = 0; number < used && left > 0; number++) {
                for (int spot = 0; spot < deep && left > 0; spot++) {
                    CELL const cell = XY_Cell(front + direction * row, middle - used * step / 2 + number * step);
                    left -= Place(side.House, type, cell, facing) ? 1 : 0;
                }
            }
            row += step;
        }
        if (left > 0) {
            fprintf(stderr, "UNITLAB %s: %d of %s found no place\n", Name, left, type->IniName);
        }
    }
}

static bool Is_Fighter(TechnoClass const* techno, SideType const& side)
{
    if (techno->House->Class->House != side.House->Class->House || techno->Strength <= 0) {
        return (false);
    }
    for (int group = 0; group < side.GroupCount; group++) {
        if (techno->Techno_Type_Class() == side.Groups[group].Type) {
            return (true);
        }
    }
    return (false);
}

static WeaponTypeClass const* Weapon_Against(TechnoClass const* own, TechnoClass const* enemy)
{
    WeaponTypeClass const* const weapons[2] = {own->Techno_Type_Class()->PrimaryWeapon, own->Techno_Type_Class()->SecondaryWeapon};
    for (WeaponTypeClass const* weapon : weapons) {
        if (weapon == NULL || weapon->WarheadPtr == NULL || weapon->Attack <= 0) {
            continue;
        }
        if (enemy->What_Am_I() == RTTI_AIRCRAFT && enemy->Height > 0 ? !weapon->Bullet->IsAntiAircraft : !weapon->Bullet->IsAntiGround && !weapon->Bullet->IsAntiSub) {
            continue;
        }
        if (enemy->What_Am_I() == RTTI_VESSEL && *(VesselClass const*)enemy == VESSEL_SS && !weapon->Bullet->IsAntiSub) {
            continue;
        }
        if (weapon->WarheadPtr->IsOrganic && enemy->What_Am_I() != RTTI_INFANTRY) {
            continue;
        }
        return (weapon);
    }
    return (NULL);
}

// Everybody attacks the nearest enemy, as with the orders of a careful player.
static void Give_Orders(void)
{
    for (int index = 0; index < Logic.Count(); index++) {
        TechnoClass* const own = Logic[index]->Is_Techno() ? (TechnoClass*)Logic[index] : NULL;
        int const which = own != NULL && own->Owner() == Sides[1].House->Class->House;
        if (own == NULL || own->IsInLimbo || !Is_Fighter(own, Sides[which]) || (Frame + index) % 8 != 0) {
            continue;
        }
        if (own->What_Am_I() == RTTI_AIRCRAFT && own->Ammo == 0) {
            continue; // On its way back.
        }
        TechnoClass* nearest = NULL;
        for (int other = 0; other < Logic.Count(); other++) {
            TechnoClass* const enemy = Logic[other]->Is_Techno() ? (TechnoClass*)Logic[other] : NULL;
            if (enemy != NULL && !enemy->IsInLimbo && Is_Fighter(enemy, Sides[!which]) && Weapon_Against(own, enemy) != NULL
                && (nearest == NULL || own->Distance(enemy) < own->Distance(nearest))) {
                nearest = enemy;
            }
        }
        if (nearest == NULL) {
            continue;
        }
        if (own->What_Am_I() == RTTI_BUILDING) {
            continue; // Towers look for themselves.
        }
        if (IsCrushing && own->What_Am_I() == RTTI_UNIT && ((UnitClass*)own)->Class->IsCrusher && nearest->What_Am_I() == RTTI_INFANTRY
            && nearest->Techno_Type_Class()->IsCrushable && own->Distance(nearest) < 5 * CELL_LEPTON_W) {
            // Over them, firing on the way.
            own->Assign_Target(nearest->As_Target());
            own->Assign_Mission(MISSION_MOVE);
            own->Assign_Destination(As_Target(Coord_Cell(nearest->Coord)));
            continue;
        }
        TechnoClass* const target = As_Techno(own->TarCom);
        bool const is_good = target != NULL && target->Strength > 0 && Is_Fighter(target, Sides[!which]) && Weapon_Against(own, target) != NULL;
        if (!is_good || (own->What_Am_I() != RTTI_AIRCRAFT && target != nearest && !own->In_Range(target, own->What_Weapon_Should_I_Use(target->As_Target())))) {
            own->Assign_Target(nearest->As_Target());
        }
        if (own->Mission != MISSION_ATTACK && own->MissionQueue != MISSION_ATTACK && Target_Legal(own->TarCom)) {
            own->Assign_Mission(MISSION_ATTACK);
        }
    }
}

static long Value_Left(SideType const& side, int& count)
{
    double value = 0;
    count = 0;
    for (int index = 0; index < Logic.Count(); index++) {
        TechnoClass const* const techno = Logic[index]->Is_Techno() ? (TechnoClass const*)Logic[index] : NULL;
        if (techno != NULL && Is_Fighter(techno, side)) {
            TechnoTypeClass const* const type = techno->Techno_Type_Class();
            value += (double)type->Cost * techno->Strength / type->MaxStrength;
            count++;
        }
    }
    return ((long)(value + 0.5));
}

static bool Read_Side(char* text, SideType& side)
{
    side.GroupCount = 0;
    for (char* part = strtok(text, "+"); part != NULL && side.GroupCount < 4; part = strtok(NULL, "+")) {
        char* const star = strchr(part, '*');
        if (star != NULL) {
            *star = '\0';
        }
        GroupType& group = side.Groups[side.GroupCount++];
        group.Type = Find_Type(part);
        group.Count = star != NULL ? atoi(star + 1) : 1;
        if (group.Type == NULL) {
            fprintf(stderr, "UNITLAB there is no %s\n", part);
            return (false);
        }
    }
    return (side.GroupCount > 0);
}

static void Start_Next(void)
{
    char line[256], place[16], first[96], second[96];
    int distance;
    while (fgets(line, sizeof(line), List) != NULL) {
        if (sscanf(line, "%63s %15s %d %95s %95s", Name, place, &distance, first, second) != 5 || !Read_Side(first, Sides[0]) || !Read_Side(second, Sides[1])) {
            continue;
        }
        IsSea = strcmp(place, "sea") == 0;
        Clear_Field();
        Place_Side(Sides[0], 0, distance);
        Place_Side(Sides[1], 1, distance);
        int count[2];
        Value_Left(Sides[0], count[0]);
        Value_Left(Sides[1], count[1]);
        for (int side = 0; side < 2; side++) {
            int wanted = 0;
            for (int group = 0; group < Sides[side].GroupCount; group++) {
                wanted += Sides[side].Groups[group].Count;
            }
            if (count[side] != wanted) {
                fprintf(stderr, "UNITLAB %s: %d instead of %d on side %d\n", Name, count[side], wanted, side);
            }
        }
        StartFrame = LastChange = Frame;
        LastSum = -1;
        return;
    }
    fflush(stdout);
    exit(0);
}

void Unit_Lab_Frame(void)
{
    if (!Unit_Lab_Is_Busy() || Frame < 5) {
        return;
    }
    if (!IsStarted) {
        IsStarted = true;
        List = fopen(getenv("IRONSIGNAL_DUELS"), "r");
        if (List == NULL) {
            fprintf(stderr, "UNITLAB cannot read %s\n", getenv("IRONSIGNAL_DUELS"));
            exit(1);
        }
        // Both sides are alike. IRONSIGNAL_DUEL_CONTROL=human: as the units of a player, they neither step aside nor
        // run over soldiers by themselves. "crush": tanks are sent over soldiers, who step aside. Otherwise as the units
        // of the computer.
        IsCrushing = getenv("IRONSIGNAL_DUEL_CONTROL") != NULL && strcmp(getenv("IRONSIGNAL_DUEL_CONTROL"), "crush") == 0;
        bool const is_human = getenv("IRONSIGNAL_DUEL_CONTROL") != NULL && strcmp(getenv("IRONSIGNAL_DUEL_CONTROL"), "human") == 0;
        Rule.IsLastStand = false;
        Rule.IQRepairSell = Rule.MaxIQ + 1; // Damaged towers stay as they are.
        for (int index = 0; index < 2; index++) {
            HouseClass* const house = HouseClass::As_Pointer((HousesType)(HOUSE_MULTI1 + index));
            Sides[index].House = house;
            house->IsHuman = is_human;
            house->IsBaseBuilding = house->IsStarted = house->IsAlerted = false;
            house->IQ = is_human ? 0 : Rule.IQProduction - 1; // Not a base of its own.
            house->Credits = 0;
            house->Difficulty = DIFF_NORMAL;
            house->FirepowerBias = house->GroundspeedBias = house->AirspeedBias = house->ArmorBias = house->ROFBias = 1;
        }
    }
    if (StartFrame < 0) {
        if (Frame >= NextStart) {
            Start_Next();
        }
        return;
    }
    Give_Orders();
    int count[2];
    long const left[2] = {Value_Left(Sides[0], count[0]), Value_Left(Sides[1], count[1])};
    if (left[0] + left[1] != LastSum) {
        LastSum = left[0] + left[1];
        LastChange = Frame;
    }
    if (count[0] == 0 || count[1] == 0 || Frame - StartFrame > LIMIT || Frame - LastChange > STANDSTILL) {
        printf("DUEL %s frames=%d cost=%ld,%ld left=%ld,%ld count=%d,%d\n", Name, (int)Frame - StartFrame, Sides[0].Cost, Sides[1].Cost, left[0], left[1], count[0], count[1]);
        StartFrame = -1;
        NextStart = Frame + PAUSE;
        Clear_Field();
    }
}

struct UsageType
{
    double Dealt = 0;     // Worth of what it shot away, in credits.
    double DealtBase = 0; // The part of it that were buildings.
    double Taken = 0;
    int Lost = 0;
};
static std::map<std::string, UsageType> Usage;

static std::string Usage_Name(TechnoClass const* techno)
{
    return (std::string(HouseTypeClass::As_Reference(techno->House->ActLike).IniName) + " " + techno->Techno_Type_Class()->IniName);
}

void Unit_Lab_Damage(TechnoClass* source, ObjectClass* victim, int damage)
{
    static bool const is_wanted = getenv("IRONSIGNAL_UNITSTATS") != NULL;
    if (!is_wanted || !victim->Is_Techno() || damage <= 0) {
        return;
    }
    TechnoClass const* const techno = (TechnoClass const*)victim;
    TechnoTypeClass const* const type = techno->Techno_Type_Class();
    double const worth = (double)type->Cost * damage / type->MaxStrength;
    UsageType& own = Usage[Usage_Name(techno)];
    own.Taken += worth;
    own.Lost += victim->Strength <= 0;
    if (source != NULL && source->Owner() != techno->Owner()) {
        UsageType& other = Usage[Usage_Name(source)];
        other.Dealt += worth;
        other.DealtBase += type->What_Am_I() == RTTI_BUILDINGTYPE ? worth : 0;
    }
}

void Unit_Lab_Print(void)
{
    if (getenv("IRONSIGNAL_UNITSTATS") == NULL) {
        return;
    }
    std::map<std::string, int> alive;
    for (int index = 0; index < Logic.Count(); index++) {
        if (Logic[index]->Is_Techno() && Logic[index]->Strength > 0) {
            std::string const name = Usage_Name((TechnoClass*)Logic[index]);
            alive[name]++;
            Usage[name];
        }
    }
    for (auto const& entry : Usage) {
        printf("USAGE %s dealt=%.0f base=%.0f taken=%.0f lost=%d alive=%d\n", entry.first.c_str(), entry.second.Dealt, entry.second.DealtBase, entry.second.Taken, entry.second.Lost, alive[entry.first]);
    }
}
