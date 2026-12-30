// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "translate.h"
#include "scene3d.h"
#include "sheet.h"
#include "training.h"
#include "touchbar.h"
#include "hud.h"
#include "minimap.h"
#include "common/video3d.h"
#include <math.h>
#include <algorithm>

extern float Touch_X, Touch_Y;
extern bool Touch_Is_Used; // video_sdl2.cpp
bool Touch_Is_Holding(float& x, float& y); // wwkeyboard_sdl2.cpp

TouchPlace Touch_Place = {6, 0, 0, 60, 0, 0};

namespace
{
enum ButtonType
{
    GROUP_1,
    GROUP_2,
    GROUP_3,
    GROUP_4,
    MENU,
    FRAME,
    FOLD,
    CONFIRM, // Builds where the footprint lies.
    ADD,     // Makes the selection the next free group.
    MORE,    // The orders that are needed less often.
    HOME,
    ALL,
    STOP,
    GUARD,
    SCATTER,
    FORCE_ATTACK,
    FORCE_MOVE,
    CANCEL,
    BUTTON_COUNT,
    REPAIR = BUTTON_COUNT, // The symbols of the sidebar.
    SELL,
    OVERVIEW,
    FIRST_ORDER = STOP // From here on only useful with a selection.
};

const float FILL = 0.9f;       // Diameter of a button, the rest of a step is space.
const float DRAG = 2.5f;       // Millimetres until a finger on the building icons scrolls them.
const float HOLD_TIME = 0.42f; // Holding a group button this long stores the selection in it.
const uint32_t INK = 0xFFE4F0F4, PALE = 0x60E4F0F4, BACK = 0xA0181C14, RIM = 0xC05A9DB4, PRESSED = 0xD03C6474, ACTIVE = 0xE02838C8, READY = 0xE0408830;

bool IsShown = false;
bool HasOrders = false; // Something of the player is selected.
bool IsPlacing = false; // A building or a target is being placed.
int Held = -1;                                    // Button below the finger.
long long HeldId = 0;
float HeldTime = 0;
bool HeldDone = false;
bool IsFolded = false;  // Radar and building buttons make room for the battlefield.
bool IsFraming = false; // The next drag draws a selection frame.
bool IsOpen = false;    // The orders behind MORE are shown.
float HintTime = 0;     // Seconds that the hint for the empty first group still stands.
bool Sticky[2] = {false, false}; // Force attack, force move.

// A finger on the building icons: a tap builds, holding cancels, moving scrolls.
struct
{
    int Column; // -1 without a finger.
    long long Id;
    float X, Y, LastY, Time;
    bool IsMoving, IsDone;
} Strip = {-1, 0, 0, 0, 0, 0, false, false};

void Triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t color)
{
    Hud_Triangle(x0, y0, x1, y1, x2, y2, color);
}

// Part of a ring; an inner radius of 0 gives a disc.
void Ring(float x, float y, float inner, float outer, uint32_t color, float part = 1.0f)
{
    const int STEPS = 40;
    int steps = std::max(1, (int)(STEPS * part));
    for (int i = 0; i < steps; i++) {
        float a = (i * part / steps - 0.25f) * 6.2831853f, b = ((i + 1) * part / steps - 0.25f) * 6.2831853f;
        float ax = cosf(a), ay = sinf(a), bx = cosf(b), by = sinf(b);
        Triangle(x + ax * inner, y + ay * inner, x + ax * outer, y + ay * outer, x + bx * outer, y + by * outer, color);
        if (inner > 0) {
            Triangle(x + ax * inner, y + ay * inner, x + bx * outer, y + by * outer, x + bx * inner, y + by * inner, color);
        }
    }
}

// Icons are drawn in a square from -1 to 1 around the middle of the button.
struct Pen
{
    float X, Y, Scale;
    uint32_t Color;

    void Fill(float x0, float y0, float x1, float y1, float x2, float y2) const
    {
        Triangle(X + x0 * Scale, Y + y0 * Scale, X + x1 * Scale, Y + y1 * Scale, X + x2 * Scale, Y + y2 * Scale, Color);
    }
    void Line(float x0, float y0, float x1, float y1, float width = 0.24f) const
    {
        float dx = x1 - x0, dy = y1 - y0, length = hypotf(dx, dy);
        float nx = -dy / length * width / 2, ny = dx / length * width / 2;
        float ex = dx / length * width / 2, ey = dy / length * width / 2;
        x0 -= ex, y0 -= ey, x1 += ex, y1 += ey;
        Fill(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny);
        Fill(x0 + nx, y0 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny);
    }
    // Part of a circle, angles in degrees clockwise from the right.
    void Arc(float x, float y, float radius, float from, float to) const
    {
        const int STEPS = 14;
        for (int i = 0; i < STEPS; i++) {
            float a = (from + (to - from) * i / STEPS) * 0.0174533f, b = (from + (to - from) * (i + 1) / STEPS) * 0.0174533f;
            Line(x + cosf(a) * radius, y + sinf(a) * radius, x + cosf(b) * radius, y + sinf(b) * radius);
        }
    }
    void Arrow(float x, float y, float dx, float dy, float length) const
    {
        float tx = x + dx * length, ty = y + dy * length;
        Line(x, y, tx - dx * 0.4f, ty - dy * 0.4f, 0.2f);
        Fill(tx, ty, tx - dx * 0.45f - dy * 0.3f, ty - dy * 0.45f + dx * 0.3f, tx - dx * 0.45f + dy * 0.3f, ty - dy * 0.45f - dx * 0.3f);
    }
};

void Icon(int button, Pen const& p)
{
    switch (button) {
    case GROUP_1:
        p.Line(0.1f, -0.8f, 0.1f, 0.8f);
        p.Line(0.1f, -0.8f, -0.35f, -0.4f);
        break;
    case GROUP_2:
        p.Arc(0, -0.36f, 0.45f, -170, 35);
        p.Line(0.37f, -0.10f, -0.45f, 0.8f);
        p.Line(-0.45f, 0.8f, 0.45f, 0.8f);
        break;
    case GROUP_3:
        p.Arc(0, -0.42f, 0.38f, -160, 90);
        p.Arc(0, 0.38f, 0.42f, -90, 160);
        break;
    case GROUP_4:
        p.Line(0.25f, -0.8f, 0.25f, 0.8f);
        p.Line(0.25f, -0.8f, -0.5f, 0.3f);
        p.Line(-0.5f, 0.3f, 0.6f, 0.3f);
        break;
    case HOME:
        p.Fill(0, -0.95f, 1.0f, -0.05f, -1.0f, -0.05f);
        p.Line(-0.52f, 0.05f, -0.52f, 0.7f, 0.36f);
        p.Line(0.52f, 0.05f, 0.52f, 0.7f, 0.36f);
        p.Line(-0.5f, 0.1f, 0.5f, 0.1f, 0.4f);
        break;
    case ALL:
        for (int i = 0; i < 4; i++) {
            float x = i & 1 ? 0.8f : -0.8f, y = i & 2 ? 0.8f : -0.8f;
            p.Line(x, y, x * 0.4f, y, 0.2f);
            p.Line(x, y, x, y * 0.4f, 0.2f);
        }
        p.Line(-0.2f, 0, 0.2f, 0, 0.5f);
        break;
    case FRAME:
        for (int i = 0; i < 4; i++) { // A dashed frame with a finger's trace.
            float a = i & 1 ? 0.85f : -0.85f;
            if (i & 2) {
                p.Line(a, -0.85f, a, -0.3f, 0.2f);
                p.Line(a, 0.3f, a, 0.85f, 0.2f);
            } else {
                p.Line(-0.85f, a, -0.3f, a, 0.2f);
                p.Line(0.3f, a, 0.85f, a, 0.2f);
            }
        }
        p.Arrow(-0.4f, -0.4f, 0.707f, 0.707f, 1.15f);
        break;
    case FOLD: // A panel at the right and the way it goes.
        p.Line(0.8f, -0.8f, 0.8f, 0.8f, 0.3f);
        if (IsFolded || !Map.IsSidebarActive) {
            p.Arrow(0.4f, 0, -1, 0, 1.3f);
        } else {
            p.Arrow(-0.9f, 0, 1, 0, 1.3f);
        }
        break;
    case STOP:
        p.Fill(-0.65f, -0.65f, 0.65f, -0.65f, 0.65f, 0.65f);
        p.Fill(-0.65f, -0.65f, 0.65f, 0.65f, -0.65f, 0.65f);
        break;
    case GUARD:
        p.Fill(-0.75f, -0.75f, 0.75f, -0.75f, 0.75f, 0.1f);
        p.Fill(-0.75f, -0.75f, 0.75f, 0.1f, -0.75f, 0.1f);
        p.Fill(-0.75f, 0.1f, 0.75f, 0.1f, 0, 0.95f);
        break;
    case SCATTER:
        p.Arrow(0.2f, 0.2f, 0.707f, 0.707f, 0.95f);
        p.Arrow(-0.2f, 0.2f, -0.707f, 0.707f, 0.95f);
        p.Arrow(0.2f, -0.2f, 0.707f, -0.707f, 0.95f);
        p.Arrow(-0.2f, -0.2f, -0.707f, -0.707f, 0.95f);
        break;
    case FORCE_ATTACK:
        Ring(p.X, p.Y, p.Scale * 0.5f, p.Scale * 0.7f, p.Color);
        p.Line(0, -0.95f, 0, -0.35f, 0.18f);
        p.Line(0, 0.95f, 0, 0.35f, 0.18f);
        p.Line(-0.95f, 0, -0.35f, 0, 0.18f);
        p.Line(0.95f, 0, 0.35f, 0, 0.18f);
        break;
    case MENU:
        p.Line(-0.7f, -0.55f, 0.7f, -0.55f);
        p.Line(-0.7f, 0, 0.7f, 0);
        p.Line(-0.7f, 0.55f, 0.7f, 0.55f);
        break;
    case ADD:
        p.Line(-0.75f, 0, 0.75f, 0);
        p.Line(0, -0.75f, 0, 0.75f);
        break;
    case MORE:
        for (int i = -1; i <= 1; i++) {
            Ring(p.X + i * 0.7f * p.Scale, p.Y, 0, 0.2f * p.Scale, p.Color);
        }
        break;
    case CONFIRM:
        p.Line(-0.75f, 0.05f, -0.2f, 0.6f, 0.3f);
        p.Line(-0.2f, 0.6f, 0.8f, -0.55f, 0.3f);
        break;
    case CANCEL:
        p.Line(-0.6f, -0.6f, 0.6f, 0.6f);
        p.Line(-0.6f, 0.6f, 0.6f, -0.6f);
        break;
    case REPAIR: // A wrench.
        p.Line(-0.7f, 0.7f, 0.25f, -0.25f, 0.42f);
        p.Arc(0.42f, -0.42f, 0.38f, -10, 280);
        break;
    case SELL:
        p.Arc(0, -0.34f, 0.40f, -20, -270);
        p.Arc(0, 0.34f, 0.40f, -90, 160);
        p.Line(0, -0.98f, 0, 0.98f, 0.18f);
        break;
    case OVERVIEW: // A folded map.
        for (int i = 0; i < 3; i++) {
            const float x = -0.85f + i * 0.5667f, a = i & 1 ? 0.18f : -0.18f;
            p.Line(x, -0.6f + a, x + 0.5667f, -0.6f - a, 0.16f);
            p.Line(x, 0.6f + a, x + 0.5667f, 0.6f - a, 0.16f);
        }
        for (int i = 0; i < 4; i++) {
            const float x = -0.85f + i * 0.5667f, a = i & 1 ? 0.18f : -0.18f;
            p.Line(x, -0.6f + a, x, 0.6f + a, 0.16f);
        }
        break;
    case FORCE_MOVE:
        p.Arrow(-0.9f, 0, 1, 0, 1.1f);
        p.Arrow(-0.2f, 0, 1, 0, 1.2f);
        break;
    default:
        break;
    }
}

template <class LIST> bool Any_In_Group(LIST& list, int group, bool& all_selected)
{
    bool any = false;
    for (int index = 0; index < list.Count(); index++) {
        FootClass* object = list.Ptr(index);
        if (object != NULL && !object->IsInLimbo && object->Group == group && object->House->IsPlayerControl) {
            any = true;
            all_selected = all_selected && object->Is_Selected_By_Player();
        }
    }
    return any;
}

bool Group_Exists(int group, bool& selected)
{
    selected = true;
    bool any = Any_In_Group(Units, group, selected);
    any = Any_In_Group(Infantry, group, selected) || any;
    any = Any_In_Group(Vessels, group, selected) || any;
    any = Any_In_Group(Aircraft, group, selected) || any;
    selected = selected && any;
    return any;
}

bool Own_Selection()
{
    for (int index = 0; index < CurrentObject.Count(); index++) {
        ObjectClass* object = CurrentObject[index];
        if (object->Is_Foot() && ((FootClass*)object)->House->IsPlayerControl) {
            return true;
        }
    }
    return false;
}

// True if the whole selection already is one of the four groups. Storing it again would empty that one.
bool Selection_Is_Group()
{
    int group = -1;
    for (int index = 0; index < CurrentObject.Count(); index++) {
        ObjectClass* object = CurrentObject[index];
        if (object->Is_Foot() && ((FootClass*)object)->House->IsPlayerControl) {
            const int own = ((FootClass*)object)->Group;
            if (own < 0 || own > 3 || (group != -1 && own != group)) {
                return false;
            }
            group = own;
        }
    }
    return group != -1;
}

template <class LIST> bool Any_Left_In_Group(LIST& list, int group)
{
    for (int index = 0; index < list.Count(); index++) {
        FootClass* object = list.Ptr(index);
        if (object != NULL && !object->IsInLimbo && object->Group == group && object->House->IsPlayerControl && !object->Is_Selected_By_Player()) {
            return true;
        }
    }
    return false;
}

// The first group that nobody is left in once the selection leaves it, or -1. So groups 1 and 2 put together become 1, not 3.
int Free_Group()
{
    for (int group = 0; group < 4; group++) {
        if (!Any_Left_In_Group(Units, group) && !Any_Left_In_Group(Infantry, group) && !Any_Left_In_Group(Vessels, group)
            && !Any_Left_In_Group(Aircraft, group)) {
            return group;
        }
    }
    return -1;
}

void Press_Key(unsigned key)
{
    Keyboard->Put((unsigned short)key);
    Keyboard->Put((unsigned short)(key | KN_RLSE_BIT));
}

void Set_Sticky(int which, bool on)
{
    if (Sticky[which] == on) {
        return;
    }
    Sticky[which] = on;
    unsigned key = which == 0 ? Options.KeyForceAttack1 : Options.KeyForceMove1;
    Keyboard->Put((unsigned short)(on ? key : key | KN_RLSE_BIT));
}

KeyNumType Group_Key(int group)
{
    const KeyNumType keys[4] = {Options.KeyTeam1, Options.KeyTeam2, Options.KeyTeam3, Options.KeyTeam4};
    return keys[group];
}

void Store_Group(int group)
{
    if (Own_Selection()) {
        Press_Key(Group_Key(group) | WWKEY_CTRL_BIT);
    }
}

void Tap(int button)
{
    bool selected;
    switch (button) {
    case GROUP_1:
    case GROUP_2:
    case GROUP_3:
    case GROUP_4:
        // The second tap shows where the group is.
        if (Group_Exists(button - GROUP_1, selected)) {
            Press_Key(Group_Key(button - GROUP_1) | (selected ? WWKEY_ALT_BIT : 0));
        } else if (Own_Selection()) {
            Store_Group(button - GROUP_1);
        } else {
            HintTime = 3.0f;
        }
        break;
    case MENU:
        Press_Key(KN_ESC);
        break;
    case ADD:
        if (Free_Group() >= 0) {
            Store_Group(Free_Group());
        }
        break;
    case MORE:
        IsOpen = !IsOpen;
        if (!IsOpen) {
            Set_Sticky(0, false);
            Set_Sticky(1, false);
        }
        break;
    case CONFIRM:
        Touch_Click(0, Touch_X, Touch_Y);
        break;
    case CANCEL: // Like the right mouse button: ends placing, or the selection.
        Touch_Click(1, Touch_Place.Right / 2, Touch_Place.Bottom / 2);
        break;
    case FRAME:
        IsFraming = !IsFraming;
        break;
    case FOLD:
        if (Map.IsSidebarActive) {
            IsFolded = !IsFolded;
        } else {
            IsFolded = false;
            Map.Activate(1);
        }
        break;
    case HOME:
        Press_Key(Options.KeyBase);
        break;
    case ALL:
        Press_Key(Options.KeySelectView);
        break;
    case STOP:
        Press_Key(Options.KeyStop);
        IsOpen = false;
        break;
    case GUARD:
        Press_Key(Options.KeyGuard);
        IsOpen = false;
        break;
    case SCATTER:
        Press_Key(Options.KeyScatter);
        IsOpen = false;
        break;
    case FORCE_ATTACK:
    case FORCE_MOVE: {
        int which = button - FORCE_ATTACK;
        bool on = !Sticky[which];
        Set_Sticky(1 - which, false);
        Set_Sticky(which, on);
        break;
    }
    default:
        break;
    }
}

// The groups stand above each other at the left edge, the first one next to the thumb. That one always shows, also empty, so that
// everybody sees what the plus above it adds. Everything else lies below, the rare orders in a second row. Returns false for a
// hidden button.
bool Where(int button, float& x, float& y)
{
    const float step = Touch_Place.Step;
    x = step * 0.55f;
    y = Touch_Place.Bottom - step * 0.55f;
    if (button <= GROUP_4 || button == ADD) {
        bool selected;
        int place = button - GROUP_1;
        if (button == ADD) {
            for (place = 1; place < 4 && Group_Exists(place, selected); place++) {
            }
        }
        y -= step * (place + 1);
        return button == ADD ? place < 4 && HasOrders && !IsPlacing && !Selection_Is_Group() : button == GROUP_1 || Group_Exists(place, selected);
    }
    if (button == MENU) {
        x = Touch_Place.MenuX;
        y = Touch_Place.MenuY;
        return true;
    }
    if (button == CONFIRM) { // Takes the place of the frame.
        x = Touch_Place.Right - step * 0.55f;
        return Map.PendingObject != NULL;
    }
    if (button == FRAME || button == FOLD) { // At the right, close to the other thumb.
        x = Touch_Place.Right - step * 0.55f;
        y -= step * (button == FRAME ? 0.0f : 1.05f);
        return button == FRAME ? !IsPlacing : Map.IsSidebarActive || Options.ToggleSidebar;
    }
    if (IsPlacing) {
        x += step * (button == CANCEL ? 2 : button - HOME);
        return button == CANCEL || button == HOME || button == ALL;
    }
    if (button == CANCEL) { // Beside the frame.
        x = Touch_Place.Right - step * 1.6f;
        return HasOrders;
    }
    if (button >= FIRST_ORDER) {
        x += step * (button - FIRST_ORDER + 1);
        y -= step * 1.05f;
        return HasOrders && IsOpen;
    }
    x += step * (button == MORE ? 2 : button - HOME);
    return button != MORE || HasOrders;
}

float Radius_Of(int button)
{
    return (button == MENU ? std::min(Touch_Place.Step, Touch_Place.MenuY * 2) : Touch_Place.Step) * FILL / 2;
}

int Button_At(float x, float y)
{
    float bx, by;
    for (int button = 0; IsShown && button < BUTTON_COUNT; button++) {
        if (Where(button, bx, by) && fabsf(x - bx) <= Touch_Place.Step * 0.5f && fabsf(y - by) <= Touch_Place.Step * 0.5f) {
            return button;
        }
    }
    return -1;
}

// Something that was built waits for its place.
bool Is_Something_Ready()
{
    for (int c = 0; c < 2; c++) {
        SidebarClass::StripClass const& column = Map.Column[c];
        for (int i = 0; i < column.BuildableCount; i++) {
            if (column.Buildables[i].Factory != -1 && Factories.Raw_Ptr(column.Buildables[i].Factory)->Has_Completed()) {
                return true;
            }
        }
    }
    return false;
}

// Column of building icons below this window pixel, or -1.
int Strip_At(float px, float py)
{
    if (!IsShown || px < Touch_Place.Right || !Map.IsSidebarActive) {
        return -1;
    }
    float x, y;
    Video3D_To_Game(px, py, x, y);
    for (int i = 0; i < 2; i++) {
        SidebarClass::StripClass const& column = Map.Column[i];
        if (x >= column.X && x < column.X + SidebarClass::StripClass::OBJECT_WIDTH * RESFACTOR && y >= column.Y
            && y < column.Y + SidebarClass::StripClass::MAX_VISIBLE * SidebarClass::StripClass::OBJECT_HEIGHT * RESFACTOR) {
            return i;
        }
    }
    return -1;
}

// Height of a building icon in window pixels.
float Icon_Height()
{
    float x0, y0, x1, y1;
    SidebarClass::StripClass const& column = Map.Column[0];
    Video3D_To_Window((float)column.X, (float)column.Y, x0, y0);
    Video3D_To_Window((float)column.X, (float)(column.Y + SidebarClass::StripClass::OBJECT_HEIGHT * RESFACTOR), x1, y1);
    return std::max(8.0f, y1 - y0);
}

bool Strip_Finger(TouchPhase phase, long long id, float x, float y)
{
    if (phase == TOUCH_DOWN) {
        int column = Strip.Column < 0 ? Strip_At(x, y) : -1;
        if (column < 0) {
            return false;
        }
        Strip.Column = column;
        Strip.Id = id;
        Strip.X = x;
        Strip.Y = Strip.LastY = y;
        Strip.Time = 0;
        Strip.IsMoving = Strip.IsDone = false;
        return true;
    }
    if (Strip.Column < 0 || id != Strip.Id) {
        return false;
    }
    if (fabsf(y - Strip.Y) > DRAG * Touch_Place.Unit) {
        Strip.IsMoving = true;
    }
    if (Strip.IsMoving && !Strip.IsDone) {
        const float height = Icon_Height();
        while (fabsf(y - Strip.LastY) >= height * 0.7f) {
            bool up = y > Strip.LastY; // The icons follow the finger.
            Map.SidebarClass::Scroll(up, Strip.Column);
            Strip.LastY += up ? height : -height;
        }
    }
    if (phase == TOUCH_UP) {
        if (!Strip.IsMoving && !Strip.IsDone) {
            Touch_Click(0, Strip.X, Strip.Y);
        }
        Strip.Column = -1;
    }
    return true;
}
} // namespace

void Touch_Bar_Hide(void)
{
    IsShown = false;
    Held = -1;
    IsFraming = false;
    Strip.Column = -1;
    Touch_Bar_Order_Given();
}

void Touch_Bar_Draw(float seconds)
{
    if (!Touch_Is_Used && PlayerPtr != NULL && Own_Selection()) {
        IsShown = false; // The orders are in the hands of hud.cpp.
        return;
    }
    if (!Touch_Is_Used || PlayerPtr == NULL || PlayerPtr->IsDefeated) {
        Touch_Bar_Hide();
        return;
    }
    IsShown = true;
    HasOrders = Own_Selection();
    // The footprint appears before a finger points anywhere. Without a free place in the picture the view moves to the next one.
    static int looks = 0;
    if (Map.PendingObject == NULL) {
        looks = 4;
    } else if (looks > 0 && Scene3D_Suggest_Place(Touch_X, Touch_Y, looks == 4)) {
        looks = 0;
    } else if (looks > 0) {
        looks--;
    }
    IsPlacing = Map.PendingObject != NULL || Map.IsTargettingMode != SPC_NONE;
    if (!HasOrders || IsPlacing) {
        Touch_Bar_Order_Given();
        IsOpen = false;
    }
    seconds = std::min(seconds, 0.07f); // Slow pictures must not turn a tap into holding.

    if (Strip.Column >= 0 && !Strip.IsMoving && !Strip.IsDone) {
        Strip.Time += seconds;
        if (Strip.Time >= HOLD_TIME) {
            Strip.IsDone = true;
            Touch_Click(1, Strip.X, Strip.Y);
        }
    }
    float x, y;
    if (Touch_Is_Holding(x, y)) { // Wider than a finger: dragging draws a frame now.
        Ring(x, y, 7.5f * Touch_Place.Unit, 8.3f * Touch_Place.Unit, INK);
    }
    if (Held >= 0 && !Where(Held, x, y)) {
        Held = -1;
    }
    if (Held >= GROUP_1 && Held <= GROUP_4 && !HeldDone) {
        HeldTime += seconds;
        if (HeldTime >= HOLD_TIME) {
            HeldDone = true;
            Store_Group(Held - GROUP_1);
        }
    }
    for (int i = 0; i < BUTTON_COUNT; i++) {
        if (!Where(i, x, y)) {
            continue;
        }
        const float radius = Radius_Of(i);
        bool selected = false, empty = false, on = i == FRAME ? IsFraming : i == MORE ? IsOpen : (i == FORCE_ATTACK || i == FORCE_MOVE) && Sticky[i - FORCE_ATTACK];
        if (i <= GROUP_4) {
            empty = !Group_Exists(i - GROUP_1, selected);
            selected = selected && !empty;
        }
        Ring(x, y, 0, radius, i == CONFIRM ? READY : on ? (i == MORE ? PRESSED : ACTIVE) : i == Held ? PRESSED : BACK);
        Ring(x, y, radius * 0.93f, radius, selected ? INK : RIM);
        if (i == Held && i <= GROUP_4) {
            Ring(x, y, radius * 0.84f, radius, INK, std::min(1.0f, HeldTime / HOLD_TIME));
        }
        Pen pen = {x, y, radius * 0.5f, empty ? PALE : INK};
        Icon(i, pen);
        if (i == GROUP_1 && HintTime > 0) {
            HintTime = empty && !HasOrders ? HintTime - seconds : 0;
            const float size = 3.4f * Touch_Place.Unit;
            const char* hint = Translated("Select units, then tap 1");
            const float w = Hud_Text_Width(hint, size) + size;
            const Render3D::Rect plate = {x + radius + size * 0.4f, y - Touch_Place.Step - size * 0.85f, w, size * 1.7f}; // Above the help of the start.
            Hud_Plate(plate, size * 0.25f);
            Hud_Text(plate.X + w / 2, plate.Y + plate.H / 2, size, INK, hint, 0);
        }
        if (i == Held && i >= ADD) { // Says what it is before the finger lets go.
            const float size = 3.4f * Touch_Place.Unit;
            const char* name = i == ADD ? Translated("New group") : i == MORE ? Translated("More orders") : Touch_Bar_Order_Name(i - HOME);
            const float w = Hud_Text_Width(name, size) + size;
            const Render3D::Rect plate = {std::max(size * 0.3f, std::min(x - w / 2, Touch_Place.Right - w)), y - radius - size * 2.1f, w, size * 1.7f};
            Hud_Plate(plate, size * 0.25f);
            Hud_Text(plate.X + w / 2, plate.Y + plate.H / 2, size, INK, name, 0);
        }
        if (i == FOLD && IsFolded && Is_Something_Ready()) {
            Ring(x + radius * 0.7f, y - radius * 0.7f, 0, radius * 0.26f, HUD_GREEN);
        }
    }
}

bool Touch_Bar_Framing(bool finished)
{
    bool on = IsFraming;
    IsFraming = IsFraming && !finished;
    return on;
}

bool Touch_Bar_Finger(TouchPhase phase, long long id, float x, float y)
{
    static bool on_chart = false;
    static long long chart_id = 0;
    if (Sheet_Is_Open()) {
        on_chart = false;
        Held = -1;
        Sheet_Finger(phase, id, x, y);
        return true;
    }
    if (on_chart && id == chart_id) {
        on_chart = phase != TOUCH_UP;
        Mini_Map_Look(x, y);
        return true;
    }
    if (Training_Press(phase, id, x, y)) {
        return true;
    }
    if (phase == TOUCH_DOWN) {
        int button = Button_At(x, y);
        if (button < 0 && IsShown && !on_chart && Mini_Map_Hit(x, y, Touch_Place.Unit)) {
            on_chart = true;
            chart_id = id;
            Mini_Map_Look(x, y);
            return true;
        }
        if (button < 0) {
            return Strip_Finger(phase, id, x, y);
        }
        if (Held < 0) {
            Held = button;
            HeldId = id;
            HeldTime = 0;
            HeldDone = false;
        }
        return true;
    }
    if (Held < 0 || id != HeldId) {
        return Strip_Finger(phase, id, x, y);
    }
    if (phase == TOUCH_UP) {
        int button = Held;
        Held = -1;
        if (!HeldDone && Button_At(x, y) == button) {
            Tap(button);
        }
    }
    return true;
}

static const char* const ButtonNames[BUTTON_COUNT] = {"group1", "group2", "group3", "group4", "menu", "frame", "fold", "confirm", "add", "more", "home", "all",
                                                       "stop", "guard", "scatter", "attack", "move", "cancel"};

bool Touch_Bar_Place(const char* name, float& x, float& y, float& radius)
{
    for (int i = 0; IsShown && i < BUTTON_COUNT; i++) {
        if (strcmp(ButtonNames[i], name) == 0 && Where(i, x, y)) {
            radius = Radius_Of(i);
            return true;
        }
    }
    return false;
}

std::string Touch_Bar_Describe(void)
{
    std::string out = "{";
    for (int i = 0; IsShown && i < BUTTON_COUNT; i++) {
        float x, y;
        if (Where(i, x, y)) {
            char line[64];
            snprintf(line, sizeof(line), "%s\"%s\":[%d,%d,%d]", out.size() > 1 ? "," : "", ButtonNames[i], (int)x, (int)y, (int)Radius_Of(i));
            out += line;
        }
    }
    return out + "}";
}

void Touch_Bar_Order_Given(void)
{
    IsOpen = IsOpen && !Sticky[0] && !Sticky[1]; // Force attack and force move count for one order.
    Set_Sticky(0, false);
    Set_Sticky(1, false);
}

bool Touch_Bar_Is_Folded(void)
{
    return IsFolded;
}

int Touch_Bar_Order_Count(void)
{
    return BUTTON_COUNT - HOME;
}

const char* Touch_Bar_Key_Text(KeyNumType key)
{
    static char text[2];
    if (key == KN_LCTRL || key == KN_RCTRL) {
        return Translated("Ctrl");
    }
    if (key == KN_LALT || key == KN_RALT) {
        return "Alt";
    }
    text[0] = key >= KN_A && key <= KN_Z ? (char)('A' + (key - KN_A)) : '\0';
    return text;
}

bool Touch_Bar_Order(int number, const char*& key, bool& is_on)
{
    const KeyNumType keys[] = {Options.KeyBase, Options.KeySelectView, Options.KeyStop, Options.KeyGuard, Options.KeyScatter,
                               Options.KeyForceAttack1, Options.KeyForceMove1, KN_NONE};
    const int button = HOME + number;
    key = button == CANCEL ? "" : Touch_Bar_Key_Text(keys[number]);
    is_on = (button == FORCE_ATTACK || button == FORCE_MOVE) && Sticky[button - FORCE_ATTACK];
    return button < FIRST_ORDER || Own_Selection();
}

void Touch_Bar_Order_Icon(int number, float x, float y, float size)
{
    Pen pen = {x, y, size, INK};
    Icon(HOME + number, pen);
}

void Touch_Bar_Side_Icon(int number, float x, float y, float size, uint32_t color)
{
    Pen pen = {x, y, size, color};
    Icon(REPAIR + number, pen);
}

const char* Touch_Bar_Order_Name(int number)
{
    static const char* const names[] = {"To the base", "Select all in view", "Stop", "Guard this area", "Scatter", "Force attack", "Force move", "Clear selection"};
    return number >= 0 && number < BUTTON_COUNT - HOME ? Translated(names[number]) : "";
}

void Touch_Bar_Give_Order(int number)
{
    Tap(HOME + number);
}
