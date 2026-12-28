// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "training.h"
#include "campaign.h"
#include "hud.h"
#include "msgbox.h"
#include "quickstart.h"
#include "scene3d.h"
#include "sheet.h"
#include "touchbar.h"
#include "translate.h"
#include <SDL.h>
#include <math.h>
#include <algorithm>
#include <string>
#include <vector>

typedef Render3D::Rect Area; // The game has a class Rect of its own.

extern bool Touch_Is_Used; // video_sdl2.cpp

namespace
{
enum StepType
{
    LOOK,
    ZOOM,
    SELECT,
    MOVE,
    FRAME,
    ATTACK,
    UNFOLD,
    POWER,
    REFINERY,
    BARRACKS,
    SOLDIERS,
    ASSAULT,
    STEP_COUNT,
};

// Flags of the mission, so that saved games know them: one for every finished step, and these.
const int TANKS_SENT = STEP_COUNT;

// Waypoints, see assetgen/training.py.
const int CAMP = 0, MEADOW = 1, GUARDS = 2, OUTPOST = 3;
const int GUARD_CELLS = 8; // As far from their waypoint soldiers of the enemy count as the two guards.

const int NEW_SOLDIERS = 3;
const Uint32 PRAISE = 900; // Milliseconds that a finished step stays with its mark.

int Entered = -1;    // The step that the values below belong to.
int LastFrame = 0;   // A smaller one means a new or a loaded game.
int Column, Row;     // Where the view was.
int Moved;           // Cells it has moved since.
int Width;           // Its width in leptons.
int Soldiers;        // At the start of the step.
Uint32 DoneSince = 0; // The step is finished, 0 if not.
bool IsPassed = false; // "Next" was pressed.
bool IsAsked = false;  // "Skip" was pressed.
bool WasSkipped = false;
std::string Spoken;             // The hint of the moment,
Uint32 SpokenSince = 0;         // how long it is there,
std::vector<std::string> Heard; // and all that were read aloud in this step.

Area NextPlace, SkipPlace, PanelPlace; // In the last picture, no width if hidden.
Area const* Held = NULL;
long long HeldId = 0;
float MarkX = -1, MarkY = -1; // Where the mark points, for tests.
float WayX = 0, WayY = 0;     // Or the way to it, if it is out of view.

int Current_Step(void)
{
    int step = 0;
    while (step < STEP_COUNT && Scen.GlobalFlags[step]) {
        step++;
    }
    return step;
}

// Nothing else depends on these two, so they need no action of the player.
bool Can_Pass(int step)
{
    return step == LOOK || step == ZOOM || step == FRAME;
}

bool Is_Regime(void)
{
    return PlayerPtr->ActLike == HOUSE_USSR;
}

StructType Building_Of(int step)
{
    return step == POWER ? STRUCT_POWER : step == REFINERY ? STRUCT_REFINERY : Is_Regime() ? STRUCT_BARRACKS : STRUCT_TENT;
}

template <class T> bool Is_Own(T const* object)
{
    return !object->IsInLimbo && object->Strength > 0 && object->Owner() == PlayerPtr->Class->House;
}

int Count_Soldiers(bool selected)
{
    int count = 0;
    for (int index = 0; index < Infantry.Count(); index++) {
        InfantryClass* const man = Infantry.Ptr(index);
        count += Is_Own(man) && (!selected || man->Is_Selected_By_Player());
    }
    return count;
}

bool Has_Building(StructType type)
{
    for (int index = 0; index < Buildings.Count(); index++) {
        if (Is_Own(Buildings.Ptr(index)) && *Buildings.Ptr(index) == type) {
            return true;
        }
    }
    return false;
}

UnitClass* Base_Truck(void)
{
    for (int index = 0; index < Units.Count(); index++) {
        if (Is_Own(Units.Ptr(index)) && *Units.Ptr(index) == UNIT_MCV) {
            return Units.Ptr(index);
        }
    }
    return NULL;
}

COORDINATE Place(int waypoint)
{
    return Cell_Coord(Scen.Waypoint[waypoint]);
}

// Any soldier of the player, or an enemy, this close to a waypoint?
InfantryClass* Soldier_Near(int waypoint, int cells, bool own)
{
    for (int index = 0; index < Infantry.Count(); index++) {
        InfantryClass* const man = Infantry.Ptr(index);
        if (!man->IsInLimbo && man->Strength > 0 && (own ? Is_Own(man) : !PlayerPtr->Is_Ally(man->Owner()))
            && Distance(man->Coord, Place(waypoint)) <= cells * CELL_LEPTON_W) {
            return man;
        }
    }
    return NULL;
}

int Guards_Left(void)
{
    int count = 0;
    for (int index = 0; index < Infantry.Count(); index++) {
        InfantryClass* const man = Infantry.Ptr(index);
        count += !man->IsInLimbo && man->Strength > 0 && !PlayerPtr->Is_Ally(man->Owner()) && Distance(man->Coord, Place(GUARDS)) <= GUARD_CELLS * CELL_LEPTON_W;
    }
    return count;
}

BuildingClass* Enemy_Building(void)
{
    for (int index = 0; index < Buildings.Count(); index++) {
        BuildingClass* const building = Buildings.Ptr(index);
        if (!building->IsInLimbo && building->Strength > 0 && !PlayerPtr->Is_Ally(building->Owner())) {
            return building;
        }
    }
    return NULL;
}

// What a building button does at the moment.
enum StateType
{
    MISSING, // Not in the list yet.
    IDLE,
    WORKING,
    WAITING, // On hold.
    READY,
    PLACING,
};

StateType State_Of(RTTIType kind, int id)
{
    if (Map.PendingObject != NULL) {
        return PLACING;
    }
    for (int c = 0; c < SidebarClass::COLUMNS; c++) {
        SidebarClass::StripClass const& strip = Map.Column[c];
        for (int i = 0; i < strip.BuildableCount; i++) {
            if (strip.Buildables[i].BuildableType != kind || strip.Buildables[i].BuildableID != id) {
                continue;
            }
            if (strip.Buildables[i].Factory == -1) {
                return IDLE;
            }
            FactoryClass* const factory = Factories.Raw_Ptr(strip.Buildables[i].Factory);
            return factory->Has_Completed() ? READY : factory->Is_Building() ? WORKING : WAITING;
        }
    }
    return MISSING;
}

StateType State_Of_Step(int step)
{
    return step == SOLDIERS ? State_Of(RTTI_INFANTRYTYPE, INFANTRY_E1) : State_Of(RTTI_BUILDINGTYPE, Building_Of(step));
}

bool Is_Done(int step)
{
    switch (step) {
    case LOOK:
        return Moved >= std::max(2, std::min(7, (int)Map.TacLeptonWidth / CELL_LEPTON_W / 5)); // Closer up a finger gets less far.
    case ZOOM:
        return abs(Map.TacLeptonWidth - Width) > Width / 10;
    case SELECT:
        return Count_Soldiers(true) > 0;
    case MOVE:
        return Soldier_Near(MEADOW, 3, true) != NULL;
    case FRAME:
        return Count_Soldiers(true) >= std::min(4, std::max(2, Count_Soldiers(false)));
    case ATTACK:
        return Guards_Left() == 0;
    case UNFOLD:
        return Has_Building(STRUCT_CONST);
    case POWER:
    case REFINERY:
    case BARRACKS:
        return Has_Building(Building_Of(step));
    case SOLDIERS:
        return Count_Soldiers(false) >= Soldiers + NEW_SOLDIERS;
    case ASSAULT:
        return Enemy_Building() == NULL;
    default:
        return false;
    }
}

// What the player reads and hears. Name is the recording, NAME_T and NAME_M if touch and mouse have words of their own.
struct Hint
{
    const char* Name;
    const char* Touch;
    const char* Mouse;
};

Hint Hint_Of(int step)
{
    const bool touch = Touch_Is_Used;
    switch (step) {
    case LOOK:
        return Hint{"LOOK", "Look around: drag the map with one finger.",
                    "Look around: hold the right mouse button and move the mouse. The arrow keys work as well."};
    case ZOOM:
        return Hint{"ZOOM", "Move two fingers apart or together to see the battlefield closer or from farther away.",
                    "Turn the mouse wheel to see the battlefield closer or from farther away."};
    case SELECT:
        return Hint{"SELECT", "Your soldiers wait at the arrow. Tap one of them to select him.",
                    "Your soldiers wait at the arrow. Click one of them to select him."};
    case MOVE:
        if (Count_Soldiers(true) == 0) {
            return Hint{"NOBODY", "Nobody is selected. Tap a soldier first.",
                        "Nobody is selected. Click a soldier first."};
        }
        return Hint{"MOVE", "Send him to the arrow: tap the ground there.",
                    "Send him to the arrow: click the ground there."};
    case FRAME:
        return Hint{"FRAME", "Now several at once: tap the frame button at the lower right, then drag a frame around your soldiers.",
                    "Now several at once: hold the left mouse button and drag a frame around your soldiers."};
    case ATTACK:
        if (Count_Soldiers(true) == 0) {
            return Hint{"GUARDS", "Two guards stand at the arrow. Select your soldiers, then tap a guard.",
                        "Two guards stand at the arrow. Select your soldiers, then click a guard."};
        }
        if (Guards_Left() < 2) {
            return Hint{"ONELEFT", "One guard is left. Tap him as well.",
                        "One guard is left. Click him as well."};
        }
        return Hint{"ATTACK", "Two guards stand at the arrow. Tap one of them to attack.",
                    "Two guards stand at the arrow. Click one of them to attack."};
    case UNFOLD:
        return Hint{"UNFOLD", "Now a base. Tap the construction vehicle, then tap it once more. It becomes the construction yard.",
                    "Now a base. Click the construction vehicle, then click it once more. It becomes the construction yard."};
    case POWER:
    case REFINERY:
    case BARRACKS:
    case SOLDIERS:
        break;
    case ASSAULT:
        return Hint{"ASSAULT", "Two tanks join you. Select all of your troops and destroy the outpost at the arrow. A tap on the small map takes you there.",
                    "Two tanks join you. Select all of your troops and destroy the outpost at the arrow. A click on the small map takes you there."};
    default:
        return Hint{"", ""};
    }
    if (touch && Touch_Bar_Is_Folded()) {
        return Hint{"OPENLIST_T", "Open the building list first, with the button at the right edge."};
    }
    switch (State_Of_Step(step)) {
    case WORKING:
        return step == POWER      ? Hint{"POWERUP", "The power plant is being built. Without power a base works slowly."}
               : step == REFINERY ? Hint{"REFINEUP", "The refinery is being built. Its truck collects ore by itself, and ore is money."}
               : step == BARRACKS ? Hint{"BARRACKUP", "The barracks are being built. The money above goes down while you build."}
                                  : Hint{"SOLDIERUP", "He is being trained. The next one can start as soon as he is there."};
    case WAITING:
        return Hint{"HOLD", "The work is on hold. Tap the picture to go on.",
                    "The work is on hold. Click the picture to go on."};
    case READY:
        return Hint{"READY", "Ready! Tap the picture again to choose a place.",
                    "Ready! Click the picture again to choose a place."};
    case PLACING:
        return Hint{"PLACE", "Drag the green outline to a place beside your base and tap the check mark.",
                    "Click a place beside your base where the outline is green."};
    default:
        break;
    }
    return step == POWER      ? Hint{"POWER", "Every base needs power. Tap the power plant in the building list.",
                                     "Every base needs power. Click the power plant in the building list."}
           : step == REFINERY ? Hint{"REFINERY", "Now income: tap the ore refinery.",
                                     "Now income: click the ore refinery."}
           : step == BARRACKS ? Hint{"BARRACKS", "Soldiers come from the barracks. Tap it in the building list.",
                                     "Soldiers come from the barracks. Click it in the building list."}
                              : Hint{"SOLDIERS", "Train three riflemen: tap the rifleman, one after the other.",
                                     "Train three riflemen: click the rifleman, one after the other."};
}

const char* Text_Of(int step)
{
    const Hint hint = Hint_Of(step);
    return Touch_Is_Used || hint.Mouse == NULL ? hint.Touch : hint.Mouse;
}

// Reads the hint aloud once it has stood for a moment, and each one only once in a step: some come and go with every tap.
void Read_Aloud(int step)
{
    const Hint hint = Hint_Of(step);
    const std::string name = std::string(hint.Name) + (hint.Mouse == NULL ? "" : Touch_Is_Used ? "_T" : "_M");
    if (name != Spoken) {
        Spoken = name;
        SpokenSince = SDL_GetTicks();
    }
    if (!name.empty() && SDL_GetTicks() - SpokenSince > 300 && std::find(Heard.begin(), Heard.end(), name) == Heard.end()) {
        Heard.push_back(name);
        Speak_Hint(name.c_str());
    }
}

// Puts something new of the player next to the camp.
void Send(TechnoClass* object)
{
    const CELL middle = Scen.Waypoint[CAMP];
    for (int far = 3; far < 9; far++) {
        for (int y = -far; y <= far; y++) {
            for (int x = -far; x <= far; x++) {
                const CELL cell = XY_Cell(Cell_X(middle) + x, Cell_Y(middle) + y);
                if (std::max(abs(x), abs(y)) == far && Map.In_Radar(cell) && Map[cell].Is_Clear_To_Move(SPEED_TRACK, false, false)
                    && object->Unlimbo(Cell_Coord(cell), DIR_E)) {
                    return;
                }
            }
        }
    }
    delete object;
}

void Enter(int step)
{
    Entered = step;
    Heard.clear();
    DoneSince = 0;
    IsPassed = false;
    Column = Coord_XCell(Map.TacticalCoord);
    Row = Coord_YCell(Map.TacticalCoord);
    Moved = 0;
    Width = std::max(1, (int)Map.TacLeptonWidth);
    Soldiers = Count_Soldiers(false);
    if (step == MOVE || step == ATTACK || step == ASSAULT) { // The target has to be seen.
        Map.Sight_From(Scen.Waypoint[step == MOVE ? MEADOW : step == ATTACK ? GUARDS : OUTPOST], 6, PlayerPtr);
    }
    if (step == ASSAULT && !Scen.GlobalFlags[TANKS_SENT]) {
        Scen.GlobalFlags[TANKS_SENT] = true;
        for (int i = 0; i < 2; i++) {
            Send(new UnitClass(Is_Regime() ? UNIT_MTANK : UNIT_LTANK, PlayerPtr->Class->House));
        }
    }
    if (!Hud_Ready() && step < STEP_COUNT) { // No panel without the letters of the 3D view.
        Session.Messages.Add_Message(NULL, 0, Translated(Text_Of(step)), PCOLOR_GREEN, TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW, TICKS_PER_MINUTE);
    }
}

void Ask_To_Skip(void)
{
    Map.Help_Text(TXT_NONE);
    Set_Video_Cursor_Clip(false);
    if (WWMessageBox().Process(Translated("Skip the training?"), Translated("Skip"), Translated("Keep training")) == 0) {
        Training_Skip();
        PlayerRestarts = true;
    }
    Set_Video_Cursor_Clip(true);
    Keyboard->Clear();
    Map.Flag_To_Redraw(true);
}

// --- the picture -------------------------------------------------------------------------------------------------------

float Pulse(void)
{
    return 0.5f + 0.5f * sinf(SDL_GetTicks() * 0.006f);
}

uint32_t Faded(uint32_t color, float part)
{
    return (color & 0x00FFFFFF) | (uint32_t)(((color >> 24) & 255) * part) << 24;
}

void Frame_Around(Area const& at, float line)
{
    const uint32_t color = Faded(HUD_YELLOW, 0.45f + 0.55f * Pulse());
    const Area sides[4] = {{at.X - line, at.Y - line, at.W + 2 * line, line}, {at.X - line, at.Y + at.H, at.W + 2 * line, line},
                           {at.X - line, at.Y, line, at.H}, {at.X + at.W, at.Y, line, at.H}};
    for (int i = 0; i < 4; i++) {
        Hud_Box(sides[i], 0, color, color);
    }
    MarkX = at.X + at.W / 2;
    MarkY = at.Y + at.H / 2;
}

void Ring_Around(float x, float y, float radius, float line)
{
    const uint32_t color = Faded(HUD_YELLOW, 0.45f + 0.55f * Pulse());
    const float in = radius + line * 0.5f, out = in + line;
    const int steps = 36;
    for (int i = 0; i < steps; i++) {
        const float a = i * 6.2831853f / steps, b = (i + 1) * 6.2831853f / steps;
        Hud_Quad(x + cosf(a) * in, y + sinf(a) * in, x + cosf(a) * out, y + sinf(a) * out, x + cosf(b) * out, y + sinf(b) * out, x + cosf(b) * in, y + sinf(b) * in,
                 color, color, color, color);
    }
    MarkX = x;
    MarkY = y;
}

// An arrow that points at (x, y) and comes from the direction (dx, dy).
void Arrow(float x, float y, float dx, float dy, float size)
{
    for (int pass = 0; pass < 2; pass++) { // First the dark edge.
        const float grow = pass == 0 ? size * 0.12f : 0;
        const uint32_t color = pass == 0 ? 0xD0100C0A : HUD_YELLOW;
        const float tx = x - dx * grow * 1.6f, ty = y - dy * grow * 1.6f, bx = x + dx * (size * 0.62f + grow), by = y + dy * (size * 0.62f + grow);
        const float half = size * 0.5f + grow * 1.6f, stem = size * 0.18f + grow, ex = x + dx * (size * 1.15f + grow), ey = y + dy * (size * 1.15f + grow);
        Hud_Triangle(tx, ty, bx - dy * half, by + dx * half, bx + dy * half, by - dx * half, color);
        Hud_Quad(bx - dy * stem, by + dx * stem, bx + dy * stem, by - dx * stem, ex + dy * stem, ey - dx * stem, ex - dy * stem, ey + dx * stem, color, color, color, color);
    }
}

// Shows a place of the battlefield, or the way there.
void Mark(COORDINATE coord, bool with_ring, float size, float top)
{
    const float left = size * 2, right = Touch_Place.Right - size * 2, low = Touch_Place.Bottom - size * 4;
    float x, y;
    const bool is_ahead = Scene3D_Coord_To_Window(coord, x, y);
    if (is_ahead && x > left && x < right && y > top + size * 2.4f && y < low) {
        if (with_ring) {
            const uint32_t color = Faded(HUD_YELLOW, 0.4f + 0.4f * Pulse());
            const int steps = 32;
            for (int i = 0; i < steps; i++) {
                float px[4], py[4];
                bool is_seen = true;
                for (int k = 0; k < 4; k++) {
                    const float a = (i + (k == 1 || k == 2)) * 6.2831853f / steps, r = (k < 2 ? 1.25f : 1.45f) * CELL_LEPTON_W;
                    is_seen &= Scene3D_Coord_To_Window(XY_Coord(Coord_X(coord) + (int)(cosf(a) * r), Coord_Y(coord) + (int)(sinf(a) * r)), px[k], py[k]);
                }
                if (is_seen) {
                    Hud_Quad(px[0], py[0], px[1], py[1], px[2], py[2], px[3], py[3], color, color, color, color);
                }
            }
        }
        Arrow(x, y - size * (1.1f + 0.5f * Pulse()), 0, -1, size * 1.5f);
        MarkX = x;
        MarkY = y;
        return;
    }
    // Outside of the picture. The map is not turned, so the way there on the map is the way on the screen.
    const COORDINATE middle = Map.TacticalCoord;
    const float dx = (float)Coord_X(coord) - Coord_X(middle) - Map.TacLeptonWidth / 2, dy = (float)Coord_Y(coord) - Coord_Y(middle) - Map.TacLeptonHeight / 2;
    const float length = std::max(1.0f, hypotf(dx, dy)), nx = dx / length, ny = dy / length;
    const float cx = (left + right) / 2, cy = (top + low) / 2 + size;
    const float far = std::min((right - left) / 2 / std::max(0.01f, fabsf(nx)), (low - top - 2 * size) / 2 / std::max(0.01f, fabsf(ny))) - size * (0.5f + 0.5f * Pulse());
    Arrow(cx + nx * far, cy + ny * far, -nx, -ny, size * 1.8f);
    WayX = dx;
    WayY = dy;
}

void Show_Target(int step, float size, float top)
{
    MarkX = MarkY = -1;
    const float line = std::max(2.0f, size * 0.16f);
    InfantryClass* man;
    switch (step) {
    case SELECT:
    case MOVE:
    case FRAME:
        if (step == MOVE && Count_Soldiers(true) > 0) {
            Mark(Place(MEADOW), true, size, top);
            return;
        }
        for (int index = 0; index < Infantry.Count(); index++) {
            if (Is_Own(Infantry.Ptr(index))) {
                float x, y, radius;
                if (step == FRAME && Touch_Is_Used && Touch_Bar_Place("frame", x, y, radius)) {
                    Ring_Around(x, y, radius, line);
                } else {
                    Mark(Infantry.Ptr(index)->Coord, false, size, top);
                }
                return;
            }
        }
        return;
    case ATTACK:
        man = Soldier_Near(GUARDS, GUARD_CELLS, false);
        if (man != NULL) {
            Mark(man->Coord, false, size, top);
        }
        return;
    case UNFOLD:
        if (Base_Truck() != NULL) {
            Mark(Base_Truck()->Coord, false, size, top);
        }
        return;
    case ASSAULT:
        if (Enemy_Building() != NULL) {
            Mark(Enemy_Building()->Center_Coord(), false, size, top);
        }
        return;
    case POWER:
    case REFINERY:
    case BARRACKS:
    case SOLDIERS: {
        const StateType state = State_Of_Step(step);
        float x, y, radius;
        if (Touch_Is_Used && (Touch_Bar_Is_Folded() || state == PLACING)) {
            if (Touch_Bar_Place(state == PLACING ? "confirm" : "fold", x, y, radius)) {
                Ring_Around(x, y, radius, line);
            }
            return;
        }
        Area card;
        if ((state == IDLE || state == READY || state == WAITING)
            && Hud_Card_Place(step == SOLDIERS ? (TechnoTypeClass const*)&InfantryTypeClass::As_Reference(INFANTRY_E1)
                                               : (TechnoTypeClass const*)&BuildingTypeClass::As_Reference(Building_Of(step)),
                              card)) {
            Frame_Around(card, line);
        }
        return;
    }
    default:
        return;
    }
}

void Button(Area& place, float right, float y, float size, const char* text)
{
    const float w = Hud_Text_Width(text, size) + size * 1.2f, h = size * (Touch_Is_Used ? 2.1f : 1.5f);
    place = Area{right - w, y, w, h};
    Hud_Plate(place, size * 0.25f, Held == &place);
    Hud_Text(place.X + w / 2, y + h / 2, size, HUD_INK, text, 0);
}

bool Inside(Area const& r, float x, float y)
{
    return r.W > 0 && x >= r.X && y >= r.Y && x < r.X + r.W && y < r.Y + r.H;
}
} // namespace

bool Training_Is_On(void)
{
    return Campaign_Is_Training();
}

void Training_AI(void)
{
    if (!Training_Is_On() || PlayerPtr->IsToWin || PlayerPtr->IsToLose) {
        return;
    }
    if (Frame < LastFrame || Frame > LastFrame + 1) {
        Entered = -1;
        IsAsked = false;
    }
    LastFrame = Frame;
    if (IsAsked) {
        IsAsked = false;
        Stop_Story();
        Ask_To_Skip();
        return;
    }

    // Nobody shall wait for his base for long, or run out of money or people.
    PlayerPtr->BuildSpeedBias = fixed(1, 3);
    const int step = Current_Step();
    if (step <= SOLDIERS && PlayerPtr->Available_Money() < 300) {
        PlayerPtr->Refund_Money(1000);
    }
    if (step < UNFOLD && Count_Soldiers(false) < 2) {
        for (int i = 0; i < 4; i++) {
            Send(new InfantryClass(INFANTRY_E1, PlayerPtr->Class->House));
        }
    }

    if (step != Entered) {
        Enter(step);
    }
    const int column = Coord_XCell(Map.TacticalCoord), row = Coord_YCell(Map.TacticalCoord);
    Moved += abs(column - Column) + abs(row - Row);
    Column = column;
    Row = row;
    if (Enemy_Building() == NULL) { // However it was done.
        PlayerPtr->Flag_To_Win();
        return;
    }
    // The scripted player has neither eyes nor hands.
    const bool is_passed = IsPassed || (Quick_Start_Is_Unattended() && step <= FRAME);
    if (DoneSince == 0 && (is_passed || Is_Done(step))) {
        DoneSince = std::max((Uint32)1, SDL_GetTicks());
        Stop_Story();
        if (!is_passed) {
            Sound_Effect(VOC_BEEP_SELECT);
        }
    }
    if (DoneSince == 0 && step < STEP_COUNT && !Quick_Start_Is_Unattended()) {
        Read_Aloud(step);
    }
    if (DoneSince != 0 && (is_passed || Quick_Start_Is_Unattended() || SDL_GetTicks() - DoneSince > PRAISE)) {
        Scen.GlobalFlags[step] = true;
        if (Quick_Start_Is_Unattended()) {
            printf("TRAINING step=%d frame=%d\n", step, (int)Frame);
        }
    }
}

float Training_Draw(Area const& field, float size, float seconds)
{
    static float shown = 0; // The bar moves slowly.
    NextPlace.W = SkipPlace.W = PanelPlace.W = 0;
    if (!Training_Is_On() || !Hud_Ready()) {
        return field.Y;
    }
    const int step = Current_Step();
    if (step >= STEP_COUNT) {
        return field.Y;
    }
    const bool is_done = DoneSince != 0 && Entered == step;
    const float pad = size * 0.6f, small = size * 0.8f, w = std::min(field.W, size * 36), right = field.X + w - pad;
    const char* const skip = Translated("Skip training");
    const char* const next = Translated("Next");
    const float side = Hud_Text_Width(skip, small) + small * 1.2f + pad;
    const std::vector<std::string> lines = Hud_Wrap(Translated(Text_Of(step)), size, w - 2 * pad - side);

    const float buttons = small * (Touch_Is_Used ? 2.1f : 1.5f) * 2 + pad * 0.6f;
    const float h = std::max(pad * 2 + buttons, pad * 1.6f + size * 1.3f + size * 1.12f * std::max((size_t)3, lines.size()));
    PanelPlace = Area{field.X, field.Y, w, h};
    Hud_Plate(PanelPlace, size * 0.3f);

    // Which step, and how many are done.
    char text[64];
    snprintf(text, sizeof(text), Translated("Training, step %d of %d"), step + 1, (int)STEP_COUNT);
    const float x = field.X + pad;
    Hud_Text(x, field.Y + pad + size * 0.35f, small, HUD_BRASS, text);
    const float goal = (step + (is_done ? 1.0f : 0.0f)) / STEP_COUNT;
    shown = goal < shown ? goal : shown + (goal - shown) * std::min(1.0f, seconds * 6);
    const float from = x + Hud_Text_Width(text, small) + pad, to = right - side;
    if (to - from > size * 2) {
        const Area whole = {from, field.Y + pad + size * 0.25f, to - from, size * 0.2f}, part = {from, whole.Y, whole.W * shown, whole.H};
        Hud_Box(whole, 0, 0xFF181410, 0xFF282420);
        Hud_Box(part, 0, HUD_GREEN, HUD_GREEN);
    }
    float y = field.Y + pad + size * 1.4f;
    for (size_t i = 0; i < lines.size(); i++, y += size * 1.12f) {
        Hud_Text(x, y, size, is_done ? HUD_GREEN : HUD_INK, lines[i].c_str());
    }

    if (Can_Pass(step) && !is_done) {
        Button(NextPlace, right, field.Y + pad, small, next);
    }
    Button(SkipPlace, right, field.Y + h - pad - small * (Touch_Is_Used ? 2.1f : 1.5f), small, skip);
    if (!is_done) {
        Show_Target(step, size, field.Y + h);
    }
    return field.Y + h;
}

bool Training_Press(TouchPhase phase, long long id, float x, float y)
{
    if (phase == TOUCH_DOWN) {
        if (!Inside(PanelPlace, x, y) || !Training_Is_On()) {
            return false;
        }
        Held = Inside(NextPlace, x, y) ? &NextPlace : Inside(SkipPlace, x, y) ? &SkipPlace : &PanelPlace;
        HeldId = id;
        return true;
    }
    if (Held == NULL || id != HeldId) {
        return false;
    }
    if (phase == TOUCH_UP) {
        IsPassed |= Held == &NextPlace && Inside(NextPlace, x, y);
        IsAsked |= Held == &SkipPlace && Inside(SkipPlace, x, y);
        Held = NULL;
    }
    return true;
}

void Training_Skip(void)
{
    char name[16];
    snprintf(name, sizeof(name), "SC%c01EA.INI", Scen.ScenarioName[2]);
    Scen.Set_Scenario_Name(name);
    WasSkipped = true;
}

bool Training_Was_Skipped(void)
{
    const bool was = WasSkipped;
    WasSkipped = false;
    return was;
}

std::string Training_Describe(void)
{
    if (!Training_Is_On()) {
        return "null";
    }
    char line[256];
    snprintf(line, sizeof(line), "{\"step\":%d,\"done\":%s,\"mark\":[%d,%d],\"way\":[%d,%d],\"panel\":[%d,%d,%d,%d],\"next\":[%d,%d],\"skip\":[%d,%d],\"guards\":%d}", Current_Step(),
             DoneSince != 0 ? "true" : "false", (int)MarkX, (int)MarkY, (int)WayX, (int)WayY, (int)PanelPlace.X, (int)PanelPlace.Y, (int)PanelPlace.W, (int)PanelPlace.H,
             NextPlace.W > 0 ? (int)(NextPlace.X + NextPlace.W / 2) : -1, (int)(NextPlace.Y + NextPlace.H / 2),
             SkipPlace.W > 0 ? (int)(SkipPlace.X + SkipPlace.W / 2) : -1, (int)(SkipPlace.Y + SkipPlace.H / 2), Guards_Left());
    return line;
}
