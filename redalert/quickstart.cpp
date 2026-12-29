// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Starts a skirmish directly from the command line. Used by automated tests.

#include "function.h"
#include "campaign.h"
#include "netauto.h"
#include "quickstart.h"
#include "scene3d.h"
#include "unitlab.h"
#include "common/debugstring.h"

static char QuickMap[_MAX_FNAME + _MAX_EXT];
static int QuickRivals = 1;
static int QuickUnits = 6;
static bool QuickReport = false;
bool QuickStartFast = false;
bool QuickStartWatch = false;
bool QuickStartShelf = false;

// Everything that the side can ever build stands in the sidebar and passes by, to look at the pictures.
template <class T> static void Shelve(RTTIType kind, TFixedIHeapClass<T>& types)
{
    for (int index = 0; index < types.Count(); index++) {
        T const* type = types.Ptr(index);
        if (type->Level != -1 && (type->Get_Ownable() & (1 << PlayerPtr->ActLike)) != 0) {
            Map.Add(kind, index);
        }
    }
}

// One of each building stands around the start of the player, to look at them.
static void Show_Buildings(void)
{
    const CELL middle = Coord_Cell(Units.Count() > 0 ? Units.Ptr(0)->Coord : Map.TacticalCoord);
    CELL start = middle;
    for (int index = 0; index < Units.Count(); index++) {
        if (Units.Ptr(index)->House == PlayerPtr) {
            start = Coord_Cell(Units.Ptr(index)->Coord);
        }
    }
    int slot = 0;
    for (int index = 0; index < BuildingTypes.Count(); index++) {
        BuildingTypeClass const* type = BuildingTypes.Ptr(index);
        if (type->Level == -1 || type->IsWall || (type->Get_Ownable() & (1 << PlayerPtr->ActLike)) == 0) {
            continue;
        }
        for (; slot < 400; slot++) {
            const int x = Cell_X(start) - 12 + slot % 7 * 4, y = Cell_Y(start) - 8 + slot / 7 * 4;
            if (x < Map.MapCellX || y < Map.MapCellY || x + 4 > Map.MapCellX + Map.MapCellWidth || y + 4 > Map.MapCellY + Map.MapCellHeight
                || !type->Legal_Placement(XY_Cell(x, y))) {
                continue;
            }
            BuildingClass* building = new BuildingClass(type->Type, PlayerPtr->Class->House);
            if (building != NULL && building->Unlimbo(Cell_Coord(XY_Cell(x, y)))) {
                slot++;
                break;
            }
            delete building;
        }
    }
}

static void Show_Shelf(void)
{
    if (Frame == 420) { // The same with damage.
        for (int index = 0; index < Buildings.Count(); index++) {
            Buildings.Ptr(index)->Strength = std::max(1, Buildings.Ptr(index)->Class->MaxStrength / 5);
        }
    }
    if (Frame == 20) {
        Show_Buildings();
    }
    if (Frame == 45) {
        Shelve(RTTI_BUILDINGTYPE, BuildingTypes);
        Shelve(RTTI_INFANTRYTYPE, InfantryTypes);
        Shelve(RTTI_UNITTYPE, UnitTypes);
        Shelve(RTTI_AIRCRAFTTYPE, AircraftTypes);
        Shelve(RTTI_VESSELTYPE, VesselTypes);
        for (int index = 0; index < SPC_COUNT; index++) {
            PlayerPtr->SuperWeapon[index].Enable(true, true, true);
            Map.Add(RTTI_SPECIAL, index);
        }
    }
    if (Frame > 45 && Frame % 60 == 0) {
        for (int column = 0; column < 2; column++) {
            SidebarClass::StripClass& strip = Map.Column[column];
            const int next = strip.TopIndex + SidebarClass::StripClass::MAX_VISIBLE;
            strip.TopIndex = next < strip.BuildableCount ? next : 0;
            strip.Flag_To_Redraw();
        }
    }
}

void Quick_Start_Request(char const* text)
{
    char const* colon = strchr(text, ':');
    size_t length = colon != NULL ? (size_t)(colon - text) : strlen(text);

    if (length == 0 || length >= sizeof(QuickMap)) {
        return;
    }
    memcpy(QuickMap, text, length);
    QuickMap[length] = '\0';
    if (colon != NULL) {
        QuickRivals = Bound(atoi(colon + 1), 1, MAX_PLAYERS - 1);
        char const* units = strchr(colon + 1, ':');
        if (units != NULL) {
            QuickUnits = Bound(atoi(units + 1), 0, 10);
        }
    }
}

// The environment can name the countries for measurements: "Greece,USSR".
void Quick_Start_Side(int player, HousesType& side)
{
    char const* list = QuickReport ? getenv("IRONSIGNAL_SIDES") : NULL;
    while (list != NULL && player-- > 0) {
        list = strchr(list, ',');
        list = list != NULL ? list + 1 : NULL;
    }
    if (list == NULL) {
        return;
    }
    char name[32];
    size_t length = strcspn(list, ",");
    if (length > 0 && length < sizeof(name)) {
        memcpy(name, list, length);
        name[length] = '\0';
        HousesType found = HouseTypeClass::From_Name(name);
        if (found != HOUSE_NONE) {
            side = found;
        }
    }
}

// The environment can make teams for measurements: "1,1,2,2".
int Quick_Start_Team(int player)
{
    char const* list = QuickReport && QuickStartWatch ? getenv("IRONSIGNAL_TEAMS") : NULL;
    while (list != NULL && player-- > 0) {
        list = strchr(list, ',');
        list = list != NULL ? list + 1 : NULL;
    }
    return (list != NULL ? atoi(list) : 0);
}

static bool Set_Up_Skirmish(char const* map, HousesType side, int rivals, int units, int credits)
{
    int found = -1;
    for (int index = 0; index < Session.Scenarios.Count(); index++) {
        if (stricmp(Session.Scenarios[index]->Get_Filename(), map) == 0) {
            found = index;
        }
    }
    if (found == -1) {
        fprintf(stderr, "Quick start: there is no such map among %d\n", Session.Scenarios.Count());
        return (false);
    }

    Session.Type = GAME_SKIRMISH;
    Session.Options.ScenarioIndex = found;
    Session.Options.Bases = true;
    Session.Options.Tiberium = true;
    Session.Options.Goodies = false;
    Session.Options.Credits = credits;
    Session.Options.UnitCount = units;
    Session.Options.AIPlayers = rivals;
    Session.ScenarioIsOfficial = Session.Scenarios[found]->Get_Official();
    Session.NumPlayers = 1;
    Special.IsTGrowth = Rule.IsTGrowth = true;
    Special.IsTSpread = Rule.IsTSpread = true;
    Special.IsShadowGrow = false;
    Special.IsCaptureTheFlag = false;
    BuildLevel = 10;

    Scen.Scenario = found;
    strcpy(Scen.ScenarioName, Session.Scenarios[found]->Get_Filename());

    NodeNameType* who = new NodeNameType;
    strcpy(who->Name, "Commander");
    who->Player.House = Session.House = side;
    who->Player.Color = Session.ColorIdx = Side_Color(side);
    who->Player.ProcessTime = -1;
    Session.Players.Add(who);
    return (true);
}

static char SingleRequest[80];
static bool SingleIsUsed = false;

void Single_Start_Request(char const* text)
{
    snprintf(SingleRequest, sizeof(SingleRequest), "%s", text);
    _strlwr(SingleRequest); // The command line arrives in capitals.
}

bool Quick_Start_Is_Chosen(void)
{
    return (QuickMap[0] != '\0' || SingleRequest[0] != '\0' || Net_Auto_Is_Active());
}

SingleStartType Single_Start_Apply(void)
{
    if (SingleIsUsed) {
        Leave_Game("SINGLE", 0);
    }
    if (SingleRequest[0] == '\0') {
        return (SINGLE_NONE);
    }
    SingleIsUsed = true;
    if (stricmp(SingleRequest, "load") == 0) {
        return (SINGLE_LOAD);
    }

    char map[16] = "", side[16] = "";
    int rivals = 1, credits = 5000, difficulty = 1, mission = 1;
    bool const is_training = sscanf(SingleRequest, "training:%15[A-Za-z]:%d", side, &difficulty) >= 1;
    bool const is_campaign = is_training || sscanf(SingleRequest, "campaign:%15[A-Za-z]:%d:%d", side, &difficulty, &mission) >= 1;
    if (!is_campaign && sscanf(SingleRequest, "skirmish:%15[A-Za-z0-9.]:%15[A-Za-z]:%d:%d:%d", map, side, &rivals, &credits, &difficulty) < 2) {
        return (SINGLE_NONE);
    }
    // As in the menu: what is easy for the player is hard for the computer.
    static DiffType const own[3] = {DIFF_EASY, DIFF_NORMAL, DIFF_HARD};
    static DiffType const other[3] = {DIFF_HARD, DIFF_NORMAL, DIFF_EASY};
    difficulty = Bound(difficulty, 0, 2);
    Scen.Difficulty = own[difficulty];
    Scen.CDifficulty = other[difficulty];
    bool const is_regime = stricmp(side, "REGIME") == 0;

    if (is_campaign) {
        Session.Type = GAME_NORMAL;
        Scen.CarryOverMoney = 0;
        BuildLevel = 10;
        IsTanyaDead = false;
        SaveTanya = false;
        Whom = HOUSE_GOOD;
        snprintf(map, sizeof(map), "SC%c%02dEA.INI", is_regime ? 'U' : 'G', is_training ? 0 : Bound(mission, 1, 99));
        if (!CCFileClass(map).Is_Available()) {
            snprintf(map, sizeof(map), "SC%c01EA.INI", is_regime ? 'U' : 'G');
        }
        Scen.Set_Scenario_Name(map);
        return (SINGLE_PLAY);
    }
    Options.ScoreVolume = Options.MultiScoreVolume;
    return (Set_Up_Skirmish(map, is_regime ? HOUSE_USSR : HOUSE_GREECE, Bound(rivals, 1, MAX_PLAYERS - 1), 0, Bound(credits, 0, 10000))
                ? SINGLE_PLAY
                : SINGLE_NONE);
}

bool Quick_Start_Apply(void)
{
    if (QuickMap[0] == '\0') {
        return (false);
    }

    if (strnicmp(QuickMap, "SCG", 3) == 0 || strnicmp(QuickMap, "SCU", 3) == 0) {
        // A mission of the campaign.
        Session.Type = GAME_NORMAL;
        Scen.Difficulty = Scen.CDifficulty = DIFF_NORMAL;
        Scen.CarryOverMoney = 0;
        BuildLevel = 10;
        Scen.Set_Scenario_Name(QuickMap);
        QuickMap[0] = '\0';
        QuickReport = true;
        return (true);
    }

    HousesType side = HOUSE_GREECE;
    QuickReport = true;
    Quick_Start_Side(0, side);
    bool const is_found = Set_Up_Skirmish(QuickMap, side, QuickRivals, QuickUnits, 10000);
    QuickMap[0] = '\0';
    return (is_found);
}

// The main house that the player of a mission fights against.
static HouseClass* Rival(void)
{
    return (HouseClass::As_Pointer(PlayerPtr->Class->House == HOUSE_USSR ? HOUSE_GREECE : HOUSE_USSR));
}

void Quick_Start_Result(char const* how)
{
    if (QuickReport && Session.Type == GAME_NORMAL && getenv("IRONSIGNAL_FRAMES") != NULL) {
        printf("MISSION %s %s frame=%d own=%d,%d,%d enemy=%d,%d,%d lost=%u\n", Scen.ScenarioName, how, (int)Frame, PlayerPtr->CurUnits,
               PlayerPtr->CurInfantry, PlayerPtr->CurBuildings, Rival()->CurUnits,
               Rival()->CurInfantry, Rival()->CurBuildings, PlayerPtr->UnitsLost);
        fflush(stdout);
        // IRONSIGNAL_CHAIN goes on with the next mission as many times as it says.
        static int chain = getenv("IRONSIGNAL_CHAIN") != NULL ? atoi(getenv("IRONSIGNAL_CHAIN")) : 0;
        if (chain-- > 0 && strcmp(how, "won") == 0) {
            return;
        }
        exit(0);
    }
    if (!QuickReport || !QuickStartWatch || getenv("IRONSIGNAL_FRAMES") == NULL) {
        return;
    }
    Unit_Lab_Print();
    for (int index = 0; index < Session.Players.Count() + Session.Options.AIPlayers; index++) {
        HouseClass const* house = HouseClass::As_Pointer((HousesType)(HOUSE_MULTI1 + index));
        long value = 0;
        for (int i = 0; i < Units.Count(); i++) {
            value += Units.Ptr(i)->House->Class->House == house->Class->House ? Units.Ptr(i)->Class->Cost : 0;
        }
        for (int i = 0; i < Infantry.Count(); i++) {
            value += Infantry.Ptr(i)->House->Class->House == house->Class->House ? Infantry.Ptr(i)->Class->Cost : 0;
        }
        for (int i = 0; i < Buildings.Count(); i++) {
            value += Buildings.Ptr(i)->House->Class->House == house->Class->House ? Buildings.Ptr(i)->Class->Cost : 0;
        }
        printf("RESULT frame=%d player=%d side=%s place=%d,%d defeated=%d value=%ld harvested=%ld units_lost=%u buildings=%d difficulty=%d start=%d\n",
               (int)Frame, index, HouseTypeClass::As_Reference(house->ActLike).IniName, Coord_XCell(house->Center), Coord_YCell(house->Center),
               (int)house->IsDefeated, value, (long)house->HarvestedCredits, house->UnitsLost, (int)house->CurBuildings, (int)house->Difficulty,
               house->StartLocationOverride);
    }
    fflush(stdout);
    exit(0);
}

// Is an armed enemy closer than this many cells?
static bool Is_Dangerous(COORDINATE coord, int cells)
{
    for (int index = 0; index < Logic.Count(); index++) {
        TechnoClass* const enemy = Logic[index]->Is_Techno() ? (TechnoClass*)Logic[index] : NULL;
        if (enemy != NULL && !PlayerPtr->Is_Ally(enemy->Owner()) && enemy->Strength > 0 && enemy->Is_Weapon_Equipped()
            && Distance(enemy->Coord, coord) < cells * CELL_LEPTON_W) {
            return (true);
        }
    }
    return (false);
}

// Something that the mission needs intact.
static bool Is_Wanted(TechnoClass const* techno)
{
    if (!techno->Trigger.Is_Valid() || techno->What_Am_I() != RTTI_BUILDING) {
        return (false);
    }
    StructType const type = *(BuildingClass const*)techno;
    if (type == STRUCT_RADAR && getenv("IRONSIGNAL_GOAL") != NULL) {
        return (false); // The list says what to do with it.
    }
    return (type == STRUCT_RADAR || type == STRUCT_SHIP_YARD || type == STRUCT_BIO_LAB || type == STRUCT_SOVIET_TECH);
}

// Would an arc tower with power reach somebody who attacks here?
static bool Is_Covered(COORDINATE coord)
{
    for (int index = 0; index < Buildings.Count(); index++) {
        BuildingClass* const tower = Buildings.Ptr(index);
        if (*tower == STRUCT_TESLA && !tower->IsInLimbo && !PlayerPtr->Is_Ally(tower->Owner()) && tower->House->Power_Fraction() >= 1
            && Distance(tower->Coord, coord) < 19 * CELL_LEPTON_W) {
            return (true);
        }
    }
    return (false);
}

// The test player's engineers capture what the mission asks for, and carriers bring civilians to waypoint 1.
static void Play_Specialists(void)
{
    for (int index = 0; index < Infantry.Count(); index++) {
        InfantryClass* const person = Infantry.Ptr(index);
        if (person->Owner() != PlayerPtr->Class->House || person->IsInLimbo || person->Strength <= 0) {
            continue;
        }
        if (Campaign_Is_Prisoner(person)) {
            if (!Is_Dangerous(person->Coord, 7)) {
                Queue_Mission(TargetClass(person), MISSION_MOVE, TARGET_NONE, As_Target(Scen.Waypoint[1]));
            }
            continue;
        }
        if (Scen.Theater == THEATER_INTERIOR && Scen.GlobalFlags[1] && !Is_Dangerous(person->Coord, 7)) {
            // The way out.
            Queue_Mission(TargetClass(person), MISSION_MOVE, TARGET_NONE, As_Target(Scen.Waypoint[1]));
            continue;
        }
        if ((*person == INFANTRY_RENOVATOR || *person == INFANTRY_SPY) && person->Mission != MISSION_CAPTURE) {
            BuildingClass* closest = NULL;
            for (int other = 0; other < Buildings.Count(); other++) {
                BuildingClass* const building = Buildings.Ptr(other);
                if (Is_Wanted(building) && !PlayerPtr->Is_Ally(building->Owner()) && !Is_Dangerous(building->Coord, 9)
                    && (closest == NULL || Distance(person->Coord, building->Coord) < Distance(person->Coord, closest->Coord))) {
                    closest = building;
                }
            }
            if (closest != NULL) {
                Queue_Mission(TargetClass(person), MISSION_CAPTURE, closest->As_Target(), closest->As_Target());
            }
        }
        if (person->Class->IsCivilian && Distance(person->Coord, Cell_Coord(Scen.Waypoint[1])) > 6 * CELL_LEPTON_W
            && person->Mission != MISSION_ENTER) {
            for (int other = 0; other < Units.Count(); other++) {
                UnitClass* const carrier = Units.Ptr(other);
                if (*carrier == UNIT_APC && carrier->Owner() == PlayerPtr->Class->House && Distance(carrier->Coord, person->Coord) < 12 * CELL_LEPTON_W
                    && carrier->How_Many() + index % 2 < 5 && carrier->Mission != MISSION_MOVE) {
                    Queue_Mission(TargetClass(person), MISSION_ENTER, TARGET_NONE, carrier->As_Target());
                    break;
                }
            }
        }
    }
    for (int index = 0; index < Units.Count(); index++) {
        UnitClass* const carrier = Units.Ptr(index);
        if (*carrier != UNIT_APC || carrier->Owner() != PlayerPtr->Class->House || carrier->How_Many() == 0) {
            continue;
        }
        COORDINATE const haven = Cell_Coord(Scen.Waypoint[1]);
        if (Distance(carrier->Coord, haven) < 3 * CELL_LEPTON_W) {
            Queue_Mission(TargetClass(carrier), MISSION_UNLOAD, TARGET_NONE, TARGET_NONE);
        } else if (carrier->How_Many() >= 3 && Frame > 4 * TICKS_PER_MINUTE) {
            Queue_Mission(TargetClass(carrier), MISSION_MOVE, TARGET_NONE, As_Target(Scen.Waypoint[1]));
        }
    }
}

// IRONSIGNAL_GOAL names buildings by their triggers, "pst1,line": the test player goes for them in this order.
static BuildingClass* Next_Goal(void)
{
    char const* list = getenv("IRONSIGNAL_GOAL");
    while (list != NULL && *list != '\0') {
        size_t const length = strcspn(list, ",");
        for (int index = 0; index < Buildings.Count(); index++) {
            BuildingClass* const building = Buildings.Ptr(index);
            if (building->Trigger.Is_Valid() && building->Strength > 0 && !building->IsInLimbo && !PlayerPtr->Is_Ally(building->Owner())
                && strlen(building->Trigger->Class->IniName) == length && strnicmp(building->Trigger->Class->IniName, list, length) == 0) {
                return (building);
            }
        }
        list += length + (list[length] == ',');
    }
    return (NULL);
}

// The test player's aircraft fly against what the mission asks for, and the iron shield protects the leading tank.
static void Play_Sky(void)
{
    int ready = 0; // They start together.
    for (int index = 0; index < Aircraft.Count(); index++) {
        AircraftClass const* const plane = Aircraft.Ptr(index);
        ready += plane->Owner() == PlayerPtr->Class->House && !plane->IsInLimbo && plane->Is_Weapon_Equipped() && plane->Ammo == plane->Class->MaxAmmo;
    }
    for (int index = 0; ready >= 3 && index < Aircraft.Count(); index++) {
        AircraftClass* const plane = Aircraft.Ptr(index);
        if (plane->Owner() != PlayerPtr->Class->House || plane->IsInLimbo || !plane->Is_Weapon_Equipped() || plane->Ammo == 0
            || Target_Legal(plane->TarCom) || plane->Ammo < plane->Class->MaxAmmo) {
            continue;
        }
        BuildingClass* target = NULL;
        for (int other = 0; other < Buildings.Count(); other++) {
            BuildingClass* const building = Buildings.Ptr(other);
            if (!PlayerPtr->Is_Ally(building->Owner()) && building->Strength > 0 && building->Trigger.Is_Valid()
                && (target == NULL || Distance(plane->Coord, building->Coord) < Distance(plane->Coord, target->Coord))) {
                target = building;
            }
        }
        if (target != NULL) {
            Queue_Mission(TargetClass(plane), MISSION_ATTACK, target->As_Target(), TARGET_NONE);
        }
    }
    if (PlayerPtr->SuperWeapon[SPC_IRON_CURTAIN].Is_Ready()) {
        for (int index = 0; index < Units.Count(); index++) {
            UnitClass* const tank = Units.Ptr(index);
            if (tank->Owner() == PlayerPtr->Class->House && !tank->IsInLimbo && tank->Is_Weapon_Equipped() && Is_Dangerous(tank->Coord, 8)) {
                PlayerPtr->Place_Special_Blast(SPC_IRON_CURTAIN, Coord_Cell(tank->Coord));
                printf("SHIELD frame=%d %s\n", (int)Frame, tank->IronCurtainCountDown > 0 ? "works" : "missed");
                break;
            }
        }
    }
}

// IRONSIGNAL_FEATURES tries what some maps for several players have: bridges that fall, oil derricks and hospitals.
// Nobody plays meanwhile. Each line starts with "FEATURE ok" or "FEATURE FAILED"; the test looks for those.
static void Feature(bool works, char const* what, int value = 0)
{
    fprintf(stderr, "FEATURE %s: %s (%d) frame=%d\n", works ? "ok" : "FAILED", what, value, (int)Frame);
}

static TechnoClass* Feature_Unit(CELL cell, bool soldier, InfantryType person = INFANTRY_E1)
{
    TechnoClass* unit = soldier ? (TechnoClass*)new InfantryClass(person, PlayerPtr->Class->House) : (TechnoClass*)new UnitClass(UNIT_MTANK, PlayerPtr->Class->House);
    for (int radius = 0; radius < 4; radius++) {
        for (int spot = 0; spot < (radius * 2 + 1) * (radius * 2 + 1); spot++) {
            CELL const at = cell + spot % (radius * 2 + 1) - radius + (spot / (radius * 2 + 1) - radius) * MAP_CELL_W;
            if (unit->Unlimbo(Cell_Coord(at), DIR_N)) {
                return (unit);
            }
        }
    }
    return (NULL);
}

static bool Shoot_Bridge(CELL middle, TemplateType until, int& shots)
{
    for (shots = 0; shots < 400 && Map[middle].TType != until; shots++) {
        Explosion_Damage(Cell_Coord(middle), 50, NULL, WARHEAD_HE);
    }
    return (Map[middle].TType == until);
}

static void Try_Features(void)
{
    static CELL middle = -1, here, there;
    static TechnoClass *tank = NULL, *guard = NULL, *engineer = NULL, *patient = NULL;
    static BuildingClass* prize = NULL;
    static int step = 0, since = 0, money = 0, earned = 0, kind = 0;
    if (Frame == 3) {
        for (int index = 0; index < Houses.Count(); index++) {
            Houses.Ptr(index)->IsHuman = true;
        }
        Rule.IsLastStand = false;
    }
    if (Frame < 20 || step < 0) {
        return;
    }
    TemplateType const whole = middle >= 0 && kind == 1 ? TEMPLATE_BRIDGE2 : TEMPLATE_BRIDGE1;
    TemplateType const broken = whole == TEMPLATE_BRIDGE2 ? TEMPLATE_BRIDGE2H : TEMPLATE_BRIDGE1H;
    TemplateType const gone = whole == TEMPLATE_BRIDGE2 ? TEMPLATE_BRIDGE2D : TEMPLATE_BRIDGE1D;
    bool const late = Frame - since > 6 * TICKS_PER_MINUTE;
    int shots = 0;
    switch (step) {
    case 0:
        since = Frame;
        step = 10;
        for (CELL cell = 0; cell < MAP_CELL_TOTAL && middle < 0; cell++) {
            if ((Map[cell].TType == TEMPLATE_BRIDGE1 || Map[cell].TType == TEMPLATE_BRIDGE2) && Map[cell].TIcon == 0) {
                kind = Map[cell].TType == TEMPLATE_BRIDGE2;
                middle = kind ? cell + 1 + 2 * MAP_CELL_W : cell + 2 + MAP_CELL_W;
                here = kind ? cell + 1 - 3 * MAP_CELL_W : cell - 3 + MAP_CELL_W;
                there = kind ? cell + 1 + 8 * MAP_CELL_W : cell + 8 + MAP_CELL_W;
                step = 1;
            }
        }
        if (step == 1) {
            tank = Feature_Unit(here, false);
            Feature(tank != NULL && Map[middle].Land_Type() != LAND_WATER, "a tank stands at a bridge that can be crossed", middle);
            tank->Assign_Mission(MISSION_MOVE);
            tank->Assign_Destination(::As_Target(there));
        }
        break;
    case 1:
        if (Distance(tank->Coord, Cell_Coord(there)) < 2 * CELL_LEPTON_W || late) {
            Feature(!late && Frame - since < TICKS_PER_MINUTE, "the tank crosses the whole bridge", Frame - since);
            bool const hit = Shoot_Bridge(middle, broken, shots);
            Feature(hit && Map[middle].Land_Type() != LAND_WATER, "shells damage the bridge, it still carries", shots);
            tank->Assign_Mission(MISSION_MOVE);
            tank->Assign_Destination(::As_Target(here));
            since = Frame;
            step = 2;
        }
        break;
    case 2:
        if (Distance(tank->Coord, Cell_Coord(here)) < 2 * CELL_LEPTON_W || late) {
            Feature(!late && Frame - since < TICKS_PER_MINUTE, "the tank crosses the damaged bridge", Frame - since);
            guard = Feature_Unit(middle, false);
            since = Frame;
            step = 3;
        }
        break;
    case 3:
        if (Frame - since > 60) {
            Feature(guard != NULL && Map[Coord_Cell(guard->Coord)].Is_Bridge_Here(), "another tank waits on the bridge");
            bool const hit = Shoot_Bridge(middle, gone, shots);
            Feature(hit && Map[middle].Land_Type() == LAND_WATER, "shells destroy the bridge", shots);
            tank->Assign_Mission(MISSION_MOVE);
            tank->Assign_Destination(::As_Target(there));
            since = Frame;
            step = 4;
        }
        break;
    case 4:
        if (Frame == since + 5) {
            Feature(!guard->IsActive || guard->Strength <= 0, "who stood on it is lost", guard->Strength);
        }
        if (Distance(tank->Coord, Cell_Coord(there)) < 2 * CELL_LEPTON_W || late) {
            Feature(!late && Frame - since > 5 * TICKS_PER_SECOND, "the tank finds the long way round", Frame - since);
            step = 10;
            since = Frame;
        }
        break;
    case 10:
        for (int index = 0; index < Buildings.Count() && prize == NULL; index++) {
            BuildingClass* const building = Buildings.Ptr(index);
            if (building->Is_Prize()) {
                prize = building;
            }
        }
        if (prize == NULL) {
            step = -1;
            fprintf(stderr, "FEATURE end\n");
            break;
        }
        engineer = Feature_Unit(Coord_Cell(prize->Center_Coord()) + 4 * MAP_CELL_W, true, INFANTRY_RENOVATOR);
        patient = Feature_Unit(Coord_Cell(prize->Center_Coord()) - 3 * MAP_CELL_W, true);
        patient->Strength = 5;
        Feature(engineer->What_Action(prize) == ACTION_CAPTURE, "an engineer can take the prize", prize->Class->Type);
        Feature(tank == NULL || tank->Greatest_Threat(THREAT_RANGE | THREAT_BUILDINGS) != prize->As_Target(), "nobody shoots at it unasked");
        engineer->Assign_Mission(MISSION_CAPTURE);
        engineer->Assign_Destination(prize->As_Target());
        engineer->Assign_Target(prize->As_Target());
        since = Frame;
        step = 11;
        break;
    case 11:
        if (prize->House == PlayerPtr || late) {
            Feature(!late, "the prize changes hands", Frame - since);
            Rule.DerrickIncome = 10000; // So that costs and refunds of a production from before the test do not matter.
            money = PlayerPtr->Available_Money();
            since = Frame;
            step = 12;
        }
        break;
    case 12:
        earned += std::max(0, PlayerPtr->Available_Money() - money);
        money = PlayerPtr->Available_Money();
        if (Frame - since >= 30 * TICKS_PER_SECOND) {
            if (*prize == STRUCT_PUMP) {
                Feature((earned + 5000) / Rule.DerrickIncome == 3, "it earns money", earned);
            } else {
                Feature(patient->IsActive && patient->Strength > 30, "it heals a soldier", patient->Strength);
            }
            step = -1;
            fprintf(stderr, "FEATURE end\n");
        }
        break;
    }
}

// IRONSIGNAL_MOVES=5 writes every five steps where everything that drives or walks is, for tests/movement.py: kind and
// number, type, house, position in leptons, facing, destination cell, whether it is moving, order, whether it has a target.
static void Print_Moves(void)
{
    static int const every = std::max(1, atoi(getenv("IRONSIGNAL_MOVES")));
    if (Frame % every != 0) {
        return;
    }
    for (int index = 0; index < Logic.Count(); index++) {
        ObjectClass* const object = Logic[index];
        if (!object->Is_Foot() || object->What_Am_I() == RTTI_AIRCRAFT || object->IsInLimbo || object->Strength <= 0) {
            continue;
        }
        FootClass* const foot = (FootClass*)object;
        printf("M %d %d:%d %s %d %d,%d %d %d %d%d%d%d %s\n", (int)Frame, (int)foot->What_Am_I(), foot->ID, foot->Class_Of().IniName,
               (int)foot->Owner(), Coord_X(foot->Center_Coord()), Coord_Y(foot->Center_Coord()), (int)foot->PrimaryFacing.Current(),
               Target_Legal(foot->NavCom) ? (int)As_Cell(foot->NavCom) : -1, (int)foot->IsDriving, (int)foot->IsRotating,
               (int)Target_Legal(foot->TarCom), (int)foot->IsTethered, MissionClass::Mission_Name(foot->Get_Mission()));
    }
    if (Frame % (every * 20) == 0) {
        for (int index = 0; index < Buildings.Count(); index++) {
            BuildingClass const* const building = Buildings.Ptr(index);
            if (!building->IsInLimbo && building->Strength > 0) {
                printf("B %d %d %s %d %d,%d\n", (int)Frame, building->ID, building->Class->IniName, (int)building->House->ActLike,
                       Coord_XCell(building->Coord), Coord_YCell(building->Coord));
            }
        }
    }
}

// IRONSIGNAL_MARCH=9000: from that step on the computers rest, all are friends and every unit follows orders like those of
// a person: groups of up to eight are sent to a free place beside some building, once a minute. The bases are in the way.
static void March(void)
{
    int const start = atoi(getenv("IRONSIGNAL_MARCH"));
    if (Frame < start) {
        return;
    }
    if (Frame == start) {
        for (int index = 0; index < Houses.Count(); index++) {
            HouseClass* const house = Houses.Ptr(index);
            house->IsHuman = true;
            house->IsBaseBuilding = false;
            for (int other = 0; other < Houses.Count(); other++) {
                house->Make_Ally(Houses.Ptr(other)->Class->House);
            }
        }
        while (Teams.Count() > 0) {
            delete Teams.Ptr(0);
        }
        Rule.IsLastStand = false;
    }
    if ((Frame - start) % TICKS_PER_MINUTE != 0 || Buildings.Count() == 0) {
        return;
    }
    int members = 0;
    CELL goal = 0;
    for (int index = 0; index < Logic.Count(); index++) {
        FootClass* const foot = Logic[index]->Is_Foot() ? (FootClass*)Logic[index] : NULL;
        if (foot == NULL || foot->IsInLimbo || foot->Strength <= 0 || (foot->What_Am_I() != RTTI_UNIT && foot->What_Am_I() != RTTI_INFANTRY)
            || (foot->What_Am_I() == RTTI_UNIT && *(UnitClass*)foot == UNIT_HARVESTER)) {
            continue;
        }
        TechnoTypeClass const* const type = foot->Techno_Type_Class();
        if (members++ % 8 == 0 || goal == 0) {
            CELL const beside = Coord_Cell(Buildings.Ptr(Random_Pick(0, Buildings.Count() - 1))->Center_Coord());
            goal = Map.Nearby_Location(beside, type->Speed, Map[foot->Center_Coord()].Zones[type->MZone], type->MZone);
        }
        foot->Assign_Target(TARGET_NONE);
        foot->Assign_Mission(MISSION_MOVE);
        foot->Assign_Destination(::As_Target(goal));
        printf("O %d %d:%d %d\n", (int)Frame, (int)foot->What_Am_I(), foot->ID, (int)goal);
    }
}

void Quick_Start_Report(void)
{
    if (QuickReport && QuickStartWatch && Session.Type == GAME_NORMAL && getenv("IRONSIGNAL_HUNT") != NULL) {
        // Plays a mission in the simplest way: from this frame on everybody is sent against the closest enemy.
        if (Frame >= atoi(getenv("IRONSIGNAL_HUNT")) && Frame % (5 * TICKS_PER_SECOND) == 0) {
            TechnoClass* lead = NULL;
            static bool fleet = false; // Ships wait until there are three.
            int const ships = Vessels.Count() - Rival()->CurVessels;
            fleet = ships >= 3 || (fleet && ships > 1);
            for (int index = 0; index < Logic.Count(); index++) {
                TechnoClass* const own = Logic[index]->Is_Foot() ? (TechnoClass*)Logic[index] : NULL;
                if (own != NULL && Scen.Theater == THEATER_INTERIOR && Scen.GlobalFlags[1] && !Is_Dangerous(own->Coord, 7)) {
                    continue;
                }
                if (own != NULL && own->What_Am_I() == RTTI_AIRCRAFT) {
                    continue; // See Play_Sky().
                }
                if (own != NULL && own->What_Am_I() == RTTI_VESSEL && !fleet) {
                    continue;
                }
                if (own == NULL || own->Strength <= 0 || own->Owner() != PlayerPtr->Class->House || !own->Is_Weapon_Equipped()
                    || (own->What_Am_I() == RTTI_INFANTRY && ((InfantryClass*)own)->Class->IsCivilian)
                    || (own->What_Am_I() == RTTI_UNIT && *(UnitClass*)own == UNIT_APC)) {
                    continue;
                }
                // Inside a building the squad stays together and follows the first of them.
                if (lead == NULL || Scen.Theater != THEATER_INTERIOR) {
                    lead = own;
                }
                TechnoClass* target = NULL;
                for (int other = 0; other < Logic.Count(); other++) {
                    TechnoClass* const enemy = Logic[other]->Is_Techno() ? (TechnoClass*)Logic[other] : NULL;
                    if (enemy != NULL && !PlayerPtr->Is_Ally(enemy->Owner()) && enemy->Strength > 0
                        && (Scen.Theater != THEATER_INTERIOR || !Is_Covered(enemy->Coord)
                            || (enemy->What_Am_I() == RTTI_BUILDING && *(BuildingClass*)enemy == STRUCT_ADVANCED_POWER))
                        && (!Is_Wanted(enemy) || getenv("IRONSIGNAL_ROUGH") != NULL) // Not what the mission still needs.
                        && (enemy->What_Am_I() == RTTI_VESSEL ? own->What_Am_I() == RTTI_VESSEL : own->What_Am_I() != RTTI_VESSEL)
                        && !(enemy->What_Am_I() == RTTI_BUILDING
                             && (*(BuildingClass*)enemy == STRUCT_BARREL || (*(BuildingClass*)enemy == STRUCT_TESLA && enemy->House->Power_Fraction() >= 1)))
                        && (target == NULL || lead->Distance(enemy) < lead->Distance(target))) {
                        target = enemy;
                    }
                }
                if (Next_Goal() != NULL && own->What_Am_I() != RTTI_VESSEL && (target == NULL || own->Distance(target) > 7 * CELL_LEPTON_W)) {
                    target = Next_Goal();
                }
                if ((PlayerPtr->ActiveBScan & STRUCTF_SHIP_YARD) && own->What_Am_I() == RTTI_INFANTRY
                    && (target == NULL || Distance(target->Coord, Cell_Coord(Scen.Waypoint[2])) > 12 * CELL_LEPTON_W)) {
                    // The soldiers guard the shipyard, everybody else goes on.
                    if (Distance(own->Coord, Cell_Coord(Scen.Waypoint[2])) > 4 * CELL_LEPTON_W) {
                        Queue_Mission(TargetClass(own), MISSION_MOVE, TARGET_NONE, As_Target(Scen.Waypoint[2]));
                    }
                    continue;
                }
                if (target != NULL) {
                    // As the order of a player does.
                    own->Transmit_Message(RADIO_OVER_OUT);
                    if (((FootClass*)own)->Team) {
                        ((FootClass*)own)->Team->Remove((FootClass*)own);
                    }
                    own->Assign_Target(target->As_Target());
                    own->Assign_Mission(MISSION_ATTACK);
                }
            }
        }
    }
    if (QuickReport && QuickStartWatch && Session.Type == GAME_NORMAL && getenv("IRONSIGNAL_HUNT") != NULL
        && Frame >= atoi(getenv("IRONSIGNAL_HUNT")) && Frame % (3 * TICKS_PER_SECOND) == 0) {
        Play_Specialists();
        Play_Sky();
    }
    if (QuickReport && QuickStartWatch && Session.Type == GAME_NORMAL && getenv("IRONSIGNAL_STRENGTH") != NULL && Frame == 2) {
        // Percent: the test player's weapons and armor are so much better or worse. See ironsignal/tests/difficulty.py.
        fixed const strength(Bound(atoi(getenv("IRONSIGNAL_STRENGTH")), 10, 1000), 100);
        PlayerPtr->FirepowerBias = PlayerPtr->FirepowerBias * strength;
        PlayerPtr->ArmorBias = PlayerPtr->ArmorBias / strength;
    }
    if (QuickReport && QuickStartWatch && Session.Type == GAME_NORMAL && getenv("IRONSIGNAL_BUILD") != NULL) {
        Net_Auto_Build_Base();
    }
    if (QuickReport && QuickStartWatch && getenv("IRONSIGNAL_LOAD") != NULL && Frame == 5) {
        // Continues the game that another run saved.
        bool const loaded = Load_Game(1);
        printf("LOAD frame=%d %s objects=%d\n", (int)Frame, loaded ? "ok" : "failed", Logic.Count());
    }
    if (QuickReport && QuickStartWatch && getenv("IRONSIGNAL_SAVE") != NULL && Frame == atoi(getenv("IRONSIGNAL_SAVE"))) {
        // Saves, goes on for a while in another state, and returns to the saved one.
        static bool saved = false;
        if (!saved) {
            saved = true;
            printf("SAVE frame=%d %s objects=%d\n", (int)Frame, Save_Game(1, "Test") ? "ok" : "failed", Logic.Count());
            Rival()->Do_All_To_Hunt();
            for (int index = Infantry.Count() - 1; index >= 0; index--) {
                delete Infantry.Ptr(index);
            }
            bool const loaded = Load_Game(1);
            printf("LOAD frame=%d %s objects=%d\n", (int)Frame, loaded ? "ok" : "failed", Logic.Count());
        }
    }
    if (QuickReport && QuickStartWatch && getenv("IRONSIGNAL_TRACE") != NULL && Frame % (getenv("IRONSIGNAL_TRACE")[0] == '2' ? 1 : 15 * TICKS_PER_SECOND) == 0) {
        // Where everybody is: house, type, cell, strength and order.
        for (int index = 0; index < Logic.Count(); index++) {
            ObjectClass* const object = Logic[index];
            if (object->Is_Techno()) {
                printf("TRACE %d %s %s %d,%d %d %s%s%s\n", (int)Frame, HouseClass::As_Pointer(object->Owner())->Class->IniName, object->Class_Of().IniName,
                       Coord_XCell(object->Coord), Coord_YCell(object->Coord), object->Strength, MissionClass::Mission_Name(object->Get_Mission()),
                       ((TechnoClass*)object)->IsDiscoveredByPlayer ? " seen" : "", Map[Coord_Cell(object->Coord)].Is_Visible(PlayerPtr) ? " open" : "");
            }
        }
    }
    if (QuickReport && QuickStartWatch && Session.Type != GAME_NORMAL && Frame == 2) {
        // The computer plays the own side as well and the whole map is visible.
        PlayerPtr->IsHuman = false;
        PlayerPtr->IsStarted = true;
        PlayerPtr->IQ = Rule.MaxIQ;
        PlayerPtr->IsBaseBuilding = true;
        Rule.IsLastStand = Rule.IsLastStand && getenv("IRONSIGNAL_NO_LAST_STAND") == NULL;
        // For comparisons "10" gives only the first player the new way to attack.
        char const* strike = getenv("IRONSIGNAL_STRIKE");
        for (int index = 0; strike != NULL && strike[index] != '\0' && index < 8; index++) {
            HouseClass* house = HouseClass::As_Pointer((HousesType)(HOUSE_MULTI1 + index));
            if (house != NULL) {
                house->IsStrikeForce = strike[index] == '1';
            }
        }
        for (int index = 0; index < MAX_PLAYERS * MAX_PLAYERS; index++) {
            int const one = index / MAX_PLAYERS, other = index % MAX_PLAYERS;
            HouseClass* house = HouseClass::As_Pointer((HousesType)(HOUSE_MULTI1 + one));
            if (house != NULL && one != other && Quick_Start_Team(one) > 0 && Quick_Start_Team(one) == Quick_Start_Team(other)) {
                house->Make_Ally((HousesType)(HOUSE_MULTI1 + other));
            }
        }
        Debug_Unshroud = true;
    }
    if (QuickReport && QuickStartWatch && Session.Type != GAME_NORMAL) {
        Unit_Lab_Frame();
    }
    if (QuickReport && QuickStartWatch && Frame % 150 == 10) {
        // For screenshots: "x,y,width" in cells moves the view there.
        char const* place = getenv("IRONSIGNAL_VIEW");
        int x, y, width;
        if (place != NULL && sscanf(place, "%d,%d,%d", &x, &y, &width) == 3) {
            Scene3D_Set_Width((float)width);
            Map.Center_Map(XY_Coord(x * CELL_LEPTON_W, y * CELL_LEPTON_H));
        } else if (PlayerPtr->Center) {
            Map.Center_Map(PlayerPtr->Center);
        }
    }
    if (QuickReport && QuickStartWatch && getenv("IRONSIGNAL_FX") != NULL && Frame % 6 == 0) {
        // Shows the effects side by side; only for looking at them.
        static AnimType const types[] = {ANIM_FBALL1, ANIM_ART_EXP1, ANIM_VEH_HIT1, ANIM_FRAG1, ANIM_NAPALM3, ANIM_FIRE_MED,
                                         ANIM_SMOKE_M, ANIM_WATER_EXP1, ANIM_PIFFPIFF, ANIM_ATOM_BLAST, ANIM_MUZZLE_FLASH, ANIM_FIRE_SMALL};
        int which = (Frame / 6) % ARRAY_SIZE(types);
        COORDINATE middle = Coord_Add(Map.TacticalCoord, XY_Coord(Map.TacLeptonWidth / 2, Map.TacLeptonHeight / 2));
        new AnimClass(types[which], Coord_Add(middle, XY_Coord((which % 4 - 2) * 0x400 + 0x200, (which / 4 - 1) * 0x380)));
    }
    if (QuickReport && QuickStartWatch && getenv("IRONSIGNAL_FEATURES") != NULL) {
        Try_Features();
    }
    if (QuickReport && QuickStartWatch && getenv("IRONSIGNAL_MARCH") != NULL) {
        March();
    }
    if (QuickReport && QuickStartWatch && getenv("IRONSIGNAL_MOVES") != NULL) {
        Print_Moves();
    }
    if (QuickReport && QuickStartWatch && getenv("IRONSIGNAL_DOOM") != NULL && Frame > 900 && Frame % 40 == 0) {
        // Destroys one thing after the other at normal speed, only for looking at it.
        QuickStartFast = false;
        int x = 0, y = 0;
        sscanf(getenv("IRONSIGNAL_DOOM"), "%d,%d", &x, &y);
        const COORDINATE place = Cell_Coord(XY_Cell(x, y));
        TechnoClass* doomed = NULL;
        for (int index = 0; index < (Frame % 80 == 0 ? Buildings.Count() : Units.Count()); index++) {
            TechnoClass* each = Frame % 80 == 0 ? (TechnoClass*)Buildings.Ptr(index) : (TechnoClass*)Units.Ptr(index);
            if (each->Strength > 0 && !each->IsInLimbo && (doomed == NULL || Distance(each->Center_Coord(), place) < Distance(doomed->Center_Coord(), place))) {
                doomed = each;
            }
        }
        if (doomed != NULL) {
            int damage = 9999;
            doomed->Take_Damage(damage, 0, WARHEAD_HE, NULL, true);
        }
    }
    if (QuickStartShelf) {
        Show_Shelf();
    }
    if (QuickReport && QuickStartWatch && Frame == 40) {
        Map.SidebarClass::Activate(1);
        for (int index = 0; index < SPC_COUNT && getenv("IRONSIGNAL_FX") != NULL; index++) { // Their buttons.
            PlayerPtr->SuperWeapon[index].Enable(true, true, true);
            if (index % 2 == 0) {
                PlayerPtr->SuperWeapon[index].Forced_Charge(true);
            }
            Map.Add(RTTI_SPECIAL, index);
        }
    }
    if (QuickReport && !QuickStartWatch && Frame % TICKS_PER_SECOND == 0) {
        // Tests with real touches need to know where to touch.
        int x, y;
        for (int index = 0; index < Units.Count(); index++) {
            UnitClass const* unit = Units.Ptr(index);
            if (unit->Is_Owned_By_Player() && *unit == UNIT_MCV && Scene3D_Window_Place(unit, x, y)) {
                fprintf(stderr, "PLACE frame=%d mcv %d %d\n", (int)Frame, x, y);
            }
        }
        for (int index = 0; index < Buildings.Count(); index++) {
            BuildingClass const* building = Buildings.Ptr(index);
            if (building->Is_Owned_By_Player() && Scene3D_Window_Place(building, x, y)) {
                fprintf(stderr, "PLACE frame=%d %s %d %d\n", (int)Frame, building->Class->IniName, x, y);
            }
        }
    }
    if (Frame >= atoi(getenv("IRONSIGNAL_FRAMES") != NULL ? getenv("IRONSIGNAL_FRAMES") : "2000000000")) {
        Quick_Start_Result();
    }
    // To look at the end of a battle: "300" wins at that frame, "-300" loses.
    int const end = QuickReport && getenv("IRONSIGNAL_VICTORY") != NULL ? atoi(getenv("IRONSIGNAL_VICTORY")) : 0;
    if (end != 0 && Frame == abs(end) && Session.Type == GAME_NORMAL) {
        end > 0 ? PlayerPtr->Flag_To_Win() : PlayerPtr->Flag_To_Lose();
    } else if (end != 0 && Frame == abs(end)) {
        for (int index = 0; index < Session.MaxPlayers; index++) {
            HouseClass* house = HouseClass::As_Pointer((HousesType)(HOUSE_MULTI1 + index));
            if (house != NULL && !house->IsDefeated && (house == PlayerPtr) == (end < 0)) {
                house->MPlayer_Defeated();
            }
        }
    }
    if (!QuickReport || Frame % (15 * TICKS_PER_SECOND) != 0) {
        return;
    }
    for (int index = 0; index < Houses.Count(); index++) {
        HouseClass const* house = Houses.Ptr(index);
        if (house->Class->House < HOUSE_MULTI1) {
            continue;
        }
        if (getenv("IRONSIGNAL_REPORT") != NULL) {
            house->Report();
        }
        DBG_INFO("REPORT frame=%d house=%s human=%d defeated=%d money=%d power=%d/%d units=%d infantry=%d buildings=%d "
                 "killed=%d",
                 (int)Frame,
                 house->IniName,
                 (int)house->IsHuman,
                 (int)house->IsDefeated,
                 (int)house->Available_Money(),
                 (int)house->Power,
                 (int)house->Drain,
                 (int)house->CurUnits,
                 (int)house->CurInfantry,
                 (int)house->CurBuildings,
                 (int)(house->UnitsLost + house->BuildingsLost));
    }
}

bool Quick_Start_Is_Unattended(void)
{
    return (QuickReport && QuickStartWatch);
}

bool Quick_Start_Is_Blind(void)
{
    static bool const wanted = getenv("IRONSIGNAL_BLIND") != NULL;
    return (wanted && QuickStartFast && Quick_Start_Is_Unattended());
}
