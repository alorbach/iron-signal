// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "minimap.h"
#include "scene3d.h"
#include <math.h>
#include <algorithm>
#include <unordered_map>
#include <vector>

typedef Render3D::Rect Area; // The game has a class Rect of its own.

uint32_t Bright_Color(int number);

namespace
{
const float UNITS = Render3D::CELL_SIZE / CELL_LEPTON_W; // World units per lepton.
const float ZOOMED_CELLS = 44;
const float PING_TIME = 4.0f;

Area Place = {0, 0, 0, 0}; // On the screen, no width if it is hidden.
Area Source = {0, 0, 1, 1}; // The part of the map, in cells.
bool IsZoomed = false;
Render3D::Scene* Out = NULL;

// Something of the player was hit here.
struct Ping
{
    float X, Y, Age;
};
std::vector<Ping> Pings;

uint32_t Color(float r, float g, float b, float a = 255)
{
    return (uint32_t)a << 24 | (uint32_t)std::min(255.0f, b) << 16 | (uint32_t)std::min(255.0f, g) << 8 | (uint32_t)std::min(255.0f, r);
}

void Corner(float x, float y, uint32_t color)
{
    const Render3D::InkVertex v = {x, y, -1, -1, color};
    Out->ChartInk.push_back(v);
}

void Fill(float x0, float y0, float x1, float y1, uint32_t color)
{
    x0 = std::max(x0, Place.X), y0 = std::max(y0, Place.Y), x1 = std::min(x1, Place.X + Place.W), y1 = std::min(y1, Place.Y + Place.H);
    if (x0 >= x1 || y0 >= y1) {
        return;
    }
    Corner(x0, y0, color), Corner(x1, y0, color), Corner(x0, y1, color);
    Corner(x0, y1, color), Corner(x1, y0, color), Corner(x1, y1, color);
}

// A round dot, whole or not at all.
void Dot(float x, float y, float radius, uint32_t color)
{
    if (x < Place.X || y < Place.Y || x > Place.X + Place.W || y > Place.Y + Place.H) {
        return;
    }
    const float reach = radius + 1, uv = reach / radius; // Room for the soft edge.
    const float side[6][2] = {{-1, -1}, {1, -1}, {-1, 1}, {-1, 1}, {1, -1}, {1, 1}};
    for (int i = 0; i < 6; i++) {
        const Render3D::InkVertex v = {x + side[i][0] * reach, y + side[i][1] * reach, -4 + side[i][0] * uv, side[i][1] * uv, color};
        Out->ChartInk.push_back(v);
    }
}

// A line, cut off at the edges of the map.
void Line(float x0, float y0, float x1, float y1, float width, uint32_t color)
{
    const float dx = x1 - x0, dy = y1 - y0;
    float from = 0, to = 1;
    const float way[4] = {-dx, dx, -dy, dy};
    const float room[4] = {x0 - Place.X, Place.X + Place.W - x0, y0 - Place.Y, Place.Y + Place.H - y0};
    for (int i = 0; i < 4; i++) {
        if (way[i] == 0) {
            if (room[i] < 0) {
                return;
            }
        } else if (way[i] < 0) {
            from = std::max(from, room[i] / way[i]);
        } else {
            to = std::min(to, room[i] / way[i]);
        }
    }
    const float length = hypotf(dx, dy);
    if (from >= to || length < 0.01f) {
        return;
    }
    const float half = width / 2 + 1, nx = -dy / length * half, ny = dx / length * half; // Room for the soft edge.
    const float ax = x0 + dx * from, ay = y0 + dy * from, bx = x0 + dx * to, by = y0 + dy * to;
    const float v = half / (width / 2);
    const Render3D::InkVertex corners[4] = {{ax + nx, ay + ny, -4, v, color}, {bx + nx, by + ny, -4, v, color}, {ax - nx, ay - ny, -4, -v, color}, {bx - nx, by - ny, -4, -v, color}};
    const int order[6] = {0, 1, 2, 2, 1, 3};
    for (int i = 0; i < 6; i++) {
        Out->ChartInk.push_back(corners[order[i]]);
    }
}

float Window_X(float cell)
{
    return Place.X + (cell - Source.X) / Source.W * Place.W;
}

float Window_Y(float cell)
{
    return Place.Y + (cell - Source.Y) / Source.H * Place.H;
}

bool Is_Known(CELL cell)
{
    return (unsigned)cell < MAP_CELL_TOTAL && (Debug_Unshroud || Map[cell].Is_Mapped(PlayerPtr));
}

struct Tint
{
    float R, G, B;
};

// Colours of the land in the order of LandLook.
const Tint GROUND_TINT[LOOK_COUNT] = {{86, 98, 54}, {132, 128, 118}, {126, 116, 100}, {204, 160, 100}, {60, 54, 53}, {136, 108, 52}};
const Tint ROCK_TINT[LOOK_COUNT] = {{112, 100, 84}, {98, 66, 54}, {76, 64, 58}, {142, 86, 52}, {34, 30, 32}, {112, 100, 84}};
const Tint ROAD_TINT[LOOK_COUNT] = {{134, 118, 88}, {66, 68, 72}, {80, 78, 76}, {226, 192, 138}, {98, 86, 78}, {146, 122, 86}};
const Tint ROUGH_TINT[LOOK_COUNT] = {{112, 96, 62}, {112, 104, 90}, {106, 92, 76}, {176, 124, 76}, {92, 56, 42}, {116, 88, 52}};

// Colour and kind of every cell of the map.
void Paint_Land(std::vector<uint32_t>& pixels)
{
    const bool is_snow = Scen.Theater == THEATER_SNOW, is_inside = Scen.Theater == THEATER_INTERIOR;
    const int look = Scen.Look < LOOK_COUNT ? Scen.Look : LOOK_PLAIN;
    const bool is_lava = look == LOOK_VOLCANO;
    pixels.resize(MAP_CELL_TOTAL);
    for (CELL cell = 0; cell < MAP_CELL_TOTAL; cell++) {
        if (!Is_Known(cell)) {
            pixels[cell] = Color(13, 17, 21, Render3D::CHART_UNKNOWN);
            continue;
        }
        CellClass const& c = Map[cell];
        float r = 86, g = 98, b = 54;
        int kind = Render3D::CHART_GROUND;
        if (is_snow) {
            r = 176, g = 186, b = 198;
        } else if (is_inside) {
            r = 74, g = 76, b = 74;
        } else {
            r = GROUND_TINT[look].R, g = GROUND_TINT[look].G, b = GROUND_TINT[look].B;
        }
        switch (c.Land_Type()) {
        case LAND_WATER:
            kind = Render3D::CHART_WATER;
            r = 28, g = 62, b = 84;
            if (is_lava) {
                r = 236, g = 92, b = 24;
            }
            break;
        case LAND_RIVER:
            kind = Render3D::CHART_WATER;
            r = 36, g = 72, b = 92;
            break;
        case LAND_BEACH:
            kind = Render3D::CHART_BEACH;
            r = 158, g = 136, b = 92;
            if (is_lava) {
                r = 132, g = 58, b = 30;
            }
            break;
        case LAND_ROCK:
        case LAND_WALL:
            kind = Render3D::CHART_ROCK;
            r = ROCK_TINT[look].R, g = ROCK_TINT[look].G, b = ROCK_TINT[look].B;
            if (is_inside) {
                r = 30, g = 31, b = 33;
            }
            break;
        case LAND_ROAD:
            kind = Render3D::CHART_ROAD;
            r = ROAD_TINT[look].R, g = ROAD_TINT[look].G, b = ROAD_TINT[look].B;
            break;
        case LAND_ROUGH:
            kind = Render3D::CHART_ROUGH;
            r = ROUGH_TINT[look].R, g = ROUGH_TINT[look].G, b = ROUGH_TINT[look].B;
            break;
        default:
            break;
        }
        if (c.Overlay >= OVERLAY_GOLD1 && c.Overlay <= OVERLAY_GOLD4) {
            r = 222, g = 168, b = 52;
            kind = Render3D::CHART_ORE;
        } else if (c.Overlay >= OVERLAY_GEMS1 && c.Overlay <= OVERLAY_GEMS4) {
            r = 176, g = 92, b = 214;
            kind = Render3D::CHART_GEMS;
        } else if (c.Overlay != OVERLAY_NONE && OverlayTypeClass::As_Reference(c.Overlay).IsWall) {
            r = 168, g = 164, b = 152;
            kind = Render3D::CHART_WALL;
        } else if (c.Smudge != SMUDGE_NONE && c.Smudge >= SMUDGE_BIB1) {
            r = 128, g = 124, b = 114;
            kind = Render3D::CHART_PAVED;
        }
        for (ObjectClass const* object = c.Cell_Occupier(); object != NULL; object = object->Next) {
            if (object->What_Am_I() == RTTI_TERRAIN) {
                kind += Render3D::CHART_TREES;
                break;
            }
        }
        pixels[cell] = Color(r, g, b, kind);
    }
}

uint32_t House_Color(TechnoClass const* object)
{
    HouseClass const* house = object->House;
    if (object->What_Am_I() == RTTI_INFANTRY && *(InfantryClass const*)object == INFANTRY_SPY && !house->IsPlayerControl) {
        house = PlayerPtr; // Passes for one of us.
    }
    return Bright_Color(house->Class->House == HOUSE_NEUTRAL ? 15 : Bound((int)house->RemapColor, 0, 14));
}

// Shown at all: the own side always, everybody else only with a radar.
bool Is_Shown(TechnoClass* object, bool has_radar)
{
    if (object->IsInLimbo || !Is_Known(Coord_Cell(object->Center_Coord()))) {
        return false;
    }
    if (object->House->IsPlayerControl || object->House->Is_Ally(PlayerPtr)) {
        return true;
    }
    return has_radar && object->Is_Visible_On_Radar();
}

// Notes where the player loses strength.
void Watch(TechnoClass const* object)
{
    static std::unordered_map<const void*, int> strength;
    static int last_frame = 0;
    if (Frame < last_frame) {
        strength.clear();
        Pings.clear();
    }
    last_frame = Frame;
    if (!object->House->IsPlayerControl) {
        return;
    }
    int& old = strength[object];
    if (object->Strength < old) {
        const COORDINATE at = object->Center_Coord();
        const Ping ping = {(float)Coord_X(at) / CELL_LEPTON_W, (float)Coord_Y(at) / CELL_LEPTON_H, 0};
        bool is_new = true;
        for (size_t i = 0; i < Pings.size(); i++) {
            is_new = is_new && hypotf(Pings[i].X - ping.X, Pings[i].Y - ping.Y) > 9;
        }
        if (is_new && Pings.size() < 3) {
            Pings.push_back(ping);
        }
    }
    old = object->Strength;
}

// The outline that a building has on the ground, with a lighter edge at the top.
void Add_Building(BuildingClass const* object, float cell, float line)
{
    const CELL corner = Coord_Cell(object->Coord);
    const uint32_t color = House_Color(object);
    for (int pass = 0; pass < 3; pass++) {
        for (short const* offset = object->Class->Occupy_List(); *offset != REFRESH_EOL; offset++) {
            const CELL at = corner + *offset;
            const float x = Window_X((float)Cell_X(at)), y = Window_Y((float)Cell_Y(at)), rim = line * 0.6f;
            if (pass == 0) {
                Fill(x - rim, y - rim, x + cell + rim, y + cell + rim, 0xFF101418);
            } else if (pass == 1) {
                Fill(x, y, x + cell, y + cell, color);
            } else {
                bool is_edge = true;
                for (short const* other = object->Class->Occupy_List(); *other != REFRESH_EOL; other++) {
                    is_edge = is_edge && *other != *offset - MAP_CELL_W;
                }
                if (is_edge) {
                    Fill(x, y, x + cell, y + cell * 0.3f, 0x60FFFFFF);
                }
            }
        }
    }
}

template <class T> void Add_Dots(TFixedIHeapClass<T>& heap, bool has_radar, float size)
{
    for (int index = 0; index < heap.Count(); index++) {
        T* object = heap.Ptr(index);
        if (!Is_Shown(object, has_radar)) {
            continue;
        }
        Watch(object);
        const COORDINATE at = object->Center_Coord();
        const float x = Window_X((float)Coord_X(at) / CELL_LEPTON_W), y = Window_Y((float)Coord_Y(at) / CELL_LEPTON_H);
        const float half = size / 2, rim = half + std::max(0.7f, size * 0.2f);
        Dot(x, y, rim, 0xA0000000);
        Dot(x, y, half, object->Is_Selected_By_Player() ? 0xFFFFFFFF : House_Color(object));
    }
}
} // namespace

uint32_t Bright_Color(int number)
{
    static const uint8_t bright[16][3] = {{250, 205, 60}, {90, 180, 255}, {255, 72, 56}, {80, 220, 90}, {255, 150, 40}, {200, 205, 210}, {110, 130, 255}, {190, 130, 80},
                                          {215, 110, 240}, {250, 205, 60}, {225, 225, 225}, {250, 205, 60}, {250, 205, 60}, {250, 205, 60}, {250, 205, 60}, {190, 190, 185}};
    const uint8_t* c = bright[Bound(number, 0, 15)];
    return 0xFF000000u | (uint32_t)c[2] << 16 | (uint32_t)c[1] << 8 | c[0];
}

Area Mini_Map_Fit(Area const& field, int align)
{
    const float shape = (float)Map.MapCellWidth / std::max(1, (int)Map.MapCellHeight);
    const float w = std::min(field.W, field.H * shape), h = std::min(field.H, field.W / shape);
    return Area{align > 0 ? field.X + field.W - w : field.X + (field.W - w) / 2, align > 0 ? field.Y : field.Y + (field.H - h) / 2, w, h};
}

void Mini_Map_Draw(Render3D::Scene& scene, Area const& at, float line, float seconds)
{
    Out = &scene;
    Place = at;
    const float all_w = (float)Map.MapCellWidth, all_h = (float)Map.MapCellHeight;
    Source = Area{(float)Map.MapCellX, (float)Map.MapCellY, all_w, all_h};
    if (IsZoomed) {
        const float part = std::min(1.0f, ZOOMED_CELLS / std::max(all_w, all_h));
        Source.W *= part;
        Source.H *= part;
        Source.X = std::max(Source.X, std::min(Source.X + all_w - Source.W, scene.View.X / Render3D::CELL_SIZE - Source.W / 2));
        Source.Y = std::max(Source.Y, std::min(Source.Y + all_h - Source.H, scene.View.Y / Render3D::CELL_SIZE - Source.H / 2));
    }

    static float wait = 0;
    static int last_scenario = -1;
    wait -= seconds;
    scene.Chart.IsNew = wait <= 0 || last_scenario != Scen.Scenario;
    if (scene.Chart.IsNew) {
        wait = 0.4f;
        last_scenario = Scen.Scenario;
        Paint_Land(scene.Chart.Pixels);
    }
    scene.Chart.Target = Place;
    scene.Chart.Source = Source;

    const bool has_radar = Map.Is_Radar_Active() && !Map.Get_Jammed(PlayerPtr);
    const float cell = Place.W / Source.W;
    for (int index = 0; index < Buildings.Count(); index++) {
        BuildingClass* object = Buildings.Ptr(index);
        if (Is_Shown(object, has_radar)) {
            Watch(object);
            Add_Building(object, cell, line);
        }
    }
    const float dot = std::max(2.2f * line, cell);
    Add_Dots(Infantry, has_radar, dot * 0.75f);
    Add_Dots(Units, has_radar, dot);
    Add_Dots(Vessels, has_radar, dot);
    Add_Dots(Aircraft, has_radar, dot);

    // Rings where something of the player is under fire.
    for (size_t i = 0; i < Pings.size();) {
        Ping& ping = Pings[i];
        ping.Age += seconds;
        if (ping.Age > PING_TIME) {
            Pings.erase(Pings.begin() + i);
            continue;
        }
        const float beat = fmodf(ping.Age, 1.0f), radius = line * (12 - 9 * beat), x = Window_X(ping.X), y = Window_Y(ping.Y);
        const uint32_t color = 0x003848FF | (uint32_t)(255 * std::min(1.0f, 1.3f - beat)) << 24;
        for (int k = 0; k < 20; k++) {
            const float a = k * 0.314159f, b = a + 0.314159f;
            Line(x + cosf(a) * radius, y + sinf(a) * radius, x + cosf(b) * radius, y + sinf(b) * radius, 1.5f * line, color);
        }
        i++;
    }

    // What the window shows.
    const float wx[4] = {0, 1, 1, 0}, wy[4] = {0, 0, 1, 1};
    float px[4], py[4];
    bool is_good = true;
    for (int i = 0; i < 4; i++) {
        float gx, gy;
        is_good = is_good && Render3D::Window_To_Ground(scene, scene.Window.X + wx[i] * scene.Window.W, scene.Window.Y + wy[i] * scene.Window.H, gx, gy);
        px[i] = Window_X(gx / Render3D::CELL_SIZE);
        py[i] = Window_Y(gy / Render3D::CELL_SIZE);
    }
    for (int pass = 0; is_good && pass < 2; pass++) {
        for (int i = 0; i < 4; i++) {
            const int k = (i + 1) & 3;
            Line(px[i], py[i], px[k], py[k], pass == 0 ? 3 * line : 1.3f * line, pass == 0 ? 0x70000000 : 0xFFF0FAFC);
        }
    }
}

void Mini_Map_Hide(void)
{
    Place = Area{0, 0, 0, 0};
}

bool Mini_Map_Is_Shown(void)
{
    return Place.W > 0;
}

void Mini_Map_Zoom(void)
{
    IsZoomed = !IsZoomed;
}

bool Mini_Map_Is_Zoomed(void)
{
    return IsZoomed;
}

bool Mini_Map_Hit(float x, float y, float margin)
{
    return Place.W > 0 && x >= Place.X - margin && y >= Place.Y - margin && x < Place.X + Place.W + margin && y < Place.Y + Place.H + margin;
}

void Mini_Map_Look(float x, float y)
{
    if (Place.W > 0) {
        const float cx = Source.X + (x - Place.X) / Place.W * Source.W, cy = Source.Y + (y - Place.Y) / Place.H * Source.H;
        Scene3D_Fit_View((int)(cx * CELL_LEPTON_W), (int)(cy * CELL_LEPTON_H));
    }
}

void Mini_Map_Order(float x, float y)
{
    if (Place.W > 0) {
        const int cx = (int)(Source.X + (x - Place.X) / Place.W * Source.W), cy = (int)(Source.Y + (y - Place.Y) / Place.H * Source.H);
        Map.Order_At(XY_Cell(Bound(cx, Map.MapCellX, Map.MapCellX + Map.MapCellWidth - 1), Bound(cy, Map.MapCellY, Map.MapCellY + Map.MapCellHeight - 1)));
    }
}
