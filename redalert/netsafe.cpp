// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "netsafe.h"
#include "common/debugstring.h"
#include "common/keyframe.h"
#include <stdarg.h>

static FILE* NetLogFile = NULL;

void Net_Open_Log(char const* name)
{
    if (NetLogFile != NULL) {
        fclose(NetLogFile);
    }
    NetLogFile = fopen(name, "w");
}

void Net_Log(char const* format, ...)
{
    char text[512];
    va_list args;

    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    DBG_INFO("NET %s", text);
    if (NetLogFile != NULL) {
        fprintf(NetLogFile, "%s\n", text);
        fflush(NetLogFile);
    }
}

unsigned int Net_Data_Checksum(void)
{
    static unsigned int checksum = 0;

    /*
    ** The rules do not change while the program runs. The animations of a theater are loaded later and do not count.
    */
    if (checksum == 0) {
        int values[4];
        values[0] = le32toh(IRON_NET_PROTOCOL);
        values[1] = le32toh(RuleINI.Get_Unique_ID());
        values[2] = le32toh(AftermathINI.Get_Unique_ID());
        values[3] = le32toh((int)Is_Aftermath_Installed());
        unsigned int hash = Net_Hash(values, sizeof(values));
        hash = Net_Hash(EventClass::EventLength, sizeof(EventClass::EventLength), hash);

        /*
        ** The length of an animation decides when its damage is done and when a building is ready.
        */
        for (int index = ANIM_FIRST; index < ANIM_COUNT; index++) {
            AnimTypeClass const& type = AnimTypeClass::As_Reference((AnimType)index);
            int frames = 0;
            if (!type.IsTheater && type.Get_Image_Data() != NULL) {
                frames = le32toh((int)Get_Build_Frame_Count(type.Get_Image_Data()));
            }
            hash = Net_Hash(&frames, sizeof(frames), hash);
        }
        for (int index = STRUCT_FIRST; index < STRUCT_COUNT; index++) {
            BuildingTypeClass const& type = BuildingTypeClass::As_Reference((StructType)index);
            int frames = 0;
            if (type.Get_Buildup_Data() != NULL) {
                frames = le32toh((int)Get_Build_Frame_Count(type.Get_Buildup_Data()));
            }
            hash = Net_Hash(&frames, sizeof(frames), hash);
        }
        checksum = hash != 0 ? hash : 1;
    }
    return (checksum);
}

bool Net_Clean_Lobby_Packet(GlobalPacketType& packet)
{
    Net_Clean_Text(packet.Name, sizeof(packet.Name));

    switch (packet.Command) {
    case NET_ANSWER_PLAYER:
    case NET_QUERY_JOIN:
    case NET_CONFIRM_JOIN:
        return (packet.PlayerInfo.House >= HOUSE_FIRST && packet.PlayerInfo.House < HOUSE_COUNT
                && packet.PlayerInfo.Color >= PCOLOR_FIRST && packet.PlayerInfo.Color < MAX_MPLAYER_COLORS
                && packet.Name[0] != '\0');

    case NET_ANSWER_GAME:
        return (packet.Name[0] != '\0');

    case NET_CHAT_ANNOUNCE:
        return (packet.Chat.Color >= PCOLOR_FIRST && packet.Chat.Color < PCOLOR_COUNT);

    case NET_MESSAGE:
        Net_Clean_Text(packet.Message.Buf, sizeof(packet.Message.Buf));
        return (packet.Message.Color >= PCOLOR_FIRST && packet.Message.Color < PCOLOR_COUNT);

    case NET_GAME_OPTIONS:
        Net_Clean_Text(packet.ScenarioInfo.Scenario, sizeof(packet.ScenarioInfo.Scenario));
        Net_Clean_Text((char*)packet.ScenarioInfo.FileDigest, sizeof(packet.ScenarioInfo.FileDigest));
        return (Net_Is_Plain_File_Name(packet.ScenarioInfo.ShortFileName, sizeof(packet.ScenarioInfo.ShortFileName))
                && packet.ScenarioInfo.BuildLevel >= 1 && packet.ScenarioInfo.BuildLevel <= 98
                && packet.ScenarioInfo.AIPlayers < MAX_PLAYERS && packet.ScenarioInfo.GameSpeed <= 15
                && packet.ScenarioInfo.Credits <= 1000000
                && packet.ScenarioInfo.FileLength <= 16 * 1024 * 1024
                && VerNum.Version_Protocol(packet.ScenarioInfo.Version & ~0x80000000u)
                       == COMM_PROTOCOL_MULTI_E_COMP);

    case NET_FILE_INFO:
        return (Net_Is_Plain_File_Name(packet.ScenarioInfo.ShortFileName, sizeof(packet.ScenarioInfo.ShortFileName))
                && le32toh(packet.ScenarioInfo.FileLength) > 0
                && le32toh(packet.ScenarioInfo.FileLength) <= 16 * 1024 * 1024);

    case NET_GO:
    case NET_LOADGAME:
        return (packet.ResponseTime.OneWay >= 1 && packet.ResponseTime.OneWay <= 250);

    case NET_QUERY_GAME:
    case NET_QUERY_PLAYER:
    case NET_CHAT_REQUEST:
    case NET_REJECT_JOIN:
    case NET_SIGN_OFF:
    case NET_PING:
    case NET_REQ_SCENARIO:
    case NET_READY_TO_GO:
    case NET_NO_SCENARIO:
        return (true);

    default:
        return (false);
    }
}

bool Net_Check_Game_Packet(void const* packet, int length, int id)
{
    static NetEventLayoutType const layout = {sizeof(EventClass::EventType),
                                              offsetof(EventClass, Data),
                                              sizeof(xTargetClass),
                                              EventClass::LAST_EVENT,
                                              EventClass::EventLength,
                                              EventClass::FRAMESYNC,
                                              EventClass::FRAMEINFO,
                                              EventClass::MEGAMISSION,
                                              EventClass::ADDPLAYER,
                                              MAX_EVENTS + 1};
    EventClass const* event = (EventClass const*)packet;
    int const info_size = (int)(offsetof(EventClass, Data) + size_of(EventClass, Data.FrameInfo));

    if (length < info_size || Session.CommProtocol != COMM_PROTOCOL_MULTI_E_COMP) {
        NetCounters.BadEvents++;
        return (false);
    }
    if (event->Type != EventClass::FRAMESYNC) {
        if (Net_Check_Compressed_Events(packet, length, layout) < 1) {
            NetCounters.BadEvents++;
            return (false);
        }
    }

    /*
    ** Nobody can be further ahead than the distance that all of us have agreed on. The distance may have been
    ** a different one when the packet was sent.
    */
    int const sent_at = (int)event->Frame - (int)event->Data.FrameInfo.Delay;
    if ((int)event->ID != id || event->Data.FrameInfo.Delay > 250 || sent_at < -8 || sent_at > (int)Frame + 1024) {
        NetCounters.BadEventData++;
        return (false);
    }
    return (true);
}

static bool Is_Sane_Target(xTargetClass const& target)
{
    if (!target.Is_Valid()) {
        return (true);
    }
    if (target == RTTI_CELL) {
        // Two coordinates of 12 bit in units of a sixteenth of a cell, see As_Target(CELL).
        return ((target.Value() & 0xFFF) < 16 * MAP_CELL_W && (target.Value() >> 12) < 16 * MAP_CELL_H);
    }
    return (As_Object(target.As_TARGET(), false) != NULL);
}

static bool Is_Sane_Cell(CELL cell)
{
    return ((unsigned)cell < MAP_CELL_TOTAL);
}

static bool Is_Sane_Factory(RTTIType type, int id)
{
    switch (type) {
    case RTTI_AIRCRAFT:
    case RTTI_AIRCRAFTTYPE:
        return (id >= AIRCRAFT_FIRST && id < AIRCRAFT_COUNT);
    case RTTI_BUILDING:
    case RTTI_BUILDINGTYPE:
        return (id >= STRUCT_FIRST && id < STRUCT_COUNT);
    case RTTI_INFANTRY:
    case RTTI_INFANTRYTYPE:
        return (id >= INFANTRY_FIRST && id < INFANTRY_COUNT);
    case RTTI_UNIT:
    case RTTI_UNITTYPE:
        return (id >= UNIT_FIRST && id < UNIT_COUNT);
    case RTTI_VESSEL:
    case RTTI_VESSELTYPE:
        return (id >= VESSEL_FIRST && id < VESSEL_COUNT);
    default:
        return (false);
    }
}

static bool Is_Sane_Mission(int mission)
{
    return (mission >= MISSION_NONE && mission < MISSION_COUNT);
}

bool Net_Event_Is_Sane(EventClass const& event)
{
    bool ok = Houses.Raw_Ptr(event.ID) != NULL;

    switch (event.Type) {
    case EventClass::ALLY:
        ok = ok && event.Data.General.Value >= HOUSE_FIRST && event.Data.General.Value < HOUSE_COUNT
             && Houses.Raw_Ptr(event.Data.General.Value) != NULL;
        break;

    case EventClass::MEGAMISSION_F:
        ok = ok && event.Data.MegaMission_F.Speed >= SPEED_NONE && event.Data.MegaMission_F.Speed < SPEED_COUNT
             && event.Data.MegaMission_F.MaxSpeed >= MPH_IMMOBILE && event.Data.MegaMission_F.MaxSpeed <= 255;
        // fallthrough
    case EventClass::MEGAMISSION:
        ok = ok && Is_Sane_Target(event.Data.MegaMission.Whom) && Is_Sane_Mission(event.Data.MegaMission.Mission)
             && Is_Sane_Target(event.Data.MegaMission.Target) && Is_Sane_Target(event.Data.MegaMission.Destination);
        break;

    case EventClass::IDLE:
    case EventClass::SCATTER:
    case EventClass::PRIMARY:
    case EventClass::REPAIR:
    case EventClass::SELL:
        ok = ok && Is_Sane_Target(event.Data.Target.Whom);
        break;

    case EventClass::ARCHIVE:
        ok = ok && Is_Sane_Target(event.Data.NavCom.Whom) && Is_Sane_Target(event.Data.NavCom.Where);
        break;

    case EventClass::PLACE:
        ok = ok && Is_Sane_Factory(event.Data.Place.Type, 0)
             && (event.Data.Place.Cell == -1 || Is_Sane_Cell(event.Data.Place.Cell));
        break;

    case EventClass::PRODUCE:
        ok = ok && Is_Sane_Factory(event.Data.Specific.Type, event.Data.Specific.ID);
        break;

    case EventClass::SUSPEND:
    case EventClass::ABANDON:
        ok = ok && Is_Sane_Factory(event.Data.Specific.Type, 0);
        break;

    case EventClass::SPECIAL_PLACE:
        ok = ok && event.Data.Special.ID >= SPC_NONE && event.Data.Special.ID < SPC_COUNT
             && Is_Sane_Cell(event.Data.Special.Cell);
        break;

    case EventClass::SELLCELL:
        ok = ok && Is_Sane_Cell(event.Data.SellCell.Cell);
        break;

    case EventClass::ANIMATION:
        ok = ok && event.Data.Anim.What >= ANIM_FIRST && event.Data.Anim.What < ANIM_COUNT
             && event.Data.Anim.Owner >= HOUSE_NONE && event.Data.Anim.Owner < HOUSE_COUNT
             && Is_Sane_Cell(Coord_Cell(event.Data.Anim.Where)) && (event.Data.Anim.Where & 0x80008000u) == 0;
        break;

    case EventClass::EXPEL:
        ok = ok && event.Data.General.Value >= HOUSE_MULTI1 && event.Data.General.Value < HOUSE_COUNT
             && Houses.Raw_Ptr(event.Data.General.Value) != NULL;
        break;

    case EventClass::GAMESPEED:
        ok = ok && event.Data.General.Value >= 0 && event.Data.General.Value <= 15;
        break;

    case EventClass::RESPONSE_TIME:
        ok = ok && event.Data.FrameInfo.Delay >= 1;
        break;

    case EventClass::TIMING:
        ok = ok && event.Data.Timing.MaxAhead >= 1 && event.Data.Timing.MaxAhead <= 250
             && event.Data.Timing.DesiredFrameRate >= 1 && event.Data.Timing.DesiredFrameRate <= 60;
        break;

    default:
        break;
    }

    if (!ok) {
        NetCounters.BadEventData++;
        Net_Log("BADEVENT frame=%d player=%d type=%d", (int)Frame, (int)event.ID, (int)event.Type);
    }
    return (ok);
}

static int Fouls[HOUSE_COUNT];

int Net_Fouls(HousesType house)
{
    return (house >= HOUSE_FIRST && house < HOUSE_COUNT ? Fouls[house] : 0);
}

void Net_Clear_Fouls(void)
{
    memset(Fouls, 0, sizeof(Fouls));
}

/*
** The missions that a player can choose with the mouse, the keyboard or the touch bar. All others are the business of
** the computer; some of them do things that a player has to earn first, such as launching a missile.
*/
static bool Is_Player_Mission(TechnoClass const* techno, int mission)
{
    switch (mission) {
    case MISSION_ATTACK:
        return (true);

    case MISSION_MOVE:
    case MISSION_QMOVE:
    case MISSION_ENTER:
    case MISSION_CAPTURE:
    case MISSION_SABOTAGE:
    case MISSION_HARVEST:
    case MISSION_GUARD_AREA:
    case MISSION_UNLOAD:
        return (techno->Is_Foot());

    default:
        return (false);
    }
}

/*
** Orders to objects that have just been destroyed are normal and have no effect.
*/
static bool Is_Own(HouseClass const* house, xTargetClass const& target)
{
    TechnoClass const* techno = target.As_Techno();
    return (techno == NULL || !techno->IsActive || techno->House == house);
}

static bool Is_Master(HouseClass const* house)
{
    for (int index = 0; index < Session.MaxPlayers; index++) {
        HouseClass const* first = HouseClass::As_Pointer((HousesType)(HOUSE_MULTI1 + index));
        if (first != NULL && first->IsHuman) {
            return (first == house);
        }
    }
    return (false);
}

static bool Is_Legal_Place(HouseClass* house, RTTIType kind, CELL cell)
{
    bool const is_building = kind == RTTI_BUILDING || kind == RTTI_BUILDINGTYPE;
    if (!is_building || cell == -1) {
        return (!is_building && cell == -1); // Units leave the factory on their own.
    }

    FactoryClass* factory = house->Fetch_Factory(kind);
    if (factory == NULL || !factory->Has_Completed() || factory->Get_Object() == NULL) {
        return (true); // Clicked twice. Place_Object ignores it.
    }

    BuildingTypeClass const* type = ((BuildingClass const*)factory->Get_Object())->Class;
    bool const passed = PassedProximity; // Belongs to the cursor.
    bool const is_near = Map.Passes_Proximity_Check(type, house->Class->House, type->Occupy_List(true), cell);
    PassedProximity = passed;
    return (is_near);
}

bool Net_Event_Is_Allowed(EventClass const& event)
{
    HouseClass* house = Houses.Raw_Ptr(event.ID);
    bool ok = true;

    switch (event.Type) {
    case EventClass::MEGAMISSION_F:
    case EventClass::MEGAMISSION: {
        TechnoClass const* techno = event.Data.MegaMission.Whom.As_Techno();
        ok = Is_Own(house, event.Data.MegaMission.Whom)
             && (techno == NULL || !techno->IsActive || Is_Player_Mission(techno, event.Data.MegaMission.Mission))
             && (event.Type != EventClass::MEGAMISSION_F || event.Data.MegaMission_F.Speed != SPEED_WINGED
                 || (techno != NULL && techno->What_Am_I() == RTTI_AIRCRAFT));
        break;
    }

    case EventClass::IDLE:
    case EventClass::SCATTER:
    case EventClass::PRIMARY:
    case EventClass::REPAIR:
    case EventClass::SELL:
        ok = Is_Own(house, event.Data.Target.Whom);
        break;

    case EventClass::ARCHIVE:
        ok = Is_Own(house, event.Data.NavCom.Whom);
        break;

    case EventClass::PRODUCE:
        // A suspended production goes on even without the building that it needed at first.
        ok = house->Fetch_Factory(event.Data.Specific.Type) != NULL
             || house->Can_Build(Fetch_Techno_Type(event.Data.Specific.Type, event.Data.Specific.ID), house->ActLike);
        break;

    case EventClass::PLACE:
        ok = Is_Legal_Place(house, event.Data.Place.Type, event.Data.Place.Cell);
        break;

    case EventClass::ANIMATION:
        // Only the mark on the ground. Others would burn or explode.
        ok = event.Data.Anim.What == ANIM_MOVE_FLASH && event.Data.Anim.Owner == house->Class->House
             && event.Data.Anim.Visible == 1 << house->Class->House;
        break;

    case EventClass::TIMING:
        ok = Is_Master(house);
        break;

    case EventClass::ALLY:
        // The teams of the lobby are made right at the start, and then they are fixed.
        if (Session.IsRanked && Frame > 300) {
            return (false);
        }
        break;

    case EventClass::GAMESPEED:
    case EventClass::SAVEGAME:
        // Fixed in a ranked match. A player who has not been told so has done nothing wrong.
        if (Session.IsRanked) {
            return (false);
        }
        break;

    case EventClass::EMPTY:
    case EventClass::DESTRUCT:
    case EventClass::SUSPEND:
    case EventClass::ABANDON:
    case EventClass::SPECIAL_PLACE:
    case EventClass::SELLCELL:
    case EventClass::PROCESS_TIME:
    case EventClass::PROPOSE_DRAW:
    case EventClass::RETRACT_DRAW:
    case EventClass::EXPEL:
        break;

    default:
        ok = false;
        break;
    }

    if (!ok) {
        Fouls[house->Class->House]++;
        Net_Log("FOUL frame=%d player=%d type=%d count=%d",
                (int)Frame,
                (int)event.ID,
                (int)event.Type,
                Fouls[house->Class->House]);
    }
    return (ok);
}

/*
** Works on values and not on bytes, so that all kinds of machines get the same result.
*/
class ChecksumClass
{
public:
    void Add(uint32_t value)
    {
        Sum = (Sum ^ value) * 0x9E3779B97F4A7C15ull;
        Sum ^= Sum >> 32;
    }
    uint64_t Sum = 0x49726F6E416C6572ull;
};

static void Add_Techno(ChecksumClass& sum, TechnoClass const* techno)
{
    sum.Add(techno->ID | techno->What_Am_I() << 16 | techno->Owner() << 24);
    sum.Add(techno->Coord);
    sum.Add((uint16_t)techno->Strength | (uint32_t)techno->Ammo << 16);
    sum.Add((uint8_t)techno->Mission | (uint8_t)techno->MissionQueue << 8 | techno->IsInLimbo << 16
            | (int)techno->Cloak << 17 | techno->IsCloakable << 20);
    sum.Add(techno->TarCom);
    sum.Add((int)techno->PrimaryFacing.Current() | (int)techno->Arm << 8);
    sum.Add((int)techno->IronCurtainCountDown);
    sum.Add((int)(techno->ArmorBias * 256) | (int)(techno->FirepowerBias * 256) << 16);
}

static void Add_Foot(ChecksumClass& sum, FootClass const* foot)
{
    Add_Techno(sum, foot);
    sum.Add(foot->NavCom);
    sum.Add(foot->Speed | (int)(foot->SpeedBias * 256) << 8 | foot->IsFormationMove << 24);
    if (foot->IsFormationMove) {
        sum.Add((uint8_t)foot->FormationSpeed | (int)foot->FormationMaxSpeed << 8);
    }
}

uint64_t Net_State_Checksum(void)
{
    ChecksumClass sum;
    int index;

    for (index = 0; index < Infantry.Count(); index++) {
        Add_Foot(sum, Infantry.Ptr(index));
    }
    for (index = 0; index < Units.Count(); index++) {
        UnitClass const* unit = Units.Ptr(index);
        Add_Foot(sum, unit);
        sum.Add((int)unit->SecondaryFacing.Current() | unit->Gold << 8 | unit->Gems << 16);
    }
    for (index = 0; index < Vessels.Count(); index++) {
        Add_Foot(sum, Vessels.Ptr(index));
    }
    for (index = 0; index < Aircraft.Count(); index++) {
        Add_Foot(sum, Aircraft.Ptr(index));
        sum.Add(Aircraft.Ptr(index)->Height);
    }
    for (index = 0; index < Buildings.Count(); index++) {
        BuildingClass const* building = Buildings.Ptr(index);
        Add_Techno(sum, building);
        sum.Add(building->IsRepairing | (uint32_t)building->BState << 8);
    }

    for (index = 0; index < Houses.Count(); index++) {
        HouseClass const* house = Houses.Ptr(index);
        sum.Add(house->Credits);
        sum.Add(house->Tiberium);
        sum.Add(house->Capacity);
        sum.Add(house->Power);
        sum.Add(house->Drain);
        sum.Add(house->ActiveBScan);
        sum.Add(house->Get_Allies());
        sum.Add(house->IsHuman | house->IsDefeated << 1 | house->IsToDie << 2 | house->IsGPSActive << 3);
        for (int weapon = SPC_FIRST; weapon < SPC_COUNT; weapon++) {
            SuperClass const& super = house->SuperWeapon[weapon];
            sum.Add(super.Is_Present() | super.Is_Ready() << 1 | super.Is_Powered() << 2);
        }
    }
    for (index = 0; index < Factories.Count(); index++) {
        FactoryClass* factory = Factories.Ptr(index);
        sum.Add(factory->Completion() | factory->Get_House()->Class->House << 8 | factory->Is_Building() << 16);
        if (factory->Get_Object() != NULL) {
            sum.Add(factory->Get_Object()->What_Am_I() | factory->Get_Object()->ID << 8);
        }
    }

    for (int layer = 0; layer < LAYER_COUNT; layer++) {
        for (index = 0; index < Map.Layer[layer].Count(); index++) {
            sum.Add(Map.Layer[layer][index]->Coord + Map.Layer[layer][index]->What_Am_I());
        }
    }
    for (index = 0; index < Logic.Count(); index++) {
        sum.Add(Logic[index]->Coord + Logic[index]->What_Am_I());
    }

    /*
    ** The map is large, so every frame takes only a part of it. Ore and walls do not repair themselves: a difference is
    ** still there when its turn comes.
    */
    int const part = MAP_CELL_TOTAL / 64;
    CELL const first = (CELL)((unsigned)Frame % 64 * part);
    for (index = first; index < first + part; index++) {
        CellClass const& cell = Map[(CELL)index];
        sum.Add((uint8_t)cell.Overlay | cell.OverlayData << 8 | (uint8_t)cell.Owner << 16 | cell.TIcon << 24);
        sum.Add((uint16_t)cell.TType);
    }

    sum.Add(Scen.RandomNumber.Seed); // Look at it, do not roll it.
    return (sum.Sum);
}

/*
** The states of the last 256 frames. A frame number fits into a byte more than once, but not within the distance
** between two players.
*/
static unsigned int HouseHash[256][HOUSE_COUNT];

static void Add_Hash(unsigned int* hashes, HousesType house, int a, int b, int c, int d)
{
    if (house >= HOUSE_FIRST && house < HOUSE_COUNT) {
        int const values[4] = {(int)le32toh(a), (int)le32toh(b), (int)le32toh(c), (int)le32toh(d)};
        hashes[house] = Net_Hash(values, sizeof(values), hashes[house]);
    }
}

template <class T> static void Add_Hashes(unsigned int* hashes, T& heap)
{
    for (int index = 0; index < heap.Count(); index++) {
        auto const* object = heap.Ptr(index);
        Add_Hash(hashes,
                 object->Owner(),
                 (int)object->Coord,
                 (int)object->PrimaryFacing.Current() + (int)object->Mission * 256 + (int)object->What_Am_I() * 65536,
                 object->Strength,
                 object->TarCom);
    }
}

void Net_Record_Frame(unsigned int crc)
{
    unsigned int* hashes = HouseHash[Frame & 0xFF];

    memset(hashes, 0, sizeof(HouseHash[0]));
    for (int index = 0; index < Houses.Count(); index++) {
        HouseClass const* house = Houses.Ptr(index);
        Add_Hash(hashes, house->Class->House, house->Credits, house->Tiberium, house->Power, house->Drain);
    }
    Add_Hashes(hashes, Infantry);
    Add_Hashes(hashes, Units);
    Add_Hashes(hashes, Vessels);
    Add_Hashes(hashes, Aircraft);
    Add_Hashes(hashes, Buildings);

    if (NetLogFile != NULL) {
        fprintf(NetLogFile, "F %d %08x", (int)Frame, crc);
        for (int index = HOUSE_MULTI1; index < HOUSE_COUNT; index++) {
            if (hashes[index] != 0) {
                fprintf(NetLogFile, " %d:%08x", index, hashes[index]);
            }
        }
        fputc('\n', NetLogFile);
        if (Frame % 32 == 0) {
            fflush(NetLogFile);
        }
    }
}

void Net_Report_Desync(int frame, int id, unsigned int own_crc, unsigned int their_crc)
{
    char text[300];
    int length = 0;

    text[0] = '\0';
    for (int index = HOUSE_FIRST; index < HOUSE_COUNT; index++) {
        if (HouseHash[frame & 0xFF][index] != 0 && length < (int)sizeof(text) - 20) {
            length += snprintf(
                text + length, sizeof(text) - length, " %d:%08x", index, HouseHash[frame & 0xFF][index]);
        }
    }
    Net_Log("DESYNC frame=%d noticed=%d player=%d own=%08x theirs=%08x houses%s",
            frame,
            (int)Frame,
            id,
            own_crc,
            their_crc,
            text);
}
