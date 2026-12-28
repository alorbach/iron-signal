// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Several units ordered at once. The list belongs to the player's own interface: when a factory is free, it presses the
// button for the next unit. The game itself still builds one after the other and knows nothing of the list.
#ifndef REDALERT_ORDERLIST_H
#define REDALERT_ORDERLIST_H

// A click on the picture of a unit. True if it went to the list because its factory has work.
bool Order_List_Add(RTTIType type, int id);

// Takes the last one of these units off the list again. False if none waits.
bool Order_List_Remove(RTTIType type, int id);

// How many of these units wait.
int Order_List_Count(RTTIType type, int id);

// The player has just ordered the first unit of this kind.
void Order_List_Started(RTTIType type);

// Orders the next ones. Call once for every picture of the sidebar.
void Order_List_AI(void);

void Order_List_Clear(void);

#endif
