// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "netauto.h"
#include "orderlist.h"
#include "netsafe.h"
#include "common/framelimit.h"
#ifdef NETWORKING
#include "wsrelay.h"
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#ifdef __ANDROID__
void IronSignal_Android_Match_Ended(char const* reason);
#endif
#include <time.h>
#include <string>

static std::string AutoMap;
static std::string AutoName;
static int AutoHumans = 2;
static int AutoComputers = 0;
static bool AutoIsHost = false;
static bool AutoIsActive = false;
static bool AutoIsApplied = false;
static bool AutoIsScripted = false;
static bool AutoKeepsGoing = false;
#ifdef IRONSIGNAL_TEST_CHEATS
static std::string AutoCheat;
#endif
static uint32_t AutoRandom = 0;
static int AutoFrames = 0;
static int AutoResigns = 0;
static time_t AutoDeadline = 0;
static int AutoTimeout = 60;
static HousesType AutoHouse = HOUSE_NONE;
static int AutoColor = -1;
static bool AutoHasSeed = false;
static int AutoSeed = 0;
static std::string AutoAllies; // ",name,name,"
static std::string AutoTeams;  // "1:name,2:name"
static bool AutoIsLobby = false;
static char const* AutoOutcome = "EXIT"; // What the lobby shows. The server does not rely on it.

/*
** What the host may set, with the limits.
*/
static struct
{
    char const* Name;
    int Value;
    int Min;
    int Max;
} AutoRules[] = {
    {"credits", 10000, 0, 10000},
    {"units", 8, 0, 12},
    {"tech", 10, 1, 10},
    {"speed", -1, 0, 7}, // -1 = the own setting of the host.
    {"bases", 1, 0, 1},
    {"ore", 1, 0, 1},
    {"crates", 1, 0, 1},
    {"shroud", -1, 0, 1},
};

static int Rule_Value(char const* name)
{
    for (int index = 0; index < ARRAY_SIZE(AutoRules); index++) {
        if (stricmp(AutoRules[index].Name, name) == 0) {
            return (AutoRules[index].Value);
        }
    }
    return (0);
}

static void Read_Rules(char const* text)
{
    while (text != NULL && *text != '\0') {
        char name[16] = "";
        int value = 0;
        if (sscanf(text, "%15[a-z]=%d", name, &value) == 2) {
            for (int index = 0; index < ARRAY_SIZE(AutoRules); index++) {
                if (stricmp(AutoRules[index].Name, name) == 0) {
                    AutoRules[index].Value = Bound(value, AutoRules[index].Min, AutoRules[index].Max);
                }
            }
        }
        text = strchr(text, ',');
        text = text != NULL ? text + 1 : NULL;
    }
}

static char const* Option(char const* argument, char const* name)
{
    size_t const length = strlen(name);
    return (strnicmp(argument, name, length) == 0 ? argument + length : NULL);
}

static void Copy(char* target, size_t size, char const* text)
{
    snprintf(target, size, "%s", text);
}

bool Net_Auto_Option(char const* argument)
{
#ifdef NETWORKING
    char const* value;

    if ((value = Option(argument, "-RELAY:")) != NULL) {
        Copy(NetConfig.RelayUrl, sizeof(NetConfig.RelayUrl), value);
    } else if ((value = Option(argument, "-ROOM:")) != NULL) {
        Copy(NetConfig.RoomCode, sizeof(NetConfig.RoomCode), stricmp(value, "NEW") == 0 ? "" : value);
    } else if ((value = Option(argument, "-ROOMTITLE:")) != NULL) {
        Copy(NetConfig.RoomTitle, sizeof(NetConfig.RoomTitle), value);
        NetConfig.IsRoomPublic = true;
    } else if ((value = Option(argument, "-LANPORT:")) != NULL) {
        NetConfig.LanPort = (unsigned short)Bound(atoi(value), 0, 65535);
    } else if ((value = Option(argument, "-LANPEER:")) != NULL) {
        NetConfig.LanPeers.push_back(value);
    } else if ((value = Option(argument, "-NETNAME:")) != NULL) {
        AutoName = value;
    } else if ((value = Option(argument, "-NETHOST:")) != NULL) {
        char map[_MAX_FNAME + _MAX_EXT] = "";
        sscanf(value, "%31[^:]:%d:%d", map, &AutoHumans, &AutoComputers);
        AutoMap = map;
        AutoHumans = Bound(AutoHumans, 2, MAX_PLAYERS);
        AutoComputers = Bound(AutoComputers, 0, MAX_PLAYERS - AutoHumans);
        AutoIsHost = AutoIsActive = true;
    } else if (stricmp(argument, "-NETJOIN") == 0) {
        AutoIsActive = true;
    } else if (stricmp(argument, "-RANKED") == 0) {
        Session.IsRanked = true;
#ifdef IRONSIGNAL_TEST_CHEATS
    } else if ((value = Option(argument, "-NETCHEAT:")) != NULL) {
        AutoCheat = value;
#endif
    } else if ((value = Option(argument, "-NETSIDE:")) != NULL) {
        AutoHouse = stricmp(value, "REGIME") == 0 ? HOUSE_USSR : HOUSE_GREECE;
    } else if ((value = Option(argument, "-NETCOLOR:")) != NULL) {
        AutoColor = Bound(atoi(value), 0, MAX_MPLAYER_COLORS - 1);
    } else if ((value = Option(argument, "-NETRULES:")) != NULL) {
        Read_Rules(value);
    } else if ((value = Option(argument, "-NETALLY:")) != NULL) {
        AutoAllies = std::string(",") + value + ",";
    } else if ((value = Option(argument, "-NETTEAMS:")) != NULL) {
        AutoTeams = value;
    } else if ((value = Option(argument, "-NETSEED:")) != NULL) {
        AutoSeed = (int)strtoul(value, NULL, 10);
        AutoHasSeed = true;
    } else if (stricmp(argument, "-NETLOBBY") == 0) {
        AutoIsLobby = true;
    } else if (stricmp(argument, "-NETKEEPGOING") == 0) {
        AutoKeepsGoing = true;
    } else if ((value = Option(argument, "-NETLOG:")) != NULL) {
        Net_Open_Log(value);
    } else if ((value = Option(argument, "-NETSCRIPT:")) != NULL) {
        AutoRandom = (uint32_t)atoi(value);
        AutoIsScripted = true;
    } else if ((value = Option(argument, "-NETFRAMES:")) != NULL) {
        AutoFrames = atoi(value);
    } else if ((value = Option(argument, "-NETRESIGN:")) != NULL) {
        AutoResigns = atoi(value);
    } else if ((value = Option(argument, "-NETTIMEOUT:")) != NULL) {
        AutoTimeout = atoi(value);
    } else {
        return (false);
    }
    return (true);
#else
    return (false);
#endif
}

bool Net_Auto_Is_Active(void)
{
    return (AutoIsActive);
}

bool Net_Auto_Keeps_Going(void)
{
    return (AutoIsActive && AutoKeepsGoing);
}

bool Net_Auto_Denies_Difference(void)
{
#ifdef IRONSIGNAL_TEST_CHEATS
    return (AutoCheat == "money-stay");
#else
    return (false);
#endif
}

bool Net_Auto_Apply(void)
{
    if (AutoIsLobby && AutoIsApplied) {
        Net_Auto_Finish(AutoOutcome, 0); // Back from the match, the menus of the game are of no use here.
    }
    if (!AutoIsActive || AutoIsApplied) {
        return (false);
    }
    AutoIsApplied = true;
    AutoDeadline = time(NULL) + AutoTimeout;
    if (!AutoName.empty()) {
        Copy(Session.Handle, sizeof(Session.Handle), AutoName.c_str());
    }
    if (AutoHouse != HOUSE_NONE) {
        Session.House = AutoHouse;
    }
    if (AutoColor != -1) {
        Session.PrefColor = Session.ColorIdx = (PlayerColorType)AutoColor;
    }
    Session.Type = GAME_IPX;
    Net_Log("START protocol=%d checksum=%08x", (int)IRON_NET_PROTOCOL, Net_Data_Checksum());
    return (true);
}

static void Check_Deadline(void)
{
    if (time(NULL) > AutoDeadline) {
        Net_Auto_Finish("TIMEOUT", 4);
    }
}

NetAutoActionType Net_Auto_Join_Dialog(bool is_idle, int games, bool is_open)
{
    static time_t last_try = 0;

    if (!AutoIsActive) {
        return (NET_AUTO_NOTHING);
    }
    Check_Deadline();
    if (!is_idle) {
        return (NET_AUTO_NOTHING);
    }
    if (AutoIsHost) {
        return (NET_AUTO_NEW);
    }
    if (games > 1 && is_open && time(NULL) != last_try) {
        last_try = time(NULL);
        return (NET_AUTO_JOIN);
    }
    return (NET_AUTO_NOTHING);
}

NetAutoActionType Net_Auto_New_Dialog(int& transmit)
{
    static bool is_first = true;
    static int players = 0;
    static time_t since = 0;

    if (!AutoIsActive) {
        return (NET_AUTO_NOTHING);
    }
    Check_Deadline();
    if (is_first) {
        is_first = false;
        int found = -1;
        for (int index = 0; index < Session.Scenarios.Count(); index++) {
            if (stricmp(Session.Scenarios[index]->Get_Filename(), AutoMap.c_str()) == 0) {
                found = index;
            }
        }
        if (found == -1) {
            Net_Auto_Finish("NOMAP", 5);
        }
        Session.Options.ScenarioIndex = found;
        bool const is_ore = Rule_Value("ore") != 0;
        Session.Options.Bases = Rule_Value("bases") != 0;
        Session.Options.Tiberium = is_ore;
        Session.Options.Goodies = Rule_Value("crates") != 0;
        Session.Options.Credits = Rule_Value("credits");
        Session.Options.UnitCount = Rule_Value("units");
        BuildLevel = Rule_Value("tech");
        Special.IsTGrowth = Rule.IsTGrowth = is_ore;
        Special.IsTSpread = Rule.IsTSpread = is_ore;
        if (Rule_Value("shroud") != -1) {
            Special.IsShadowGrow = Rule_Value("shroud") != 0;
        }
        if (Rule_Value("speed") != -1) {
            Options.GameSpeed = Rule_Value("speed");
        }
        transmit = 1;
    }

    /*
    ** The dialog takes the number of computer players from its slider whenever somebody comes or leaves.
    */
    if (Session.Options.AIPlayers != AutoComputers) {
        Session.Options.AIPlayers = AutoComputers;
        transmit = 1;
    }
    if (Session.Players.Count() != players) {
        players = Session.Players.Count();
        since = time(NULL);
        transmit = 1;
    }
    if (players >= AutoHumans && time(NULL) >= since + 2) {
        return (NET_AUTO_START);
    }
    return (NET_AUTO_NOTHING);
}

int Net_Auto_Seed(int seed)
{
    return (AutoIsActive && AutoHasSeed ? AutoSeed : seed);
}

int Net_Auto_Team(char const* name)
{
    if (!AutoIsActive) {
        return (0);
    }
    std::string const list = "," + AutoTeams + ",", wanted = std::string(":") + name + ",";
    size_t const end = list.find(wanted);
    size_t const start = end != std::string::npos ? list.rfind(',', end) : end;
    return (start != std::string::npos ? Bound(atoi(list.c_str() + start + 1), 0, MAX_PLAYERS) : 0);
}

void Net_Auto_Rejected(int why, char const* text)
{
    Net_Log("REJECTED reason=%d %s", why, text != NULL ? text : "");
    Net_Auto_Finish("REJECTED", 2);
}

void Net_Auto_Finish(char const* reason, int status)
{
    if (!AutoIsActive) {
        return;
    }
    Net_Log("DONE reason=%s frame=%d players=%d received=%u dropped=%u length=%u magic=%u header=%u sender=%u lobby=%u "
            "events=%u data=%u overflow=%u",
            reason,
            (int)Frame,
            Session.NumPlayers,
            NetCounters.Received,
            Net_Dropped_Packets(),
            NetCounters.BadLength,
            NetCounters.BadMagic,
            NetCounters.BadHeader,
            NetCounters.UnknownSender,
            NetCounters.BadLobby,
            NetCounters.BadEvents,
            NetCounters.BadEventData,
            NetCounters.Overflow);
    for (int index = 0; index < Houses.Count(); index++) {
        HouseClass const* house = Houses.Ptr(index);
        if (house->Class->House >= HOUSE_MULTI1) {
            Net_Log("HOUSE id=%d human=%d allies=%x defeated=%d units=%d infantry=%d buildings=%d lost=%d fouls=%d start=%d team=%d",
                    (int)house->Class->House,
                    (int)house->IsHuman,
                    house->Get_Allies(),
                    (int)house->IsDefeated,
                    (int)house->CurUnits,
                    (int)house->CurInfantry,
                    (int)house->CurBuildings,
                    (int)(house->UnitsLost + house->BuildingsLost),
                    Net_Fouls(house->Class->House),
                    house->StartLocationOverride,
                    Net_Auto_Team(house->IniName));
        }
    }
#ifdef NETWORKING
    CDTimerClass<SystemTimerClass> timer;
    RelayInterfaceClass* server = NULL;
    if (PacketTransport != NULL && PacketTransport->Get_Protocol() == PROTOCOL_RELAY) {
        server = (RelayInterfaceClass*)PacketTransport;
    }
    bool const is_match = server != NULL && server->Is_Match();
    timer = is_match && strcmp(reason, "OVER") == 0 ? 15 * 60 : 60;
    while (PacketTransport != NULL && timer) {
        Ipx.Service();
        PacketTransport->Message_Handler();
        if (is_match && server->Get_Verdict()[0] != '\0') {
            Net_Log("VERDICT %s", server->Get_Verdict());
            break;
        }
        Frame_Limiter(FrameLimitFlags::FL_NO_BLOCK);
    }
    delete PacketTransport;
    PacketTransport = NULL;
#endif
    Leave_Game(reason, status);
}

void Leave_Game(char const* reason, int status)
{
    fflush(NULL);
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (Module.onMatchEnd) Module.onMatchEnd(UTF8ToString($0), $1); }, reason, status);
#endif
#ifdef __ANDROID__
    IronSignal_Android_Match_Ended(reason);
#endif
    _exit(status);
}

/*
** The scripted player. It only looks at the game and gives orders through the event queue like a human being. It has
** its own random numbers: those of the game have to stay the same for all players.
*/
static int Random(int range)
{
    AutoRandom = AutoRandom * 1664525u + 1013904223u;
    return ((int)((AutoRandom >> 8) % (unsigned)range));
}

static void Produce(RTTIType factory, RTTIType kind, int id)
{
    FactoryClass* busy = PlayerPtr->Fetch_Factory(factory);
    if (busy == NULL && PlayerPtr->Can_Build(Fetch_Techno_Type(kind, id), PlayerPtr->ActLike)) {
        OutList.Add(EventClass(EventClass::PRODUCE, kind, id));
    }
}

static void Place_Building(void)
{
    FactoryClass* factory = PlayerPtr->Fetch_Factory(RTTI_BUILDING);
    if (factory == NULL || !factory->Has_Completed() || factory->Get_Object() == NULL) {
        return;
    }
    BuildingClass const* building = (BuildingClass const*)factory->Get_Object();
    BuildingTypeClass const* type = building->Class;
    short const* list = type->Occupy_List(true);

    int const start = Random(MAP_CELL_TOTAL);
    for (int step = 0; step < MAP_CELL_TOTAL; step++) {
        CELL const cell = (CELL)((start + step * 37) % MAP_CELL_TOTAL);
        if (Map.In_Radar(cell) && type->Legal_Placement(cell)
            && Map.Passes_Proximity_Check(type, PlayerPtr->Class->House, list, cell)) {
            OutList.Add(EventClass(EventClass::PLACE, RTTI_BUILDING, cell));
            return;
        }
    }
    OutList.Add(EventClass(EventClass::ABANDON, RTTI_BUILDING, 0));
}

static CELL Random_Cell(void)
{
    return (XY_Cell(Map.MapCellX + Random(Map.MapCellWidth), Map.MapCellY + Random(Map.MapCellHeight)));
}

/*
** On maps with bridges, oil derricks or hospitals: the tanks shoot at a bridge, engineers go for what nobody has.
*/
static void Use_Map(void)
{
    static CELL bridge = -1;
    if (bridge < 0) {
        for (CELL cell = 0; cell < MAP_CELL_TOTAL; cell++) {
            if (Map[cell].TIcon == 0 && (Map[cell].TType == TEMPLATE_BRIDGE1 || Map[cell].TType == TEMPLATE_BRIDGE2)) {
                bridge = cell + MAP_CELL_W + 1;
            }
        }
    }
    BuildingClass const* prize = NULL;
    for (int index = 0; index < Buildings.Count(); index++) {
        if (Buildings.Ptr(index)->Is_Prize()) {
            prize = Buildings.Ptr(index);
        }
    }
    if (bridge >= 0 && Map[bridge].Is_Bridge_Here() && Map[bridge].TType != TEMPLATE_BRIDGE1D && Map[bridge].TType != TEMPLATE_BRIDGE2D) {
        for (int index = 0; index < Units.Count(); index++) {
            UnitClass const* unit = Units.Ptr(index);
            if (unit->Owner() == PlayerPtr->Class->House && unit->Is_Weapon_Equipped() && !Target_Legal(unit->TarCom)) {
                Queue_Mission(TargetClass(unit), MISSION_ATTACK, As_Target(bridge), TARGET_NONE);
            }
        }
    }
    if (prize != NULL) {
        Produce(RTTI_INFANTRY, RTTI_INFANTRYTYPE, INFANTRY_RENOVATOR);
        for (int index = 0; index < Infantry.Count(); index++) {
            InfantryClass const* soldier = Infantry.Ptr(index);
            if (soldier->Owner() == PlayerPtr->Class->House && *soldier == INFANTRY_RENOVATOR && soldier->Mission != MISSION_CAPTURE) {
                Queue_Mission(TargetClass(soldier), MISSION_CAPTURE, prize->As_Target(), prize->As_Target());
            }
        }
    }
    if (Frame % 600 == 50) {
        int taken = 0;
        for (int index = 0; index < Buildings.Count(); index++) {
            taken += (*Buildings.Ptr(index) == STRUCT_PUMP || *Buildings.Ptr(index) == STRUCT_HOSPITAL) && Buildings.Ptr(index)->Owner() != HOUSE_NEUTRAL;
        }
        if (bridge >= 0 || prize != NULL || taken > 0) {
            fprintf(stderr, "MAP frame=%d bridge=%d taken=%d\n", (int)Frame, bridge >= 0 ? (int)Map[bridge].TType : -1, taken);
        }
    }
}

/*
** Any object of an enemy, or nothing.
*/
static TechnoClass* Random_Enemy(void)
{
    for (int attempt = 0; attempt < 20; attempt++) {
        TechnoClass* techno = NULL;
        if (Random(2) && Buildings.Count() > 0) {
            techno = Buildings.Ptr(Random(Buildings.Count()));
        } else if (Units.Count() > 0) {
            techno = Units.Ptr(Random(Units.Count()));
        }
        if (techno != NULL && techno->IsActive && !techno->IsInLimbo && !PlayerPtr->Is_Ally(techno)) {
            return (techno);
        }
    }
    return (NULL);
}

template <class T> static void Command(T& heap, int chance)
{
    for (int index = 0; index < heap.Count(); index++) {
        FootClass* foot = (FootClass*)heap.Ptr(index);
        if (foot->House->Class->House != PlayerPtr->Class->House || foot->IsInLimbo || !foot->IsActive || Random(100) >= chance) {
            continue;
        }
        switch (Random(5)) {
        case 0:
            if (TechnoClass* enemy = Random_Enemy()) {
                Queue_Mission(TargetClass(foot), MISSION_ATTACK, enemy->As_Target(), TARGET_NONE);
            }
            break;
        case 1:
            Queue_Mission(TargetClass(foot), MISSION_GUARD_AREA, As_Target(Random_Cell()), TARGET_NONE);
            break;
        default:
            Queue_Mission(TargetClass(foot), MISSION_MOVE, TARGET_NONE, As_Target(Random_Cell()));
            break;
        }
    }
}

static void Play(void)
{
    static StructType const plan[] = {STRUCT_POWER,
                                      STRUCT_REFINERY,
                                      STRUCT_BARRACKS,
                                      STRUCT_TENT,
                                      STRUCT_WEAP,
                                      STRUCT_POWER,
                                      STRUCT_RADAR,
                                      STRUCT_PILLBOX,
                                      STRUCT_FLAME_TURRET,
                                      STRUCT_ADVANCED_POWER};

    /*
    ** Make friends with the other human players. Everybody sends this once.
    */
    if (Frame == 60 && !Session.IsRanked) {
        for (int index = 0; index < Houses.Count(); index++) {
            HouseClass* house = Houses.Ptr(index);
            if (house != PlayerPtr && house->IsHuman && !PlayerPtr->Is_Ally(house)) {
                OutList.Add(EventClass(EventClass::ALLY, (int)house->Class->House));
            }
        }
    }

    if (Frame % 30 == 15) {
        for (int index = 0; index < Units.Count(); index++) {
            UnitClass* unit = Units.Ptr(index);
            if (unit->House == PlayerPtr && *unit == UNIT_MCV && !unit->IsInLimbo && unit->Mission != MISSION_UNLOAD) {
                if (Frame % 120 == 15) {
                    Queue_Mission(TargetClass(unit), MISSION_UNLOAD, TARGET_NONE, TARGET_NONE);
                } else if (Frame > 200 && Frame % 120 == 45) {
                    // No space here, so try it somewhere else.
                    Queue_Mission(TargetClass(unit), MISSION_MOVE, TARGET_NONE, As_Target(Random_Cell()));
                }
            }
        }
        Place_Building();
        Produce(RTTI_BUILDING, RTTI_BUILDINGTYPE, plan[Random(Frame < 1500 ? 5 : (int)(sizeof(plan) / sizeof(plan[0])))]);
        // Without its building a unit would never come out and block the factory for good.
        if (PlayerPtr->ActiveBScan & (STRUCTF_BARRACKS | STRUCTF_TENT)) {
            Produce(RTTI_INFANTRY, RTTI_INFANTRYTYPE, Random(2) ? INFANTRY_E1 : INFANTRY_E3);
        }
        if (PlayerPtr->ActiveBScan & STRUCTF_WEAP) {
            Produce(RTTI_UNIT, RTTI_UNITTYPE, Random(UNIT_COUNT));
        }
        if (Random(3) == 0) { // Several at once, like a player who taps more often.
            Order_List_Add(RTTI_INFANTRYTYPE, Random(2) ? INFANTRY_E1 : INFANTRY_E3);
            Order_List_Add(RTTI_UNITTYPE, Random(UNIT_COUNT));
        }
    }

    if (Frame % 60 == 50) {
        Use_Map();
    }
    if (Frame % 45 == 30) {
        Command(Infantry, 25);
        if (Frame > 600) {
            Command(Units, 25);
        }
    }

    /*
    ** Now and then sell or repair something.
    */
    if (Frame % 400 == 399 && Buildings.Count() > 0) {
        BuildingClass* building = Buildings.Ptr(Random(Buildings.Count()));
        if (building->House == PlayerPtr && *building != STRUCT_CONST) {
            OutList.Add(EventClass(Random(2) ? EventClass::SELL : EventClass::REPAIR, TargetClass(building)));
        }
    }
}

void Net_Auto_Build_Base(void)
{
    static StructType const plan[] = {STRUCT_POWER, STRUCT_REFINERY, STRUCT_TENT, STRUCT_BARRACKS, STRUCT_RADAR,
                                      STRUCT_PILLBOX, STRUCT_POWER, STRUCT_TURRET, STRUCT_TURRET, STRUCT_SOVIET_TECH,
                                      STRUCT_ADVANCED_POWER, STRUCT_IRON_CURTAIN};
    bool const soviet = PlayerPtr->ActLike == HOUSE_USSR;

    if (Frame % 30 != 15) {
        return;
    }
    for (int index = 0; index < Units.Count(); index++) {
        UnitClass* unit = Units.Ptr(index);
        if (unit->House == PlayerPtr && *unit == UNIT_MCV && !unit->IsInLimbo && unit->Mission != MISSION_UNLOAD) {
            Queue_Mission(TargetClass(unit), MISSION_UNLOAD, TARGET_NONE, TARGET_NONE);
        }
    }
    Place_Building();
    for (int index = 0; index < ARRAY_SIZE(plan); index++) {
        int count = 0; // How many of this type the plan has up to here; the same number has to stand.
        for (int before = 0; before <= index; before++) {
            count += plan[before] == plan[index];
        }
        for (int other = 0; other < Buildings.Count(); other++) {
            count -= Buildings.Ptr(other)->House == PlayerPtr && *Buildings.Ptr(other) == plan[index];
        }
        if (count > 0 && PlayerPtr->Can_Build(Fetch_Techno_Type(RTTI_BUILDINGTYPE, plan[index]), PlayerPtr->ActLike)) {
            Produce(RTTI_BUILDING, RTTI_BUILDINGTYPE, plan[index]);
            break;
        }
    }
    for (int index = 0; index < Buildings.Count(); index++) {
        BuildingClass* const building = Buildings.Ptr(index);
        if (building->House == PlayerPtr && !building->IsInLimbo && !building->IsRepairing && building->Can_Repair()
            && building->Health_Ratio() < fixed(3, 4) && PlayerPtr->Available_Money() > 500) {
            OutList.Add(EventClass(EventClass::REPAIR, TargetClass(building)));
        }
    }
    if (PlayerPtr->ActiveBScan & STRUCTF_SHIP_YARD) {
        Produce(RTTI_VESSEL, RTTI_VESSELTYPE, PlayerPtr->Can_Build(Fetch_Techno_Type(RTTI_VESSELTYPE, VESSEL_DD), PlayerPtr->ActLike) ? VESSEL_DD : VESSEL_PT);
    }
    if (PlayerPtr->ActiveBScan & STRUCTF_SUB_PEN) {
        Produce(RTTI_VESSEL, RTTI_VESSELTYPE, VESSEL_SS);
    }
    if (PlayerPtr->ActiveBScan & STRUCTF_AIRSTRIP) {
        Produce(RTTI_AIRCRAFT, RTTI_AIRCRAFTTYPE, PlayerPtr->ActiveBScan & STRUCTF_SOVIET_TECH ? AIRCRAFT_MIG : AIRCRAFT_YAK);
    }
    if (PlayerPtr->ActiveBScan & STRUCTF_HELIPAD) {
        Produce(RTTI_AIRCRAFT, RTTI_AIRCRAFTTYPE, AIRCRAFT_LONGBOW);
    }
    if (PlayerPtr->ActiveBScan & STRUCTF_WEAP) {
        Produce(RTTI_UNIT, RTTI_UNITTYPE, soviet ? UNIT_MTANK : PlayerPtr->ActiveBScan & STRUCTF_REPAIR ? UNIT_MTANK2 : UNIT_LTANK);
    }
    if (PlayerPtr->CurInfantry >= 20 && (PlayerPtr->ActiveBScan & (STRUCTF_SHIP_YARD | STRUCTF_SUB_PEN | STRUCTF_AIRSTRIP))) {
        return; // The money goes into ships and aircraft.
    }
    if (PlayerPtr->ActiveBScan & (STRUCTF_TENT | STRUCTF_BARRACKS)) {
        Produce(RTTI_INFANTRY,
                RTTI_INFANTRYTYPE,
                Random(8) == 0 && PlayerPtr->Can_Build(Fetch_Techno_Type(RTTI_INFANTRYTYPE, INFANTRY_RENOVATOR), PlayerPtr->ActLike)
                    ? INFANTRY_RENOVATOR
                    : (Random(3) ? INFANTRY_E1 : soviet ? INFANTRY_E2 : INFANTRY_E3));
    }
}

#ifdef IRONSIGNAL_TEST_CHEATS
/*
** What a changed game could try. None of it may help.
*/
static void Cheat(void)
{
    if (AutoCheat.compare(0, 5, "money") == 0 && Frame == 600) {
        PlayerPtr->Credits += 5000;
    }
    if (AutoCheat == "orders" && Frame > 300 && Frame % 60 == 20) {
        TechnoClass* enemy = Random_Enemy();
        if (enemy != NULL) {
            TargetClass const whom(enemy);
            Queue_Mission(whom, MISSION_MOVE, TARGET_NONE, As_Target(Random_Cell()));
            OutList.Add(EventClass(EventClass::REPAIR, whom));
            OutList.Add(EventClass(EventClass::SCATTER, whom));
            OutList.Add(EventClass(ANIM_ATOM_BLAST, HOUSE_NONE, enemy->Center_Coord()));
        }
        OutList.Add(EventClass(EventClass::PRODUCE, RTTI_BUILDINGTYPE, STRUCT_MSLO));
        OutList.Add(EventClass(EventClass::PRODUCE, RTTI_UNITTYPE, UNIT_HTANK));
        OutList.Add(EventClass(EventClass::PLACE, RTTI_BUILDING, Random_Cell()));
        OutList.Add(EventClass(EventClass::PLACE, RTTI_INFANTRY, Random_Cell()));
        for (int index = 0; index < Units.Count(); index++) {
            TechnoClass* unit = Units.Ptr(index);
            if (unit->House == PlayerPtr) {
                Queue_Mission(TargetClass(unit), MISSION_MOVE, TARGET_NONE, As_Target(Random_Cell()), SPEED_WINGED, MPH_LIGHT_SPEED);
            }
        }
        EventClass timing(EventClass::TIMING);
        timing.Data.Timing.DesiredFrameRate = 1;
        timing.Data.Timing.MaxAhead = 1;
        if (!Session.Am_I_Master()) {
            OutList.Add(timing);
        }
    }
}
#endif

/*
** Teams of the lobby. Everybody declares the others of his team as allies, once.
*/
static void Make_Team(void)
{
    for (int index = 0; index < Houses.Count(); index++) {
        HouseClass* house = Houses.Ptr(index);
        std::string const name = std::string(",") + house->IniName + ",";
        if (house != PlayerPtr && house->IsHuman && AutoAllies.find(name) != std::string::npos && !PlayerPtr->Is_Ally(house)) {
            OutList.Add(EventClass(EventClass::ALLY, (int)house->Class->House));
        }
    }
}

void Net_Auto_Frame(void)
{
    if (!AutoIsActive || Session.Type != GAME_IPX) {
        return;
    }
    if (AutoIsLobby && (PlayerWins || PlayerLoses)) {
        AutoOutcome = PlayerWins ? "WON" : "LOST"; // The score comes next, see Net_Auto_Apply for the end.
    } else if (!GameActive && !AutoIsLobby) {
        Net_Auto_Finish("EXIT", 0);
    } else if (PlayerWins || PlayerLoses) {
        Net_Auto_Finish("OVER", 0);
    }
#ifdef IRONSIGNAL_TEST_CHEATS
    Cheat();
#endif
    if (AutoResigns > 0 && Frame >= AutoResigns && Frame % 60 == 0 && !PlayerPtr->IsResigner) {
        OutList.Add(EventClass(EventClass::DESTRUCT));
    }
    if (Frame == 15 && !AutoAllies.empty()) {
        Make_Team();
    }
    if (AutoFrames > 0 && Frame == AutoFrames) {
        Queue_Exit();
    } else if (AutoIsScripted && (AutoFrames == 0 || Frame < AutoFrames)) {
        Play();
    }
}
