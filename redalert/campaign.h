// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#ifndef CAMPAIGN_H
#define CAMPAIGN_H

#include "sheet.h"

// Whether the current mission belongs to the own campaign.
bool Campaign_Is_Own(void);

// Whether it is the training before the first mission, see training.h.
bool Campaign_Is_Training(void);

// Goals that the triggers of the engine do not know, such as people who have to reach a place. Once per frame.
void Campaign_AI(void);

// Shows the result and prepares the next mission. Returns false when there is none.
bool Campaign_Next(void);

// Somebody whom both sides want alive; nobody shoots at him without an order.
bool Campaign_Is_Prisoner(InfantryClass const* person);

// A house has put its iron shield over something.
void Campaign_Shield_Used(HouseClass const* house);

// The color a side has unless somebody chooses another: blue for Nordwacht, red for the Regime.
// After a skirmish or a match: what everybody did. True if the player wants the same battle again.
bool Battle_Report(SheetTone tone);

PlayerColorType Side_Color(HousesType house);

#endif
