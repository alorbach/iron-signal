// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "hud.h"
#include "minimap.h"
#include "translate.h"
#include "scene3d.h"
#include "sheet.h"
#include "touchbar.h"
#include "training.h"
#include "txtlabel.h"
#include "common/video3d.h"
#include <math.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>

typedef Render3D::Rect Area; // The game has a class Rect of its own.

extern bool Touch_Is_Used; // video_sdl2.cpp

HudPlace Hud_Place = {1, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}};

namespace
{
struct Letter
{
    uint16_t X, Y, W, H;
    int16_t Left, Top; // From the pen on the base line.
    float Advance;
};

const int FIRST = 32, LETTERS = 224;
Letter Font[LETTERS];
float FontSize = 0, SheetWidth = 1, SheetHeight = 1;

Render3D::Scene* Out = NULL;
std::vector<Render3D::InkVertex>* InkOut = NULL;
float MouseX = -1, MouseY = -1;

// A building button, or the picture of a selected kind.
struct Spot
{
    Area Place, Clip;
    TechnoTypeClass const* Type; // NULL for a special weapon.
    int Cost; // Or the number of the special weapon.
};
std::vector<Spot> Cards, Chosen;

const char* Name_Of(Spot const& spot)
{
    return Text_String(spot.Type == NULL ? SpecialWeaponHelp[spot.Cost] : spot.Type->Full_Name());
}

struct Order
{
    Area Place;
    int Number; // See Touch_Bar_Order().
};
std::vector<Order> Orders;
std::vector<Order> OldOrders; // Those of the last picture.
bool OnChart = false; // The left button went down on the small map.
int Pressed = -1; // Mouse button that went down on the interface.

bool Inside(Area const& r, float x, float y)
{
    return x >= r.X && y >= r.Y && x < r.X + r.W && y < r.Y + r.H;
}

void Corner(float x, float y, uint32_t color)
{
    Render3D::InkVertex v = {x, y, -1, -1, color};
    InkOut->push_back(v);
}

// A box with cut corners and a colour that changes from top to bottom.
void Box(Area const& r, float cut, uint32_t above, uint32_t below)
{
    const float x0 = r.X, y0 = r.Y, x1 = r.X + r.W, y1 = r.Y + r.H;
    const float px[8] = {x0 + cut, x1 - cut, x1, x1, x1 - cut, x0 + cut, x0, x0};
    const float py[8] = {y0, y0, y0 + cut, y1 - cut, y1, y1, y1 - cut, y0 + cut};
    uint32_t color[8];
    for (int i = 0; i < 8; i++) {
        const float part = r.H > 0 ? (py[i] - y0) / r.H : 0;
        color[i] = 0;
        for (int shift = 0; shift < 32; shift += 8) {
            const float a = (float)((above >> shift) & 255), b = (float)((below >> shift) & 255);
            color[i] |= (uint32_t)(a + (b - a) * part + 0.5f) << shift;
        }
    }
    for (int i = 1; i < 7; i++) {
        Corner(px[0], py[0], color[0]);
        Corner(px[i], py[i], color[i]);
        Corner(px[i + 1], py[i + 1], color[i + 1]);
    }
}

Letter const& Letter_Of(char c)
{
    const int code = (unsigned char)c;
    Letter const& found = Font[code < FIRST ? 0 : code - FIRST];
    return found.Advance > 0 ? found : Font['?' - FIRST];
}

// Text that has to be read on top of the battlefield.
void Text_On_Map(float x, float y, float size, uint32_t color, const char* text)
{
    const float d = std::max(1.0f, size * 0.06f);
    Hud_Text(x + d, y + d, size, 0xC0000000, text);
    Hud_Text(x - d * 0.5f, y + d, size, 0x80000000, text);
    Hud_Text(x, y, size, color, text);
}

uint32_t Palette_Color(int index)
{
    if (index == HELP_TEXT_COLOR || index == 0) {
        return HUD_INK;
    }
    RGBClass const& c = GamePalette[index];
    // Dark colours of players are hard to read, so everything is brightened a little.
    const int r = c.Red_Component(), g = c.Green_Component(), b = c.Blue_Component();
    const int add = std::max(0, 170 - std::max(r, std::max(g, b))), lift = 40;
    return 0xFF000000 | std::min(255, b + add + lift) << 16 | std::min(255, g + add + lift) << 8 | std::min(255, r + add + lift);
}

void Bolt(float x, float y, float s, uint32_t color)
{
    Hud_Triangle(x + 0.18f * s, y - 0.5f * s, x - 0.32f * s, y + 0.1f * s, x + 0.06f * s, y + 0.08f * s, color);
    Hud_Triangle(x - 0.18f * s, y + 0.5f * s, x + 0.32f * s, y - 0.1f * s, x - 0.06f * s, y - 0.08f * s, color);
}

void Coin(float x, float y, float s)
{
    const Area rim = {x - s / 2, y - s / 2, s, s}, face = {x - s * 0.36f, y - s * 0.36f, s * 0.72f, s * 0.72f};
    Box(rim, s * 0.29f, 0xFF7CD4F4, 0xFF2C78A8);
    Box(face, s * 0.21f, 0xFF3C90C0, 0xFF60BCE4);
    Hud_Text(x, y, s * 0.72f, 0xFF143850, "$", 0);
}

// The object of the player below this type, for the picture of a selected kind.
struct Kind
{
    TechnoTypeClass const* Type;
    int Count;
};

void Collect(std::vector<Kind>& kinds)
{
    for (int index = 0; index < CurrentObject.Count(); index++) {
        ObjectClass* object = CurrentObject[index];
        if (!object->Is_Techno() || !((TechnoClass*)object)->House->IsPlayerControl) {
            continue;
        }
        TechnoTypeClass const* type = ((TechnoClass*)object)->Techno_Type_Class();
        size_t i = 0;
        while (i < kinds.size() && kinds[i].Type != type) {
            i++;
        }
        if (i == kinds.size()) {
            Kind kind = {type, 0};
            kinds.push_back(kind);
        }
        kinds[i].Count++;
    }
}

// Leaves only this kind in the selection, or takes it out of it.
void Choose(TechnoTypeClass const* type, bool keep)
{
    for (int index = CurrentObject.Count() - 1; index >= 0; index--) {
        ObjectClass* object = CurrentObject[index];
        const bool is_kind = object->Is_Techno() && ((TechnoClass*)object)->Techno_Type_Class() == type;
        if (is_kind != keep) {
            object->Unselect();
        }
    }
}

std::string Number(int value)
{
    char text[32];
    snprintf(text, sizeof(text), "%d", value);
    return text;
}

bool Is_Over(GadgetClass const& button)
{
    float x0, y0, x1, y1;
    Video3D_To_Window((float)button.X, (float)button.Y, x0, y0);
    Video3D_To_Window((float)(button.X + button.Width - 1), (float)(button.Y + button.Height - 1), x1, y1);
    return MouseX >= x0 && MouseY >= y0 && MouseX < x1 && MouseY < y1;
}

void Draw_Info(Area const& at)
{
    const float u = Hud_Place.Unit, x = at.X + 14 * u, right = at.X + at.W - 14 * u;
    if (at.H < 60 * u) {
        return;
    }
    Hud_Plate(at, 6 * u);
    float y = at.Y + 24 * u;
    for (size_t i = 0; i < Cards.size(); i++) {
        if (!Inside(Cards[i].Place, MouseX, MouseY) || !Inside(Cards[i].Clip, MouseX, MouseY)) {
            continue;
        }
        TechnoTypeClass const* type = Cards[i].Type;
        if (type == NULL) {
            SuperClass const& weapon = PlayerPtr->SuperWeapon[Cards[i].Cost];
            Hud_Text(x, y, 24 * u, HUD_INK, Name_Of(Cards[i]));
            y += 28 * u;
            char state[64];
            snprintf(state, sizeof(state), Translated("Charged: %d percent"), weapon.Anim_Stage() * 100 / SuperClass::ANIMATION_STAGES);
            Hud_Text(x, y, 20 * u, weapon.Is_Ready() ? HUD_GREEN : HUD_DIM, weapon.Is_Ready() ? Translated("Ready, choose a target") : state);
            return;
        }
        const std::string cost = "$" + Number(Cards[i].Cost);
        const float room = right - x - Hud_Text_Width(cost.c_str(), 24 * u) - 8 * u;
        const char* name = Text_String(type->Full_Name());
        Hud_Text(x, y, std::min(24 * u, 24 * u * room / std::max(1.0f, Hud_Text_Width(name, 24 * u))), HUD_INK, name);
        Hud_Text(right, y, 24 * u, Cards[i].Cost > PlayerPtr->Available_Money() ? HUD_RED : HUD_BRASS, cost.c_str(), 1);
        y += 28 * u;
        if (type->What_Am_I() == RTTI_BUILDINGTYPE) {
            BuildingTypeClass const* building = (BuildingTypeClass const*)type;
            const int power = building->Power - building->Drain;
            if (power != 0) {
                Bolt(x + 7 * u, y, 18 * u, power > 0 ? HUD_GREEN : HUD_YELLOW);
                Hud_Text(x + 20 * u, y, 20 * u, power > 0 ? HUD_GREEN : HUD_YELLOW, ((power > 0 ? "+" : "") + Number(power)).c_str());
            }
            Hud_Text(right, y, 18 * u, HUD_DIM, (Number(building->MaxStrength) + " HP").c_str(), 1);
        } else {
            Hud_Text(x, y, 18 * u, HUD_DIM, (Number(type->MaxStrength) + " HP").c_str());
        }
        y += 26 * u;
        if (y + 10 * u < at.Y + at.H) {
            const char *const build = Translated("Left click: build"), *const hold = Translated("Right click: hold, cancel");
            Hud_Text(x, y, 17 * u, HUD_DIM, build);
            if (Hud_Text_Width(build, 17 * u) + Hud_Text_Width(hold, 17 * u) + 12 * u < right - x) {
                Hud_Text(right, y, 17 * u, HUD_DIM, hold, 1);
            } else if (y + 30 * u < at.Y + at.H) { // German is longer.
                Hud_Text(x, y + 20 * u, 17 * u, HUD_DIM, hold);
            }
        }
        return;
    }
    if (Mini_Map_Hit(MouseX, MouseY, 0)) {
        Hud_Text(x, y, 24 * u, HUD_INK, Translated("Map"));
        const char* const lines[3] = {"Left click: look there", "Right click: send units", "Enemies need a radar dome"};
        for (int i = 0; i < 3 && y + 34 * u < at.Y + at.H; i++) {
            y += i == 0 ? 28 * u : 24 * u;
            Hud_Text(x, y, 20 * u, HUD_DIM, Translated(lines[i]));
        }
        return;
    }
    const GadgetClass* buttons[3] = {&Map.Repair, &Map.Upgrade, &Map.Zoom};
    const KeyNumType keys[3] = {Options.KeyRepair, Options.KeySell, Options.KeyMap};
    const char* const names[3] = {"Repair buildings", "Sell buildings", "Map section"};
    for (int i = 0; i < 3; i++) {
        if (Is_Over(*buttons[i])) {
            Hud_Text(x, y, 24 * u, HUD_INK, Translated(names[i]));
            Hud_Text(right, y, 24 * u, HUD_BRASS, Touch_Bar_Key_Text(keys[i]), 1);
            return;
        }
    }
    if (CurrentObject.Count() == 1 && CurrentObject[0]->Is_Techno()) {
        TechnoClass* object = (TechnoClass*)CurrentObject[0];
        const float health = std::max(0.0f, std::min(1.0f, (float)object->Strength / std::max(1, (int)object->Techno_Type_Class()->MaxStrength)));
        Hud_Text(x, y, 24 * u, HUD_INK, Text_String(object->Full_Name()));
        y += 26 * u;
        const Area whole = {x, y - 5 * u, right - x, 10 * u}, part = {x, y - 5 * u, (right - x) * health, 10 * u};
        Box(whole, 2 * u, 0xFF181410, 0xFF282420);
        if (health > 0.02f) {
            Box(part, 2 * u, health > 0.5f ? 0xFF66D878 : health > 0.25f ? 0xFF4CC8FA : 0xFF5060F0, health > 0.5f ? 0xFF389848 : health > 0.25f ? 0xFF2080B0 : 0xFF2028A0);
        }
        return;
    }
    if (CurrentObject.Count() > 1) {
        char text[64];
        snprintf(text, sizeof(text), Translated("%d selected"), CurrentObject.Count());
        Hud_Text(x, y, 24 * u, HUD_INK, text);
        return;
    }
    std::vector<std::string> lines = Hud_Wrap(Scen.Description, 22 * u, right - x);
    for (size_t i = 0; i < lines.size() && y + 10 * u < at.Y + at.H; i++, y += 24 * u) {
        Hud_Text(x, y, 22 * u, HUD_DIM, lines[i].c_str());
    }
}
} // namespace

std::vector<std::string> Hud_Wrap(const char* text, float size, float width)
{
    std::vector<std::string> lines(1);
    std::string word;
    for (const char* at = text;; at++) {
        if (*at == ' ' || *at == '\r' || *at == '\n' || *at == '\0') {
            std::string longer = lines.back().empty() ? word : lines.back() + " " + word;
            if (!lines.back().empty() && Hud_Text_Width(longer.c_str(), size) > width) {
                lines.push_back(word);
            } else {
                lines.back() = longer;
            }
            word.clear();
            if (*at == '\0') {
                return lines;
            }
        } else {
            word += *at;
        }
    }
}

bool Hud_Ready(void)
{
    static bool is_read = false;
    if (!is_read) {
        is_read = true;
        const uint8_t* data = (const uint8_t*)MFCD::Retrieve("FONT.BIN"); // Only among the own data.
        if (data != NULL) {
            uint32_t head[3]; // size, width, height of the sheet
            memcpy(head, data, sizeof(head));
            memcpy(Font, data + sizeof(head), sizeof(Font));
            FontSize = (float)head[0];
            SheetWidth = (float)head[1];
            SheetHeight = (float)head[2];
            Render3D::Set_Font(data + sizeof(head) + sizeof(Font), head[1], head[2]);
        }
    }
    return FontSize > 0;
}

void Hud_Begin(Render3D::Scene& scene)
{
    Out = &scene;
    InkOut = &scene.Ink;
    scene.Ink.clear();
    scene.Under.clear();
    Cards.clear();
    Chosen.clear();
    OldOrders = Orders;
    Orders.clear();
}

void Hud_Draw_Into(std::vector<Render3D::InkVertex>* ink)
{
    InkOut = ink != NULL || Out == NULL ? ink : &Out->Ink;
}

void Hud_Box(Area const& at, float cut, uint32_t above, uint32_t below)
{
    Box(at, cut, above, below);
}

void Hud_Quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c0, uint32_t c1, uint32_t c2, uint32_t c3)
{
    Corner(x0, y0, c0);
    Corner(x1, y1, c1);
    Corner(x2, y2, c2);
    Corner(x0, y0, c0);
    Corner(x2, y2, c2);
    Corner(x3, y3, c3);
}

void Hud_Gradient(Area const& at, uint32_t c00, uint32_t c10, uint32_t c01, uint32_t c11)
{
    Hud_Quad(at.X, at.Y, at.X + at.W, at.Y, at.X + at.W, at.Y + at.H, at.X, at.Y + at.H, c00, c10, c11, c01);
}

void Hud_Triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t color)
{
    Corner(x0, y0, color);
    Corner(x1, y1, color);
    Corner(x2, y2, color);
}

float Hud_Text_Width(const char* text, float size)
{
    float width = 0;
    for (; *text != '\0'; text++) {
        width += Letter_Of(*text).Advance;
    }
    return FontSize > 0 ? width * size / FontSize : 0;
}

void Hud_Fit_Text(std::vector<Render3D::InkVertex>& ink, float x, float y, float size, float width, uint32_t color, const char* text)
{
    const float natural = Hud_Text_Width(text, size);
    if (FontSize <= 0 || natural <= 0) {
        return;
    }
    // The letters themselves are stretched only a little, the rest is space between them.
    const float k = size / FontSize, wide = k * std::max(0.6f, std::min(1.35f, width / natural)), step = k * width / natural;
    y += size * 0.35f; // Half the height of a capital letter: from the middle to the base line.
    for (; *text != '\0'; text++) {
        Letter const& letter = Letter_Of(*text);
        const float x0 = x + letter.Left * wide + letter.Advance * (step - wide) * 0.5f, y0 = y + letter.Top * k, x1 = x0 + letter.W * wide, y1 = y0 + letter.H * k;
        const float u0 = letter.X / SheetWidth, v0 = letter.Y / SheetHeight, u1 = (letter.X + letter.W) / SheetWidth, v1 = (letter.Y + letter.H) / SheetHeight;
        const Render3D::InkVertex v[6] = {{x0, y0, u0, v0, color}, {x1, y0, u1, v0, color}, {x0, y1, u0, v1, color},
                                          {x0, y1, u0, v1, color}, {x1, y0, u1, v0, color}, {x1, y1, u1, v1, color}};
        ink.insert(ink.end(), v, v + 6);
        x += letter.Advance * step;
    }
}

void Hud_Text(float x, float y, float size, uint32_t color, const char* text, int align)
{
    const float width = Hud_Text_Width(text, size);
    Hud_Fit_Text(*InkOut, align < 0 ? x : x - width * (align == 0 ? 0.5f : 1.0f), y, size, width, color, text);
}

void Hud_Plate(Area const& at, float cut, bool lit)
{
    const float line = std::max(1.0f, floorf(cut * 0.28f + 0.5f));
    const Area inner = {at.X + line, at.Y + line, at.W - 2 * line, at.H - 2 * line};
    Box(at, cut, lit ? 0xFF90DCFA : 0xE0508CA8, lit ? 0xFF4C98C8 : 0xE0284858);
    Box(inner, std::max(0.0f, cut - line * 0.6f), lit ? 0xF8485058 : 0xF0302C28, lit ? 0xF8303438 : 0xF0181614);
}

void Hud_Draw_Head(Area const& at)
{
    const int power = PlayerPtr->Power, drain = PlayerPtr->Drain;
    const uint32_t color = drain > power * 2 ? HUD_RED : drain > power ? HUD_YELLOW : HUD_GREEN;
    const uint32_t money = Map.Is_Money_Flashing() ? HUD_RED : HUD_INK;
    const std::string credits = Number(Map.Credits.Current), need = Number(drain) + "/" + Number(power);
    const float h = at.H;
    Hud_Plate(at, h * 0.16f);
    if (at.W > h * 5) {
        const float y = at.Y + h / 2, x = at.X + at.W - h * 0.3f;
        Coin(at.X + h * 0.52f, y, h * 0.56f);
        Hud_Text(at.X + h * 0.92f, y, h * 0.62f, money, credits.c_str());
        Hud_Text(x, y, h * 0.5f, color, need.c_str(), 1);
        Bolt(x - Hud_Text_Width(need.c_str(), h * 0.5f) - h * 0.26f, y, h * 0.56f, color);
    } else { // Little width on a phone: one above the other.
        const float x = at.X + h * 0.34f, y0 = at.Y + h * 0.31f, y1 = at.Y + h * 0.71f;
        Coin(x, y0, h * 0.36f);
        Hud_Text(x + h * 0.32f, y0, h * 0.48f, money, credits.c_str());
        Bolt(x, y1, h * 0.38f, color);
        Hud_Text(x + h * 0.32f, y1, h * 0.40f, color, need.c_str());
    }
}

void Hud_Add_Card(Render3D::Card const& card, TechnoTypeClass const* type, int cost, int waiting)
{
    const Spot spot = {card.Target, card.Clip, type, cost};
    Cards.push_back(spot);
    const bool is_whole = card.Target.Y >= card.Clip.Y - 1 && card.Target.Y + card.Target.H <= card.Clip.Y + card.Clip.H + 1;
    if (Hud_Ready() && waiting > 0 && is_whole) {
        const float size = card.Target.H * 0.3f;
        const std::string text = "+" + Number(waiting);
        const float w = Hud_Text_Width(text.c_str(), size) + size * 0.5f;
        const Area back = {card.Target.X + size * 0.15f, card.Target.Y + card.Target.H * 0.36f, w, size * 1.1f};
        Box(back, size * 0.2f, 0xFF60BCE4, 0xFF3C90C0);
        Hud_Text(back.X + w / 2, back.Y + back.H / 2, size, 0xFF101820, text.c_str(), 0);
    }
    // The price, unless the plate with the state covers this place or the list moves.
    if (!Hud_Ready() || card.State != 0 || card.Done < 1 || !is_whole) {
        return;
    }
    const float size = card.Target.H * 0.19f, pad = size * 0.3f;
    const std::string text = "$" + Number(cost);
    const float w = Hud_Text_Width(text.c_str(), size) + 2 * pad;
    const Area back = {card.Target.X + card.Target.W - w - pad * 0.7f, card.Target.Y + pad * 0.7f, w, size * 1.1f};
    Box(back, size * 0.2f, 0xB0100C0A, 0xB0100C0A);
    Hud_Text(back.X + w / 2, back.Y + back.H / 2, size, card.IsDark ? HUD_DIM : cost > PlayerPtr->Available_Money() ? HUD_RED : HUD_YELLOW, text.c_str(), 0);
}

bool Hud_Card_Place(TechnoTypeClass const* type, Area& at)
{
    for (size_t i = 0; i < Cards.size(); i++) {
        at = Cards[i].Place;
        if (Cards[i].Type == type && Inside(Cards[i].Clip, at.X + at.W / 2, at.Y + at.H / 2)) {
            return true;
        }
    }
    return false;
}

void Hud_Add_Special(Render3D::Card const& card, int weapon)
{
    const Spot spot = {card.Target, card.Clip, NULL, weapon};
    Cards.push_back(spot);
}

void Hud_Draw_Shelf(Area const& source, Area const& target)
{
    typedef SidebarClass::StripClass Strip;
    const float kx = target.W / source.W, ky = target.H / source.H, left = target.X - source.X * kx, top = target.Y - source.Y * ky;
    std::vector<Render3D::InkVertex>* const before = InkOut;
    InkOut = &Out->Under;
    Box(target, 0, 0xFF26211D, 0xFF14110F);
    float high = target.Y;
    if (Touch_Is_Used && high > 0) { // The space for the small map and the money.
        const Area above = {target.X, 0, target.W, high};
        Box(above, 0, 0xFF26211D, 0xFF26211D);
        high = 0;
    }
    const Area edge = {target.X, high, std::max(1.0f, 0.7f * kx), target.Y + target.H - high};
    Box(edge, 0, 0xFF508CA8, 0xFF284858);

    const GadgetClass* const tools[3] = {&Map.Repair, &Map.Upgrade, &Map.Zoom};
    for (int i = 0; i < 3; i++) {
        GadgetClass const& tool = *tools[i];
        const bool is_on = i == 0 ? Map.IsRepairMode : i == 1 ? Map.IsSellMode : false;
        const Area at = {left + (tool.X - 3) * kx, top + (tool.Y + 0.5f) * ky, (tool.Width + 6) * kx, (tool.Height - 1) * ky};
        const bool lit = is_on || (!Touch_Is_Used && Is_Over(tool));
        Hud_Plate(at, at.H * 0.15f, lit);
        Touch_Bar_Side_Icon(i, at.X + at.W / 2, at.Y + at.H / 2, at.H * 0.29f, is_on ? HUD_YELLOW : HUD_INK);
    }

    for (int c = 0; c < SidebarClass::COLUMNS; c++) {
        Strip const& strip = Map.Column[c];
        for (int i = 0; i < Strip::MAX_VISIBLE; i++) {
            const Area slot = {left + (strip.X + Strip::LEFT_EDGE_OFFSET * RESFACTOR + 1) * kx, top + (strip.Y + i * Strip::OBJECT_HEIGHT * RESFACTOR + 1) * ky,
                               (Strip::OBJECT_WIDTH * RESFACTOR - 2) * kx, (Strip::OBJECT_HEIGHT * RESFACTOR - 2) * ky};
            const float line = std::max(1.0f, floorf(slot.H * 0.018f + 0.5f)), cut = slot.H * 0.075f;
            const Area inner = {slot.X + line, slot.Y + line, slot.W - 2 * line, slot.H - 2 * line};
            Box(slot, cut, 0xFF2A2E30, 0xFF3A3F42);
            Box(inner, cut, 0xFF100E0C, 0xFF1A1714);
        }
        const GadgetClass* const ways[2] = {&Strip::UpButton[c], &Strip::DownButton[c]};
        for (int i = 0; i < 2; i++) {
            GadgetClass const& way = *ways[i];
            const bool can = i == 0 ? strip.TopIndex > 0 : strip.TopIndex + Strip::MAX_VISIBLE < strip.BuildableCount;
            const Area at = {left + (way.X + 1) * kx, top + (way.Y + 1) * ky, (way.Width - 2) * kx, (way.Height - 2) * ky};
            Hud_Plate(at, at.H * 0.15f, can && !Touch_Is_Used && Is_Over(way));
            const float x = at.X + at.W / 2, y = at.Y + at.H / 2, s = at.H * 0.24f, d = i == 0 ? -s : s;
            const uint32_t color = can ? HUD_YELLOW : 0xFF454C50;
            Hud_Triangle(x - s * 1.3f, y - d * 0.7f, x + s * 1.3f, y - d * 0.7f, x, y + d * 0.8f, color);
        }
    }

    // Power: the filled part is what the base makes, the mark is what it needs.
    const float power = (float)PlayerPtr->Power, drain = (float)PlayerPtr->Drain;
    Strip const& first = Map.Column[0];
    const float x0 = target.X + 3.5f * kx, x1 = left + (first.X + 1) * kx;
    const Area gauge = {x0, top + (first.Y + 1) * ky, x1 - x0, (Strip::UP_Y_OFFSET * RESFACTOR + 22) * ky};
    const float line = std::max(1.0f, 0.7f * kx), low = gauge.Y + gauge.H - line, room = gauge.H - 2 * line;
    Box(gauge, 1.5f * kx, 0xFF2A2E30, 0xFF3A3F42);
    const Area hole = {gauge.X + line, gauge.Y + line, gauge.W - 2 * line, room};
    Box(hole, kx, 0xFF100E0C, 0xFF1A1714);
    const float most = room * 0.94f, made = most * power / (power + 400), need = most * drain / (drain + 400);
    if (made > 1) {
        const Area part = {hole.X + line, low - made, hole.W - 2 * line, made};
        const bool is_bad = drain > power * 2, is_low = drain > power;
        Box(part, 0, is_bad ? 0xFF5060F0 : is_low ? 0xFF4CC8FA : 0xFF66D878, is_bad ? 0xFF202890 : is_low ? 0xFF1C6890 : 0xFF2C7038);
        for (float y = low - 6 * ky; y > part.Y; y -= 6 * ky) { // A scale of steps.
            const Area gap = {part.X, y, part.W, std::max(1.0f, 0.9f * ky)};
            Box(gap, 0, 0xB0100E0C, 0xB0100E0C);
        }
    }
    if (drain > 0) {
        const float y = low - need, h = std::max(1.0f, 1.1f * ky);
        const Area mark = {gauge.X, y - h / 2, gauge.W, h};
        Box(mark, 0, HUD_INK, HUD_INK);
        Hud_Triangle(gauge.X - 2 * kx, y - 3 * ky, gauge.X + 2.5f * kx, y, gauge.X - 2 * kx, y + 3 * ky, HUD_INK);
    }
    InkOut = before;
}

void Hud_Draw_Texts(float left, float top, float right, float size)
{
    // Messages, the newest at the bottom.
    float y = top + size * 0.7f;
    for (TextLabelClass const* label = Session.Messages.First_Label(); label != NULL; label = (TextLabelClass const*)label->Get_Next()) {
        const std::vector<std::string> lines = Hud_Wrap(label->Text, size, right - left);
        for (size_t i = 0; i < lines.size(); i++, y += size * 1.12f) {
            Text_On_Map(left, y, size, Palette_Color(label->Color != NULL ? label->Color->Color : 0), lines[i].c_str());
        }
    }

    // The time that is left.
    if (Scen.MissionTimer.Is_Active()) {
        const int seconds = Scen.MissionTimer / TICKS_PER_SECOND;
        char text[32];
        if (seconds >= 3600) {
            snprintf(text, sizeof(text), "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
        } else {
            snprintf(text, sizeof(text), "%02d:%02d", seconds / 60, seconds % 60);
        }
        const float w = Hud_Text_Width(text, size * 1.5f) + size * 1.4f;
        const Area plate = {(left + right - w) / 2, y - size * 0.4f, w, size * 2};
        Hud_Plate(plate, size * 0.3f);
        const bool hurry = (int)Scen.MissionTimer < TICKS_PER_MINUTE * Rule.TimerWarning;
        Hud_Text(plate.X + w / 2, plate.Y + plate.H / 2, size * 1.5f, hurry ? HUD_RED : HUD_INK, text, 0);
    }

    // The name of what the pointer rests on. The building buttons carry names and prices of their own.
    int x, help_y, cost;
    bool is_side;
    const char* text = Map.Get_Help(x, help_y, cost, is_side);
    for (size_t i = 0; i < OldOrders.size(); i++) { // The button lies on top of the map.
        if (!Touch_Is_Used && Inside(OldOrders[i].Place, MouseX, MouseY)) {
            return;
        }
    }
    float unused[4];
    if (text != NULL && !Mouse_Is_Scrolling(unused[0], unused[1], unused[2], unused[3])) {
        float px, py;
        if (is_side) {
            // Its card shows it already.
            for (size_t i = 0; i < Cards.size(); i++) {
                if (Name_Of(Cards[i]) == text) {
                    return;
                }
            }
        }
        Video3D_To_Window((float)x, (float)help_y, px, py);
        const float w = Hud_Text_Width(text, size) + size;
        Area plate = {px, py, w, size * 1.6f};
        const float edge = Touch_Is_Used ? Touch_Place.Right : Hud_Place.View.X + Hud_Place.View.W;
        plate.X = std::max(0.0f, std::min(is_side ? edge - w - size * 0.4f : plate.X, edge - w));
        Hud_Plate(plate, size * 0.25f);
        Hud_Text(plate.X + w / 2, plate.Y + plate.H / 2, size, HUD_INK, text, 0);
    }
}

// The name of a button, above it.
static void Hint_Above(Area const& at, Area const& view, const char* text)
{
    const float size = 22 * Hud_Place.Unit, w = Hud_Text_Width(text, size) + size;
    const Area plate = {std::max(view.X, std::min(at.X + at.W / 2 - w / 2, view.X + view.W - w)), at.Y - size * 1.9f, w, size * 1.6f};
    Hud_Plate(plate, size * 0.25f);
    Hud_Text(plate.X + w / 2, plate.Y + plate.H / 2, size, HUD_INK, text, 0);
}

void Hud_Draw_Hints(float middle, float bottom, float width, float size)
{
    // How it works, at the start of the first battle.
    static double since = -1;
    static bool is_over = false;
    static bool with_fingers = false;
    const double now = SDL_GetTicks() / 1000.0;
    if (is_over || !Hud_Ready() || PlayerPtr == NULL || !PlayerPtr->IsHuman || Training_Is_On()) {
        return;
    }
    if (since < 0 || with_fingers != Touch_Is_Used) {
        since = now;
        with_fingers = Touch_Is_Used;
    }
    if (now - since > 14) {
        is_over = true;
        return;
    }
    static const char* const mouse[] = {"Left: select and give orders", "Right: clear, hold and move to scroll", "Wheel: zoom", "Arrow keys: scroll"};
    static const char* const fingers[] = {"Tap: select and give orders", "Drag: scroll", "Two fingers: zoom", "Hold and drag: frame"};
    std::string line;
    for (int i = 0; i < 4; i++) {
        line += (i > 0 ? "   \xB7   " : "") + std::string(Translated(with_fingers ? fingers[i] : mouse[i]));
    }
    const std::vector<std::string> lines = Hud_Wrap(line.c_str(), size, width - 2 * size);
    float widest = 0;
    for (size_t i = 0; i < lines.size(); i++) {
        widest = std::max(widest, Hud_Text_Width(lines[i].c_str(), size));
    }
    const float h = size * (0.7f + 1.2f * lines.size());
    const Area plate = {middle - widest / 2 - size, bottom - h, widest + 2 * size, h};
    Hud_Plate(plate, size * 0.3f);
    for (size_t i = 0; i < lines.size(); i++) {
        Hud_Text(middle, plate.Y + size * (0.95f + 1.2f * i), size, HUD_INK, lines[i].c_str(), 0);
    }
}

void Hud_Draw_Chart(Area const& at, float line, float seconds)
{
    if (at.W <= 0 || at.H <= 0) {
        return;
    }
    const float rim = 3 * line;
    const Area frame = {at.X - rim, at.Y - rim, at.W + 2 * rim, at.H + 2 * rim};
    Hud_Plate(frame, rim);
    Mini_Map_Draw(*Out, at, line, seconds);
}

void Hud_Draw_Desk(int (*portrait)(TechnoTypeClass const*), int (*label)(TechnoTypeClass const*))
{
    const float u = Hud_Place.Unit;
    Area const& view = Hud_Place.View;

    // The menu button.
    Area const& menu = Hud_Place.Menu;
    Hud_Plate(menu, 6 * u, Inside(menu, MouseX, MouseY));
    for (int i = 0; i < 3; i++) {
        const Area bar = {menu.X + 13 * u, menu.Y + (14 + i * 7) * u, 22 * u, 3 * u};
        Box(bar, 0, HUD_INK, HUD_INK);
    }
    Hud_Text(menu.X + 44 * u, menu.Y + menu.H / 2, 20 * u, HUD_DIM, "Esc");

    // Four corners: fills the screen, or gives it back.
    Area const& fill = Hud_Place.Fill;
    if (fill.W > 0) {
        Hud_Plate(fill, 6 * u, Inside(fill, MouseX, MouseY));
        const float cx = fill.X + fill.W / 2, cy = fill.Y + fill.H / 2, far = (Video_Has_Edges() ? 5 : 12) * u, arm = 7 * u, thick = 3 * u;
        const float to = Video_Has_Edges() ? 1.0f : -1.0f; // The way the arms go.
        for (int i = 0; i < 4; i++) {
            const float sx = i & 1 ? 1.0f : -1.0f, sy = i & 2 ? 1.0f : -1.0f, x = cx + sx * far, y = cy + sy * far;
            const float ex = x + sx * to * arm, ey = y + sy * to * arm, half = thick / 2;
            const Area flat = {std::min(x, ex) - half, y - half, arm + thick, thick}, up = {x - half, std::min(y, ey) - half, thick, arm + thick};
            Box(flat, 0, HUD_INK, HUD_INK);
            Box(up, 0, HUD_INK, HUD_INK);
        }
    }

    // While the right button scrolls: where it was pressed, and the way it goes.
    float x0, y0, x1, y1;
    if (Mouse_Is_Scrolling(x0, y0, x1, y1)) {
        const float dx = x1 - x0, dy = y1 - y0, length = std::max(1.0f, hypotf(dx, dy)), nx = dx / length, ny = dy / length;
        const float ring = 9 * u;
        const int steps = 24;
        for (int pass = 0; pass < 2; pass++) { // First the dark edge.
            const float extra = pass == 0 ? 2 * u : 0;
            const uint32_t color = pass == 0 ? 0xC0100C0A : HUD_INK;
            for (int i = 0; i < steps; i++) {
                const float a = i * 6.2831853f / steps, b = (i + 1) * 6.2831853f / steps, in = ring - 3 * u - extra, out = ring + extra;
                Hud_Triangle(x0 + cosf(a) * in, y0 + sinf(a) * in, x0 + cosf(a) * out, y0 + sinf(a) * out, x0 + cosf(b) * out, y0 + sinf(b) * out, color);
                Hud_Triangle(x0 + cosf(a) * in, y0 + sinf(a) * in, x0 + cosf(b) * out, y0 + sinf(b) * out, x0 + cosf(b) * in, y0 + sinf(b) * in, color);
            }
            const float half = 8 * u + 1.6f * extra, tip = 27 * u + 3 * extra;
            Hud_Triangle(x1 + nx * tip * 0.5f, y1 + ny * tip * 0.5f, x1 - nx * tip * 0.5f - ny * half, y1 - ny * tip * 0.5f + nx * half,
                         x1 - nx * tip * 0.5f + ny * half, y1 - ny * tip * 0.5f - nx * half, color);
        }
    }

    Draw_Info(Hud_Place.Info);

    // Without a radar its place would be an empty field.
    Area const& radar = Hud_Place.Radar;
    if (radar.H > 0 && !Map.IsSidebarActive) {
        Hud_Plate(radar, 6 * u, Inside(radar, MouseX, MouseY));
        Hud_Text(radar.X + radar.W / 2, radar.Y + radar.H / 2, 22 * u, HUD_INK, Text_String(TXT_TAB_SIDEBAR), 0);
    } else if (radar.H > 0 && Hud_Place.Chart.W > 0) {
        Box(radar, 0, 0xFF1C1814, 0xFF100E0C); // Covers the classic one.
    }

    // The orders, next to the sidebar.
    const float step = 60 * u, side = 54 * u, low = view.Y + view.H - 16 * u;
    float right = view.X + view.W - 16 * u;
    for (int number = Touch_Bar_Order_Count() - 1; number >= 0; number--) {
        const char* key;
        bool is_on;
        if (!Touch_Bar_Order(number, key, is_on)) {
            continue;
        }
        const Order order = {{right - side, low - side, side, side}, number};
        Hud_Plate(order.Place, 7 * u, is_on || Inside(order.Place, MouseX, MouseY));
        Touch_Bar_Order_Icon(number, order.Place.X + side / 2, order.Place.Y + side * 0.4f, side * 0.24f);
        Hud_Text(order.Place.X + side / 2, order.Place.Y + side * 0.83f, 15 * u, HUD_DIM, key, 0);
        Orders.push_back(order);
        if (Inside(order.Place, MouseX, MouseY)) {
            Hint_Above(order.Place, view, Touch_Bar_Order_Name(number));
        }
        right -= step;
    }

    // What is selected, one picture for each kind.
    std::vector<Kind> kinds;
    Collect(kinds);
    if (kinds.empty()) {
        return;
    }
    const float w = 92 * u, h = 69 * u;
    float x = view.X + 16 * u;
    for (size_t i = 0; i < kinds.size() && x + w < right - 10 * u; i++) {
        Render3D::Card card;
        card.Target = card.Clip = Area{x, low - h, w, h};
        card.Portrait = portrait(kinds[i].Type);
        card.Label = label(kinds[i].Type);
        card.State = 0;
        card.Done = 1;
        card.IsDark = false;
        card.IsEvil = ((1L << PlayerPtr->ActLike) & HOUSEF_SOVIET) != 0;
        if (card.Portrait < 0 || card.Label < 0) {
            continue;
        }
        Out->Cards.push_back(card);
        const Spot spot = {card.Target, card.Clip, kinds[i].Type, 0};
        Chosen.push_back(spot);
        if (kinds[i].Count > 1) {
            const std::string text = Number(kinds[i].Count);
            const float tw = std::max(22 * u, Hud_Text_Width(text.c_str(), 20 * u) + 10 * u);
            const Area plate = {x + w - tw - 2 * u, low - h + 2 * u, tw, 22 * u};
            Hud_Plate(plate, 4 * u);
            Hud_Text(plate.X + tw / 2, plate.Y + plate.H / 2, 20 * u, HUD_INK, text.c_str(), 0);
        }
        x += w + 6 * u;
    }
}

bool Hud_Mouse(int button, bool release, float x, float y)
{
    MouseX = x;
    MouseY = y;
    if (Sheet_Is_Open()) {
        Sheet_Mouse(button, release, x, y);
        return true;
    }
    int band[4];
    if (button < 0 && OnChart) {
        Mini_Map_Look(x, y);
        return true;
    }
    if (button < 0 || Touch_Is_Used || Map.Get_Band(band)) {
        return false;
    }
    if (release) {
        const bool mine = Pressed == button;
        OnChart = OnChart && button != 0;
        Pressed = mine ? -1 : Pressed;
        Training_Press(TOUCH_UP, -1, x, y);
        return mine;
    }
    if (Training_Press(TOUCH_DOWN, -1, x, y)) {
        Pressed = button;
        return true;
    }
    if (Inside(Hud_Place.Fill, x, y)) {
        Pressed = button;
        if (button == 0) {
            Video_Fill_Screen();
        }
        return true;
    }
    if (Mini_Map_Hit(x, y, 0)) {
        Pressed = button;
        OnChart = button == 0;
        if (button == 0) {
            Mini_Map_Look(x, y);
        } else if (button == 1) {
            Mini_Map_Order(x, y);
        }
        return true;
    }
    for (size_t i = 0; i < Orders.size(); i++) {
        if (Inside(Orders[i].Place, x, y)) {
            Pressed = button;
            if (button == 0) {
                Touch_Bar_Give_Order(Orders[i].Number);
            }
            return true;
        }
    }
    for (size_t i = 0; i < Chosen.size(); i++) {
        if (Inside(Chosen[i].Place, x, y)) {
            Pressed = button;
            Choose(Chosen[i].Type, button == 0);
            return true;
        }
    }
    return false;
}
