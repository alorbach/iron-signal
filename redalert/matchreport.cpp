// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "matchreport.h"
#include "netsafe.h"
#ifdef NETWORKING
#include "wsrelay.h"
#endif

#ifdef NETWORKING

enum
{
    CHECK_INTERVAL = 256, // Frames.

    STATE_DEFEATED = 1,
    STATE_RESIGNED = 2,

    OUTCOME_OPEN = 0,
    OUTCOME_WON = 1,
    OUTCOME_LOST = 2,
    OUTCOME_DRAW = 3,
};

static bool IsRunning = false;
static uint8_t Numbers[HOUSE_COUNT]; // The number of the player on the server for every house, 0 = no player.
static uint8_t LastStates[HOUSE_COUNT];
static uint64_t LastChecksum;

static RelayInterfaceClass* Match_Server(void)
{
    if (PacketTransport == NULL || PacketTransport->Get_Protocol() != PROTOCOL_RELAY) {
        return (NULL);
    }
    RelayInterfaceClass* relay = (RelayInterfaceClass*)PacketTransport;
    return (relay->Is_Match() ? relay : NULL);
}

static void Closed(void)
{
    Match_Quit(MATCH_QUIT_CLOSED);
}

void Match_Begin(void)
{
    static bool is_registered = false;

    RelayInterfaceClass* server = Match_Server();
    IsRunning = server != NULL;
    memset(Numbers, 0, sizeof(Numbers));
    memset(LastStates, 0, sizeof(LastStates));
    LastChecksum = 0;
    if (server == NULL) {
        return;
    }
    if (!is_registered) {
        is_registered = true;
        atexit(Closed);
    }
    Numbers[PlayerPtr->Class->House] = (uint8_t)server->Get_Number();
    for (int index = 0; index < Ipx.Num_Connections(); index++) {
        int const id = Ipx.Connection_ID(index);
        Numbers[id] = (uint8_t)RelayInterfaceClass::Address_Number(Ipx.Connection_Address(id));
    }
}

static uint8_t State_Of(HouseClass const* house)
{
    if (!house->IsHuman) {
        return (LastStates[house->Class->House]); // He has left. What becomes of the rest is not his defeat.
    }
    return ((house->IsDefeated ? STATE_DEFEATED : 0) | (house->IsResigner ? STATE_RESIGNED : 0));
}

template <class T> static void Add_Values(int64_t* values, T& heap)
{
    for (int index = 0; index < heap.Count(); index++) {
        TechnoClass const* techno = heap.Ptr(index);
        TechnoTypeClass const* type = techno->Techno_Type_Class();
        if (!techno->IsInLimbo && techno->Strength > 0 && type->MaxStrength > 0) {
            values[techno->Owner()] += (int64_t)type->Cost * techno->Strength / type->MaxStrength;
        }
    }
}

void Match_Frame(uint64_t checksum)
{
    if (!IsRunning) {
        return;
    }
    LastChecksum = checksum;

    bool is_due = Frame % CHECK_INTERVAL == 0;
    for (int index = HOUSE_MULTI1; index < HOUSE_COUNT; index++) {
        HouseClass const* house = HouseClass::As_Pointer((HousesType)index);
        if (house != NULL && Numbers[index] != 0 && State_Of(house) != LastStates[index]) {
            LastStates[index] = State_Of(house);
            is_due = true;
        }
    }
    RelayInterfaceClass* server = Match_Server();
    if (!is_due || server == NULL) {
        return;
    }

    int64_t values[HOUSE_COUNT] = {};
    Add_Values(values, Infantry);
    Add_Values(values, Units);
    Add_Values(values, Vessels);
    Add_Values(values, Aircraft);
    Add_Values(values, Buildings);

    // No vector may grow here: the engine has its own swap(), which libc++ can not tell from std::swap().
    RelayStandingType standings[HOUSE_COUNT];
    int count = 0;
    for (int index = HOUSE_MULTI1; index < HOUSE_COUNT; index++) {
        HouseClass const* house = HouseClass::As_Pointer((HousesType)index);
        if (house != NULL && Numbers[index] != 0) {
            RelayStandingType standing;
            standing.Number = Numbers[index];
            standing.State = LastStates[index];
            standing.Fouls = (uint8_t)min(Net_Fouls((HousesType)index), 255);
            standing.Value = (uint32_t)(values[index] + house->Available_Money());
            standings[count++] = standing;
        }
    }
    server->Send_Control(Relay_Make_Check((uint32_t)Frame, checksum, std::vector<RelayStandingType>(standings, standings + count)));
}

/*
** A defeated player wins together with an ally who is still there.
*/
static bool Has_Won(HouseClass const* house)
{
    if (!house->IsDefeated) {
        return (true);
    }
    for (int index = HOUSE_MULTI1; index < HOUSE_COUNT; index++) {
        HouseClass const* other = HouseClass::As_Pointer((HousesType)index);
        if (other != NULL && other != house && other->IsHuman && !other->IsDefeated && other->Is_Ally(house) && house->Is_Ally(other)) {
            return (true);
        }
    }
    return (false);
}

void Match_End(bool is_draw)
{
    RelayInterfaceClass* server = Match_Server();
    if (!IsRunning || server == NULL) {
        IsRunning = false;
        return;
    }
    IsRunning = false;

    RelayOutcomeType outcomes[HOUSE_COUNT];
    int count = 0;
    for (int index = HOUSE_MULTI1; index < HOUSE_COUNT; index++) {
        HouseClass const* house = HouseClass::As_Pointer((HousesType)index);
        if (house == NULL || Numbers[index] == 0) {
            continue;
        }
        RelayOutcomeType outcome;
        outcome.Number = Numbers[index];
        if (is_draw) {
            outcome.Outcome = OUTCOME_DRAW;
        } else {
            outcome.Outcome = Has_Won(house) ? OUTCOME_WON : OUTCOME_LOST;
        }
        outcomes[count++] = outcome;
    }
    Net_Log("RESULT frame=%d me=%d", (int)Frame, (int)Numbers[PlayerPtr->Class->House]);
    for (int index = 0; index < count; index++) {
        Net_Log("OUTCOME player=%d result=%d", (int)outcomes[index].Number, (int)outcomes[index].Outcome);
    }
    server->Send_Control(Relay_Make_Result((uint32_t)Frame, LastChecksum, std::vector<RelayOutcomeType>(outcomes, outcomes + count)));
}

void Match_Quit(MatchQuitType reason)
{
    RelayInterfaceClass* server = Match_Server();
    if (IsRunning && server != NULL) {
        Net_Log("QUIT reason=%d frame=%d", (int)reason, (int)Frame);
        server->Send_Control(Relay_Make_Quit(reason));
    }
    IsRunning = false;
}

#else

void Match_Begin(void)
{
}

void Match_Frame(uint64_t)
{
}

void Match_End(bool)
{
}

void Match_Quit(MatchQuitType)
{
}

#endif
