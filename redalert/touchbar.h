// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Buttons on the battlefield for players without a keyboard. Every button presses the same key a
// computer player would press, so touch and keyboard give the same orders.
#ifndef REDALERT_TOUCHBAR_H
#define REDALERT_TOUCHBAR_H

#include "common/touch.h"
#include "ironsignal/render3d/render3d.h"
#include <string>

// Where the buttons go, in window pixels. The layout of the window sets it.
struct TouchPlace
{
    float Unit;          // Pixels in a millimetre.
    float Right, Bottom; // Edges of the visible battlefield.
    float Step;          // Distance of two buttons.
    float MenuX, MenuY;  // Middle of the menu button.
};
extern TouchPlace Touch_Place;

// Adds the buttons to the picture.
void Touch_Bar_Draw(float seconds);

// No buttons, for example below a dialog.
void Touch_Bar_Hide(void);

// Tells the bar about a finger. True if the finger belongs to a button.
bool Touch_Bar_Finger(TouchPhase phase, long long id, float x, float y);

// A click on the battlefield was carried out: "force attack" and "force move" count for one order.
void Touch_Bar_Order_Given(void);

// Frame mode: the next drag selects instead of moving the view. finished: the frame is drawn, back to moving.
bool Touch_Bar_Framing(bool finished);

// True while the player has folded away the radar and the building buttons.
bool Touch_Bar_Is_Folded(void);

// The same orders as buttons on a computer, see hud.cpp. Returns false if the order makes no sense now.
int Touch_Bar_Order_Count(void);
const char* Touch_Bar_Key_Text(KeyNumType key); // Empty for unusual keys.
bool Touch_Bar_Order(int number, const char*& key, bool& is_on);
void Touch_Bar_Order_Icon(int number, float x, float y, float size);
void Touch_Bar_Side_Icon(int number, float x, float y, float size, uint32_t color); // 0 repair, 1 sell, 2 map
const char* Touch_Bar_Order_Name(int number); // In the language of the player.
void Touch_Bar_Give_Order(int number);

// Middle and radius of a button by the name that Touch_Bar_Describe() gives it. False if it is hidden.
bool Touch_Bar_Place(const char* name, float& x, float& y, float& radius);

// For tests: name, middle and radius of the visible buttons as JSON.
std::string Touch_Bar_Describe(void);

#endif
