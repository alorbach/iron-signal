// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// The sharp part of the interface in the 3D view: text, plates and buttons in the resolution of the window. Phones and
// computers get a layout of their own, see Lay_Out() in scene3d.cpp.
#ifndef REDALERT_HUD_H
#define REDALERT_HUD_H

#include "ironsignal/render3d/render3d.h"
#include <stdint.h>
#include <string>
#include <vector>

class TechnoTypeClass;

// Colours are 0xAABBGGRR.
const uint32_t HUD_INK = 0xFFE4F0F4, HUD_DIM = 0xFF9AA4A8, HUD_BRASS = 0xFF5CB4DC, HUD_GREEN = 0xFF66D878, HUD_YELLOW = 0xFF4CC8FA, HUD_RED = 0xFF5060F0;

// Where things go on a computer, in window pixels. The layout of the window sets it.
struct HudPlace
{
    float Unit;        // Pixels for one point: 1 on a screen with 1080 lines.
    Render3D::Rect View; // The visible battlefield.
    Render3D::Rect Menu; // The menu button.
    Render3D::Rect Fill; // The button that fills the screen, no width where that is not possible.
    Render3D::Rect Head; // Money and power.
    Render3D::Rect Radar;
    Render3D::Rect Chart; // The small map, no width if it is hidden.
    Render3D::Rect Info; // Below the building buttons; no height if there is no space.
};
extern HudPlace Hud_Place;

// True if the data set brings the letters. Without them the classic parts of the screen are shown.
bool Hud_Ready(void);

// Starts a new picture.
void Hud_Begin(Render3D::Scene& scene);
// Everything is drawn into this list instead; NULL returns to the picture of the battle.
void Hud_Draw_Into(std::vector<Render3D::InkVertex>* ink);

// Drawing. Text stands in the middle of "y"; align: -1 starts at x, 0 is centred, 1 ends at x.
void Hud_Triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t color);
float Hud_Text_Width(const char* text, float size);
void Hud_Text(float x, float y, float size, uint32_t color, const char* text, int align = -1);
// Splits a text into lines that fit.
std::vector<std::string> Hud_Wrap(const char* text, float size, float width);
// Stretched to exactly this width, into a list of its own.
void Hud_Fit_Text(std::vector<Render3D::InkVertex>& ink, float x, float y, float size, float width, uint32_t color, const char* text);
void Hud_Box(Render3D::Rect const& at, float cut, uint32_t above, uint32_t below);
// Colours of the corners: above left, above right, below left, below right.
void Hud_Gradient(Render3D::Rect const& at, uint32_t c00, uint32_t c10, uint32_t c01, uint32_t c11);
// The corners in the order around it.
void Hud_Quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c0, uint32_t c1, uint32_t c2, uint32_t c3);
void Hud_Plate(Render3D::Rect const& at, float cut, bool lit = false);

// Money and power.
void Hud_Draw_Head(Render3D::Rect const& at);

// A building button was added at this place. "waiting" more of the kind are ordered, see orderlist.h.
void Hud_Add_Card(Render3D::Card const& card, TechnoTypeClass const* type, int cost, int waiting);
// Where the button of this type is in the current picture. False if it is not in view.
bool Hud_Card_Place(TechnoTypeClass const* type, Render3D::Rect& at);
// The same for a special weapon.
void Hud_Add_Special(Render3D::Card const& card, int weapon);

// The sidebar without its building buttons. "source" is its place on the classic screen.
void Hud_Draw_Shelf(Render3D::Rect const& source, Render3D::Rect const& target);

// The rest of the interface: messages, names, and on computers the info field, the selection and the orders.
// "left" and "top" are free of buttons, "size" is the height of the letters.
void Hud_Draw_Texts(float left, float top, float right, float size);
// How to play with fingers or mouse, for a few seconds. "bottom" is free of buttons.
void Hud_Draw_Hints(float middle, float bottom, float width, float size);
// The small map with its frame.
void Hud_Draw_Chart(Render3D::Rect const& at, float line, float seconds);
void Hud_Draw_Desk(int (*portrait)(TechnoTypeClass const*), int (*label)(TechnoTypeClass const*));

// The mouse, in window pixels; button -1 only moves. True if the click belongs to a button of the interface.
bool Hud_Mouse(int button, bool release, float x, float y);

#endif
