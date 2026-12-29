// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "scene3d.h"
#include "translate.h"
#include "sharptext.h"
#include "touchbar.h"
#include "orderlist.h"
#include "training.h"
#include "hud.h"
#include "sheet.h"
#include "testtalk.h"
#include "minimap.h"
#include "artwork.h"
#include "quickstart.h"
#include "common/video3d.h"
#include "common/debugstring.h"

#include <algorithm>
#include <chrono>
#include <deque>
#include <map>
#include <math.h>
#include <SDL.h>
#include <stdio.h>
#include <string>
#include <unordered_map>

extern bool Touch_Is_Used; // video_sdl2.cpp
void Get_Window_Pixels(int& w, int& h, float& unit); // video_sdl2.cpp
void Window_To_Pixels(int wx, int wy, float& px, float& py); // video_sdl2.cpp

// Read access to members that the engine keeps private.
struct Scene3DAccess
{
    static FacingClass const& Turret(VesselClass const* vessel)
    {
        return vessel->SecondaryFacing;
    }
    static int Crumbling(TerrainClass const* terrain)
    {
        return terrain->IsCrumbling;
    }
    static FacingClass const& Facing(BulletClass const* bullet)
    {
        return bullet->PrimaryFacing;
    }
    static bool Hidden(AnimClass const* anim)
    {
        return anim->IsInvisible;
    }
    static AnimTypeClass const* Type(AnimClass const* anim)
    {
        return &*anim->Class;
    }
};

namespace
{
using namespace Render3D;

const float UNITS = CELL_SIZE / CELL_LEPTON_W; // World units per lepton.
const float TURN = 6.2831853f;
const float SIN_PITCH = 0.819f; // The ground looks shorter by this factor.
const float NEAREST = 9.0f;     // Visible width in cells, for a window of the shape EVEN_SHAPE.
const float FARTHEST = 64.0f;
const float PHONE_START = 16.0f;

bool Available = false;
bool Battle = false;
bool DialogOpen = false;
Render3D::Rect DialogArea;
const float EVEN_SHAPE = 1.6f;
float ZoomCells = 27.0f;
float ZoomGoal = 27.0f;
float ZoomSpeed = 12.0f; // Lower at the end of a battle.
float ZoomBefore = 0; // The zoom of the player while the end of a battle is shown, or 0.
int Beyond = 0; // How far the view has gone past the right edge of the map, in leptons. See Room_Beyond().
float ZoomX = 0, ZoomY = 0; // Where the wheel was turned, in pixels from the middle of the view.
Scene TheScene;
float Sight[MAP_CELL_TOTAL];
int BandCorners[4];
bool BandUsed = false;

// --- smooth movement between two steps of the simulation ---------------------------------------------------------------

struct Track
{
    float Old[5]; // x, y, z, facing, second facing or progress
    float New[5];
    int Seen;
};
std::unordered_map<const void*, Track> Tracks;
int LastFrame = -1;
double LastTick = 0;
double TickLength = 1.0 / 15;
float Between = 1.0f;

double Now()
{
    static const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

void Update_Clock(double now)
{
    if (Frame != LastFrame) {
        if (LastFrame >= 0 && Frame == LastFrame + 1) {
            double length = now - LastTick;
            if (length > 0.005 && length < 0.5) {
                TickLength += (length - TickLength) * 0.15;
            }
        }
        if (Frame < LastFrame) {
            Tracks.clear();
        }
        LastFrame = Frame;
        LastTick = now;
        if (Frame % 64 == 0) {
            for (std::unordered_map<const void*, Track>::iterator it = Tracks.begin(); it != Tracks.end();) {
                if (it->second.Seen < Frame - 32) {
                    it = Tracks.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }
    Between = (float)std::min(1.0, (now - LastTick) / TickLength);
}

float Turn_Between(float a, float b, float t)
{
    float d = fmodf(b - a + 1.5f * TURN, TURN) - 0.5f * TURN;
    return a + d * t;
}

// values: x, y, z, two angles or progress. Returns the position between the last two steps.
void Follow(const void* key, float* values, bool second_is_angle)
{
    std::unordered_map<const void*, Track>::iterator it = Tracks.find(key);
    if (it == Tracks.end() || it->second.Seen < Frame - 1) {
        Track track;
        memcpy(track.Old, values, sizeof(track.Old));
        memcpy(track.New, values, sizeof(track.New));
        track.Seen = Frame;
        Tracks[key] = track;
        return;
    }
    Track& track = it->second;
    if (track.Seen != Frame) {
        memcpy(track.Old, track.New, sizeof(track.Old));
        track.Seen = Frame;
    }
    memcpy(track.New, values, sizeof(track.New));
    if (fabsf(track.New[0] - track.Old[0]) + fabsf(track.New[1] - track.Old[1]) > 1.5f * CELL_SIZE) {
        memcpy(track.Old, track.New, sizeof(track.Old)); // Jumped, for example by the chronosphere.
    }
    for (int i = 0; i < 3; i++) {
        values[i] = track.Old[i] + (track.New[i] - track.Old[i]) * Between;
    }
    values[3] = Turn_Between(track.Old[3], track.New[3], Between);
    if (second_is_angle) {
        values[4] = Turn_Between(track.Old[4], track.New[4], Between);
    } else {
        values[4] = track.New[4] < track.Old[4] ? track.New[4] : track.Old[4] + (track.New[4] - track.Old[4]) * Between;
    }
}

// --- helpers -----------------------------------------------------------------------------------------------------------

int Sprite_Of(const char* name)
{
    static std::map<std::string, int> known;
    std::map<std::string, int>::iterator it = known.find(name);
    if (it != known.end()) {
        return it->second;
    }
    int sprite = Find_Sprite(name);
    known[name] = sprite;
    return sprite;
}

// The Regime has its own models ("NAME=R"). A type without one looks the same on both sides.
int Side_Sprite(std::string const& name, HousesType side)
{
    if (side != HOUSE_NONE && ((1L << side) & HOUSEF_SOVIET) != 0) {
        int sprite = Sprite_Of((name + "=R").c_str());
        if (sprite >= 0) {
            return sprite;
        }
    }
    return Sprite_Of(name.c_str());
}

float Angle_Of(FacingClass const& facing)
{
    return -(float)(int)facing.Current() / 256.0f * TURN;
}

int Team_Of(ObjectClass const* object)
{
    HouseClass* house = HouseClass::As_Pointer(object->Owner());
    return house == NULL || object->Owner() == HOUSE_NEUTRAL ? 15 : Bound((int)house->RemapColor, 0, 14);
}

Render3D::Object New_Object(uint16_t mesh, float x, float y, float z, float angle, int team)
{
    Render3D::Object out;
    out.Mesh = mesh;
    out.X = x;
    out.Y = y;
    out.Z = z;
    out.Angle = angle;
    out.Scale = 1.0f;
    out.Rise = 1.0f;
    out.Alpha = 1.0f;
    out.Team = (uint8_t)team;
    out.Damage = 0;
    out.Burn = 0;
    out.Glow = 0;
    return out;
}

void Rotate(float angle, float& x, float& y)
{
    float c = cosf(angle), s = sinf(angle), a = x, b = y;
    x = a * c + b * s;
    y = -a * s + b * c;
}

bool Can_See(COORDINATE coord)
{
    CELL cell = Coord_Cell(coord);
    return (unsigned)cell < MAP_CELL_TOTAL && (Map[cell].Is_Mapped(PlayerPtr) || Debug_Unshroud);
}

// Transparency by cloaking, 0 for invisible.
float Solidity(TechnoClass const* techno)
{
    switch (techno->Visual_Character()) {
    case VISUAL_HIDDEN:
        return 0.0f;
    case VISUAL_NORMAL:
        return 1.0f;
    case VISUAL_INDISTINCT:
        return 0.8f;
    case VISUAL_DARKEN:
        return 0.6f;
    default:
        return 0.35f;
    }
}

uint8_t Wear(TechnoClass const* techno)
{
    float health = (float)techno->Strength / std::max(1, (int)techno->Techno_Type_Class()->MaxStrength);
    return (uint8_t)(health > 0.75f ? 0 : health > 0.5f ? 90 : health > 0.25f ? 170 : 235);
}

bool Is_Sinking_Shade(TechnoClass const* techno)
{
    return techno->IronCurtainCountDown > 0;
}

// Draws one frame of a sprite; effects and models are both possible.
void Add_Frame(int sprite, unsigned number, float* at, float extra_angle, int team, const void* key)
{
    const SpriteFrame* frame = Get_Frame(sprite, number);
    if (frame == NULL) {
        return;
    }
    if (frame->Flags & FRAME_EFFECT) {
        Effect effect;
        effect.Id = frame->Mesh;
        effect.X = at[0];
        effect.Y = at[1];
        effect.Z = at[2];
        effect.Progress = frame->Angle;
        effect.Scale = 1.0f;
        effect.Seed = (uint32_t)((size_t)key >> 4);
        TheScene.Effects.push_back(effect);
        return;
    }
    if (frame->Mesh == NO_MESH) {
        return;
    }
    Render3D::Object object = New_Object(frame->Mesh, at[0], at[1], at[2], frame->Angle / 360.0f * TURN + extra_angle, team);
    if (frame->Flags & FRAME_RISING) {
        object.Rise = frame->Param / 14.0f;
    }
    if (frame->Flags & FRAME_BURNING) {
        object.Burn = frame->Param;
    }
    if (frame->Flags & FRAME_DAMAGED) {
        object.Damage = 200;
    }
    TheScene.Objects.push_back(object);
}

void Add_Zap(TechnoClass const* techno, float x, float y, float z)
{
    if (techno->ElectricZapDelay >= 0 && techno->ElectricZapTarget) {
        Beam beam = {x,
                     y,
                     z,
                     Coord_X(techno->ElectricZapTarget) * UNITS,
                     Coord_Y(techno->ElectricZapTarget) * UNITS,
                     4.0f,
                     1.3f,
                     0xFFFFFFFF};
        TheScene.Beams.push_back(beam);
    }
}

// --- objects -----------------------------------------------------------------------------------------------------------

void Position(ObjectClass const* object, float* at)
{
    COORDINATE coord = object->Center_Coord();
    at[0] = Coord_X(coord) * UNITS;
    at[1] = Coord_Y(coord) * UNITS;
    at[2] = object->Height * UNITS;
    at[3] = at[4] = 0;
}

// Tracks on the ground and dust. Only pictures, the game knows nothing of them.
struct Trace
{
    float X, Y, DirX, DirY, Length, Gauge;
    bool IsCaterpillar;
    int Born;
};
std::deque<Trace> Traces;
struct TraceEnd
{
    float X, Y;
    int Seen;
};
std::map<UnitClass const*, TraceEnd> TraceEnds;
int TraceFrame = 0;

void Leave_Trace(UnitClass* unit, float x, float y)
{
    const float STEP = 5.0f;
    if (Scen.Theater == THEATER_INTERIOR) {
        return;
    }
    TraceEnd here = {x, y, (int)Frame};
    TraceEnd& last = TraceEnds.insert(std::make_pair(unit, here)).first->second;
    const float dx = x - last.X, dy = y - last.Y, length = sqrtf(dx * dx + dy * dy);
    if (length < STEP) {
        last.Seen = Frame;
        return;
    }
    // Longer ways than a unit can drive: it was out of sight or travelled inside something.
    if (length < STEP + 5.0f * std::min(20, (int)Frame - last.Seen)) {
        const bool big = *unit == UNIT_HARVESTER || *unit == UNIT_MCV || *unit == UNIT_HTANK;
        const int parts = (int)ceilf(length / 9.0f);
        for (int i = 0; i < parts; i++) {
            const float at = (i + 0.5f) / parts;
            Trace trace = {last.X + dx * at, last.Y + dy * at, dx / length, dy / length, length / parts, big ? 6.0f : 4.4f,
                           unit->Class->Speed == SPEED_TRACK, (int)Frame};
            Traces.push_back(trace);
        }
        while (Traces.size() > 900) {
            Traces.pop_front();
        }
    }
    last = here;
}

void Add_Traces()
{
    const int LIFE = 60 * TICKS_PER_SECOND, DUST = 26;
    if ((int)Frame < TraceFrame) { // Another game
        Traces.clear();
        TraceEnds.clear();
    }
    TraceFrame = Frame;
    while (!Traces.empty() && (int)Frame - Traces.front().Born >= LIFE) {
        Traces.pop_front();
    }
    const float reach = TheScene.View.Width * 0.9f + 40;
    for (size_t i = 0; i < Traces.size(); i++) {
        Trace const& t = Traces[i];
        if (fabsf(t.X - TheScene.View.X) > reach || fabsf(t.Y - TheScene.View.Y) > reach) {
            continue;
        }
        const float age = Frame + Between - t.Born;
        const float seen = std::min(1.0f, (LIFE - age) / (LIFE * 0.6f));
        const float box = t.Gauge + t.Length / 2 + 2;
        uint32_t color = (uint32_t)((t.DirX * 0.5f + 0.5f) * 255) | (uint32_t)((t.DirY * 0.5f + 0.5f) * 255) << 8
                         | (uint32_t)(t.Gauge * 16) << 16 | (uint32_t)(std::max(0.0f, seen) * 255) << 24;
        Render3D::Decal decal = {t.X - box, t.Y - box, box * 2, box * 2, DECAL_TRACK,
                                 (uint8_t)(((int)(t.Length * 4) << 1) | (t.IsCaterpillar ? 1 : 0)), color};
        TheScene.Decals.push_back(decal);
        if (age < DUST) {
            Render3D::Dust dust = {t.X, t.Y, age / DUST, (uint32_t)(t.Born * 31 + i)};
            TheScene.Dusts.push_back(dust);
        }
    }
}

// What the last seconds left behind. Only pictures as well.
struct Wreck
{
    std::vector<Render3D::Object> Objects;
    void const* Building; // Stands until the game takes it away, then it comes down. NULL for a vehicle.
    float X, Y, Size;
    int Born;
    int Pressed; // Since when somebody drives over it, or -1.
};
std::deque<Wreck> Wrecks;
struct Boom
{
    float X, Y, Z, Size;
    int Born;
    uint32_t Seed;
};
std::deque<Boom> Booms;
std::map<AnimClass const*, int> SeenBooms; // When each one was seen last.
int RemainFrame = 0;

void Add_Plume(float x, float y, float z, float size, float age, float life, int kind, uint32_t seed)
{
    if (size < 4.0f || Scene3D_Used_Detail() == DETAIL_LOW) {
        return;
    }
    Plume plume = {x, y, z, size, age, life, (uint8_t)kind, seed};
    TheScene.Plumes.push_back(plume);
}

void Remember_Boom(AnimClass const* anim, float const* at, float size)
{
    int& seen = SeenBooms.insert(std::make_pair(anim, -100)).first->second;
    if ((int)Frame - seen > 2 && size >= 18.0f) {
        Boom boom = {at[0], at[1], at[2], size, (int)Frame, (uint32_t)(Frame * 31 + (int)at[0])};
        Booms.push_back(boom);
        if (Booms.size() > 40) {
            Booms.pop_front();
        }
    }
    seen = Frame;
}

void Add_Remains()
{
    const int STAND = 5 * TICKS_PER_SECOND, SINK = 2 * TICKS_PER_SECOND, FALL = TICKS_PER_SECOND * 5 / 4, DUST = 4 * TICKS_PER_SECOND, PRESS = TICKS_PER_SECOND * 2 / 3;
    const float SMOKE = 5.0f;
    if ((int)Frame < RemainFrame) { // Another game
        Wrecks.clear();
        Booms.clear();
        SeenBooms.clear();
    }
    RemainFrame = Frame;
    for (std::map<AnimClass const*, int>::iterator it = SeenBooms.begin(); it != SeenBooms.end();) {
        if ((int)Frame - it->second > 30) {
            it = SeenBooms.erase(it);
        } else {
            ++it;
        }
    }
    while (!Booms.empty() && (int)Frame - Booms.front().Born > SMOKE * TICKS_PER_SECOND) {
        Booms.pop_front();
    }
    for (size_t i = 0; i < Booms.size(); i++) {
        Boom const& b = Booms[i];
        Add_Plume(b.X, b.Y, b.Z, b.Size * 0.55f, (Frame + Between - b.Born) / TICKS_PER_SECOND, SMOKE, PLUME_SMOKE, b.Seed);
    }
    for (size_t i = 0; i < Wrecks.size();) {
        Wreck& w = Wrecks[i];
        if (w.Building != NULL) {
            bool stands = false;
            for (int index = 0; index < Buildings.Count() && !stands; index++) {
                stands = Buildings.Ptr(index) == w.Building && Buildings.Ptr(index)->Strength == 0;
            }
            if (stands) {
                w.Born = Frame;
                i++;
                continue;
            }
        }
        const float age = Frame + Between - w.Born, pressed = w.Pressed < 0 ? 0.0f : (Frame + Between - w.Pressed) / PRESS;
        if (pressed >= 1.0f || age >= (w.Building != NULL ? DUST : STAND + SINK)) {
            Wrecks.erase(Wrecks.begin() + i);
            continue;
        }
        const float down = w.Building != NULL ? std::min(1.0f, age / FALL) : std::max(pressed, (age - STAND) / SINK);
        for (size_t k = 0; k < w.Objects.size() && down < 1.0f; k++) {
            Render3D::Object object = w.Objects[k];
            if (w.Building != NULL) {
                object.Rise = std::max(0.05f, 1.0f - down * down);
                object.X += sinf(age * 9.0f) * 0.35f;
            } else {
                object.Z -= down * 9.0f;
                object.Burn = 218 + 30 * std::min(1.0f, age / (STAND * 0.8f)); // The embers go out.
            }
            TheScene.Objects.push_back(object);
        }
        if (w.Building != NULL) {
            Add_Plume(w.X, w.Y, 0, w.Size, age / TICKS_PER_SECOND, (float)DUST / TICKS_PER_SECOND, PLUME_COLLAPSE, (uint32_t)(w.X * 7 + w.Y));
        } else {
            Add_Plume(w.X, w.Y, 9.0f, w.Size, age / TICKS_PER_SECOND, (float)(STAND + SINK) / TICKS_PER_SECOND, PLUME_SMOKE, (uint32_t)(w.X * 7 + w.Y));
        }
        i++;
    }
}

// Rain and snow come and go. Nobody sees less through them, and everybody in a match has the same weather.
void Update_Weather(float seconds)
{
    static float rain = 0, wet = 0;
    float wanted = 0;
    if (Scen.Theater != THEATER_INTERIOR && Scen.Look != LOOK_DESERT && Scen.Look != LOOK_VOLCANO) {
        uint32_t seed = 2166136261U;
        for (char const* c = Scen.ScenarioName; *c != '\0'; c++) {
            seed = (seed ^ (uint8_t)*c) * 16777619U;
        }
        const float at = Frame / (100.0f * TICKS_PER_SECOND) + seed % 977;
        const float t = at - floorf(at), smooth = t * t * (3 - 2 * t);
        float noise[2];
        for (int i = 0; i < 2; i++) {
            uint32_t n = ((uint32_t)floorf(at) + i) * 2654435761U ^ seed;
            n = (n ^ (n >> 15)) * 2246822519U;
            noise[i] = ((n ^ (n >> 13)) & 0xFFFF) / 65535.0f;
        }
        const float value = noise[0] + (noise[1] - noise[0]) * smooth;
        wanted = Scen.Theater == THEATER_SNOW ? Bound(value * 1.6f - 0.3f, 0.0f, 1.0f) : Bound((value - 0.58f) * 5.0f, 0.0f, 1.0f);
    }
    static char const* const forced = getenv("IRONSIGNAL_WEATHER"); // For looking at it.
    if (forced != NULL) {
        wanted = (float)atof(forced);
        rain = wet = wanted;
    }
    if (Frame < 5) { // A battle begins.
        rain = wet = wanted;
    }
    rain += Bound(wanted - rain, -seconds / 8.0f, seconds / 8.0f);
    wet += Bound((rain > 0.1f ? 1.0f : 0.0f) - wet, -seconds / 60.0f, seconds * rain / 15.0f);
    TheScene.Rain = Scene3D_Used_Detail() == DETAIL_LOW ? 0.0f : rain;
    TheScene.Wet = Scene3D_Used_Detail() == DETAIL_LOW || Scen.Theater == THEATER_SNOW ? 0.0f : wet;
}

// The game knows only cells: a tank that stands across its cell, or a harvester that is longer than one, reaches into the next.
// The pictures make room for each other, up to a quarter of a cell, and keep out of walls. The game itself
// knows nothing of it, so it stays the same for all players.
struct Room
{
    float X, Y;
    int Seen;
};
std::unordered_map<const void*, Room> Rooms;

struct Footing
{
    UnitClass const* Unit;
    float X, Y, DirX, DirY, Long, Wide; // Middle, direction of the bow, half of length and width.
    float OffX, OffY;
};

float Unit_Scale(UnitType type)
{
    return type == UNIT_HTANK ? 0.90f : type == UNIT_HARVESTER || type == UNIT_MCV ? 0.92f : 1.0f;
}

Footing Footing_Of(UnitClass const* unit, float const* at)
{
    // Sizes of the models (vehicles.py, regime_units.py): half of the width, bow, stern.
    float wide = 9.5f, bow = 12.5f, stern = 13.0f;
    switch (unit->Class->Type) {
    case UNIT_HTANK:
        wide = 15.5f, bow = 17.2f, stern = 18.0f;
        break;
    case UNIT_MTANK:
        wide = 12.0f, bow = 14.0f, stern = 14.8f;
        break;
    case UNIT_MTANK2:
        wide = 10.5f, bow = 13.0f, stern = 13.5f;
        break;
    case UNIT_MCV:
        wide = 13.0f, bow = 20.5f, stern = 20.7f;
        break;
    case UNIT_HARVESTER:
        wide = 11.3f, bow = 23.0f, stern = 17.5f;
        break;
    case UNIT_V2_LAUNCHER:
        wide = 9.9f, bow = 15.6f, stern = 16.2f;
        break;
    case UNIT_JEEP:
        wide = 7.7f, bow = 11.0f, stern = 11.6f;
        break;
    default:
        break;
    }
    const float scale = Unit_Scale(unit->Class->Type);
    Footing out;
    out.Unit = unit;
    out.DirX = -sinf(at[3]);
    out.DirY = -cosf(at[3]);
    const float middle = (bow - stern) / 2 * scale;
    out.X = at[0] + out.DirX * middle;
    out.Y = at[1] + out.DirY * middle;
    out.Long = (bow + stern) / 2 * scale - 0.7f;
    out.Wide = wide * scale - 0.7f;
    out.OffX = out.OffY = 0;
    return out;
}

// How deep two of them overlap, and the direction from the first to the second one.
float Overlap(Footing const& a, Footing const& b, float& x, float& y)
{
    const float dx = b.X + b.OffX - a.X - a.OffX, dy = b.Y + b.OffY - a.Y - a.OffY;
    const float axes[4][2] = {{a.DirX, a.DirY}, {-a.DirY, a.DirX}, {b.DirX, b.DirY}, {-b.DirY, b.DirX}};
    float best = 1000.0f;
    for (int i = 0; i < 4; i++) {
        const float u = axes[i][0], v = axes[i][1], away = dx * u + dy * v;
        const float reach = a.Long * fabsf(a.DirX * u + a.DirY * v) + a.Wide * fabsf(a.DirX * v - a.DirY * u)
                            + b.Long * fabsf(b.DirX * u + b.DirY * v) + b.Wide * fabsf(b.DirX * v - b.DirY * u);
        const float depth = reach - fabsf(away);
        if (depth <= 0) {
            return 0;
        }
        if (depth < best) {
            best = depth;
            x = away >= 0 ? u : -u;
            y = away >= 0 ? v : -v;
        }
    }
    return best;
}

// Vehicles make each other move only a little. A wall has the last word: the long ones reach far over it when they turn beside it.
const float MOST_FOR_VEHICLES = 6.0f, MOST_FOR_WALLS = 10.0f;

void Push(Footing& who, float x, float y, float most)
{
    most = std::max(most, sqrtf(who.OffX * who.OffX + who.OffY * who.OffY));
    who.OffX += x;
    who.OffY += y;
    const float length = sqrtf(who.OffX * who.OffX + who.OffY * who.OffY);
    if (length > most) {
        who.OffX *= most / length;
        who.OffY *= most / length;
    }
}

// Does something solid fill this cell, that a vehicle beside it must not touch?
bool Is_Solid(CELL cell, UnitClass const* unit)
{
    CellClass const& land = Map[cell];
    BuildingClass const* building = land.Cell_Building();
    if (building != NULL) {
        if (building == unit->Contact_With_Whom()) {
            // On the way there it is a wall like any other, only on its own ground the unit goes into the dock or out of the gate.
            CELL const here = Coord_Cell(unit->Center_Coord());
            int const x = Cell_X(here) - Coord_XCell(building->Coord), y = Cell_Y(here) - Coord_YCell(building->Coord);
            if (x >= 0 && y >= 0 && x < building->Class->Width() && y <= building->Class->Height()) {
                return false;
            }
        }
        return !building->Class->IsWall && *building != STRUCT_REPAIR && *building != STRUCT_AVMINE && *building != STRUCT_APMINE;
    }
    return Scen.Look == LOOK_CITY && land.Land_Type() == LAND_ROCK;
}

void Make_Room(float seconds)
{
    static std::vector<Footing> all;
    all.clear();
    for (int index = 0; index < Units.Count(); index++) {
        UnitClass* unit = Units.Ptr(index);
        if (!unit->IsInLimbo && Can_See(unit->Center_Coord()) && Solidity(unit) > 0) { // Nobody gives a hidden one away.
            float at[5];
            Position(unit, at);
            at[3] = Angle_Of(unit->PrimaryFacing);
            at[4] = Angle_Of(unit->SecondaryFacing);
            Follow(unit, at, true);
            all.push_back(Footing_Of(unit, at));
        }
    }
    static std::vector<std::pair<int, int> > near_ones;
    near_ones.clear();
    for (size_t i = 0; i < all.size(); i++) {
        for (size_t k = 0; k < i; k++) {
            if (fabsf(all[i].X - all[k].X) < 50.0f && fabsf(all[i].Y - all[k].Y) < 50.0f) {
                near_ones.push_back(std::make_pair((int)i, (int)k));
            }
        }
    }
    for (int round = 0; round < 4; round++) {
        float x = 0, y = 0;
        for (size_t i = 0; i < near_ones.size(); i++) {
            Footing &a = all[near_ones[i].first], &b = all[near_ones[i].second];
            const float depth = Overlap(a, b, x, y);
            if (depth > 0) {
                Push(a, -x * depth / 2, -y * depth / 2, MOST_FOR_VEHICLES);
                Push(b, x * depth / 2, y * depth / 2, MOST_FOR_VEHICLES);
            }
        }
        for (size_t i = 0; i < all.size(); i++) {
            Footing& one = all[i];
            CELL const here = Coord_Cell(one.Unit->Center_Coord());
            if (one.Unit->IsTethered || Is_Solid(here, one.Unit)) {
                continue; // On its way out of a factory or into a dock.
            }
            for (int face = 0; face < FACING_COUNT; face++) {
                CELL const cell = Adjacent_Cell(here, (FacingType)face);
                if (Map.In_Radar(cell) && Is_Solid(cell, one.Unit)) {
                    const float HALF = CELL_SIZE / 2;
                    Footing block = {NULL, Cell_X(cell) * CELL_SIZE + HALF, Cell_Y(cell) * CELL_SIZE + HALF, 1, 0, HALF - 1.2f, HALF - 1.2f, 0, 0};
                    const float depth = Overlap(block, one, x, y);
                    if (depth > 0) {
                        Push(one, x * depth, y * depth, MOST_FOR_WALLS);
                    }
                }
            }
        }
    }
    const float step = 1.0f - expf(-seconds * 12.0f);
    for (size_t i = 0; i < all.size(); i++) {
        std::unordered_map<const void*, Room>::iterator it = Rooms.find(all[i].Unit);
        if (it == Rooms.end() || abs((int)Frame - it->second.Seen) > 2) {
            Room fresh = {all[i].OffX, all[i].OffY, (int)Frame};
            Rooms[all[i].Unit] = fresh;
            continue;
        }
        it->second.X += (all[i].OffX - it->second.X) * step;
        it->second.Y += (all[i].OffY - it->second.Y) * step;
        it->second.Seen = Frame;
    }
    if (Rooms.size() > 512) {
        Rooms.clear();
    }

    // Tracks and wheels press a wreck into the ground.
    for (size_t i = 0; i < Wrecks.size(); i++) {
        for (size_t k = 0; k < all.size() && Wrecks[i].Building == NULL && Wrecks[i].Pressed < 0; k++) {
            if (fabsf(all[k].X - Wrecks[i].X) < 21.0f && fabsf(all[k].Y - Wrecks[i].Y) < 21.0f && all[k].Unit->IsDriving) {
                Wrecks[i].Pressed = Frame;
            }
        }
    }
}

void Shift(void const* object, float* at)
{
    std::unordered_map<const void*, Room>::const_iterator it = Rooms.find(object);
    if (it != Rooms.end() && abs((int)Frame - it->second.Seen) <= 2) {
        at[0] += it->second.X;
        at[1] += it->second.Y;
    }
}

// The harvester in two parts: the truck shows how much ore it carries, and the intake in front moves back and forth.
void Add_Harvester(UnitClass* unit, int sprite, Render3D::Object object)
{
    const int TRUCK = 32 + 8 * UnitTypeClass::Harvester_Load_Count + 15; // Order of the models: vehicles.py, harv().
    const int FULL = 4;
    const float REACH = 3.0f, LIFT = 1.5f;

    // Between two places it drives, and the intake must not jump. So it only follows, at a limited speed.
    struct Intake
    {
        float Out;
        double Time;
    };
    static std::unordered_map<const void*, Intake> intakes;
    const double now = Now();
    if (intakes.size() > 256) {
        intakes.clear();
    }
    Intake& intake = intakes[unit];
    float goal = 0;
    if (unit->IsHarvesting && !unit->IsDriving && !unit->NavCom && !unit->PrimaryFacing.Is_Rotating()) {
        goal = sinf((Frame + Between) * TURN / 36);
        goal *= goal;
    }
    const float step = (float)std::min(now - intake.Time, 0.2) * 4;
    intake.Out += Bound(goal - intake.Out, -step, step);
    intake.Time = now;

    // Nobody sees the load of an enemy, there is always some ore on his trucks.
    int load = FULL / 2;
    if (unit->House->Is_Ally(PlayerPtr)) {
        load = unit->Tiberium > 0 ? Bound((unit->Tiberium * FULL + Rule.BailCount - 1) / std::max(1, Rule.BailCount), 1, FULL) : 0;
        if (unit->IsDumping) {
            load = std::min(load, std::max(0, FULL - (int)unit->Fetch_Stage() / 2));
        }
    }
    const SpriteFrame* truck = Get_Frame(sprite, TRUCK + load);
    const SpriteFrame* front = Get_Frame(sprite, TRUCK + FULL + 1);
    if (truck == NULL || truck->Mesh == NO_MESH || front == NULL || front->Mesh == NO_MESH) {
        TheScene.Objects.push_back(object);
        return;
    }
    object.Mesh = truck->Mesh;
    TheScene.Objects.push_back(object);
    float x = 0, y = -REACH * intake.Out;
    Rotate(object.Angle, x, y);
    object.Mesh = front->Mesh;
    object.X += x;
    object.Y += y;
    object.Z -= LIFT * intake.Out;
    TheScene.Objects.push_back(object);
}

void Add_Unit(UnitClass* unit)
{
    float solid = Solidity(unit);
    int sprite = Side_Sprite(unit->Class->Graphic_Name(), unit->House->ActLike);
    if (solid <= 0.0f || sprite < 0) {
        return;
    }
    float at[5];
    Position(unit, at);
    at[3] = Angle_Of(unit->PrimaryFacing);
    at[4] = Angle_Of(unit->SecondaryFacing);
    Follow(unit, at, true);
    Shift(unit, at);

    Leave_Trace(unit, at[0], at[1]);

    int shape = unit->Shape_Number();
    const SpriteFrame* body = Get_Frame(sprite, shape);
    if (body == NULL || body->Mesh == NO_MESH) {
        return;
    }
    int team = Team_Of(unit);
    Render3D::Object object = New_Object(body->Mesh, at[0], at[1], at[2], at[3], team);
    object.Scale = Unit_Scale(unit->Class->Type);
    object.Alpha = solid;
    object.Damage = Wear(unit);
    object.Glow = Is_Sinking_Shade(unit) ? 60 : unit->FlashCount ? 90 : 0;
    if (unit->IsInRecoilState && !unit->Class->IsTurretEquipped) {
        float x = 0, y = 1.6f;
        Rotate(at[3], x, y);
        object.X += x;
        object.Y += y;
    }
    if (*unit == UNIT_HARVESTER) {
        Add_Harvester(unit, sprite, object);
    } else {
        TheScene.Objects.push_back(object);
    }

    if (unit->Class->IsRadarEquipped) {
        const SpriteFrame* dish = Get_Frame(sprite, *unit == UNIT_MGG ? 32 + (Frame & 7) : 32);
        if (dish != NULL && dish->Mesh != NO_MESH) {
            float x = 0, y = 4;
            Rotate(at[3], x, y);
            object.Mesh = dish->Mesh;
            object.X = at[0] + x;
            object.Y = at[1] + y;
            object.Angle = *unit == UNIT_MGG ? at[3] : at[3] + (Frame + Between) / 32.0f * TURN;
            TheScene.Objects.push_back(object);
        }
    } else if (unit->Class->IsTurretEquipped) {
        const SpriteFrame* turret = Get_Frame(sprite, 32);
        if (turret != NULL && turret->Mesh != NO_MESH) {
            float x = 0, y = unit->IsInRecoilState ? 1.8f : 0.0f;
            Rotate(at[4], x, y);
            object.Mesh = turret->Mesh;
            object.X = at[0] + x;
            object.Y = at[1] + y;
            object.Angle = at[4];
            TheScene.Objects.push_back(object);
        }
    }
    if (unit->Flagged != HOUSE_NONE) {
        Add_Frame(Sprite_Of("FLAGFLY"), Frame % 14, at, 0, Bound((int)HouseClass::As_Pointer(unit->Flagged)->RemapColor, 0, 14), unit);
    }
    Add_Zap(unit, at[0], at[1], 12);
}

void Add_Vessel(VesselClass* vessel)
{
    float solid = Solidity(vessel);
    int sprite = Side_Sprite(vessel->Class->Graphic_Name(), vessel->House->ActLike);
    const SpriteFrame* body = Get_Frame(sprite, *vessel == VESSEL_TRANSPORT ? vessel->Shape_Number() : 0);
    if (solid <= 0.0f || body == NULL || body->Mesh == NO_MESH) {
        return;
    }
    float at[5];
    Position(vessel, at);
    at[3] = Angle_Of(vessel->PrimaryFacing);
    at[4] = Angle_Of(Scene3DAccess::Turret(vessel));
    Follow(vessel, at, true);
    float swell = sinf((float)TheScene.Time * 1.3f + at[0] * 0.05f) * 0.35f;
    Render3D::Object object = New_Object(body->Mesh, at[0], at[1], at[2] - 3.4f + swell, at[3], Team_Of(vessel));
    object.Alpha = solid;
    object.Damage = Wear(vessel);
    TheScene.Objects.push_back(object);

    const char* turret = NULL;
    float places[2] = {0, 0};
    int count = 1;
    if (*vessel == VESSEL_DD) {
        turret = "SSAM";
        places[0] = -14;
    } else if (*vessel == VESSEL_CA) {
        turret = "TURR";
        places[0] = -17;
        places[1] = 17;
        count = 2;
    } else if (*vessel == VESSEL_PT) {
        turret = "MGUN";
        places[0] = -9;
    }
    const SpriteFrame* gun = turret != NULL ? Get_Frame(Side_Sprite(turret, vessel->House->ActLike), 0) : NULL;
    for (int i = 0; gun != NULL && i < count; i++) {
        float x = 0, y = places[i];
        Rotate(at[3], x, y);
        object.Mesh = gun->Mesh;
        object.X = at[0] + x;
        object.Y = at[1] + y;
        object.Angle = at[4];
        TheScene.Objects.push_back(object);
    }
}

// Lowest height of an aircraft, so that it stands on the surface of a pad instead of sinking into it.
float Landing_Height(AircraftClass const* aircraft)
{
    float floor = aircraft->Class->IsRotorEquipped ? 2.0f : 0.0f; // The skids are below the origin of the model.
    CELL cell = Coord_Cell(aircraft->Center_Coord());
    BuildingClass const* building = (unsigned)cell < MAP_CELL_TOTAL ? Map[cell].Cell_Building() : NULL;
    if (building != NULL && *building == STRUCT_HELIPAD) {
        floor += 4.6f;
    } else if (building != NULL && *building == STRUCT_AIRSTRIP) {
        floor += 2.0f;
    }
    return floor;
}

void Add_Aircraft(AircraftClass* aircraft)
{
    int sprite = Side_Sprite(aircraft->Class->Graphic_Name(), aircraft->House->ActLike);
    int shape = aircraft->Shape_Number();
    const SpriteFrame* body = Get_Frame(sprite, shape);
    float solid = Solidity(aircraft);
    if (body == NULL || body->Mesh == NO_MESH || solid <= 0.0f) {
        return;
    }
    float at[5];
    Position(aircraft, at);
    at[2] *= 1.35f;
    at[2] = std::max(at[2], Landing_Height(aircraft));
    at[3] = Angle_Of(aircraft->SecondaryFacing);
    Follow(aircraft, at, true);
    if (aircraft->Height > 0) {
        at[2] += sinf((float)TheScene.Time * 2.1f + (float)aircraft->ID) * 0.5f;
    }
    Render3D::Object object = New_Object(body->Mesh, at[0], at[1], at[2], at[3], Team_Of(aircraft));
    object.Alpha = solid;
    object.Damage = Wear(aircraft);
    TheScene.Objects.push_back(object);
    if (aircraft->Class->IsRotorEquipped) {
        const SpriteFrame* rotor = Get_Frame(Sprite_Of("RROTOR"), 0);
        bool twin = *aircraft == AIRCRAFT_TRANSPORT;
        for (int i = 0; rotor != NULL && i < (twin ? 2 : 1); i++) {
            float x = 0, y = !twin ? 0.0f : i == 0 ? -11.0f : 12.0f;
            Rotate(at[3], x, y);
            object.Mesh = rotor->Mesh;
            object.X = at[0] + x;
            object.Y = at[1] + y;
            object.Z = at[2] + (!twin ? 10.6f : i == 0 ? 11.0f : 14.0f);
            object.Angle = (float)fmod(TheScene.Time * (aircraft->Height > 0 ? 31.0 : 9.0) * (i == 0 ? 1 : -1), TURN);
            object.Alpha = aircraft->Height > 0 ? 0.6f * solid : solid;
            object.Damage = 0;
            TheScene.Objects.push_back(object);
        }
    }
}

void Add_Infantry(InfantryClass* infantry)
{
    float solid = Solidity(infantry);
    int sprite = Side_Sprite(infantry->Class->Graphic_Name(), infantry->House->ActLike);
    const SpriteFrame* frame = Get_Frame(sprite, infantry->Shape_Number());
    if (solid <= 0.0f || frame == NULL || frame->Mesh == NO_MESH) {
        return;
    }
    float at[5];
    Position(infantry, at);
    at[3] = frame->Angle / 360.0f * TURN;
    Follow(infantry, at, true);
    Render3D::Object object = New_Object(frame->Mesh, at[0], at[1], at[2], at[3], Team_Of(infantry));
    object.Alpha = solid;
    object.Burn = frame->Flags & FRAME_BURNING ? frame->Param : 0;
    TheScene.Objects.push_back(object);
}

void Add_Building(BuildingClass* building)
{
    float solid = Solidity(building);
    std::string name = building->Class->Graphic_Name();
    bool rising = building->BState == BSTATE_CONSTRUCTION;
    int plain = Side_Sprite(name, building->ActLike);
    int sprite = rising ? Side_Sprite(name + "MAKE", building->ActLike) : plain;
    if (solid <= 0.0f || sprite < 0) {
        return;
    }
    float at[5];
    Position(building, at);
    int team = Team_Of(building);
    bool turning = building->Class->IsTurretEquipped && !rising && Frame_Count(plain) == 3;
    const SpriteFrame* frame = Get_Frame(sprite, turning ? 0 : building->Shape_Number());
    if (frame == NULL) {
        frame = Get_Frame(sprite, 0);
    }
    if (frame->Mesh == NO_MESH) {
        return;
    }
    Render3D::Object object = New_Object(frame->Mesh, at[0], at[1], 0, 0, team);
    object.Alpha = solid;
    object.Glow = Is_Sinking_Shade(building) ? 60 : building->FlashCount ? 60 : 0;
    if (frame->Flags & FRAME_RISING) {
        object.Rise = std::max(0.05f, frame->Param / 14.0f);
    } else {
        object.Damage = Wear(building);
    }
    TheScene.Objects.push_back(object);
    if (!building->Class->IsWall && *building != STRUCT_SHIP_YARD && *building != STRUCT_SUB_PEN && Scen.Theater != THEATER_INTERIOR
        && *building != STRUCT_FAKE_YARD && *building != STRUCT_FAKE_PEN) {
        // Below everything else that lies on the ground.
        const float w = building->Class->Width() * CELL_SIZE + 14, h = building->Class->Height() * CELL_SIZE + 14;
        Render3D::Decal yard = {at[0] - w / 2, at[1] - h / 2, w, h, DECAL_YARD, 255, 0xFFFFFFFF};
        TheScene.Decals.insert(TheScene.Decals.begin(), yard);
    }
    if (turning) {
        const SpriteFrame* top = Get_Frame(plain, 1);
        const SpriteFrame* axis = Get_Frame(plain, 2);
        at[3] = Angle_Of(building->PrimaryFacing);
        Follow(building, at, true);
        float x = 0, y = building->IsInRecoilState ? 1.6f : 0.0f;
        Rotate(at[3], x, y);
        object.Mesh = top->Mesh;
        object.X = at[0] + x;
        object.Y = at[1] + axis->Angle + y;
        object.Angle = at[3];
        TheScene.Objects.push_back(object);
    }
    if (!rising && (*building == STRUCT_WEAP || *building == STRUCT_FAKEWEAP)) {
        const SpriteFrame* door = Get_Frame(Side_Sprite("WEAP2", building->ActLike), building->Door_Stage());
        if (door != NULL && door->Mesh != NO_MESH) {
            object.Mesh = door->Mesh;
            TheScene.Objects.push_back(object);
        }
    }
    Add_Zap(building, at[0], at[1] + 10, 34);
    if (!rising && !building->Class->IsWall && solid >= 0.99f && building->Strength > 0 && object.Damage >= 170) {
        const float size = std::min(building->Class->Width(), building->Class->Height()) * CELL_SIZE * (object.Damage > 200 ? 0.62f : 0.42f);
        Add_Plume(at[0] + 3.0f, at[1] - 2.0f, Mesh_Height(frame->Mesh) * 0.55f, size, 0, 0, PLUME_DAMAGE, (uint32_t)building->ID * 7919u + 3);
    }
}

// Trees of other climates have models of their own, see cities.py.
int Tree_Sprite(char const* name)
{
    char const* const climate = Scen.Theater != THEATER_TEMPERATE ? NULL
                                : Scen.Look == LOOK_DESERT ? "=D"
                                : Scen.Look == LOOK_VOLCANO || Scen.Look == LOOK_RUINS ? "=X" : NULL;
    const int sprite = climate == NULL ? -1 : Sprite_Of((std::string(name) + climate).c_str());
    return sprite < 0 ? Sprite_Of(name) : sprite;
}

void Add_Terrain(TerrainClass* terrain)
{
    int sprite = Tree_Sprite(terrain->Class->Graphic_Name());
    void const* image = terrain->Get_Image_Data();
    if (sprite < 0 || image == NULL) {
        return;
    }
    COORDINATE coord = terrain->Coord;
    float at[5] = {Coord_X(coord) * UNITS + Get_Build_Frame_Width(image) * 0.5f,
                   Coord_Y(coord) * UNITS + Get_Build_Frame_Height(image) * 0.5f,
                   0,
                   0,
                   0};
    int shape = Scene3DAccess::Crumbling(terrain) ? terrain->Fetch_Stage() + Scene3DAccess::Crumbling(terrain) : terrain->Strength < 2 ? 1 : 0;
    const size_t before = TheScene.Objects.size();
    Add_Frame(sprite, shape, at, 0, 15, terrain);
    if (sprite != Sprite_Of(terrain->Class->Graphic_Name()) && TheScene.Objects.size() > before) {
        TheScene.Objects.back().Scale = 0.98f; // Too slender for the contact shadow that full-size things get.
    }
}

void Add_Bullet(BulletClass* bullet)
{
    if (bullet->Class->IsInvisible) {
        return;
    }
    int sprite = Sprite_Of(bullet->Class->Graphic_Name());
    const SpriteFrame* frame = Get_Frame(sprite, bullet->Shape_Number());
    if (frame == NULL) {
        frame = Get_Frame(sprite, 0);
    }
    if (frame == NULL) {
        return;
    }
    float at[5];
    Position(bullet, at);
    at[2] = std::max(at[2], 5.0f);
    at[3] = Angle_Of(Scene3DAccess::Facing(bullet));
    Follow(bullet, at, true);
    if (frame->Flags & FRAME_EFFECT || frame->Mesh == NO_MESH) {
        Add_Frame(sprite, 0, at, 0, 0, bullet);
    } else {
        TheScene.Objects.push_back(New_Object(frame->Mesh, at[0], at[1], at[2], at[3], Team_Of(bullet)));
    }
}

void Add_Anim(AnimClass* anim)
{
    if (Scene3DAccess::Hidden(anim) || anim->Fetch_Stage() >= Scene3DAccess::Type(anim)->Stages) {
        return;
    }
    int sprite = Sprite_Of(Scene3DAccess::Type(anim)->Graphic_Name());
    int stage = Scene3DAccess::Type(anim)->Start + anim->Fetch_Stage();
    const SpriteFrame* frame = Get_Frame(sprite, stage);
    if (frame == NULL) {
        return;
    }
    COORDINATE coord = anim->Center_Coord();
    float at[5] = {Coord_X(coord) * UNITS, Coord_Y(coord) * UNITS, 2.0f, 0, frame->Angle};
    ObjectClass* carrier = Target_Legal(anim->xObject) ? As_Object(anim->xObject) : NULL;
    if (carrier != NULL) {
        at[2] += carrier->Height * UNITS * (carrier->What_Am_I() == RTTI_AIRCRAFT ? 1.35f : 1.0f);
        if (carrier->What_Am_I() == RTTI_BUILDING) {
            at[2] += 9.0f;
        } else if (carrier->What_Am_I() == RTTI_INFANTRY && carrier->Height > 0) {
            at[2] += 6.0f;
        }
    }
    Follow(anim, at, false);
    if (frame->Flags & FRAME_EFFECT) {
        Add_Frame(sprite, stage, at, 0, 0, anim);
        TheScene.Effects.back().Progress = at[4];
        Remember_Boom(anim, at, Explosion_Size(frame->Mesh));
    } else {
        at[2] -= 2.0f;
        int team = anim->OwnerHouse != HOUSE_NONE && HouseClass::As_Pointer(anim->OwnerHouse) != NULL
                       ? Bound((int)HouseClass::As_Pointer(anim->OwnerHouse)->RemapColor, 0, 14)
                       : 0;
        Add_Frame(sprite, stage, at, 0, team, anim);
    }
}

// --- map ---------------------------------------------------------------------------------------------------------------

bool Is_City()
{
    return Scen.Theater != THEATER_INTERIOR && (Scen.Look == LOOK_CITY || Scen.Look == LOOK_RUINS);
}

// Houses, street lamps and bridges. They belong to the land, the simulation only knows blocked cells.
struct Prop
{
    Render3D::Object Object;
    int X, Y, W, H; // Cells
    bool IsLamp;
};
std::vector<Prop> Props;
std::vector<Render3D::Decal> Paint; // Lines on the streets of a city

// How a bridge lies: 0 none, 1 from west to east, 2 from north to south. state: 0 whole, 1 damaged, 2 destroyed.
int Bridge_Of(TemplateType type, int& state)
{
    state = type == TEMPLATE_BRIDGE1H || type == TEMPLATE_BRIDGE2H ? 1 : type == TEMPLATE_BRIDGE1D || type == TEMPLATE_BRIDGE2D ? 2 : 0;
    switch (type) {
    case TEMPLATE_BRIDGE1:
    case TEMPLATE_BRIDGE1H:
    case TEMPLATE_BRIDGE1D:
        return 1;
    case TEMPLATE_BRIDGE2:
    case TEMPLATE_BRIDGE2H:
    case TEMPLATE_BRIDGE2D:
        return 2;
    default:
        return 0;
    }
}

const int BRIDGE_LENGTH = 6, BRIDGE_WIDTH = 4; // See scenery.templates()

void Add_Prop(int sprite, unsigned number, float x, float y, float angle, int w, int h, bool lamp = false)
{
    const SpriteFrame* frame = Get_Frame(sprite, number);
    if (frame == NULL || frame->Mesh == NO_MESH) {
        return;
    }
    Prop prop = {New_Object(frame->Mesh, x * CELL_SIZE, y * CELL_SIZE, 0, angle + frame->Angle / 360.0f * TURN, 15), (int)(x - w * 0.5f), (int)(y - h * 0.5f), w, h, lamp};
    Props.push_back(prop);
}

// Fills the blocked land of a city with houses, the largest first. Tall ones stand only where they hide other houses
// and not the street behind them.
void Fill_Blocks(GroundCell const* cells)
{
    static const int SIZES[][2] = {{4, 3}, {3, 3}, {3, 2}, {2, 3}, {2, 2}, {2, 1}, {1, 2}, {1, 1}};
    const bool ruined = Scen.Look == LOOK_RUINS;
    std::vector<uint8_t> solid(MAP_CELL_TOTAL), taken(MAP_CELL_TOTAL);
    std::vector<int> behind(MAP_CELL_TOTAL); // Blocked rows to the north
    for (CELL cell = 0; cell < MAP_CELL_TOTAL; cell++) {
        solid[cell] = cells[cell].Kind == GROUND_CLIFF && cells[cell].Corners == 15;
        behind[cell] = cell >= MAP_CELL_W && solid[cell - MAP_CELL_W] ? behind[cell - MAP_CELL_W] + 1 : 0;
    }
    for (int y = 1; y < MAP_CELL_H - 4; y++) {
        for (int x = 1; x < MAP_CELL_W - 5; x++) {
            const CELL cell = XY_Cell(x, y);
            if (!solid[cell] || taken[cell]) {
                continue;
            }
            const uint32_t dice = ((uint32_t)cell + 77u) * 2654435761U >> 8;
            const int first = dice % 5;
            for (int i = 0; i < 8; i++) {
                const int k = i < 5 ? (i + first) % 5 : i;
                const int w = SIZES[k][0], h = SIZES[k][1];
                bool fits = true;
                int rows = 99;
                for (int j = 0; j < w * h && fits; j++) {
                    const CELL at = cell + j % w + j / w * MAP_CELL_W;
                    fits = solid[at] && !taken[at];
                    rows = j < w ? std::min(rows, behind[at]) : rows;
                }
                if (!fits) {
                    continue;
                }
                char name[16];
                sprintf(name, "%s%d%d", ruined ? "RUIN" : "CITY", w, h);
                const int sprite = Sprite_Of(name);
                const int count = Frame_Count(sprite);
                if (sprite < 0 || count == 0) {
                    continue;
                }
                const float most = 36.0f + rows * CELL_SIZE * 1.4f;
                int pick = (dice >> 6) % count;
                for (int j = 0; j < count && Mesh_Height(Get_Frame(sprite, pick)->Mesh) > most; j++) {
                    pick = (pick + 1) % count;
                }
                if (Mesh_Height(Get_Frame(sprite, pick)->Mesh) > most) {
                    continue;
                }
                for (int j = 0; j < w * h; j++) {
                    taken[cell + j % w + j / w * MAP_CELL_W] = 1;
                }
                Add_Prop(sprite, pick, x + w * 0.5f, y + h * 0.5f, 0, w, h);
                break;
            }
        }
    }
    // The pavement: only cells that are blocked, so nobody drives through a lamp.
    const int street = Sprite_Of(ruined ? "STREET=X" : "STREET");
    for (CELL cell = 0; street >= 0 && cell < MAP_CELL_TOTAL; cell++) {
        const int corners = cells[cell].Corners;
        if (cells[cell].Kind != GROUND_CLIFF || (corners != 12 && corners != 3 && corners != 10 && corners != 5)) {
            continue; // Straight edges only
        }
        const int x = Cell_X(cell), y = Cell_Y(cell);
        const uint32_t dice = ((uint32_t)cell + 191u) * 2654435761U >> 8;
        const bool across = corners == 12 || corners == 3;
        const float px = x + (corners == 10 ? 0.62f : corners == 5 ? 0.38f : 0.5f), py = y + (corners == 12 ? 0.62f : corners == 3 ? 0.38f : 0.5f);
        if ((across ? x : y) % 4 == 0) {
            Add_Prop(street, 0, px, py, across ? 0 : TURN / 4, 1, 1, !ruined);
        } else if (dice % 100 < (ruined ? 45 : 30)) {
            const int kind = 1 + (dice >> 8) % 4;
            Add_Prop(street, kind, px, py, across ? 0 : TURN / 4, 1, 1);
        }
    }
}

// Broken lines in the middle of the streets and zebra crossings where they meet.
void Paint_Streets(GroundCell const* cells)
{
    const int strength = Scen.Look == LOOK_RUINS ? 130 : 205;
    auto road = [cells](int x, int y) {
        return x >= 0 && y >= 0 && x < MAP_CELL_W && y < MAP_CELL_H && cells[XY_Cell(x, y)].Kind == GROUND_ROAD && cells[XY_Cell(x, y)].Corners == 15;
    };
    auto run = [&road](int x, int y, int dx, int dy) {
        int count = 0;
        for (; count < 40 && road(x + dx * count, y + dy * count); count++) {
        }
        return count;
    };
    // 0 no street here, else its width. way: 0 from north to south, 1 from west to east.
    auto width = [&](int x, int y, int way) {
        if (!road(x, y)) {
            return 0;
        }
        const int across = way == 0 ? run(x, y, 1, 0) + run(x, y, -1, 0) - 1 : run(x, y, 0, 1) + run(x, y, 0, -1) - 1;
        const int along = way == 0 ? run(x, y, 0, 1) + run(x, y, 0, -1) - 1 : run(x, y, 1, 0) + run(x, y, -1, 0) - 1;
        return across >= 3 && across <= 7 && along >= 7 ? across : 0;
    };
    auto add = [strength](float x, float y, float w, float h) {
        Render3D::Decal line = {(x - w / 2) * CELL_SIZE, (y - h / 2) * CELL_SIZE, w * CELL_SIZE, h * CELL_SIZE, DECAL_PAINT, (uint8_t)strength, 0xFF7C8488};
        Paint.push_back(line);
    };
    for (int y = 1; y < MAP_CELL_H - 1; y++) {
        for (int x = 1; x < MAP_CELL_W - 1; x++) {
            for (int way = 0; way < 2; way++) {
                const int dx = way, dy = 1 - way; // Along the street
                const int wide = width(x, y, way);
                if (wide == 0 || road(x - dy, y - dx)) {
                    continue; // Once for each row of the street
                }
                const float mx = x + (way == 0 ? wide * 0.5f : 0.5f), my = y + (way == 1 ? wide * 0.5f : 0.5f);
                const bool before = width(x - dx, y - dy, way) == 0 && road(x - dx, y - dy);
                const bool after = width(x + dx, y + dy, way) == 0 && road(x + dx, y + dy);
                if (before || after) {
                    for (float at = 0.3f; at < wide - 0.1f; at += 0.36f) {
                        add(x + (way == 0 ? at : 0.5f), y + (way == 1 ? at : 0.5f), way == 0 ? 0.17f : 0.62f, way == 0 ? 0.62f : 0.17f);
                    }
                } else if ((way == 0 ? y : x) % 2 == 0) {
                    add(mx, my, way == 0 ? 0.085f : 0.95f, way == 0 ? 0.95f : 0.085f);
                }
            }
        }
    }
}

bool Is_Map_Shot();

// Those in view. Unexplored ones would give the city away.
void Add_Props()
{
    const float reach = TheScene.View.Width * 0.75f / CELL_SIZE + 5;
    const float cx = TheScene.View.X / CELL_SIZE, cy = TheScene.View.Y / CELL_SIZE;
    const bool far = TheScene.View.Width > 1100.0f && !Is_Map_Shot();
    std::vector<Render3D::Decal> lines;
    for (Render3D::Decal const& line : Paint) {
        const int x = (int)((line.X + line.Width / 2) / CELL_SIZE), y = (int)((line.Y + line.Height / 2) / CELL_SIZE);
        if (fabsf(x - cx) < reach && fabsf(y - cy) < reach && (Debug_Unshroud || Map[(CELL)XY_Cell(x, y)].Is_Mapped(PlayerPtr))) {
            lines.push_back(line);
        }
    }
    TheScene.Decals.insert(TheScene.Decals.begin(), lines.begin(), lines.end()); // Below ore, craters and tracks
    for (Prop const& prop : Props) {
        if (prop.X + prop.W < cx - reach || prop.X > cx + reach || prop.Y + prop.H < cy - reach || prop.Y > cy + reach) {
            continue;
        }
        if (far && prop.W == 1 && prop.H == 1 && Mesh_Height(prop.Object.Mesh) < 17.0f) {
            continue; // Too small to be seen
        }
        bool known = false;
        for (int i = 0; i < prop.W * prop.H && !known; i++) {
            const int x = prop.X + i % prop.W, y = prop.Y + i / prop.W;
            known = Debug_Unshroud || Map[(CELL)XY_Cell(x, y)].Is_Mapped(PlayerPtr);
        }
        if (!known) {
            continue;
        }
        TheScene.Objects.push_back(prop.Object);
        if (prop.IsLamp && Scen.IsNight) {
            const float size = 84.0f;
            Decal glow = {prop.Object.X - size / 2, prop.Object.Y - size / 2, size, size, DECAL_GLOW, 150, 0xFF4890FF};
            TheScene.Decals.push_back(glow);
        }
    }
}

void Update_Ground()
{
    static uint32_t last = 0;
    static GroundCell cells[MAP_CELL_TOTAL];
    uint32_t sum = 2166136261U + Scen.Theater + Scen.Look * 16;
    for (CELL cell = 0; cell < MAP_CELL_TOTAL; cell++) {
        CellClass const& c = Map[cell];
        sum = (sum ^ (((uint32_t)(uint16_t)c.TType << 8) | c.TIcon)) * 16777619U;
    }
    if (sum == last) {
        return;
    }
    last = sum;
    Props.clear();
    Paint.clear();
    for (CELL cell = 0; cell < MAP_CELL_TOTAL; cell++) {
        CellClass const& c = Map[cell];
        GroundCell& out = cells[cell];
        out.Kind = GROUND_CLEAR;
        out.Corners = 15;
        if (Scen.Theater == THEATER_INTERIOR && (c.TType == TEMPLATE_NONE || c.TType == TEMPLATE_CLEAR1)) {
            out.Kind = GROUND_WALL; // As in CellClass::Recalc_Attributes().
            continue;
        }
        switch (c.TType) {
        case TEMPLATE_WATER:
        case TEMPLATE_WATER2:
            out.Kind = GROUND_WATER;
            break;
        // The own templates name the corners that belong to the material.
        case TEMPLATE_SHORE01:
            out.Kind = GROUND_WATER;
            out.Corners = c.TIcon & 15;
            break;
        case TEMPLATE_SLOPE01:
            out.Kind = GROUND_CLIFF;
            out.Corners = c.TIcon & 15;
            break;
        case TEMPLATE_ROAD01:
            out.Kind = GROUND_ROAD;
            out.Corners = c.TIcon & 15;
            break;
        case TEMPLATE_ROUGH01:
            out.Kind = GROUND_ROUGH;
            out.Corners = c.TIcon & 15;
            break;
        default:
            break;
        }
        int state;
        if (const int way = Bridge_Of(c.TType, state)) {
            // Below it the river goes on.
            const int along = way == 1 ? c.TIcon % BRIDGE_LENGTH : c.TIcon / BRIDGE_WIDTH;
            out.Kind = GROUND_WATER;
            out.Corners = along == 0 ? (way == 1 ? 10 : 12) : along == BRIDGE_LENGTH - 1 ? (way == 1 ? 5 : 3) : 15;
            if (c.TIcon == 0) {
                const int w = way == 1 ? BRIDGE_LENGTH : BRIDGE_WIDTH, h = way == 1 ? BRIDGE_WIDTH : BRIDGE_LENGTH;
                Add_Prop(Sprite_Of("BRIDGE"), (way - 1) * 3 + state, Cell_X(cell) + w * 0.5f, Cell_Y(cell) + h * 0.5f, 0, w, h);
            }
        }
    }
    if (Is_City()) {
        Fill_Blocks(cells);
        Paint_Streets(cells);
    }
    Set_Ground(cells, Scen.Look);
}

void Add_Decal(float x, float y, float w, float h, int kind, int strength, uint32_t color)
{
    Decal decal = {x, y, w, h, (uint8_t)kind, (uint8_t)strength, color};
    TheScene.Decals.push_back(decal);
}

void Add_Cells()
{
    // Only the surroundings of the view; a margin covers tall or wide things.
    float reach = TheScene.View.Width * 0.75f / CELL_SIZE + 4;
    int cx = (int)(TheScene.View.X / CELL_SIZE), cy = (int)(TheScene.View.Y / CELL_SIZE);
    int x0 = std::max(Map.MapCellX, (int)(cx - reach)), x1 = std::min(Map.MapCellX + Map.MapCellWidth, (int)(cx + reach));
    int y0 = std::max(Map.MapCellY, (int)(cy - reach)), y1 = std::min(Map.MapCellY + Map.MapCellHeight, (int)(cy + reach));
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            CELL cell = XY_Cell(x, y);
            CellClass const& c = Map[cell];
            if (!c.Is_Mapped(PlayerPtr) && !Debug_Unshroud) {
                continue;
            }
            float px = x * CELL_SIZE, py = y * CELL_SIZE;
            if (c.Smudge != SMUDGE_NONE) {
                if (c.Smudge >= SMUDGE_BIB1) {
                    if (c.SmudgeData == 0) {
                        float w = CELL_SIZE * (c.Smudge == SMUDGE_BIB1 ? 4 : c.Smudge == SMUDGE_BIB2 ? 3 : 2);
                        Add_Decal(px - 2, py - 2, w + 4, CELL_SIZE * 2 + 4, DECAL_CONCRETE, 255, 0xFFFFFFFF);
                    }
                } else {
                    bool crater = c.Smudge <= SMUDGE_CRATER6;
                    // No two are alike, and none lies exactly in the middle of its cell.
                    const unsigned luck = ((unsigned)cell * 2654435761u) >> 8;
                    const float size = CELL_SIZE + (float)(luck % 15) - 1.0f;
                    const float sx = px + CELL_SIZE / 2 + (float)((luck >> 5) % 15) - 7.0f, sy = py + CELL_SIZE / 2 + (float)((luck >> 10) % 15) - 7.0f;
                    Add_Decal(sx - size / 2, sy - size / 2, size, size, crater ? DECAL_CRATER : DECAL_SCORCH,
                              std::min(255, 60 + c.SmudgeData * 45), 0xFFFFFFFF);
                }
            }
            if (c.Overlay != OVERLAY_NONE) {
                int sprite = Sprite_Of(OverlayTypeClass::As_Reference(c.Overlay).Graphic_Name());
                float at[5] = {px + CELL_SIZE / 2, py + CELL_SIZE / 2, 0, 0, 0};
                float angle = 0;
                bool ore = c.Overlay >= OVERLAY_GOLD1 && c.Overlay <= OVERLAY_GOLD4;
                bool gems = c.Overlay >= OVERLAY_GEMS1 && c.Overlay <= OVERLAY_GEMS4;
                if (ore || gems) {
                    angle = ((x * 7 + y * 13) & 3) * TURN / 4;
                    Add_Decal(px - 13, py - 13, CELL_SIZE + 26, CELL_SIZE + 26, DECAL_ORE, ore ? c.OverlayData * 20 : 90 + c.OverlayData * 40,
                              ore ? 0xFF0E2438 : 0xFF2A1C24);
                }
                int team = c.Owner != HOUSE_NONE && HouseClass::As_Pointer(c.Owner) != NULL
                               ? Bound((int)HouseClass::As_Pointer(c.Owner)->RemapColor, 0, 14)
                               : 0;
                Add_Frame(sprite, c.OverlayData, at, angle, team, &c);
            }
        }
    }
}

void Update_Sight(float seconds)
{
    float step = std::min(1.0f, seconds * 5.0f);
    for (CELL cell = 0; cell < MAP_CELL_TOTAL; cell++) {
        CellClass const& c = Map[cell];
        float goal = Debug_Unshroud || c.Is_Visible(PlayerPtr) ? 255.0f : c.Is_Mapped(PlayerPtr) ? 190.0f : 0.0f;
        Sight[cell] += (goal - Sight[cell]) * step;
        TheScene.Sight[cell] = (uint8_t)(Sight[cell] + 0.5f);
    }
}

// --- marks on the screen -----------------------------------------------------------------------------------------------

void Add_Bar(float x0, float y0, float x1, float y1, uint32_t color)
{
    Bar bar = {x0, y0, x1, y1, color};
    TheScene.Bars.push_back(bar);
}

void Add_Frame_Lines(float x0, float y0, float x1, float y1, float line, uint32_t color)
{
    Add_Bar(x0, y0, x1, y0 + line, color);
    Add_Bar(x0, y1 - line, x1, y1, color);
    Add_Bar(x0, y0 + line, x0 + line, y1 - line, color);
    Add_Bar(x1 - line, y0 + line, x1, y1 - line, color);
}

void Select_Kind_Of_Tapped(void);

struct Outline
{
    float X, Y, HalfWidth, Up, Down;
};

// Place and size of an object in window pixels.
bool Outline_Of(ObjectClass const* object, Outline& out)
{
    float at[5];
    Position(object, at);
    std::unordered_map<const void*, Track>::iterator it = Tracks.find(object);
    if (it != Tracks.end() && it->second.Seen >= Frame - 1) {
        for (int i = 0; i < 3; i++) {
            at[i] = it->second.Old[i] + (it->second.New[i] - it->second.Old[i]) * Between;
        }
    }
    Shift(object, at);
    float half = 10, high = 9, deep = 6;
    switch (object->What_Am_I()) {
    case RTTI_INFANTRY:
        half = 5;
        high = 13;
        deep = 2;
        break;
    case RTTI_BUILDING: {
        BuildingTypeClass const& type = *((BuildingClass const*)object)->Class;
        half = type.Width() * CELL_SIZE / 2 - 1;
        deep = type.Height() * CELL_SIZE / 2 - 2;
        high = deep + 9;
        break;
    }
    case RTTI_VESSEL:
        half = 15;
        break;
    case RTTI_AIRCRAFT:
        half = 13;
        high = 13;
        break;
    default:
        break;
    }
    if (!World_To_Window(TheScene, at[0], at[1], at[2], out.X, out.Y)) {
        return false;
    }
    float scale = Pixels_Per_Unit(TheScene);
    out.HalfWidth = half * scale;
    out.Up = high * scale;
    out.Down = deep * scale * SIN_PITCH;
    return true;
}

void Add_Marks(ObjectClass* object, float line)
{
    bool selected = object->Is_Selected_By_Player();
    bool hurt = Rule.HealthBarDisplayMode == RulesClass::HB_ALWAYS
                || (Rule.HealthBarDisplayMode == RulesClass::HB_DAMAGED && object->Strength < object->Class_Of().MaxStrength);
    Outline o;
    if (!Can_See(object->Center_Coord())) {
        return; // Not drawn either. Marks would show enemies where nobody has been yet.
    }
    if ((!selected && !hurt) || !object->Is_Techno() || ((TechnoClass*)object)->Is_Cloaked(PlayerPtr) || !Outline_Of(object, o)) {
        return;
    }
    TechnoClass* techno = (TechnoClass*)object;
    float x0 = o.X - o.HalfWidth, x1 = o.X + o.HalfWidth, y0 = o.Y - o.Up, y1 = o.Y + o.Down;
    if (selected) {
        float arm = std::max(4 * line, o.HalfWidth * 0.36f);
        for (int pass = 0; pass < 2; pass++) {
            uint32_t color = pass == 0 ? 0x90000000 : 0xF0FFFFFF;
            float d = pass == 0 ? line : 0;
            for (int corner = 0; corner < 4; corner++) {
                float x = corner & 1 ? x1 : x0, y = corner & 2 ? y1 : y0;
                float sx = corner & 1 ? -1.0f : 1.0f, sy = corner & 2 ? -1.0f : 1.0f;
                Add_Bar(std::min(x, x + sx * arm) + d, std::min(y, y + sy * line) + d, std::max(x, x + sx * arm) + d,
                        std::max(y, y + sy * line) + d, color);
                Add_Bar(std::min(x, x + sx * line) + d, std::min(y, y + sy * arm) + d, std::max(x, x + sx * line) + d,
                        std::max(y, y + sy * arm) + d, color);
            }
        }
    }
    fixed ratio = techno->Health_Ratio();
    float part = std::min(1.0f, (float)techno->Strength / std::max(1, (int)techno->Techno_Type_Class()->MaxStrength));
    uint32_t color = ratio <= Rule.ConditionRed ? 0xFF2828E0 : ratio <= Rule.ConditionYellow ? 0xFF20C8F0 : 0xFF38D058;
    float top = y0 - 5 * line;
    Add_Bar(x0, top, x1, top + 3.4f * line, 0xD0000000);
    Add_Bar(x0 + line * 0.6f, top + line * 0.6f, x0 + line * 0.6f + (x1 - x0 - 1.2f * line) * part, top + 2.8f * line, color);

    // Load of transports and harvesters, ammunition of aircraft.
    int most = techno->Techno_Type_Class()->Max_Pips();
    if (selected && most > 0 && techno->House->Is_Ally(PlayerPtr)) {
        int full = techno->Pip_Count();
        float size = std::min(3.0f * line, (x1 - x0) / most - line * 0.4f);
        for (int i = 0; i < most; i++) {
            float x = x0 + i * (size + line * 0.6f);
            Add_Bar(x, y1 + line, x + size, y1 + line + size, 0xD0000000);
            Add_Bar(x + line * 0.4f, y1 + line * 1.4f, x + size - line * 0.4f, y1 + line * 0.6f + size, i < full ? 0xFF30C8F0 : 0xFF404040);
        }
    }
}

void Add_Placement()
{
    if (Map.CursorSize == NULL || Map.ZoneCell == -1 || Map.PendingObjectPtr == NULL) {
        return;
    }
    SpeedType loco = SPEED_NONE;
    if (Map.PendingObjectPtr->What_Am_I() == RTTI_BUILDING) {
        loco = ((BuildingClass*)Map.PendingObjectPtr)->Class->Speed;
    }
    for (short const* list = Map.CursorSize; *list != REFRESH_EOL; list++) {
        CELL cell = Map.ZoneCell + Map.ZoneOffset + *list;
        if ((unsigned)cell >= MAP_CELL_TOTAL) {
            continue;
        }
        bool good = Map.ProximityCheck && Map[cell].Is_Clear_To_Build(loco);
        Add_Decal(Cell_X(cell) * CELL_SIZE, Cell_Y(cell) * CELL_SIZE, CELL_SIZE, CELL_SIZE, DECAL_MARK, 255, good ? 0xC050E070 : 0xC03038E8);
    }
}

// --- the building buttons ----------------------------------------------------------------------------------------------

std::vector<std::string> Labels; // Names of the lines of the label sheet.

void Read_Labels()
{
    static bool is_read = false;
    if (is_read) {
        return;
    }
    is_read = true;
    const uint8_t* data = (const uint8_t*)MFCD::Retrieve(Translated("LABELS.BIN")); // Only among the own data.
    if (data == NULL) {
        return;
    }
    uint32_t head[3]; // lines, width, height
    memcpy(head, data, sizeof(head));
    for (unsigned i = 0; i < head[0]; i++) {
        const char* name = (const char*)data + sizeof(head) + i * 12;
        Labels.push_back(std::string(name, strnlen(name, 12)));
    }
    Render3D::Set_Labels(data + sizeof(head) + head[0] * 12, head[1], head[2], head[0]);
}

void Add_Part(std::vector<Render3D::Object>& parts, int sprite, unsigned number, float y, float angle, int team)
{
    const SpriteFrame* frame = Get_Frame(sprite, number);
    if (frame != NULL && frame->Mesh != NO_MESH && !(frame->Flags & FRAME_EFFECT)) {
        parts.push_back(New_Object(frame->Mesh, 0, y, 0, frame->Angle / 360.0f * TURN + angle, team));
    }
}

// The pictures for the buttons. They are kept until the colour of the player changes.
std::map<std::string, int> Known;

void Check_Portraits(void)
{
    static int last_team = -1;
    const int team = Bound((int)PlayerPtr->RemapColor, 0, 14);
    if (team != last_team) {
        last_team = team;
        Known.clear();
        Render3D::Forget_Portraits();
    }
}

// The painting of a special weapon. Without it, for example before the browser has it, a model stands for the weapon.
int Portrait_Of(SpecialWeaponType weapon)
{
    static const char* const models[SPC_COUNT] = {"SS", "ATOMICUP", "PDOX", "PARABOMB", "E1", "U2", "IRON", "SPUTNIK"};
    Check_Portraits();
    const std::string key = std::string("*") + SpecialWeaponFile[weapon];
    std::map<std::string, int>::iterator it = Known.find(key);
    if (it != Known.end()) {
        return it->second;
    }
    int number = -1;
    Artwork art;
    if (Artwork_Read(SpecialWeaponFile[weapon], art) && art.Width == Render3D::PORTRAIT_WIDTH && art.Height == Render3D::PORTRAIT_HEIGHT) {
        number = Render3D::Make_Portrait(art.Pixels.data());
    } else {
        const int team = Bound((int)PlayerPtr->RemapColor, 0, 14);
        std::vector<Render3D::Object> parts;
        const float turn = weapon == SPC_SONAR_PULSE || weapon == SPC_SPY_MISSION ? 2.2f : weapon == SPC_PARA_INFANTRY ? 2.6f : 0;
        Add_Part(parts, Side_Sprite(models[weapon], PlayerPtr->ActLike), 0, 0, turn, team);
        if (weapon == SPC_PARA_INFANTRY) {
            Add_Part(parts, Sprite_Of("PARACH"), 5, 0, 0, team);
            if (parts.size() > 1) {
                parts.back().Z = 14;
            }
        }
        number = parts.empty() ? -1 : Render3D::Make_Portrait(parts);
    }
    Known[key] = number;
    return number;
}

int Portrait_Of(TechnoTypeClass const* type)
{
    Check_Portraits();
    const int team = Bound((int)PlayerPtr->RemapColor, 0, 14);
    const std::string name = type->Graphic_Name();
    const HousesType side = PlayerPtr->ActLike;
    const std::string key = name + ((1L << side) & HOUSEF_SOVIET ? "=R" : "");
    std::map<std::string, int>::iterator it = Known.find(key);
    if (it != Known.end()) {
        return it->second;
    }
    std::vector<Render3D::Object> parts;
    const int sprite = Side_Sprite(name, side);
    const RTTIType kind = type->What_Am_I();
    if (sprite >= 0 && kind == RTTI_BUILDINGTYPE) {
        BuildingTypeClass const* building = (BuildingTypeClass const*)type;
        Add_Part(parts, sprite, building->IsWall ? 10 : 0, 0, 0, team);
        if (building->IsTurretEquipped && Frame_Count(sprite) == 3) {
            const SpriteFrame* axis = Get_Frame(sprite, 2);
            Add_Part(parts, sprite, 1, axis->Angle, -0.6f, team);
        }
        if (name == "WEAP") {
            Add_Part(parts, Side_Sprite("WEAP2", side), 0, 0, 0, team);
        }
    } else if (sprite >= 0 && kind == RTTI_INFANTRYTYPE) {
        Add_Part(parts, sprite, 0, 0, 2.6f, team);
    } else if (sprite >= 0) {
        const float turn = 2.2f; // Seen from the front and the side.
        Add_Part(parts, sprite, 0, 0, turn, team);
        if (kind == RTTI_UNITTYPE && (((UnitTypeClass const*)type)->IsTurretEquipped || ((UnitTypeClass const*)type)->IsRadarEquipped)) {
            Add_Part(parts, sprite, 32, 0, turn, team);
        }
    }
    const int number = parts.empty() ? -1 : Render3D::Make_Portrait(parts);
    Known[key] = number;
    return number;
}

int Label_Of(std::string const& name)
{
    Read_Labels();
    const std::vector<std::string>::iterator label = std::find(Labels.begin(), Labels.end(), name);
    return label == Labels.end() ? -1 : (int)(label - Labels.begin());
}

int Label_Of(TechnoTypeClass const* type)
{
    return Label_Of(std::string(type->Graphic_Name()));
}

// Sharp pictures take the place of the small icons of the sidebar, which stay below them for the mouse and as a reserve.
void Add_Cards(const Panel& bar)
{
    typedef SidebarClass::StripClass Strip;
    Read_Labels();
    if (Labels.empty()) {
        return;
    }
    const float kx = bar.Target.W / bar.Source.W, ky = bar.Target.H / bar.Source.H;
    for (int c = 0; c < 2; c++) {
        Strip const& strip = Map.Column[c];
        Card card;
        card.Clip = Render3D::Rect{bar.Target.X + (strip.X - bar.Source.X) * kx, bar.Target.Y + (strip.Y - bar.Source.Y) * ky,
                                   Strip::OBJECT_WIDTH * RESFACTOR * kx + 8 * kx, Strip::MAX_VISIBLE * Strip::OBJECT_HEIGHT * RESFACTOR * ky};
        card.IsEvil = ((1L << PlayerPtr->ActLike) & HOUSEF_SOVIET) != 0;
        for (int i = 0; i < Strip::MAX_VISIBLE + (strip.IsScrolling ? 1 : 0); i++) {
            const int index = i + strip.TopIndex;
            if (index >= strip.BuildableCount) {
                continue;
            }
            const RTTIType kind = strip.Buildables[index].BuildableType;
            const int id = strip.Buildables[index].BuildableID;
            const bool is_special = kind == RTTI_SPECIAL && (unsigned)id < SPC_COUNT;
            TechnoTypeClass const* type = is_special ? NULL : Fetch_Techno_Type(kind, id);
            if (type == NULL && !is_special) {
                continue;
            }
            card.Label = Label_Of(is_special ? std::string(SpecialWeaponFile[id]) : std::string(type->Graphic_Name()));
            if (card.Label < 0) {
                continue;
            }
            card.Portrait = is_special ? Portrait_Of((SpecialWeaponType)id) : Portrait_Of(type);
            card.State = 0;
            card.Done = 1;
            card.IsDark = false;
            if (is_special) {
                SuperClass const& weapon = PlayerPtr->SuperWeapon[id];
                card.Done = (float)weapon.Anim_Stage() / SuperClass::ANIMATION_STAGES;
                card.State = weapon.Is_Ready() ? 1 : weapon.Is_Powered() && PlayerPtr->Power_Fraction() < 1 && !weapon.Is_One_Time() ? 2 : 0;
            } else if (strip.Buildables[index].Factory != -1) {
                FactoryClass* factory = Factories.Raw_Ptr(strip.Buildables[index].Factory);
                if (factory->Has_Completed()) {
                    card.State = 1;
                } else {
                    card.Done = (float)factory->Completion() / FactoryClass::STEP_COUNT;
                    card.State = factory->Is_Building() ? 0 : 2;
                }
            } else {
                // A unit can be ordered while another one is built, see orderlist.h.
                FactoryClass* busy = PlayerPtr->Fetch_Factory(kind);
                card.IsDark = PlayerPtr->Is_Hack_Prevented(kind, id)
                              || (busy != NULL && (kind == RTTI_BUILDINGTYPE || (!busy->Is_Building() && !busy->Has_Completed())));
            }
            float y = (float)(strip.Y + i * Strip::OBJECT_HEIGHT * RESFACTOR);
            if (strip.IsScrolling) {
                y -= (Strip::OBJECT_HEIGHT - strip.Slid) * RESFACTOR;
            }
            card.Target = Render3D::Rect{bar.Target.X + (strip.X + Strip::LEFT_EDGE_OFFSET * RESFACTOR - bar.Source.X) * kx,
                                         bar.Target.Y + (y - bar.Source.Y) * ky, 64 * kx, 48 * ky};
            if (Hud_Ready()) { // A little space between the buttons.
                card.Target = Render3D::Rect{card.Target.X + kx, card.Target.Y + ky, card.Target.W - 2 * kx, card.Target.H - 2 * ky};
            }
            TheScene.Cards.push_back(card);
            if (is_special) {
                Hud_Add_Special(card, id);
            } else {
                Hud_Add_Card(card, type, type->Cost_Of() * PlayerPtr->CostBias, Order_List_Count(kind, id));
            }
        }
    }
}


// --- the picture -------------------------------------------------------------------------------------------------------

Panel New_Panel(float sx, float sy, float sw, float sh, float tx, float ty, float tw, float th, bool clear)
{
    Panel panel = {{sx, sy, sw, sh}, {tx, ty, tw, th}, clear};
    return panel;
}

// Every window shows the same amount of ground at the same zoom, so a wide phone and a
// computer have equal sight in multiplayer.
float View_Cells()
{
    float shape = TheScene.Window.H > 0 ? TheScene.Window.W / TheScene.Window.H : EVEN_SHAPE;
    return ZoomCells * sqrtf(shape / EVEN_SHAPE);
}

float Tactical_Width()
{
    return (float)Map.TacButton.Width;
}

// A wide dialog covers the sidebar on the game screen, so its place in the window stays empty.
bool Is_Sidebar_Covered()
{
    return DialogOpen && DialogArea.X + DialogArea.W > Tactical_Width();
}

// The names of the players and what a spy has seen still come from the classic radar.
bool Is_Classic_Radar()
{
    return Map.IsSidebarActive && (Map.Is_Player_Names() || Map.Spying_On_House());
}

// Fingers need larger targets than a mouse pointer. The column on the right leaves out the radar and grows instead, the
// radar gets a place on the map, and round buttons take over from the tabs. Sizes are in millimetres times "unit".
const float COLUMN_TOP = 148; // First line of the screen below the radar: repair, sell, map.

void Lay_Out_For_Fingers(float W, float H, float unit, Video3DLayout& layout)
{
    Hud_Place.Radar = Hud_Place.Chart = Render3D::Rect{0, 0, 0, 0};
    const float full_h = (float)SeenBuff.Get_Height(), left = Tactical_Width(), side = SeenBuff.Get_Width() - left, top = (float)Map.TacPixelY;
    const float s = std::min(W / SeenBuff.Get_Width(), H / full_h);
    TouchPlace& place = Touch_Place;
    const float head = 9.5f * unit;
    const float k = std::min(38 * unit / 160, (H - head) / (full_h - COLUMN_TOP));
    const bool is_folded = Touch_Bar_Is_Folded(), is_sharp = Hud_Ready();
    const float column = side > 0 && !is_folded ? side * k : 0, view_w = W - column;
    place.Unit = unit;
    place.Right = view_w;
    place.Bottom = H;
    place.MenuX = W - head * 0.55f;
    place.MenuY = head * 0.5f;
    place.Step = std::min(11.5f * unit, std::min(view_w / 8.2f, H / 5.4f));
    TheScene.Window = Render3D::Rect{0, 0, view_w, H};
    layout.Areas.push_back(New_Panel(0, top, left, full_h - top, 0, 0, view_w, H, true));

    // Messages and the names of things keep clear of the buttons on the left.
    const float margin = place.Step * 1.1f;
    int help[4];
    const bool has_name = !DialogOpen && column > 0 && Map.Get_Side_Help(help);
    if (!DialogOpen) {
        const float h = (has_name ? (float)help[1] : full_h) - top, m = std::max(s, std::min(1.25f * s, (view_w - margin) / left));
        layout.Panels.push_back(New_Panel(0, top, left, h, margin, 0, left * m, h * m, true));
    }
    // Money, left of the menu button.
    if (is_sharp) {
        const float w = std::min(30 * unit, std::max(column, 30 * unit) - head * 1.1f), h = head * 0.66f;
        Hud_Place.Head = Render3D::Rect{W - head * 1.1f - w, (head - h) / 2, w, h};
    } else {
        const float coin = std::min(head * 0.62f / 16, (std::max(column, 36 * unit) - head * 1.1f) / 160);
        layout.Panels.push_back(New_Panel(320, 0, 160, top, W - head * 1.1f - 160 * coin, (head - top * coin) / 2, 160 * coin, top * coin, false));
    }

    float below = side > 0 ? 0 : head;
    if (side > 0 && is_folded) {
        below = head;
    } else if (side > 0) {
        Panel bar = New_Panel(left, COLUMN_TOP, side, full_h - COLUMN_TOP, view_w, H - (full_h - COLUMN_TOP) * k, column, (full_h - COLUMN_TOP) * k, false);
        if (!is_sharp && !Is_Sidebar_Covered()) {
            layout.Panels.push_back(bar);
        }
        layout.Areas.push_back(bar);
        if (is_sharp ? Is_Classic_Radar() && !Is_Sidebar_Covered() : Map.Is_Radar_Active() && !Is_Sidebar_Covered()) {
            const float r = 24 * unit / 160;
            Panel radar = New_Panel(left, top, side, COLUMN_TOP - top, view_w - side * r, 0, side * r, (COLUMN_TOP - top) * r, false);
            Hud_Place.Radar = radar.Target;
            layout.Panels.push_back(radar);
            layout.Areas.push_back(radar);
            below = radar.Target.H;
        }
        if (has_name && !is_sharp) {
            const float x0 = (float)help[0], y0 = (float)help[1], w = left - x0, h = (float)help[3] - y0, n = s * 1.2f;
            layout.Panels.push_back(New_Panel(x0, y0, w, h, view_w - w * n, bar.Target.Y + (y0 - COLUMN_TOP) * k, w * n, h * n, true));
        }
    } else if (Options.ToggleSidebar && !is_sharp) {
        const float r = 34 * unit / 160;
        Panel tab = New_Panel(480, 0, 160, top, W - 160 * r, head, 160 * r, top * r, false);
        layout.Panels.push_back(tab);
        layout.Areas.push_back(tab);
        layout.Areas.back().Target.H = 7 * unit;
        below = head + 7 * unit;
    }
    if (is_sharp && Hud_Place.Radar.W <= 0) {
        // The small map: above the building buttons where a tablet has room, otherwise in the upper right corner of the
        // battlefield. There it begins below the money, unless that fits above the building buttons.
        const float edge = 1.4f * unit, room = H - (full_h - COLUMN_TOP) * k - head - edge;
        if (column > 0 && room >= 18 * unit) {
            Hud_Place.Radar = Hud_Place.Chart = Mini_Map_Fit(Render3D::Rect{view_w + edge, head, column - 2 * edge, room}, 0);
        } else {
            const float top_edge = column <= 0 || Hud_Place.Head.X < view_w - edge ? head + edge * 0.5f : edge;
            const float low = H - 2.3f * place.Step; // The buttons at the right begin here.
            // Beside the open building list the battlefield is narrow, the small map must not cover what happens there.
            const float size = std::min((column > 0 ? 15 : 24) * unit, low - top_edge);
            Hud_Place.Radar = Hud_Place.Chart = Mini_Map_Fit(Render3D::Rect{view_w - edge - size, top_edge, size, size}, 1);
        }
    }
    if (Scen.MissionTimer.Is_Active() && !is_sharp) {
        const float r = 24 * unit / 160;
        layout.Panels.push_back(New_Panel(160, 0, 160, top, view_w - 160 * r, below, 160 * r, top * r, false));
    }
}

// A mouse pointer is exact, so the battlefield gets the space: a slim column with money, radar, building buttons and an info
// field on the right, everything else as small buttons at the edges of the map. The keys stand on the buttons.
void Lay_Out_For_Mouse(float W, float H, float density, Video3DLayout& layout)
{
    const float full_w = (float)SeenBuff.Get_Width(), full_h = (float)SeenBuff.Get_Height();
    const float left = Tactical_Width(), side = full_w - left, top = (float)Map.TacPixelY;
    const float fit = std::min(W / full_w, H / full_h), k = fit * 0.82f;
    const float unit = std::max(fit / 2.7f, 0.8f * density); // Letters and buttons stay readable in a small window.
    const float column = side * k, view_w = W - column, head = side > 0 ? 50 * unit : 0;
    HudPlace& place = Hud_Place;
    place.Chart = Render3D::Rect{0, 0, 0, 0};
    place.Unit = unit;
    place.View = Render3D::Rect{0, 0, view_w, H};
    place.Menu = Render3D::Rect{10 * unit, 10 * unit, 84 * unit, 44 * unit};
    place.Fill = Render3D::Rect{100 * unit, 10 * unit, Video_Can_Fill_Screen() ? 44 * unit : 0, 44 * unit};
    TheScene.Window = place.View;
    Touch_Place.Right = view_w;
    Touch_Place.Bottom = H;
    layout.Areas.push_back(New_Panel(0, top, left, full_h - top, 0, 0, view_w, H, true));
    if (!DialogOpen) {
        layout.Panels.push_back(New_Panel(0, top, left, full_h - top, 0, 0, left * fit, (full_h - top) * fit, true));
    }
    Panel menu = New_Panel(0, 0, 160, top, place.Menu.X, place.Menu.Y, place.Menu.W, place.Menu.H, false);
    layout.Areas.push_back(menu);
    if (side > 0) {
        place.Head = Render3D::Rect{view_w, 0, column, head};
        Panel bar = New_Panel(left, top, side, full_h - top, view_w, head, column, (full_h - top) * k, false);
        if (Is_Classic_Radar() && !Is_Sidebar_Covered()) {
            layout.Panels.push_back(New_Panel(left, top, side, COLUMN_TOP - top, view_w, head, column, (COLUMN_TOP - top) * k, false));
        }
        layout.Areas.push_back(bar);
        const float end = head + bar.Target.H;
        place.Radar = Render3D::Rect{view_w, head, column, (COLUMN_TOP - top) * k};
        place.Info = Render3D::Rect{view_w, end, column, std::max(0.0f, H - end)};
        if (!Is_Classic_Radar()) {
            const float rim = 6 * unit;
            place.Chart = Mini_Map_Fit(Render3D::Rect{place.Radar.X + rim, place.Radar.Y + rim, column - 2 * rim, place.Radar.H - 2 * rim}, 0);
        }
    } else {
        const float w = 300 * unit;
        place.Head = Render3D::Rect{W - w, 0, w, 50 * unit};
        place.Radar = place.Info = Render3D::Rect{0, 0, 0, 0};
        if (Options.ToggleSidebar) {
            place.Radar = Render3D::Rect{W - w, 50 * unit, w, 38 * unit}; // Opens the sidebar.
            layout.Areas.push_back(New_Panel(480, 0, 160, top, place.Radar.X, place.Radar.Y, w, place.Radar.H, false));
        }
        const float rim = 6 * unit;
        place.Chart = Mini_Map_Fit(Render3D::Rect{W - w + rim, place.Radar.Y + place.Radar.H + 2 * rim, w - 2 * rim, w * 0.85f}, 1);
    }
    layout.Areas.push_back(New_Panel(0, 0, left, 1, 0, 0, view_w, 2, true)); // The edge that scrolls the map.
}

// The dialog in the middle, as large as it fits.
void Add_Dialog(float W, float H, bool large, Video3DLayout& layout)
{
    const Render3D::Rect& d = DialogArea;
    float s = std::min(W / SeenBuff.Get_Width(), H / SeenBuff.Get_Height());
    if (large && d.W > 0 && d.H > 0) {
        s = std::max(s, std::min(2.4f * s, std::min(W * 0.98f / d.W, H * 0.97f / d.H)));
    }
    Panel box = New_Panel(d.X, d.Y, d.W, d.H, (W - d.W * s) / 2, (H - d.H * s) / 2, d.W * s, d.H * s, false);
    layout.Panels.push_back(box);
    layout.Areas.push_back(box);
}

void Lay_Out(int width, int height, Video3DLayout& layout)
{
    const float W = (float)width, H = (float)height;
    const float full_w = (float)SeenBuff.Get_Width(), full_h = (float)SeenBuff.Get_Height();
    float fit = std::min(W / full_w, H / full_h);
    if (!Battle) {
        // Menus: the whole screen in the middle.
        Panel all = New_Panel(0, 0, full_w, full_h, (W - full_w * fit) / 2, (H - full_h * fit) / 2, full_w * fit, full_h * fit, false);
        layout.Panels.push_back(all);
        layout.Areas.push_back(all);
        if (DialogOpen && Touch_Is_Used) {
            Add_Dialog(W, H, true, layout);
        }
        return;
    }
    if (Touch_Is_Used) {
        int w, h;
        float unit;
        Get_Window_Pixels(w, h, unit);
        Lay_Out_For_Fingers(W, H, unit, layout);
        if (DialogOpen) {
            Add_Dialog(W, H, true, layout);
        }
        return;
    }

    if (Hud_Ready()) {
        float px, py;
        Window_To_Pixels(99, 99, px, py);
        Lay_Out_For_Mouse(W, H, px / 99.5f, layout);
        if (DialogOpen) {
            Add_Dialog(W, H, false, layout);
        }
        return;
    }

    // Battle: sidebar and tabs keep their size at the edges, the map takes all the space in between.
    const float s = fit;
    const float left = Tactical_Width(), side = full_w - left, top = (float)Map.TacPixelY;
    const float view_w = W - side * s;
    TheScene.Window = Render3D::Rect{0, 0, view_w, H};
    layout.Areas.push_back(New_Panel(0, top, left, full_h - top, 0, top * s, view_w, H - top * s, true));
    int help[4];
    if (DialogOpen) {
        // The map's part of the surface holds the dialog, which is shown once in the middle below.
    } else if (Map.Get_Side_Help(help)) {
        // The name of a building icon stays beside the sidebar, everything else on the left.
        const float x0 = (float)help[0], y0 = (float)help[1], x1 = (float)help[2], y1 = (float)help[3];
        const float parts[4][4] = {{0, top, left, y0}, {0, y1, left, full_h}, {0, y0, x0, y1}, {x1, y0, left, y1}};
        for (int i = 0; i < 4; i++) {
            const float* p = parts[i];
            if (p[2] > p[0] && p[3] > p[1]) {
                layout.Panels.push_back(New_Panel(p[0], p[1], p[2] - p[0], p[3] - p[1], p[0] * s, p[1] * s, (p[2] - p[0]) * s, (p[3] - p[1]) * s, true));
            }
        }
        layout.Panels.push_back(New_Panel(x0, y0, x1 - x0, y1 - y0, view_w - (left - x0) * s, y0 * s, (x1 - x0) * s, (y1 - y0) * s, true));
    } else {
        layout.Panels.push_back(New_Panel(0, top, left, full_h - top, 0, top * s, left * s, (full_h - top) * s, true));
    }
    Panel options = New_Panel(0, 0, 160, top, 0, 0, 160 * s, top * s, false);
    Panel money = New_Panel(320, 0, 160, top, W - 320 * s, 0, 160 * s, top * s, false);
    Panel tab = New_Panel(480, 0, 160, top, W - 160 * s, 0, 160 * s, top * s, false);
    if (Scen.MissionTimer.Is_Active()) {
        layout.Panels.push_back(New_Panel(160, 0, 160, top, W - 480 * s, 0, 160 * s, top * s, false));
    }
    const Panel* tabs[3] = {&options, &money, &tab};
    for (int i = 0; i < 3; i++) {
        layout.Panels.push_back(*tabs[i]);
        layout.Areas.push_back(*tabs[i]);
    }
    if (side > 0) {
        Panel bar = New_Panel(left, top, side, full_h - top, view_w, top * s, side * s, H - top * s, false);
        bar.Target.H = (full_h - top) * s;
        layout.Panels.push_back(bar);
        layout.Areas.push_back(bar);
    }
    if (DialogOpen) {
        Add_Dialog(W, H, false, layout);
    }
}

int Right_Edge()
{
    return (Map.MapCellX + Map.MapCellWidth) * CELL_LEPTON_W;
}

// The engine knows only views within the map. Any other way of moving there leaves the right edge or keeps it in view.
int Beyond_At(COORDINATE corner)
{
    return (int)Coord_X(corner) + Map.TacLeptonWidth >= Right_Edge() ? Beyond : 0;
}

// The small map and the money cover the battlefield on its right side. The view may go so far past the edge of the map that
// all of the land comes out beside them, and no further. 0 where they have a column of their own.
int Room_Beyond()
{
    const Render3D::Rect* covers[3] = {&Hud_Place.Head, &Hud_Place.Radar, &Hud_Place.Chart};
    const Render3D::Rect& window = TheScene.Window;
    const float gap = window.H * 0.015f, old = TheScene.View.Width;
    float room = 0;
    TheScene.View.Width = View_Cells() * CELL_SIZE;
    for (int i = 0; i < 3; i++) {
        const Render3D::Rect& cover = *covers[i];
        float x, y;
        // Lower on the screen is closer to the eye, so the lower left corner needs the most.
        if (cover.W > 0 && cover.X < window.X + window.W && Window_To_Ground(TheScene, cover.X - gap, cover.Y + cover.H, x, y)) {
            room = std::max(room, Map.TacLeptonWidth / 2 - (x - TheScene.View.X) / UNITS);
        }
    }
    TheScene.View.Width = old;
    return (int)room;
}

// Shows this many cells. The point so many pixels from the middle of the view keeps its place.
void Zoom_Around(float cells, float dx, float dy)
{
    const float before = View_Cells();
    ZoomCells = cells;
    const float gain = (before - View_Cells()) * CELL_LEPTON_W / std::max(1.0f, TheScene.Window.W);
    Scene3D_Fit_View((int)Coord_X(Map.DesiredTacticalCoord) + Beyond_At(Map.DesiredTacticalCoord) + Map.TacLeptonWidth / 2 + (int)lroundf(dx * gain),
                     (int)Coord_Y(Map.DesiredTacticalCoord) + Map.TacLeptonHeight / 2 + (int)lroundf(dy * gain / SIN_PITCH));
}

// The engine moves the view with its next full redraw. Zooming and panning in the meantime need the new place at once.
void Look_From(int x, int y)
{
    ScenarioInit++;
    Map.Set_Tactical_Position(XY_Coord(x, y));
    ScenarioInit--;
}

// The same for any place, kept in the bounds of the view.
void Look_From_Within(int x, int y)
{
    const int last = Right_Edge() - Map.TacLeptonWidth;
    Beyond = x > last ? std::min(x - last, Room_Beyond()) : 0;
    Look_From(Bound(x, Map.MapCellX * CELL_LEPTON_W, last),
              Bound(y, Map.MapCellY * CELL_LEPTON_H, (Map.MapCellY + Map.MapCellHeight) * CELL_LEPTON_H - (int)Map.TacLeptonHeight));
}

// IRONSIGNAL_MAPSHOT, for the previews of the lobby: only the land of the whole map, without a side or a panel. The places
// of its corners in the window go to the output, so that lobby/mapimages.py can cut the picture out.
bool Is_Map_Shot()
{
    static bool const wanted = Quick_Start_Is_Unattended() && getenv("IRONSIGNAL_MAPSHOT") != NULL;
    return wanted;
}

void Look_At_Whole_Map(int width, int height)
{
    const Render3D::Rect& map = TheScene.Map;
    TheScene.Window = Render3D::Rect{0, 0, (float)width, (float)height};
    TheScene.View = Camera{map.X + map.W / 2, map.Y + map.H / 2, map.W};
    float corners[8];
    for (int round = 0; round < 40; round++) {
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (int i = 0; i < 4; i++) {
            float& x = corners[i * 2];
            float& y = corners[i * 2 + 1];
            World_To_Window(TheScene, map.X + (i & 1 ? map.W : 0), map.Y + (i & 2 ? map.H : 0), 0, x, y);
            x0 = std::min(x0, x);
            x1 = std::max(x1, x);
            y0 = std::min(y0, y);
            y1 = std::max(y1, y);
        }
        TheScene.View.Y += ((y0 + y1) / 2 - height / 2.0f) * TheScene.View.Width / width;
        TheScene.View.Width *= std::max((x1 - x0) / width, (y1 - y0) / height) * 1.02f;
    }
    Debug_Unshroud = true;
    std::fill(Sight, Sight + MAP_CELL_TOTAL, 255.0f);
    static int pictures = 0;
    if (++pictures == 3) { // By now the window shows it.
        printf("MAPSHOT");
        for (int i = 0; i < 8; i++) {
            printf(" %.2f", corners[i]);
        }
        printf("\n");
        fflush(stdout);
    }
}

Scene* Picture(int width, int height, Video3DLayout& layout)
{
    static double last = 0;
    double now = Now();
    float seconds = (float)std::min(0.25, now - last);
    last = now;

    if (Battle && PlayerPtr == NULL) {
        Battle = false;
    }
    Lay_Out(width, height, layout);
    if (!Battle) {
        return NULL;
    }
    Update_Clock(now);
    if (fabsf(ZoomGoal - ZoomCells) > 0.01f) {
        Zoom_Around(ZoomCells + (ZoomGoal - ZoomCells) * std::min(1.0f, seconds * ZoomSpeed), ZoomX, ZoomY);
    }
    static float last_w = 0, last_h = 0;
    if (last_w != TheScene.Window.W || last_h != TheScene.Window.H) {
        last_w = TheScene.Window.W;
        last_h = TheScene.Window.H;
        Scene3D_Fit_View();
    }

    TheScene.Time = now;
    Set_Detail(Scene3D_Used_Detail());
    TheScene.Look = Scen.Look;
    TheScene.IsNight = Scen.IsNight;
    TheScene.Theater = Scen.Theater == THEATER_SNOW ? 1 : Scen.Theater == THEATER_INTERIOR ? 2 : 0;
    TheScene.Map = Render3D::Rect{Map.MapCellX * CELL_SIZE, Map.MapCellY * CELL_SIZE, Map.MapCellWidth * CELL_SIZE, Map.MapCellHeight * CELL_SIZE};
    TheScene.View.X = (Coord_X(Map.TacticalCoord) + Beyond_At(Map.TacticalCoord) + Map.TacLeptonWidth * 0.5f) * UNITS;
    TheScene.View.Y = (Coord_Y(Map.TacticalCoord) + Map.TacLeptonHeight * 0.5f) * UNITS;
    TheScene.View.Width = View_Cells() * CELL_SIZE;
    if (ChronalVortex.Is_Active()) {
        TheScene.View.X += sinf((float)now * 40) * 0.4f;
    }
    if (Is_Map_Shot()) {
        Look_At_Whole_Map(width, height);
    }
    TheScene.Objects.clear();
    TheScene.Effects.clear();
    TheScene.Decals.clear();
    TheScene.Dusts.clear();
    TheScene.Beams.clear();
    TheScene.Plumes.clear();
    TheScene.Bars.clear();
    TheScene.Cards.clear();
    Hud_Begin(TheScene);
    TheScene.Chart.Target = Render3D::Rect{0, 0, 0, 0};
    TheScene.ChartInk.clear();
    Mini_Map_Hide();
    TheScene.CardLayer = TheScene.InkLayer = (int)layout.Panels.size() - (DialogOpen ? 1 : 0);
    // The panel with the building icons. With the sharp interface the classic one is not shown.
    const std::vector<Panel>& places = Hud_Ready() ? layout.Areas : layout.Panels;
    for (size_t i = 0; i < places.size() && !(Hud_Ready() && Is_Sidebar_Covered()); i++) {
        const Render3D::Rect& part = places[i].Source;
        if (part.X >= Tactical_Width() && part.Y < Map.Column[0].Y && part.Y + part.H > Map.Column[0].Y && !(DialogOpen && i + 1 == places.size())) {
            if (Hud_Ready()) {
                // Only what is below the radar.
                const float k = places[i].Target.H / part.H, skip = std::max(0.0f, COLUMN_TOP - part.Y);
                Panel shelf = places[i];
                shelf.Source.Y += skip;
                shelf.Source.H -= skip;
                shelf.Target.Y += skip * k;
                shelf.Target.H -= skip * k;
                Hud_Draw_Shelf(shelf.Source, shelf.Target);
                Add_Cards(shelf);
            } else {
                Add_Cards(places[i]);
                TheScene.CardLayer = (int)i + 1;
            }
            break;
        }
    }

    Update_Ground();
    Update_Sight(seconds);
    Add_Cells();
    Add_Props();
    Add_Traces();
    int index;
    for (index = 0; index < Terrains.Count(); index++) {
        TerrainClass* p = Terrains.Ptr(index);
        if (!p->IsInLimbo && Can_See(p->Center_Coord())) {
            Add_Terrain(p);
        }
    }
    if (Is_Map_Shot()) {
        for (index = 0; index < Buildings.Count(); index++) {
            if (Buildings.Ptr(index)->Owner() == HOUSE_NEUTRAL) { // Oil derricks and hospitals belong to the map.
                Add_Building(Buildings.Ptr(index));
            }
        }
        layout.Panels.clear();
        layout.Areas.clear();
        TheScene.Rain = TheScene.Wet = 0;
        return &TheScene;
    }
    for (index = 0; index < Buildings.Count(); index++) {
        BuildingClass* p = Buildings.Ptr(index);
        if (!p->IsInLimbo && Can_See(p->Center_Coord())) {
            Add_Building(p);
        }
    }
    Make_Room(seconds);
    for (index = 0; index < Units.Count(); index++) {
        UnitClass* p = Units.Ptr(index);
        if (!p->IsInLimbo && Can_See(p->Center_Coord())) {
            Add_Unit(p);
        }
    }
    for (index = 0; index < Infantry.Count(); index++) {
        InfantryClass* p = Infantry.Ptr(index);
        if (!p->IsInLimbo && Can_See(p->Center_Coord())) {
            Add_Infantry(p);
        }
    }
    for (index = 0; index < Vessels.Count(); index++) {
        VesselClass* p = Vessels.Ptr(index);
        if (!p->IsInLimbo && Can_See(p->Center_Coord())) {
            Add_Vessel(p);
        }
    }
    for (index = 0; index < Aircraft.Count(); index++) {
        AircraftClass* p = Aircraft.Ptr(index);
        if (!p->IsInLimbo && Can_See(p->Center_Coord())) {
            Add_Aircraft(p);
        }
    }
    for (index = 0; index < Bullets.Count(); index++) {
        BulletClass* p = Bullets.Ptr(index);
        if (!p->IsInLimbo && Can_See(p->Center_Coord())) {
            Add_Bullet(p);
        }
    }
    for (index = 0; index < Anims.Count(); index++) {
        AnimClass* p = Anims.Ptr(index);
        if (!p->IsInLimbo && Can_See(p->Center_Coord())) {
            Add_Anim(p);
        }
    }
    Add_Remains();
    Update_Weather(seconds);
    Add_Placement();

    float line = std::max(1.0f, floorf(height / 540.0f + 0.5f));
    if (Touch_Is_Used) {
        line = std::max(line, floorf(Touch_Place.Unit * 0.16f + 0.5f)); // Small screens need stronger marks.
    }
    for (index = 0; index < Buildings.Count(); index++) {
        Add_Marks(Buildings.Ptr(index), line);
    }
    for (index = 0; index < Units.Count(); index++) {
        Add_Marks(Units.Ptr(index), line);
    }
    for (index = 0; index < Infantry.Count(); index++) {
        Add_Marks(Infantry.Ptr(index), line);
    }
    for (index = 0; index < Vessels.Count(); index++) {
        Add_Marks(Vessels.Ptr(index), line);
    }
    for (index = 0; index < Aircraft.Count(); index++) {
        Add_Marks(Aircraft.Ptr(index), line);
    }
    int band[4];
    if (Map.Get_Band(band)) {
        float x0, y0, x1, y1;
        Video3D_Layout = layout;
        Video3D_To_Window((float)band[0] + Map.TacPixelX, (float)band[1] + Map.TacPixelY, x0, y0);
        Video3D_To_Window((float)band[2] + Map.TacPixelX, (float)band[3] + Map.TacPixelY, x1, y1);
        if (x0 > x1) {
            std::swap(x0, x1);
        }
        if (y0 > y1) {
            std::swap(y0, y1);
        }
        Add_Bar(x0, y0, x1, y1, 0x20FFFFFF);
        Add_Frame_Lines(x0, y0, x1, y1, line, 0xE0FFFFFF);
    }
    if (Hud_Ready()) {
        Hud_Draw_Head(Hud_Place.Head);
        if (Is_Sidebar_Covered() && Map.IsSidebarActive && !(Touch_Is_Used && Touch_Bar_Is_Folded())) {
            const float x = TheScene.Window.W, y = Touch_Is_Used ? Touch_Place.MenuY * 2 : Hud_Place.Head.H;
            Hud_Plate(Render3D::Rect{x, y, width - x, height - y}, 6);
        }
    }
    if (DialogOpen || Sheet_Is_Open()) {
        Touch_Bar_Hide();
        return &TheScene;
    }
    Select_Kind_Of_Tapped();
    Touch_Bar_Draw(seconds);
    if (Hud_Ready()) {
        Video3D_Layout = layout;
        if (Touch_Is_Used) {
            const float unit = Touch_Place.Unit, start = Touch_Place.Step * 1.15f;
            Hud_Draw_Chart(Hud_Place.Chart, std::max(1.0f, 0.17f * unit), seconds);
            const bool is_beside = Hud_Place.Radar.W > 0 && Hud_Place.Radar.X < Touch_Place.Right; // The small map lies on the battlefield.
            const float right = is_beside ? Hud_Place.Radar.X : std::min(Touch_Place.Right, Hud_Place.Head.X);
            const float top = Training_Draw(Render3D::Rect{start, unit, std::min(right, Hud_Place.Head.X) - unit - start, 0}, 3.2f * unit, seconds);
            Hud_Draw_Texts(start, top, right - 2 * unit, 3.4f * unit);
            float x, y, radius;
            const bool is_open = Touch_Bar_Place("stop", x, y, radius); // The rare orders have a row of their own.
            const float low = Touch_Place.Bottom - Touch_Place.Step * (is_open ? 2.25f : 1.2f);
            float free = Touch_Place.Right - start - Touch_Place.Step * 1.15f;
            if (is_beside && Hud_Place.Radar.Y + Hud_Place.Radar.H > low - 3.4f * unit * 4.3f) { // Room for three lines.
                free = std::min(free, Hud_Place.Radar.X - unit - start);
            }
            Hud_Draw_Hints(start + free / 2, low, free, 3.4f * unit);
        } else {
            const float unit = Hud_Place.Unit, start = Hud_Place.Fill.X + Hud_Place.Fill.W + 14 * unit;
            Hud_Draw_Desk(Portrait_Of, Label_Of);
            Hud_Draw_Chart(Hud_Place.Chart, std::max(1.0f, unit), seconds);
            const float top = Training_Draw(Render3D::Rect{start, 10 * unit, Hud_Place.View.W - 14 * unit - start, 0}, 26 * unit, seconds);
            Hud_Draw_Texts(start, top, Hud_Place.View.W - 14 * unit, 26 * unit);
            Hud_Draw_Hints(Hud_Place.View.W / 2, Hud_Place.View.H - 100 * unit, Hud_Place.View.W * 0.94f, 24 * unit);
        }
    }
    return &TheScene;
}

void Zoom_By(float factor, float x, float y)
{
    ZoomGoal = std::max(NEAREST, std::min(FARTHEST, ZoomGoal / factor));
    // Follows the fingers at once.
    Zoom_Around(ZoomGoal, x - TheScene.Window.X - TheScene.Window.W / 2, y - TheScene.Window.Y - TheScene.Window.H / 2);
}

bool Placing()
{
    return Map.PendingObject != NULL || Map.IsTargettingMode != SPC_NONE;
}

template <class T> void Select_Kind(TFixedIHeapClass<T>& heap, ObjectClass const* like, float right, float bottom)
{
    for (int index = 0; index < heap.Count(); index++) {
        T* object = heap.Ptr(index);
        Outline o;
        if (!object->IsInLimbo && object->House->IsPlayerControl && &object->Class_Of() == &like->Class_Of() && Outline_Of(object, o)
            && o.X >= 0 && o.X < right && o.Y >= 0 && o.Y < bottom && !object->Is_Selected_By_Player()) {
            object->Select();
        }
    }
}

// Two taps on an own unit select all of its kind in view. The click of the first tap may still wait in the queue of the
// game, so this happens as soon as that click has selected the unit.
TARGET KindOf = TARGET_NONE;
double KindSince = 0;

bool Double_Tap(float px, float py)
{
    float x, y;
    if (Placing() || Map.IsRepairMode || Map.IsSellMode) {
        return false;
    }
    Video3D_To_Game(px, py, x, y);
    ObjectClass* object = Scene3D_Object_At((int)x, (int)y);
    if (object == NULL || !object->Is_Foot() || !((FootClass*)object)->House->IsPlayerControl) {
        return false;
    }
    // A second tap on something that can deploy or unload is an order.
    if (((FootClass*)object)->Techno_Type_Class()->Max_Passengers() > 0
        || (object->What_Am_I() == RTTI_UNIT && *(UnitClass*)object == UNIT_MCV)
        || (object->Is_Selected_By_Player() && object->What_Action(object) == ACTION_SELF)) {
        return false;
    }
    KindOf = object->As_Target();
    KindSince = Now();
    return true;
}

void Select_Kind_Of_Tapped(void)
{
    if (KindOf == TARGET_NONE) {
        return;
    }
    ObjectClass* object = As_Object(KindOf);
    if (object == NULL || Now() - KindSince > 1.5) {
        KindOf = TARGET_NONE;
    } else if (object->Is_Selected_By_Player()) {
        KindOf = TARGET_NONE;
        AllowVoice = false; // The first one has answered.
        Select_Kind(Units, object, Touch_Place.Right, Touch_Place.Bottom);
        Select_Kind(Infantry, object, Touch_Place.Right, Touch_Place.Bottom);
        Select_Kind(Vessels, object, Touch_Place.Right, Touch_Place.Bottom);
        Select_Kind(Aircraft, object, Touch_Place.Right, Touch_Place.Bottom);
        AllowVoice = true;
    }
}

// During a battle only a dialog shows text of the old screen; the rest is drawn by the interface itself.
void Letters(uint8_t* pixels, int width, int height, int pitch, const uint8_t* palette, const Video3DLayout& layout, std::vector<Render3D::InkVertex>& ink)
{
    if (!Battle) {
        Sharp_Text_Replace(pixels, width, height, pitch, palette, layout.Panels, ink);
    } else if (DialogOpen && !layout.Panels.empty()) {
        Sharp_Text_Replace(pixels, width, height, pitch, palette, std::vector<Panel>(1, layout.Panels.back()), ink);
    }
    Sheet_Draw(ink, Battle);
    Test_Talk();
}

const Video3DGame Game = {Picture, Scene3D_Pan, Zoom_By, Scene3D_Scroll_Speed, Placing, Touch_Bar_Finger, Touch_Bar_Framing, Double_Tap, Hud_Mouse, Sheet_Is_Open, Letters};
} // namespace

void Scene3D_Init(void)
{
    if (Available || getenv("IRONSIGNAL_2D") != NULL) {
        return;
    }
    // Beside the other data. The current directory is another one on Android.
    const std::string places[3] = {"models.bin", Paths.Concatenate_Paths(Paths.Program_Path(), "models.bin"),
                                   Paths.Concatenate_Paths(Paths.Data_Path(), "models.bin")};
    RawFileClass file;
    for (int i = 0; i < 3 && !file.Is_Available(); i++) {
        file.Set_Name(places[i].c_str());
    }
    if (!file.Is_Available()) {
        DBG_WARN("models.bin is missing, using the flat view");
        Video3D_Problem = "models.bin is missing";
        return;
    }
    int size = file.Size();
    std::vector<char> data(size);
    if (file.Read(data.data(), size) == size && Load_Models(data.data(), size)) {
        Available = true;
        Video3D_Game = &Game;
        Sharp_Text_Init();
    } else {
        DBG_ERROR("models.bin is damaged");
        Video3D_Problem = "models.bin is damaged";
    }
}

bool Scene3D_Active(void)
{
    return Available && Video3D_Active;
}

void Scene3D_Show(bool battle)
{
    if (battle && !Battle) {
        memset(Sight, 0, sizeof(Sight));
        Tracks.clear();
        LastFrame = -1;
    }
    static bool is_first = true;
    if (battle && is_first) {
        // Soldiers are tiny on a phone at the usual start. Whoever wants another zoom keeps it for the next battles.
        is_first = false;
        int w, h;
        float unit;
        Get_Window_Pixels(w, h, unit);
        if (Touch_Is_Used && std::min(w, h) < 90 * unit) {
            ZoomCells = ZoomGoal = PHONE_START;
            Scene3D_Fit_View();
        }
    }
    if (ZoomBefore > 0) { // Before the next battle looks for its first place.
        ZoomCells = ZoomGoal = ZoomBefore;
        ZoomBefore = 0;
        ZoomSpeed = 12.0f;
        Scene3D_Fit_View();
    }
    Battle = battle;
    DialogOpen = false;
}

bool Scene3D_Shows_Battle(void)
{
    return Battle;
}

void Scene3D_Close_Dialog(void)
{
    DialogOpen = false;
}

void Scene3D_Dialog(int x, int y, int w, int h)
{
    DialogOpen = true;
    DialogArea = Render3D::Rect{(float)x, (float)y, (float)w, (float)h};
}

void Scene3D_Fit_View(void)
{
    Scene3D_Fit_View((int)Coord_X(Map.DesiredTacticalCoord) + Beyond_At(Map.DesiredTacticalCoord) + Map.TacLeptonWidth / 2, Coord_Y(Map.DesiredTacticalCoord) + Map.TacLeptonHeight / 2);
}

void Scene3D_Fit_View(int cx, int cy)
{
    if (!Scene3D_Active()) {
        return;
    }
    float aspect = TheScene.Window.H > 0 ? TheScene.Window.W / TheScene.Window.H : 1.25f;
    int width = (int)(View_Cells() * CELL_LEPTON_W);
    int height = (int)(width / aspect / SIN_PITCH);
    width = std::min(width, Map.MapCellWidth * CELL_LEPTON_W);
    height = std::min(height, Map.MapCellHeight * CELL_LEPTON_H);
    Map.TacLeptonWidth = width;
    Map.TacLeptonHeight = height;
    Look_From_Within(cx - width / 2, cy - height / 2);
    TheScene.View.Width = View_Cells() * CELL_SIZE; // Moving the view before the next picture needs the scale.
}

void Scene3D_Zoom(float steps)
{
    ZoomX = ZoomY = 0;
    int wx, wy;
    float px, py;
    SDL_GetMouseState(&wx, &wy);
    Window_To_Pixels(wx, wy, px, py);
    if (!Touch_Is_Used && px < TheScene.Window.W && py < TheScene.Window.H) {
        ZoomX = px - TheScene.Window.W / 2;
        ZoomY = py - TheScene.Window.H / 2;
    }
    ZoomGoal = std::max(NEAREST, std::min(FARTHEST, ZoomGoal * powf(0.88f, steps)));
}

void Scene3D_Zoom_Out(void)
{
    if (Scene3D_Active() && ZoomBefore <= 0) {
        ZoomBefore = ZoomGoal;
        ZoomGoal = FARTHEST;
        ZoomSpeed = 2.0f;
        ZoomX = ZoomY = 0;
    }
}

void Scene3D_Set_Width(float cells)
{
    ZoomGoal = std::max(NEAREST, std::min(FARTHEST, cells));
    ZoomCells = ZoomGoal;
    Scene3D_Fit_View();
}

void Scene3D_Pan(float dx, float dy)
{
    float scale = 1.0f / (std::max(0.01f, Pixels_Per_Unit(TheScene)) * UNITS);
    Look_From_Within((int)Coord_X(Map.DesiredTacticalCoord) + Beyond_At(Map.DesiredTacticalCoord) - (int)lroundf(dx * scale),
                     (int)Coord_Y(Map.DesiredTacticalCoord) - (int)lroundf(dy * scale / SIN_PITCH));
}

bool Scene3D_Has_More_Right(void)
{
    return Scene3D_Active() && Beyond_At(Map.DesiredTacticalCoord) < Room_Beyond();
}

float Scene3D_Scroll_Speed(void)
{
    return TheScene.Window.W * 0.12f * (10 - Bound((int)Options.ScrollRate, 0, 7));
}

bool Scene3D_Suggest_Place(float& px, float& py, bool may_scroll)
{
    if (!Battle || Map.CursorSize == NULL || Map.PendingObjectPtr == NULL || Map.PendingObject == NULL) {
        return false;
    }
    const SpeedType loco = Map.PendingObjectPtr->What_Am_I() == RTTI_BUILDING ? ((BuildingClass*)Map.PendingObjectPtr)->Class->Speed : SPEED_NONE;
    const float edge = 12.0f * Touch_Place.Unit; // Not below the buttons.
    const float mx = TheScene.Window.X + TheScene.Window.W / 2, my = TheScene.Window.Y + TheScene.Window.H / 2;
    float best = 1e9f, nearest = 1e9f;
    int near_x = 0, near_y = 0; // The next place outside of the picture.
    for (int y = Map.MapCellY; y < Map.MapCellY + Map.MapCellHeight; y++) {
        for (int x = Map.MapCellX; x < Map.MapCellX + Map.MapCellWidth; x++) {
            float wx, wy;
            const bool is_in_view = World_To_Window(TheScene, (x + 0.5f) * CELL_SIZE, (y + 0.5f) * CELL_SIZE, 0, wx, wy) && fabsf(wx - mx) <= TheScene.Window.W / 2 - edge
                                    && fabsf(wy - my) <= TheScene.Window.H / 2 - edge;
            const float way = hypotf((x + 0.5f) * CELL_SIZE - TheScene.View.X, (y + 0.5f) * CELL_SIZE - TheScene.View.Y);
            if (is_in_view ? hypotf(wx - mx, wy - my) >= best : !may_scroll || best < 1e9f || way >= nearest) {
                continue;
            }
            const CELL cell = XY_Cell(x, y);
            bool good = Map.Passes_Proximity_Check(Map.PendingObject, Map.PendingHouse, Map.CursorSize, cell + Map.ZoneOffset);
            for (short const* list = Map.CursorSize; good && *list != REFRESH_EOL; list++) {
                const CELL part = cell + Map.ZoneOffset + *list;
                good = (unsigned)part < MAP_CELL_TOTAL && Map.In_Radar(part) && Map[part].Is_Clear_To_Build(loco);
            }
            // A tall building further down would hide the footprint.
            for (int below = 1; good && below <= 2; below++) {
                const CELL front = cell + below * MAP_CELL_W;
                good = (unsigned)front < MAP_CELL_TOTAL && Map[front].Cell_Building() == NULL;
            }
            if (good && !is_in_view) {
                nearest = way;
                near_x = x;
                near_y = y;
            } else if (good) {
                best = hypotf(wx - mx, wy - my);
                px = wx;
                py = wy;
            }
        }
    }
    if (best == 1e9f && nearest < 1e9f) { // Only the next picture knows where on the window it is.
        Scene3D_Fit_View(near_x * CELL_LEPTON_W + CELL_LEPTON_W / 2, near_y * CELL_LEPTON_H + CELL_LEPTON_H / 2);
    }
    return best < 1e9f;
}

bool Scene3D_Window_Place(ObjectClass const* object, int& x, int& y)
{
    Outline o;
    if (!Scene3D_Active() || !Outline_Of(object, o)) {
        return false;
    }
    x = (int)o.X;
    y = (int)o.Y;
    return true;
}

bool Scene3D_Coord_To_Window(COORDINATE coord, float& x, float& y)
{
    return World_To_Window(TheScene, Coord_X(coord) * UNITS, Coord_Y(coord) * UNITS, 0, x, y);
}

COORDINATE Scene3D_Pixel_To_Coord(int x, int y)
{
    x -= Map.TacPixelX;
    y -= Map.TacPixelY;
    if (x < 0 || y < 0 || x >= Map.TacButton.Width || y >= Map.TacButton.Height) {
        return 0;
    }
    float px, py, gx, gy;
    Video3D_To_Window(x + Map.TacPixelX + 0.5f, y + Map.TacPixelY + 0.5f, px, py);
    if (!Window_To_Ground(TheScene, px, py, gx, gy)) {
        return 0;
    }
    int lx = Bound((int)(gx / UNITS), Map.MapCellX * CELL_LEPTON_W, (Map.MapCellX + Map.MapCellWidth) * CELL_LEPTON_W - 1);
    int ly = Bound((int)(gy / UNITS), Map.MapCellY * CELL_LEPTON_H, (Map.MapCellY + Map.MapCellHeight) * CELL_LEPTON_H - 1);
    return XY_Coord(lx, ly);
}

template <class T> static void Find_Nearest(TFixedIHeapClass<T>& heap, float px, float py, float own, float other, ObjectClass*& best, float& nearest)
{
    for (int index = 0; index < heap.Count(); index++) {
        T* object = heap.Ptr(index);
        Outline o;
        if (object->IsInLimbo || !Can_See(object->Center_Coord())
            || (object->Is_Techno() && ((TechnoClass*)(ObjectClass*)object)->Is_Cloaked(PlayerPtr)) || !Outline_Of(object, o)) {
            continue;
        }
        float dx = fabsf(px - o.X) - o.HalfWidth, dy = py > o.Y ? py - o.Y - o.Down : o.Y - o.Up - py;
        float outside = std::max(dx, dy);
        if (outside > (object->House->IsPlayerControl ? own : other)) {
            continue;
        }
        // Hits win over near misses.
        float middle = o.Y + (o.Down - o.Up) / 2;
        float distance = hypotf(px - o.X, py - middle) + 3 * std::max(outside, 0.0f);
        if (best == NULL || distance < nearest) {
            best = object;
            nearest = distance;
        }
    }
}

ObjectClass* Scene3D_Object_At(int x, int y)
{
    float px, py, nearest = 0;
    Video3D_To_Window(x + 0.5f, y + 0.5f, px, py);
    ObjectClass *best = NULL, *building = NULL;
    Find_Nearest(Buildings, px, py, 0.0f, 0.0f, building, nearest);

    /*
    **	A fingertip covers far more than a soldier, so units nearby count as hit. Less so when the tap may also mean the
    **	building below it or an order to go there.
    */
    float own = 0.004f * TheScene.Window.H, other = own;
    if (Touch_Is_Used) {
        const float unit = Touch_Place.Unit;
        own = (building != NULL ? 1.3f : CurrentObject.Count() > 0 ? 2.0f : 5.5f) * unit;
        other = (building != NULL ? 1.3f : CurrentObject.Count() > 0 ? 3.5f : 2.5f) * unit;
    }
    Find_Nearest(Units, px, py, own, other, best, nearest);
    Find_Nearest(Infantry, px, py, own, other, best, nearest);
    Find_Nearest(Vessels, px, py, own, other, best, nearest);
    Find_Nearest(Aircraft, px, py, own, other, best, nearest);
    if (best == NULL) {
        best = building; // Small objects win over the large ones behind them.
    }
    if (best == NULL) {
        COORDINATE coord = Scene3D_Pixel_To_Coord(x, y);
        best = coord ? Map.Close_Object(coord) : NULL; // Trees and the like.
    }
    return best;
}

void Scene3D_Set_Band(int x1, int y1, int x2, int y2)
{
    BandCorners[0] = std::min(x1, x2) + Map.TacPixelX;
    BandCorners[1] = std::min(y1, y2) + Map.TacPixelY;
    BandCorners[2] = std::max(x1, x2) + Map.TacPixelX;
    BandCorners[3] = std::max(y1, y2) + Map.TacPixelY;
    BandUsed = true;
}

void Scene3D_Clear_Band(void)
{
    BandUsed = false;
}

bool Scene3D_Band_Used(void)
{
    return BandUsed;
}

bool Scene3D_In_Band(ObjectClass const* object)
{
    Outline o;
    if (!Outline_Of(object, o)) {
        return false;
    }
    float x0, y0, x1, y1;
    Video3D_To_Window((float)BandCorners[0], (float)BandCorners[1], x0, y0);
    Video3D_To_Window((float)BandCorners[2], (float)BandCorners[3], x1, y1);
    float y = o.Y + (o.Down - o.Up) / 2;
    return o.X >= x0 && o.X <= x1 && y >= y0 && y <= y1;
}

int Scene3D_Detail = -1;

int Scene3D_Used_Detail(void)
{
    // Phones get what they can draw for hours without getting hot; everybody can choose.
    return Scene3D_Detail >= 0 ? std::min(Scene3D_Detail, (int)DETAIL_HIGH) : Touch_Is_Used ? DETAIL_MEDIUM : DETAIL_HIGH;
}

void Scene3D_Lost(TechnoClass const* techno)
{
    if (!Scene3D_Active() || techno->IsInLimbo || !Can_See(techno->Center_Coord()) || Scene3D_Used_Detail() == DETAIL_LOW) {
        return;
    }
    const size_t before = TheScene.Objects.size(), beams = TheScene.Beams.size(), decals = TheScene.Decals.size(), plumes = TheScene.Plumes.size();
    if (techno->What_Am_I() == RTTI_UNIT) {
        if (Map[techno->Center_Coord()].Land_Type() == LAND_WATER) {
            return;
        }
        Add_Unit((UnitClass*)techno);
    } else if (techno->What_Am_I() == RTTI_BUILDING && !((BuildingClass const*)techno)->Class->IsWall) {
        Add_Building((BuildingClass*)techno);
    } else {
        return;
    }
    Wreck wreck;
    wreck.Objects.assign(TheScene.Objects.begin() + before, TheScene.Objects.end());
    TheScene.Objects.resize(before);
    TheScene.Beams.resize(beams);
    TheScene.Plumes.resize(plumes);
    if (TheScene.Decals.size() > decals) {
        TheScene.Decals.clear(); // They are collected again for the next picture.
    }
    if (wreck.Objects.empty()) {
        return;
    }
    const bool is_house = techno->What_Am_I() == RTTI_BUILDING;
    for (size_t i = 0; i < wreck.Objects.size(); i++) {
        wreck.Objects[i].Damage = 255;
        wreck.Objects[i].Burn = is_house ? 0 : 215;
        wreck.Objects[i].Glow = 0;
    }
    wreck.Building = is_house ? techno : NULL;
    wreck.X = wreck.Objects[0].X;
    wreck.Y = wreck.Objects[0].Y;
    wreck.Size = is_house ? std::max(((BuildingClass const*)techno)->Class->Width(), ((BuildingClass const*)techno)->Class->Height()) * CELL_SIZE : 24.0f;
    wreck.Born = Frame;
    wreck.Pressed = -1;
    Wrecks.push_back(wreck);
    if (Wrecks.size() > 40) {
        Wrecks.pop_front();
    }
}
