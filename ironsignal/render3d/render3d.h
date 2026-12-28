// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Real time renderer. It knows nothing about the game: the game hands over a list of objects per picture.
//
// World units: one map cell is 24 units wide. x points east, y south, z up.
#ifndef IRONSIGNAL_RENDER3D_H
#define IRONSIGNAL_RENDER3D_H

#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace Render3D
{
const int MAP_SIZE = 128;
const float CELL_SIZE = 24.0f;
const uint16_t NO_MESH = 0xFFFF;

enum FrameFlags
{
    FRAME_DAMAGED = 1,
    FRAME_RISING = 2,
    FRAME_BURNING = 4,
    FRAME_EFFECT = 8,
    FRAME_FLIPPED = 16,
};

// Which mesh and direction stand for one frame of a classic sprite.
struct SpriteFrame
{
    uint16_t Mesh; // Or the number of the effect.
    uint8_t Flags;
    uint8_t Param;
    float Angle; // Degrees counter-clockwise; progress 0..1 for effects.
};

struct Sprite
{
    char Name[13];
    unsigned First;
    unsigned Count;
};

struct Object
{
    uint16_t Mesh;
    float X, Y, Z;
    float Angle; // Radians counter-clockwise, seen from above.
    float Scale;
    float Rise;  // 0..1 height factor while under construction.
    float Alpha; // 1 is solid.
    uint8_t Team;
    uint8_t Damage;
    uint8_t Burn;
    uint8_t Glow;
};

struct Effect
{
    uint16_t Id;
    float X, Y, Z;
    float Progress; // 0..1
    float Scale;
    uint32_t Seed;
};

// The land within a theater, the same numbers as in LandLook of the game.
enum Look
{
    LAND_PLAIN,
    LAND_CITY,  // Rocks are blocks of houses, the caller sets the houses.
    LAND_RUINS, // The same, destroyed.
    LAND_DESERT,
    LAND_VOLCANO, // Water is lava.
    LAND_AUTUMN,
};

enum GroundKind
{
    GROUND_CLEAR,
    GROUND_WATER,
    GROUND_CLIFF,
    GROUND_ROAD,
    GROUND_ROUGH,
    GROUND_WALL, // Solid block of a building seen from inside.
};

struct GroundCell
{
    uint8_t Kind;
    uint8_t Corners; // Bit 0 north west, 1 north east, 2 south west, 3 south east.
};

enum DecalKind
{
    DECAL_CRATER,
    DECAL_SCORCH,
    DECAL_CONCRETE,
    DECAL_ORE,
    DECAL_MARK, // Plain colour, for building placement.
    DECAL_SHADE, // Used by the renderer for contact shadows.
    DECAL_TRACK, // Tracks of a vehicle: colour is direction x, direction y (0..255), half gauge * 16, visibility;
                 // strength is the length * 8, odd for caterpillar tracks.
    DECAL_YARD,  // Worn ground around a building.
    DECAL_GLOW,  // Light of a street lamp on the ground.
    DECAL_PAINT, // Lines on a street, the strength says how much of the paint is left.
};

struct Decal
{
    float X, Y, Width, Height;
    uint8_t Kind;
    uint8_t Strength;
    uint32_t Color;
};

// Rectangle in window pixels, drawn between the scene and the user interface.
struct Bar
{
    float X0, Y0, X1, Y1;
    uint32_t Color; // 0xAABBGGRR
};

// Corner of a triangle on the window. With U = -1 it is filled, from 0 on it cuts a letter out of the font sheet. Something with
// a soft edge has its middle at U = -4, V = 0 and its edge at the distance 1 from there: round dots, and lines along U = -4.
struct InkVertex
{
    float X, Y, U, V;
    uint32_t Color;
};

// Dirt that a vehicle whirls up.
struct Dust
{
    float X, Y;
    float Age; // 0..1
    uint32_t Seed;
};

// Smoke and dust that stay behind when the effect of the game is over.
enum PlumeKind
{
    PLUME_SMOKE,    // Rises where something exploded.
    PLUME_COLLAPSE, // A building comes down.
    PLUME_DAMAGE,   // A damaged building smoulders as long as it stands.
};
struct Plume
{
    float X, Y, Z, Size;
    float Age, Life; // Seconds
    uint8_t Kind;
    uint32_t Seed;
};

struct Beam
{
    float X0, Y0, Z0, X1, Y1, Z1;
    float Width;
    uint32_t Color;
};

struct Camera
{
    float X, Y;  // Point on the ground in the middle of the view.
    float Width; // Visible width there.
};

struct Rect
{
    float X, Y, W, H;
};

// The picture of something that can be built, as it stands on the ground. See Make_Portrait().
const int PORTRAIT_WIDTH = 384, PORTRAIT_HEIGHT = 288;

// A button with a portrait, in window pixels.
struct Card
{
    Rect Target;
    Rect Clip;
    int Portrait;
    int Label;   // Line of the label sheet, see Set_Labels().
    int State;   // 0 nothing, 1 ready, 2 on hold: lines 0 and 1 of the label sheet.
    float Done;  // 0..1 while it is being built, 1 otherwise.
    bool IsDark; // Cannot be ordered now.
    bool IsEvil; // The Regime has a darker backdrop.
};

// The kinds of land on the small map, the same numbers as in CHART_FRAGMENT. Trees come on top of another kind.
enum ChartKind
{
    CHART_UNKNOWN,
    CHART_GROUND,
    CHART_WATER,
    CHART_BEACH,
    CHART_ROCK,
    CHART_ROAD,
    CHART_ROUGH,
    CHART_ORE,
    CHART_GEMS,
    CHART_WALL,
    CHART_PAVED,
    CHART_TREES = 32
};

// The small map: a colour and a kind for every cell.
struct Chart
{
    Rect Target; // In window pixels. No width: hidden.
    Rect Source; // In cells.
    std::vector<uint32_t> Pixels; // MAP_SIZE x MAP_SIZE, 0xKKBBGGRR with a ChartKind.
    bool IsNew;                   // The pixels have changed.
};

struct Scene
{
    Camera View;
    Rect Window; // Part of the window that shows the scene, in pixels from the top left.
    Rect Map;    // Playable area in world units.
    int Theater; // 0 temperate, 1 snow, 2 interior
    int Look;    // See Look above.
    bool IsNight;
    double Time;
    std::vector<Object> Objects;
    std::vector<Effect> Effects;
    std::vector<Decal> Decals;
    std::vector<Dust> Dusts;
    std::vector<Beam> Beams;
    std::vector<Plume> Plumes;
    float Rain; // 0..1; snow in the snow theater.
    float Wet;  // 0..1, the ground dries slowly.
    std::vector<Bar> Bars;
    std::vector<InkVertex> Under; // Triangles below the cards.
    std::vector<Card> Cards;
    int CardLayer; // Number of panels that lie below them.
    std::vector<InkVertex> Ink; // Triangles above the cards: buttons, plates and text.
    int InkLayer; // Number of panels that lie below them.
    Render3D::Chart Chart;
    std::vector<InkVertex> ChartInk; // On top of the small map.
    uint8_t Sight[MAP_SIZE * MAP_SIZE]; // 0 unexplored, 255 explored
};

// A part of the 8 bit user interface and where it goes.
struct Panel
{
    Rect Source;
    Rect Target;
    bool Clear; // Colour 0 is transparent.
};

struct Interface
{
    const uint8_t* Pixels;
    int Width, Height, Pitch;
    const uint8_t* Palette; // 256 x RGBA
    std::vector<Panel> Panels;
    std::vector<InkVertex> Ink; // On top of everything but the cursor.
    const uint8_t* Cursor; // May be null.
    int CursorWidth, CursorHeight, CursorPitch;
    Rect CursorTarget;
};

// Model data. The caller may free the memory afterwards.
bool Load_Models(const void* data, size_t size);
int Find_Sprite(const char* name);
const SpriteFrame* Get_Frame(int sprite, unsigned frame);
unsigned Frame_Count(int sprite);
float Mesh_Height(uint16_t mesh);
float Mesh_Radius(uint16_t mesh);
float Explosion_Size(unsigned effect); // 0 if it is no explosion.

// Needs a current OpenGL ES 3 context.
bool Init_Graphics();
void Forget_Graphics(); // The context was lost.
const char* Graphics_Problem(); // Why Init_Graphics() failed.

void Set_Ground(const GroundCell* cells, int look = LAND_PLAIN);

// Names below the portraits: "count" lines of 8 bit coverage, one below the other.
void Set_Labels(const uint8_t* pixels, int width, int line_height, int count);

// The letters for Scene::Ink, 8 bit coverage.
void Set_Font(const uint8_t* pixels, int width, int height);

// A painting behind the windows, 8 bit RGB from the top left. NULL takes it away.
void Set_Painting(const uint8_t* pixels, int width, int height);
// Shows a part of it in the next picture, above the battle and below Interface::Ink. "source" goes from 0 to 1.
void Show_Painting(const Rect& target, const Rect& source, float alpha);

// Asks for a picture of a group of objects around the origin and gives its number, or -1 if there is no more space.
int Make_Portrait(const std::vector<Object>& objects);
// The same for a finished picture, RGB, PORTRAIT_WIDTH x PORTRAIT_HEIGHT.
int Make_Portrait(const uint8_t* pixels);
void Forget_Portraits();

// How much the picture may cost. A device that cannot keep up gets less than that by itself.
enum DetailLevel
{
    DETAIL_LOW,
    DETAIL_MEDIUM,
    DETAIL_HIGH,
};
void Set_Detail(int level);

void Draw(const Scene* scene, const Interface& ui, int width, int height);

// Conversion between window pixels and the ground of the scene.
bool Window_To_Ground(const Scene& scene, float px, float py, float& x, float& y);
bool World_To_Window(const Scene& scene, float x, float y, float z, float& px, float& py);
float Pixels_Per_Unit(const Scene& scene);
} // namespace Render3D

#endif
