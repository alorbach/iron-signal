// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "orderlist.h"
#include <stdlib.h>
#include <vector>

namespace
{
const int KINDS = 4;
const RTTIType Kinds[KINDS] = {RTTI_INFANTRYTYPE, RTTI_UNITTYPE, RTTI_AIRCRAFTTYPE, RTTI_VESSELTYPE};
const size_t MOST = 20;                          // Units that wait for one kind of factory.
const long PATIENCE = TICKS_PER_SECOND * 4;      // Longer than an order takes, also over a slow network.

std::vector<int> Waiting[KINDS];
bool IsSent[KINDS] = {false, false, false, false}; // Ordered, but its factory has not begun yet.
long SentAt[KINDS] = {0, 0, 0, 0};

int Kind_Of(RTTIType type)
{
    for (int kind = 0; kind < KINDS; kind++) {
        if (Kinds[kind] == type) {
            return kind;
        }
    }
    return -1; // Buildings have to be placed first.
}

bool Is_On_Offer(RTTIType type, int id)
{
    for (int c = 0; c < SidebarClass::COLUMNS; c++) {
        SidebarClass::StripClass const& strip = Map.Column[c];
        for (int i = 0; i < strip.BuildableCount; i++) {
            if (strip.Buildables[i].BuildableType == type && strip.Buildables[i].BuildableID == id) {
                return !PlayerPtr->Is_Hack_Prevented(type, id);
            }
        }
    }
    return false;
}

bool Is_On_Its_Way(int kind)
{
    if (IsSent[kind] && (PlayerPtr->Fetch_Factory(Kinds[kind]) != NULL || labs(Frame - SentAt[kind]) > PATIENCE)) {
        IsSent[kind] = false;
    }
    return IsSent[kind];
}
} // namespace

bool Order_List_Add(RTTIType type, int id)
{
    const int kind = Kind_Of(type);
    if (kind < 0 || !Is_On_Offer(type, id) || Waiting[kind].size() >= MOST) {
        return false;
    }
    FactoryClass* factory = PlayerPtr->Fetch_Factory(type);
    if (factory == NULL ? !Is_On_Its_Way(kind) && Waiting[kind].empty() : !factory->Is_Building() && !factory->Has_Completed()) {
        return false; // Nothing is being built, or it is on hold and a click lets it go on.
    }
    Waiting[kind].push_back(id);
    return true;
}

bool Order_List_Remove(RTTIType type, int id)
{
    const int kind = Kind_Of(type);
    for (int i = kind < 0 ? -1 : (int)Waiting[kind].size() - 1; i >= 0; i--) {
        if (Waiting[kind][i] == id) {
            Waiting[kind].erase(Waiting[kind].begin() + i);
            return true;
        }
    }
    return false;
}

int Order_List_Count(RTTIType type, int id)
{
    const int kind = Kind_Of(type);
    int count = 0;
    for (size_t i = 0; kind >= 0 && i < Waiting[kind].size(); i++) {
        count += Waiting[kind][i] == id;
    }
    return count;
}

void Order_List_Started(RTTIType type)
{
    const int kind = Kind_Of(type);
    if (kind >= 0) {
        IsSent[kind] = true;
        SentAt[kind] = Frame;
    }
}

void Order_List_AI(void)
{
    if (PlayerPtr == NULL || PlayerPtr->IsDefeated) {
        Order_List_Clear();
        return;
    }
    for (int kind = 0; kind < KINDS; kind++) {
        // What cannot be built any more, for example without its factory, is forgotten.
        while (!Waiting[kind].empty() && !Is_On_Offer(Kinds[kind], Waiting[kind].front())) {
            Waiting[kind].erase(Waiting[kind].begin());
        }
        if (Waiting[kind].empty() || Is_On_Its_Way(kind) || PlayerPtr->Fetch_Factory(Kinds[kind]) != NULL) {
            continue;
        }
        OutList.Add(EventClass(EventClass::PRODUCE, Kinds[kind], Waiting[kind].front()));
        Waiting[kind].erase(Waiting[kind].begin());
        Order_List_Started(Kinds[kind]);
    }
}

void Order_List_Clear(void)
{
    for (int kind = 0; kind < KINDS; kind++) {
        Waiting[kind].clear();
        IsSent[kind] = false;
    }
}
