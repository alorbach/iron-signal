// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "render3d.h"
#include "glapi.h"
#include "shaders.h"
#include "common/debugstring.h"

#include <algorithm>
#include <chrono>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <string>

namespace Render3D
{
namespace
{
const float PITCH = 0.96f;     // Camera angle below the horizon, 55 degrees.
const float HALF_VIEW = 0.27f; // Half of the horizontal opening angle at a 16:9 window.
const int GROUND_STEPS = 5;    // Ground vertices per cell and direction.
const int CHUNK = 16;          // Cells per ground chunk.
const int CHUNKS = MAP_SIZE / CHUNK;
int ShadowSize = 2048;
const int NOISE_SIZE = 512;
const int MAX_LAMPS = 8;

struct Vec3
{
    float X, Y, Z;
};
Vec3 operator+(Vec3 a, Vec3 b)
{
    return Vec3{a.X + b.X, a.Y + b.Y, a.Z + b.Z};
}
Vec3 operator-(Vec3 a, Vec3 b)
{
    return Vec3{a.X - b.X, a.Y - b.Y, a.Z - b.Z};
}
Vec3 operator*(Vec3 a, float k)
{
    return Vec3{a.X * k, a.Y * k, a.Z * k};
}
float Dot(Vec3 a, Vec3 b)
{
    return a.X * b.X + a.Y * b.Y + a.Z * b.Z;
}
Vec3 Cross(Vec3 a, Vec3 b)
{
    return Vec3{a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X};
}
Vec3 Unit(Vec3 a)
{
    return a * (1.0f / std::max(1e-6f, sqrtf(Dot(a, a))));
}
float Clamp(float v, float low, float high)
{
    return v < low ? low : v > high ? high : v;
}
float Smooth(float a, float b, float v)
{
    float t = Clamp((v - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

struct MeshEntry
{
    uint32_t FirstIndex, IndexCount;
    float Height, Radius;
};

struct EffectEntry
{
    float Kind, W, H, Seed, Sparks, Smoke, Rise, Flat;
};
enum EffectKind
{
    FX_EXPLOSION,
    FX_FLAMES,
    FX_SMOKE,
    FX_SPLASH,
    FX_TRACER,
    FX_JET,
    FX_LIGHTNING,
    FX_GLOW,
    FX_FLASH,
};

// A place on a mesh that lets off steam or smoke.
struct Vent
{
    uint32_t Mesh, Kind; // 0 steam, 1 smoke, 2 embers
    float X, Y, Z, Size;
};

std::vector<MeshEntry> Meshes;
std::vector<Vent> Vents; // Sorted by mesh.
std::vector<SpriteFrame> Frames;
std::vector<Sprite> Sprites;
std::vector<EffectEntry> EffectTypes;
std::vector<uint8_t> VertexData;
std::vector<uint8_t> SurfaceData; // Detail textures, see assetgen/textures.py.
int SurfaceLayers = 0, SurfaceSize = 0;
std::vector<uint8_t> IndexData;
size_t VertexCount = 0;

// Instance record as the shaders see it.
struct Instance
{
    float Place[4];
    float Turn[4];
    uint8_t State[4];
};
struct Puff
{
    float Place[4];
    float Look[4];
    float Axis[4];
};
struct DecalInstance
{
    float Area[4];
    uint8_t Color[4];
    uint8_t Kind[2];
    uint8_t Pad[2];
};
struct Lamp
{
    float Place[4];
    float Color[4];
};
struct GroundVertex
{
    int16_t Place[3];
    int8_t Tilt[2]; // Normal, x and y
    uint8_t Kind[4];
};

struct View
{
    Vec3 Eye, Right, Up, Forward;
    float TanX, TanY, Distance;
    float Matrix[16];
};

GLuint SceneFrame; // The scene before the lens effects
GLuint ObjectProgram, ShadowProgram, GroundProgram, WaterProgram, DecalProgram, PuffProgram, BarProgram, PanelProgram, CardProgram, InkProgram, ChartProgram, HollowProgram, ShrinkProgram, GrowProgram, LensProgram;
GLuint ModelBuffer, ModelIndices, StreamBuffer, CornerBuffer, GroundIndices;
GLuint GroundBuffer[CHUNKS * CHUNKS];
bool GroundUsed[CHUNKS * CHUNKS];
GLuint EmptyArray;
GLuint SurfaceTexture, NoiseTexture, SightTexture, ShadowTexture, WaterTexture, PixelTexture, PaletteTexture, CursorTexture, ChartTexture;
GLuint ShadowFrame;
GLuint TargetFrame = 0; // Where Draw_Scene() draws: 0 for the window.
bool IsPortrait = false; // Without land.
int Detail = DETAIL_MEDIUM;
float Fineness = 1.0f;   // Pixels of the scene for each pixel of the window, in both directions.
GLuint PortraitFrame, PortraitResolve, PortraitPlain, PortraitTexture, LabelTexture, FontTexture;
const int MAX_PORTRAITS = 80, PORTRAIT_LEVELS = 4;
struct Portrait
{
    std::vector<Object> Objects;
    std::vector<uint8_t> Pixels; // Instead of the objects: RGBA, the lowest line first.
};
std::vector<Portrait> Portraits;
size_t PortraitsDone = 0;

std::vector<uint8_t> PaintingData;
int PaintingWidth = 0, PaintingHeight = 0;
GLuint PaintingTexture = 0, PaintingProgram = 0;
Rect PaintingTarget, PaintingSource;
float PaintingAlpha = 0;
std::vector<uint8_t> LabelData, FontData;
int FontWidth, FontHeight;
int LabelWidth = 0, LabelHeight = 0, LabelCount = 0;
int PixelWidth, PixelHeight;
bool GraphicsReady = false;
bool ChartIsEmpty = true; // The texture lost its picture.
bool HasWater = false;
bool HasGround = false;
std::string Problem;
std::vector<GroundCell> GroundCells;

GLuint Compile(GLenum type, const char* name, const char* light, const char* body)
{
    const char* parts[3] = {SHADER_HEAD, light, body};
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 3, parts, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char text[1024] = "";
        glGetShaderInfoLog(shader, sizeof(text), nullptr, text);
        DBG_ERROR("Shader %s: %s", name, text);
        Problem = std::string("shader ") + name + ": " + text;
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint Build(const char* name, const char* vertex, const char* fragment, bool light)
{
    GLuint v = Compile(GL_VERTEX_SHADER, name, "", vertex);
    GLuint f = Compile(GL_FRAGMENT_SHADER, name, light ? SHADER_LIGHT : "", fragment);
    if (v == 0 || f == 0) {
        return 0;
    }
    GLuint program = glCreateProgram();
    glAttachShader(program, v);
    glAttachShader(program, f);
    glLinkProgram(program);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    glDeleteShader(v);
    glDeleteShader(f);
    if (!ok) {
        char text[1024] = "";
        glGetProgramInfoLog(program, sizeof(text), nullptr, text);
        DBG_ERROR("Program %s: %s", name, text);
        Problem = std::string("program ") + name + ": " + text;
        return 0;
    }
    return program;
}

GLint Uniform(GLuint program, const char* name)
{
    return glGetUniformLocation(program, name);
}

uint32_t Scramble(uint32_t v)
{
    v ^= v >> 16;
    v *= 0x7feb352dU;
    v ^= v >> 15;
    v *= 0x846ca68bU;
    return v ^ (v >> 16);
}

// Own random numbers: the renderer must never touch the generators of the simulation.
struct Dice
{
    uint32_t State;
    explicit Dice(uint32_t seed)
        : State(Scramble(seed + 0x9e3779b9U))
    {
    }
    float Next()
    {
        State = Scramble(State + 0x9e3779b9U);
        return (State & 0xFFFFFF) / 16777216.0f;
    }
    float Range(float a, float b)
    {
        return a + (b - a) * Next();
    }
};

void Make_Noise()
{
    std::vector<uint8_t> pixels(NOISE_SIZE * NOISE_SIZE * 4);
    std::vector<float> sum(NOISE_SIZE * NOISE_SIZE);
    for (int channel = 0; channel < 4; channel++) {
        std::fill(sum.begin(), sum.end(), 0.0f);
        float weight = 1.0f;
        for (int grid = 8; grid <= NOISE_SIZE; grid *= 2) {
            std::vector<float> node(grid * grid);
            Dice dice(channel * 1000 + grid);
            for (float& value : node) {
                value = dice.Next() - 0.5f;
            }
            for (int y = 0; y < NOISE_SIZE; y++) {
                for (int x = 0; x < NOISE_SIZE; x++) {
                    float u = (float)x * grid / NOISE_SIZE, v = (float)y * grid / NOISE_SIZE;
                    int iu = (int)u, iv = (int)v;
                    float fu = Smooth(0, 1, u - iu), fv = Smooth(0, 1, v - iv);
                    int ju = (iu + 1) % grid, jv = (iv + 1) % grid;
                    float a = node[iv * grid + iu] * (1 - fu) + node[iv * grid + ju] * fu;
                    float b = node[jv * grid + iu] * (1 - fu) + node[jv * grid + ju] * fu;
                    sum[y * NOISE_SIZE + x] += (a * (1 - fv) + b * fv) * weight;
                }
            }
            weight *= 0.62f;
        }
        float low = *std::min_element(sum.begin(), sum.end());
        float high = *std::max_element(sum.begin(), sum.end());
        for (size_t i = 0; i < sum.size(); i++) {
            pixels[i * 4 + channel] = (uint8_t)((sum[i] - low) / (high - low) * 255.0f);
        }
    }
    glGenTextures(1, &SurfaceTexture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, SurfaceTexture);
    if (SurfaceLayers > 0) {
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, SurfaceSize, SurfaceSize, SurfaceLayers, 0, GL_RGBA, GL_UNSIGNED_BYTE, SurfaceData.data());
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    }
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);

    glGenTextures(1, &NoiseTexture);
    glBindTexture(GL_TEXTURE_2D, NoiseTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, NOISE_SIZE, NOISE_SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
}

GLuint Plain_Texture(GLint filter)
{
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return texture;
}

float Value_Noise(float x, float y)
{
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = Smooth(0, 1, x - ix), fy = Smooth(0, 1, y - iy);
    float n[4];
    for (int i = 0; i < 4; i++) {
        n[i] = (Scramble((uint32_t)(ix + (i & 1)) * 7919U + (uint32_t)(iy + (i >> 1)) * 104729U) & 0xFFFF) / 65535.0f;
    }
    return (n[0] * (1 - fx) + n[1] * fx) * (1 - fy) + (n[2] * (1 - fx) + n[3] * fx) * fy;
}

int GroundLook = LAND_PLAIN;

void Upload_Ground()
{
    const int corners = MAP_SIZE + 1;
    std::vector<float> field[4];
    for (int k = 0; k < 4; k++) {
        field[k].assign(corners * corners, 0.0f);
    }
    for (int y = 0; y < MAP_SIZE; y++) {
        for (int x = 0; x < MAP_SIZE; x++) {
            const GroundCell& cell = GroundCells[y * MAP_SIZE + x];
            if (cell.Kind == GROUND_CLEAR || cell.Kind > GROUND_ROUGH) {
                continue;
            }
            for (int c = 0; c < 4; c++) {
                if (cell.Corners & (1 << c)) {
                    field[cell.Kind - 1][(y + (c >> 1)) * corners + x + (c & 1)] = 1.0f;
                }
            }
        }
    }

    // Is every cell that touches this place part of a wall?
    auto walled = [&](float u, float v) {
        const int x0 = (int)ceilf(u) - 1, x1 = (int)floorf(u), y0 = (int)ceilf(v) - 1, y1 = (int)floorf(v);
        for (int y = std::max(0, y0); y <= std::min(MAP_SIZE - 1, y1); y++) {
            for (int x = std::max(0, x0); x <= std::min(MAP_SIZE - 1, x1); x++) {
                if (GroundCells[y * MAP_SIZE + x].Kind != GROUND_WALL) {
                    return false;
                }
            }
        }
        return true;
    };

    std::vector<uint8_t> water(corners * corners);
    HasWater = false;
    for (size_t i = 0; i < water.size(); i++) {
        water[i] = (uint8_t)(field[0][i] * 255.0f);
        HasWater = HasWater || water[i] != 0;
    }
    glBindTexture(GL_TEXTURE_2D, WaterTexture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, corners, corners, 0, GL_RED, GL_UNSIGNED_BYTE, water.data());

    // One row more on each side, so that the light has no seams between chunks.
    const int side = CHUNK * GROUND_STEPS + 1, wide = side + 2;
    std::vector<GroundVertex> mesh(side * side);
    std::vector<float> heights(wide * wide);
    for (int chunk = 0; chunk < CHUNKS * CHUNKS; chunk++) {
        int cx = chunk % CHUNKS * CHUNK, cy = chunk / CHUNKS * CHUNK;
        for (int j = -1; j <= side; j++) {
            for (int i = -1; i <= side; i++) {
                // Whole numbers have to come out exactly, the walls depend on it.
                const int gx = std::max(0, std::min(MAP_SIZE * GROUND_STEPS, cx * GROUND_STEPS + i));
                const int gy = std::max(0, std::min(MAP_SIZE * GROUND_STEPS, cy * GROUND_STEPS + j));
                float u = gx / GROUND_STEPS + (float)(gx % GROUND_STEPS) / GROUND_STEPS;
                float v = gy / GROUND_STEPS + (float)(gy % GROUND_STEPS) / GROUND_STEPS;
                int iu = std::min((int)u, MAP_SIZE - 1), iv = std::min((int)v, MAP_SIZE - 1);
                float fu = u - iu, fv = v - iv;
                float kind[4];
                for (int k = 0; k < 4; k++) {
                    const float* at = &field[k][iv * corners + iu];
                    kind[k] = (at[0] * (1 - fu) + at[1] * fu) * (1 - fv) + (at[corners] * (1 - fu) + at[corners + 1] * fu) * fv;
                }
                float bump = Value_Noise(u * 1.7f, v * 1.7f), small = Value_Noise(u * 4.3f, v * 4.3f);
                float height = -9.0f * Smooth(0.22f, 0.85f, kind[0] + (bump - 0.5f) * 0.12f * (kind[0] > 0 ? 1 : 0));
                if (kind[1] > 0.0f && (GroundLook == LAND_CITY || GroundLook == LAND_RUINS)) {
                    height += 0.9f * Smooth(0.26f, 0.32f, kind[1]); // Pavement
                } else if (kind[1] > 0.0f) {
                    float rock = kind[1] + (bump - 0.5f) * 0.30f * Smooth(0, 0.2f, kind[1]);
                    height += 15.0f * Smooth(0.30f, 0.58f, rock) + 7.0f * Smooth(0.6f, 1.0f, kind[1]) * bump
                              + 2.5f * (small - 0.5f) * Smooth(0.2f, 0.5f, kind[1]);
                }
                if (GroundCells[iv * MAP_SIZE + iu].Kind == GROUND_WALL && walled(u, v)) {
                    height = 15.0f;
                    kind[1] = 1.0f;
                }
                heights[(j + 1) * wide + i + 1] = height;
                if (i < 0 || j < 0 || i >= side || j >= side) {
                    continue;
                }
                GroundVertex& out = mesh[j * side + i];
                out.Place[0] = (int16_t)i;
                out.Place[1] = (int16_t)j;
                out.Place[2] = (int16_t)(height * 16.0f);
                for (int k = 0; k < 4; k++) {
                    out.Kind[k] = (uint8_t)(kind[k] * 255.0f);
                }
            }
        }
        for (int j = 0; j < side; j++) {
            for (int i = 0; i < side; i++) {
                const float* at = &heights[(j + 1) * wide + i + 1];
                const float across = 2.0f * CELL_SIZE / GROUND_STEPS;
                Vec3 n = Unit(Vec3{at[-1] - at[1], at[-wide] - at[wide], across});
                mesh[j * side + i].Tilt[0] = (int8_t)(n.X * 127.0f);
                mesh[j * side + i].Tilt[1] = (int8_t)(n.Y * 127.0f);
            }
        }
        glBindBuffer(GL_ARRAY_BUFFER, GroundBuffer[chunk]);
        glBufferData(GL_ARRAY_BUFFER, mesh.size() * sizeof(GroundVertex), mesh.data(), GL_STATIC_DRAW);
    }
    HasGround = true;
}

void Make_View(const Scene& scene, View& view)
{
    float aspect = scene.Window.W / std::max(1.0f, scene.Window.H);
    view.TanX = tanf(HALF_VIEW) * std::min(1.0f, aspect / 1.4f);
    view.TanY = view.TanX / aspect;
    view.Distance = scene.View.Width * 0.5f / view.TanX;
    view.Right = Vec3{1, 0, 0};
    view.Forward = Vec3{0, -cosf(PITCH), -sinf(PITCH)};
    view.Up = Vec3{0, -sinf(PITCH), cosf(PITCH)};
    view.Eye = Vec3{scene.View.X, scene.View.Y, 0} - view.Forward * view.Distance;

    float n = std::max(20.0f, view.Distance * 0.3f), f = view.Distance * 3.2f;
    Vec3 r = view.Right * (1.0f / view.TanX), u = view.Up * (1.0f / view.TanY);
    float a = (f + n) / (f - n), b = -2.0f * f * n / (f - n);
    Vec3 d = view.Forward;
    float rows[4][4] = {{r.X, r.Y, r.Z, -Dot(r, view.Eye)},
                        {u.X, u.Y, u.Z, -Dot(u, view.Eye)},
                        {d.X * a, d.Y * a, d.Z * a, -Dot(d, view.Eye) * a + b},
                        {d.X, d.Y, d.Z, -Dot(d, view.Eye)}};
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            view.Matrix[j * 4 + i] = rows[i][j];
        }
    }
}

// Area of the ground that can be seen, with a margin for tall objects.
Rect Footprint(const View& view)
{
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < 4; i++) {
        Vec3 d = view.Forward + view.Right * (view.TanX * (i & 1 ? 1.0f : -1.0f)) + view.Up * (view.TanY * (i & 2 ? 1.0f : -1.0f));
        float t = view.Eye.Z / std::max(0.05f, -d.Z);
        Vec3 p = view.Eye + d * t;
        x0 = std::min(x0, p.X);
        x1 = std::max(x1, p.X);
        y0 = std::min(y0, p.Y);
        y1 = std::max(y1, p.Y);
    }
    return Rect{x0 - 40, y0 - 40, x1 - x0 + 80, y1 - y0 + 130};
}

void Make_Sun(const Rect& area, float* matrix)
{
    Vec3 to = Unit(Vec3{-0.5f, 0.3f, 0.812f});
    Vec3 right = Unit(Cross(to, Vec3{0, 1, 0}));
    Vec3 up = Cross(right, to);
    float low[2] = {1e9f, 1e9f}, high[2] = {-1e9f, -1e9f};
    for (int i = 0; i < 8; i++) {
        Vec3 p{area.X + (i & 1 ? area.W : 0), area.Y + (i & 2 ? area.H : 0), i & 4 ? 60.0f : -10.0f};
        float c[2] = {Dot(p, right), Dot(p, up)};
        for (int k = 0; k < 2; k++) {
            low[k] = std::min(low[k], c[k]);
            high[k] = std::max(high[k], c[k]);
        }
    }
    Vec3 middle{area.X + area.W / 2, area.Y + area.H / 2, 0};
    float reach = (area.W + area.H) * 0.6f + 120.0f;
    // Moving in whole shadow pixels keeps the edges calm while scrolling.
    float axis[2][2];
    for (int k = 0; k < 2; k++) {
        float size = ceilf((high[k] - low[k]) / 32.0f) * 32.0f + 32.0f;
        float step = size / ShadowSize;
        float centre = floorf((high[k] + low[k]) / 2 / step) * step;
        axis[k][0] = 2.0f / size;
        axis[k][1] = -centre * axis[k][0];
    }
    float rows[4][4] = {{right.X * axis[0][0], right.Y * axis[0][0], right.Z * axis[0][0], axis[0][1]},
                        {up.X * axis[1][0], up.Y * axis[1][0], up.Z * axis[1][0], axis[1][1]},
                        {-to.X / reach, -to.Y / reach, -to.Z / reach, Dot(middle, to) / reach},
                        {0, 0, 0, 1}};
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            matrix[j * 4 + i] = rows[i][j];
        }
    }
}

struct Batch
{
    uint16_t Mesh;
    unsigned First, Count;
};

void Object_Attributes(size_t offset)
{
    const GLsizei stride = sizeof(Instance);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(offset));
    glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(offset + 16));
    glVertexAttribPointer(6, 4, GL_UNSIGNED_BYTE, GL_FALSE, stride, (const void*)(offset + 32));
}

void Draw_Batches(const std::vector<Batch>& batches)
{
    const GLsizei stride = 12;
    glBindBuffer(GL_ARRAY_BUFFER, ModelBuffer);
    glVertexAttribPointer(0, 3, GL_SHORT, GL_FALSE, stride, (const void*)0);
    glVertexAttribPointer(1, 2, GL_BYTE, GL_FALSE, stride, (const void*)6);
    glVertexAttribPointer(2, 3, GL_BYTE, GL_TRUE, stride, (const void*)8);
    glVertexAttribPointer(3, 1, GL_UNSIGNED_BYTE, GL_FALSE, stride, (const void*)11);
    for (int i = 0; i < 7; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, i >= 4 ? 1 : 0);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ModelIndices);
    glBindBuffer(GL_ARRAY_BUFFER, StreamBuffer);
    for (const Batch& batch : batches) {
        const MeshEntry& mesh = Meshes[batch.Mesh];
        Object_Attributes(batch.First * sizeof(Instance));
        glDrawElementsInstanced(GL_TRIANGLES,
                                mesh.IndexCount,
                                GL_UNSIGNED_INT,
                                (const void*)(size_t)(mesh.FirstIndex * 4),
                                batch.Count);
    }
    for (int i = 0; i < 7; i++) {
        glDisableVertexAttribArray(i);
        glVertexAttribDivisor(i, 0);
    }
}

void Add_Lamp(std::vector<Lamp>& lamps, float x, float y, float z, float radius, float r, float g, float b)
{
    // Several fires in one place shine like the brightest and a little more, or a falling house would blind.
    for (Lamp& lamp : lamps) {
        if (fabsf(lamp.Place[0] - x) + fabsf(lamp.Place[1] - y) < 0.35f * std::max(radius, lamp.Place[3])) {
            const float more = 0.25f, colour[3] = {r, g, b};
            for (int i = 0; i < 3; i++) {
                const float high = std::max(lamp.Color[i], colour[i]);
                lamp.Color[i] = std::min(high + more * std::min(lamp.Color[i], colour[i]), std::max(high, 4.0f));
            }
            lamp.Place[3] = std::max(lamp.Place[3], radius);
            return;
        }
    }
    lamps.push_back(Lamp{{x, y, z, radius}, {r, g, b, 1.0f}});
}

void Add_Puff(std::vector<Puff>& puffs, Vec3 at, float radius, float heat, float alpha, float seed, float kind = 0)
{
    puffs.push_back(Puff{{at.X, at.Y, at.Z, radius}, {heat, alpha, seed, 0}, {0, 0, 0, kind}});
}

void Add_Streak(std::vector<Puff>& puffs, Vec3 at, Vec3 along, float width, float length, float heat, float alpha, float kind = 0)
{
    puffs.push_back(Puff{{at.X, at.Y, at.Z, width}, {heat, alpha, 0, length}, {along.X, along.Y, along.Z, kind}});
}

Vec3 Compass(float direction)
{
    float a = direction * 0.785398f;
    return Vec3{sinf(a), -cosf(a), 0};
}

// Steam and smoke from the vents of a mesh: puffs that rise, drift with the wind and fade, over and over.
void Add_Vents(const Object& object, double time, std::vector<Puff>& puffs)
{
    std::vector<Vent>::const_iterator vent = std::lower_bound(
        Vents.begin(), Vents.end(), object.Mesh, [](const Vent& v, uint16_t mesh) { return v.Mesh < mesh; });
    const float c = cosf(object.Angle), s = sinf(object.Angle);
    for (; vent != Vents.end() && vent->Mesh == object.Mesh; ++vent) {
        Vec3 at{object.X + vent->X * c + vent->Y * s, object.Y - vent->X * s + vent->Y * c, object.Z + vent->Z};
        const bool steam = vent->Kind == 0, embers = vent->Kind == 2;
        // Every vent has its own rhythm. Steam comes in bursts, smoke all the time.
        const float own = fmodf(fabsf(object.X * 0.137f + object.Y * 0.071f + vent->X * 1.7f + vent->Y * 2.3f), 1.0f);
        const float life = steam ? 1.6f : embers ? 1.8f : 4.2f;
        const int parts = steam ? 7 : 11;
        const float rate = parts / life;
        const double beat = time * rate + own * 17.0;
        for (int i = 0; i < parts; i++) {
            const double number = floor(beat) - i;
            const float age = (float)(beat - number) / rate;
            const float t = age / life;
            if (t >= 1.0f || number < 0) {
                continue;
            }
            Dice dice((uint32_t)(number * 7.0 + own * 9973.0));
            const float born = (float)fmod(number / rate / 3.7 + own, 1.0);
            if (steam && born > 0.45f) {
                continue;
            }
            const float climb = vent->Size * (steam ? 5.0f : 6.5f) * sqrtf(t);
            Vec3 p = at + Vec3{t * t * vent->Size * 4.5f + dice.Range(-0.3f, 0.3f) * vent->Size, -t * vent->Size * 1.2f, climb};
            if (embers) {
                Add_Puff(puffs, p, 0.35f + vent->Size * 0.1f, 1.1f - 0.7f * t, 1.0f - t, dice.Next());
            } else {
                const float fade = Smooth(0, 0.12f, t) * (1.0f - Smooth(0.35f, 1.0f, t));
                Add_Puff(puffs, p, vent->Size * (0.75f + 2.0f * t), steam ? 0.0f : -0.74f, fade * (steam ? 0.85f : 0.80f), dice.Next(), steam ? 1.0f : 0.0f);
            }
        }
    }
}

void Expand_Effect(const Effect& effect, double time, std::vector<Puff>& puffs, std::vector<Lamp>& lamps)
{
    if (effect.Id >= EffectTypes.size()) {
        return;
    }
    const EffectEntry& type = EffectTypes[effect.Id];
    const float size = type.W * effect.Scale;
    const float t = Clamp(effect.Progress, 0.0f, 1.0f);
    const Vec3 at{effect.X, effect.Y, effect.Z};
    Dice dice(effect.Seed ^ (uint32_t)(type.Seed * 7919));

    switch ((int)type.Kind) {
    case FX_EXPLOSION: {
        bool flat = type.Flat > 0.5f;
        float open = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        int count = 5 + (int)std::min(9.0f, size / 7.0f);
        for (int i = 0; i < count; i++) { // smoke first, so that fire covers it
            float a = dice.Range(0, 6.283f), d = dice.Range(0.05f, 0.34f) * size, lift = dice.Next();
            float late = Clamp((t - 0.12f - 0.2f * dice.Next()) / 0.7f, 0.0f, 1.0f);
            Vec3 p = at + Vec3{cosf(a) * d * (0.5f + 0.7f * open), sinf(a) * d * (0.5f + 0.7f * open),
                               size * (0.10f + (0.25f + type.Rise) * lift * (0.3f + 1.2f * late))};
            float fade = Smooth(0.0f, 0.2f, late) * (1.0f - Smooth(0.45f, 1.0f, late));
            Add_Puff(puffs, p, size * (0.12f + 0.20f * late), -0.55f * (1 - 0.5f * late), fade * 0.62f * type.Smoke, dice.Next());
        }
        for (int i = 0; i < count + 2; i++) {
            float a = dice.Range(0, 6.283f), d = dice.Range(0.0f, 0.26f) * size, lift = dice.Next();
            float own = Clamp(t * dice.Range(1.5f, 2.6f), 0.0f, 1.0f);
            Vec3 p = at + Vec3{cosf(a) * d * open, sinf(a) * d * open,
                               flat ? 1.5f : size * (0.06f + 0.30f * lift * open)};
            float fade = 1.0f - Smooth(0.55f, 1.0f, own);
            Add_Puff(puffs, p, size * (0.10f + 0.16f * sqrtf(own)), std::max(0.05f, 1.05f - own * 0.95f), fade, dice.Next());
        }
        int sparks = (int)type.Sparks;
        if (Detail == DETAIL_LOW) {
            sparks /= 2;
        } else if (!flat && size > 14.0f) {
            // The blast runs over the ground, and pieces fly with a tail of smoke behind them.
            const float run = Clamp(t * 1.9f, 0.0f, 1.0f);
            if (run < 1.0f) {
                Add_Puff(puffs, Vec3{at.X, at.Y, at.Z + 0.6f}, size * (0.25f + 0.95f * sqrtf(run)), 0, 0.50f * (1.0f - run) * (1.0f - run), dice.Next(), 4);
            }
            const int pieces = std::min(Detail == DETAIL_HIGH ? 14 : 7, (int)(size / (Detail == DETAIL_HIGH ? 3.0f : 6.0f)));
            for (int i = 0; i < pieces; i++) {
                const float a = dice.Range(0, 6.283f), speed = dice.Range(0.5f, 1.25f) * size, climb = dice.Range(0.9f, 2.0f) * size, chunk = dice.Range(0.5f, 1.1f);
                for (int tail = 5; tail >= 0; tail--) {
                    const float then = t - tail * 0.035f, z = climb * then - 2.1f * size * then * then;
                    if (then <= 0.0f || z < 0.3f) {
                        continue;
                    }
                    const Vec3 p = at + Vec3{cosf(a) * speed * then, sinf(a) * speed * then, z};
                    if (tail == 0) {
                        Add_Puff(puffs, p, chunk, 0, 1.0f, dice.Next(), 6);
                    } else {
                        Add_Puff(puffs, p, chunk * (0.7f + 0.35f * tail), t < 0.25f ? 0.8f - 0.12f * tail : -0.6f, (0.5f - 0.08f * tail) * (1.0f - t), i * 0.17f);
                    }
                }
            }
        }
        for (int i = 0; i < sparks; i++) {
            float a = dice.Range(0, 6.283f), speed = dice.Range(0.35f, 0.95f) * size, climb = dice.Range(0.4f, 1.3f) * size;
            float z = climb * t - 1.5f * size * t * t;
            if (z < 0.0f || t > 0.92f) {
                continue;
            }
            Vec3 way{cosf(a) * speed, sinf(a) * speed, climb - 3.0f * size * t};
            Add_Streak(puffs, at + Vec3{cosf(a) * speed * t, sinf(a) * speed * t, z}, way, 0.55f, 1.5f + 2.5f * (1 - t), 0.95f - 0.4f * t, 1.0f - t);
        }
        float power = (1.0f - Smooth(0.0f, 0.75f, t));
        if (power > 0.02f) {
            Add_Lamp(lamps, at.X, at.Y, at.Z + size * 0.35f, 26.0f + size * 2.6f, 3.0f * power, 1.6f * power, 0.55f * power);
        }
        if (t < 0.16f) {
            Add_Puff(puffs, at + Vec3{0, 0, size * 0.15f}, size * 0.36f, 1.1f, 0.7f * (1.0f - t / 0.16f), dice.Next());
        }
        break;
    }
    case FX_FLAMES: {
        float width = type.W * effect.Scale, height = type.H * effect.Scale;
        float life = Smooth(0.0f, 0.1f, t) * (1.0f - Smooth(0.85f, 1.0f, t));
        int count = 7 + (int)(width / 5);
        for (int i = 0; i < count; i++) {
            float phase = fmodf((float)fmod(time * dice.Range(0.9f, 1.6f), 1000.0) + dice.Next(), 1.0f);
            float a = dice.Range(0, 6.283f), d = dice.Range(0, 0.30f) * width * (1 - phase * 0.7f);
            Vec3 p = at + Vec3{cosf(a) * d, sinf(a) * d, 1.0f + phase * height * 0.85f};
            Add_Puff(puffs, p, width * (0.24f - 0.13f * phase), 0.95f - 0.75f * phase, life * Smooth(0, 0.15f, phase) * (1 - Smooth(0.6f, 1, phase)),
                     dice.Next());
        }
        for (int i = 0; i < 4; i++) {
            float phase = fmodf((float)fmod(time * 0.45, 1000.0) + i * 0.25f + dice.Next() * 0.1f, 1.0f);
            Add_Puff(puffs, at + Vec3{phase * 5.0f, -phase * 2.0f, height * (0.7f + 1.2f * phase)}, width * (0.18f + 0.30f * phase), -0.72f,
                     life * 0.42f * Smooth(0, 0.3f, phase) * (1 - phase), dice.Next());
        }
        float flicker = 0.75f + 0.25f * sinf((float)fmod(time, 1000.0) * 13.0f + type.Seed);
        Add_Lamp(lamps, at.X, at.Y, at.Z + height * 0.5f, 18 + width * 2.4f, 2.4f * life * flicker, 1.05f * life * flicker, 0.28f * life * flicker);
        break;
    }
    case FX_SMOKE: {
        float life = Smooth(0.0f, 0.1f, t) * (1.0f - Smooth(0.75f, 1.0f, t));
        for (int i = 0; i < 9; i++) {
            float phase = fmodf((float)fmod(time * 0.35, 1000.0) + i / 9.0f, 1.0f);
            Add_Puff(puffs, at + Vec3{phase * size * 0.35f + dice.Range(-1, 1), dice.Range(-1, 1), phase * size * 1.1f}, size * (0.09f + 0.24f * phase),
                     -type.Smoke * 1.3f, life * 0.55f * Smooth(0, 0.15f, phase) * (1 - phase), dice.Next());
        }
        break;
    }
    case FX_SPLASH:
        for (int i = 0; i < 14; i++) {
            float a = i * 0.449f + dice.Next(), speed = dice.Range(0.15f, 0.5f) * size, climb = dice.Range(0.7f, 1.6f) * size;
            float z = climb * t - 1.6f * size * t * t;
            if (z > -2.0f) {
                Add_Puff(puffs, at + Vec3{cosf(a) * speed * t, sinf(a) * speed * t, z}, size * (0.05f + 0.10f * t), 0, (1 - t) * 0.9f, dice.Next(), 3);
            }
        }
        break;
    case FX_TRACER: {
        Vec3 way = Compass(type.Seed);
        if ((int)(t * 6.0f + 0.01f) % 2 == 0) {
            Add_Puff(puffs, at + way * 2.0f + Vec3{0, 0, 4}, 2.6f, 1.2f, 0.9f, dice.Next());
            Add_Streak(puffs, at + way * (size * 0.8f) + Vec3{0, 0, 4}, way, 0.7f, size * 0.7f, 1.0f, 0.9f);
            Add_Lamp(lamps, at.X + way.X * 4, at.Y + way.Y * 4, at.Z + 6, 30, 1.6f, 1.0f, 0.4f);
        }
        break;
    }
    case FX_JET: {
        Vec3 way = Compass(type.Seed);
        for (int i = 0; i < 12; i++) {
            float phase = i / 12.0f;
            if (t * 1.6f > phase && t < 0.75f + 0.25f * phase) {
                Vec3 p = at + way * (phase * size * 0.48f) + Vec3{dice.Range(-1, 1), dice.Range(-1, 1), 4 + 4 * phase};
                Add_Puff(puffs, p, 1.8f + 5.5f * phase, 1.0f - 0.6f * phase - 0.3f * t, 0.9f, dice.Next() + (float)i);
            }
        }
        Add_Lamp(lamps, at.X + way.X * size * 0.3f, at.Y + way.Y * size * 0.3f, 8, 55, 3.0f * (1 - t), 1.4f * (1 - t), 0.4f * (1 - t));
        break;
    }
    case FX_LIGHTNING:
        for (int i = 0; i < 3; i++) {
            Add_Puff(puffs, at + Vec3{dice.Range(-3, 3), dice.Range(-3, 3), 5 + dice.Range(-2, 2)}, size * 0.4f, 0, 0.8f, dice.Next(), 2);
        }
        Add_Lamp(lamps, at.X, at.Y, at.Z + 8, 50, 0.8f, 1.5f, 3.2f);
        break;
    default:
        Add_Puff(puffs, at, std::max(1.6f, type.H * effect.Scale), 1.1f, 1.0f, dice.Next());
        Add_Streak(puffs, at, Vec3{0, 0, 1}, 0.5f, 1.0f, 1.0f, 0.5f);
        break;
    }
}

void Expand_Plume(const Plume& plume, double time, std::vector<Puff>& puffs)
{
    const Vec3 at{plume.X, plume.Y, plume.Z};
    const float size = plume.Size, t = plume.Life > 0 ? Clamp(plume.Age / plume.Life, 0.0f, 1.0f) : 0.0f;
    Dice dice(plume.Seed);
    if (plume.Kind == PLUME_COLLAPSE) {
        // Dust rolls outwards and hangs in the air for a while.
        const int count = Detail == DETAIL_HIGH ? 34 : 18;
        const float open = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        for (int i = 0; i < count; i++) {
            const float a = dice.Range(0, 6.283f), d = dice.Range(0.15f, 0.62f) * size * (0.45f + 0.85f * open);
            const Vec3 p = at + Vec3{cosf(a) * d + t * 5.0f, sinf(a) * d * 0.9f - t * 2.0f, 1.5f + dice.Next() * size * (0.10f + 0.30f * open)};
            const float fade = Smooth(0.0f, 0.10f, t) * (1.0f - Smooth(0.35f, 1.0f, t));
            Add_Puff(puffs, p, size * (0.13f + 0.18f * open) * dice.Range(0.7f, 1.2f), -0.12f - 0.25f * dice.Next(), fade * 0.62f, dice.Next());
        }
        return;
    }
    // Puffs climb one after the other, drift with the wind and grow.
    const bool lasts = plume.Kind == PLUME_DAMAGE;
    const int parts = Detail == DETAIL_HIGH ? 12 : 7;
    const float life = lasts ? 1.0f : Smooth(0.0f, 0.08f, t) * (1.0f - Smooth(0.45f, 1.0f, t));
    const float own = dice.Next(), slow = lasts ? 0.22f : 0.30f;
    for (int i = 0; i < parts; i++) {
        const double beat = time * slow + (double)i / parts + own;
        const float phase = (float)(beat - floor(beat));
        // A puff that would have left the ground before the explosion does not exist.
        if (!lasts && phase / slow > plume.Age) {
            continue;
        }
        Dice each((uint32_t)(int64_t)floor(beat) * 31u + i * 7919u + plume.Seed);
        const Vec3 p = at + Vec3{phase * size * 0.55f + each.Range(-0.12f, 0.12f) * size, -phase * size * 0.16f + each.Range(-0.12f, 0.12f) * size, phase * size * 1.35f};
        const float fade = Smooth(0.0f, 0.12f, phase) * (1.0f - Smooth(0.35f, 1.0f, phase));
        Add_Puff(puffs, p, size * (0.13f + 0.30f * phase), -0.74f + 0.22f * phase, life * fade * (lasts ? 0.55f : 0.62f), each.Next());
    }
}

// Drops and flakes in a box around the view. They keep their place in the world while the view moves.
void Add_Weather(const Scene& scene, const View& view, std::vector<Puff>& puffs)
{
    if (scene.Rain < 0.02f || Detail == DETAIL_LOW || scene.Theater == 2) {
        return;
    }
    const bool snow = scene.Theater == 1;
    const float wide = scene.View.Width * 1.35f, high = view.Distance * 0.55f, pixel = 1.0f / std::max(0.1f, Pixels_Per_Unit(scene) * Fineness);
    const int count = (int)((Detail == DETAIL_HIGH ? 1100 : 480) * scene.Rain);
    const double time = fmod(scene.Time, 3600.0);
    Dice dice(4711);
    for (int i = 0; i < count; i++) {
        const float hx = dice.Next(), hy = dice.Next(), hz = dice.Next(), some = dice.Next();
        const float fall = snow ? high * (0.05f + 0.04f * some) : high * (0.95f + 0.35f * some);
        const float down = (float)fmod(hz * high + time * fall, high), z = high - down;
        // The wind carries them along while they fall.
        const float drift = snow ? 0.55f * down + sinf((float)fmod(time, 628.318) * (0.6f + some) + i) * wide * 0.006f : 0.16f * down;
        const float x = scene.View.X + fmodf(fmodf(hx * wide + drift - scene.View.X, wide) + wide, wide) - wide / 2;
        const float y = scene.View.Y + fmodf(fmodf(hy * wide - drift * 0.35f - scene.View.Y, wide) + wide, wide) - wide / 2;
        if (snow) {
            Add_Puff(puffs, Vec3{x, y, z}, pixel * (1.6f + 3.4f * some * some), 0, 0.75f * Smooth(0, 0.08f, down / high), some, 7);
        } else {
            Add_Streak(puffs, Vec3{x, y, z}, Vec3{0.16f, -0.056f, -1.0f}, pixel * 0.85f, high * 0.028f * (0.7f + some), 0, 0.26f, 5);
        }
    }
    if (!snow) {
        // Rings where drops hit the ground.
        const int rings = (int)((Detail == DETAIL_HIGH ? 260 : 90) * scene.Rain);
        for (int i = 0; i < rings; i++) {
            const double beat = time * 2.6 + dice.Next() * 17.0;
            const float phase = (float)(beat - floor(beat));
            Dice each((uint32_t)floor(beat) * 131u + i * 7919u);
            const float x = scene.View.X + (each.Next() - 0.5f) * wide, y = scene.View.Y + (each.Next() - 0.5f) * wide;
            Add_Puff(puffs, Vec3{x, y, 0.35f}, 0.5f + 1.7f * phase, 1.0f, 0.34f * (1.0f - phase), 0, 4);
        }
    }
}

GLuint CurrentProgram;

void Common_Uniforms(GLuint program, const Scene& scene, const View& view, const float* sun, const std::vector<Lamp>& lamps)
{
    CurrentProgram = program;
    glUseProgram(program);
    glUniformMatrix4fv(Uniform(program, "uView"), 1, GL_FALSE, view.Matrix);
    glUniformMatrix4fv(Uniform(program, "uSunMatrix"), 1, GL_FALSE, sun);
    glUniform3f(Uniform(program, "uEye"), view.Eye.X, view.Eye.Y, view.Eye.Z);
    glUniform4f(Uniform(program, "uMap"), scene.Map.X, scene.Map.Y, scene.Map.X + scene.Map.W, scene.Map.Y + scene.Map.H);
    glUniform1f(Uniform(program, "uSnow"), scene.Theater == 1 ? 1.0f : 0.0f);
    glUniform1i(Uniform(program, "uLook"), IsPortrait ? LAND_PLAIN : scene.Look);
    glUniform1f(Uniform(program, "uNight"), scene.IsNight && !IsPortrait ? 1.0f : 0.0f);
    // Pixels for each unit of the ground, a cell has 24 units.
    glUniform1f(Uniform(program, "uNear"), IsPortrait || Detail == DETAIL_LOW ? 0.0f : Smooth(3.4f, 6.4f, Pixels_Per_Unit(scene) * Fineness));
    glUniform1f(Uniform(program, "uRain"), IsPortrait ? 0.0f : scene.Rain);
    glUniform1f(Uniform(program, "uWet"), IsPortrait ? 0.0f : scene.Wet);
    glUniform1f(Uniform(program, "uMark"), TargetFrame != 0 && TargetFrame == SceneFrame ? 1.0f : 0.0f);
    glUniform1f(Uniform(program, "uTime"), (float)fmod(scene.Time, 1000.0));
    glUniform1i(Uniform(program, "uNoise"), 0);
    glUniform1i(Uniform(program, "uShadow"), 1);
    glUniform1i(Uniform(program, "uSight"), 2);
    glUniform1i(Uniform(program, "uSurface"), 4);
    int count = std::min((int)lamps.size(), MAX_LAMPS);
    glUniform1i(Uniform(program, "uLampCount"), count);
    if (count > 0) {
        float place[MAX_LAMPS * 4], color[MAX_LAMPS * 4];
        for (int i = 0; i < count; i++) {
            memcpy(place + i * 4, lamps[i].Place, 16);
            memcpy(color + i * 4, lamps[i].Color, 16);
        }
        glUniform4fv(Uniform(program, "uLamp"), count, place);
        glUniform4fv(Uniform(program, "uLampColor"), count, color);
    }
}

void Quad_Corners()
{
    glBindBuffer(GL_ARRAY_BUFFER, CornerBuffer);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (const void*)0);
    glVertexAttribDivisor(0, 0);
}

template <class T> void Stream(const std::vector<T>& data)
{
    glBindBuffer(GL_ARRAY_BUFFER, StreamBuffer);
    glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(T), data.data(), GL_STREAM_DRAW);
}

// Tufts of grass and stones on open ground. Their places follow from the map cell, so they never move.
void Strew(const Scene& scene, const Rect& area, std::vector<Object>& out)
{
    static int sprite = -2;
    if (sprite == -2) {
        sprite = Find_Sprite("SCATTER");
    }
    if (sprite < 0 || GroundCells.empty() || scene.Theater == 2) {
        return;
    }
    const unsigned kinds = Frame_Count(sprite);
    const int x0 = std::max(1, (int)(area.X / CELL_SIZE)), x1 = std::min(MAP_SIZE - 2, (int)((area.X + area.W) / CELL_SIZE));
    const int y0 = std::max(1, (int)(area.Y / CELL_SIZE)), y1 = std::min(MAP_SIZE - 2, (int)((area.Y + area.H) / CELL_SIZE));
    // Seen from far above they would only cost time.
    const int most = scene.View.Width < 420 ? 7 : scene.View.Width < 700 ? 5 : scene.View.Width < 950 ? 2 : 0;
    const int full = Detail == DETAIL_LOW ? most / 2 : Detail == DETAIL_HIGH ? most * 3 / 2 : most;
    // Little grows in a city, in the desert and on ashes.
    const bool bare = scene.Look != LAND_PLAIN && scene.Look != LAND_AUTUMN;
    const int count = bare ? (full + 1) / 2 : full;
    std::vector<uint8_t> paved(MAP_SIZE * MAP_SIZE);
    for (const Decal& d : scene.Decals) {
        if (d.Kind == DECAL_CONCRETE || d.Kind == DECAL_ORE) {
            for (int y = std::max(0, (int)(d.Y / CELL_SIZE)); y <= std::min(MAP_SIZE - 1, (int)((d.Y + d.Height - 1) / CELL_SIZE)); y++) {
                for (int x = std::max(0, (int)(d.X / CELL_SIZE)); x <= std::min(MAP_SIZE - 1, (int)((d.X + d.Width - 1) / CELL_SIZE)); x++) {
                    paved[y * MAP_SIZE + x] = 1;
                }
            }
        }
    }
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const int cell = y * MAP_SIZE + x;
            if (GroundCells[cell].Kind != GROUND_CLEAR || paved[cell] || scene.Sight[cell] == 0) {
                continue;
            }
            Dice dice(cell * 7919u + 17u);
            for (int i = 0; i < count; i++) {
                float px = (x + dice.Next()) * CELL_SIZE, py = (y + dice.Next()) * CELL_SIZE;
                // Grass grows in groups; ten tufts, four bushes and five groups of stones, see scatter() in scenery.py.
                const float lush = Value_Noise(px / 61.0f, py / 61.0f) * 0.7f + Value_Noise(px / 17.0f, py / 17.0f) * 0.3f;
                const float pick = dice.Next(), which = dice.Next() * 0.999f, turn = dice.Next() * 6.28f, size = dice.Next();
                unsigned kind = (unsigned)(which * 10);
                float scale = 0.6f + 0.55f * size;
                if (pick > (scene.Look == LAND_DESERT || scene.Look == LAND_VOLCANO ? 0.80f : 0.955f)) {
                    kind = 14 + (unsigned)(which * 5);
                    scale = 0.5f + 0.7f * size;
                } else if (pick > 0.90f && lush > 0.45f) {
                    kind = 10 + (unsigned)(which * 4);
                    scale = 0.65f + 0.5f * size;
                } else if (lush < (bare ? 0.62f : 0.42f)) {
                    continue;
                }
                const SpriteFrame* frame = Get_Frame(sprite, kind % kinds);
                Object object = {frame->Mesh, px, py, 0, turn, scale, 1, 1, 0, 0, 0, 0};
                out.push_back(object);
            }
        }
    }
}

void Draw_Scene(const Scene& scene, int width, int height)
{
    View view;
    Make_View(scene, view);
    Rect area = Footprint(view);

    // Objects sorted by mesh, so that equal ones are drawn together.
    std::vector<const Object*> order;
    order.reserve(scene.Objects.size());
    for (const Object& object : scene.Objects) {
        if (object.Mesh < Meshes.size()) {
            float r = Meshes[object.Mesh].Radius * object.Scale + 30.0f;
            if (object.X + r > area.X && object.X - r < area.X + area.W && object.Y + r > area.Y && object.Y - r < area.Y + area.H) {
                order.push_back(&object);
            }
        }
    }
    std::vector<Object> strewn;
    if (!IsPortrait) {
        Strew(scene, area, strewn);
    }
    for (const Object& object : strewn) {
        order.push_back(&object);
    }
    std::stable_sort(order.begin(), order.end(), [](const Object* a, const Object* b) { return a->Mesh < b->Mesh; });
    std::vector<Instance> instances(order.size());
    std::vector<Batch> batches;
    for (size_t i = 0; i < order.size(); i++) {
        const Object& o = *order[i];
        Instance& out = instances[i];
        out = Instance{{o.X, o.Y, o.Z, o.Scale}, {cosf(o.Angle), sinf(o.Angle), o.Rise, o.Alpha}, {o.Team, o.Damage, o.Burn, o.Glow}};
        if (batches.empty() || batches.back().Mesh != o.Mesh) {
            batches.push_back(Batch{o.Mesh, (unsigned)i, 0});
        }
        batches.back().Count++;
    }

    std::vector<Puff> puffs;
    std::vector<Lamp> lamps;
    for (const Effect& effect : scene.Effects) {
        Expand_Effect(effect, scene.Time, puffs, lamps);
    }
    for (const Dust& dust : scene.Dusts) {
        Dice dice(dust.Seed);
        const float fade = Smooth(0.0f, 0.15f, dust.Age) * (1.0f - dust.Age);
        for (int i = 0; i < 2; i++) {
            Vec3 at = {dust.X + dice.Range(-3.5f, 3.5f) + dust.Age * 3.0f, dust.Y + dice.Range(-2.5f, 2.5f), 1.0f + dust.Age * dice.Range(3, 6)};
            Add_Puff(puffs, at, 1.8f + 4.2f * sqrtf(dust.Age), scene.Theater == 1 ? -0.05f : -0.18f, fade * 0.34f, dice.Next(), scene.Theater == 1 ? 1.0f : 0.0f);
        }
    }
    for (const Object& object : scene.Objects) {
        if (object.Alpha >= 0.99f && object.Rise >= 0.99f) {
            Add_Vents(object, scene.Time, puffs);
        }
    }
    for (const Plume& plume : scene.Plumes) {
        Expand_Plume(plume, scene.Time, puffs);
    }
    for (const Beam& beam : scene.Beams) {
        Vec3 a{beam.X0, beam.Y0, beam.Z0}, b{beam.X1, beam.Y1, beam.Z1};
        Vec3 way = b - a;
        float length = sqrtf(Dot(way, way));
        Dice dice((uint32_t)(scene.Time * 30));
        int parts = std::max(2, (int)(length / 9));
        Vec3 last = a;
        for (int i = 1; i <= parts; i++) {
            Vec3 next = a + way * ((float)i / parts);
            if (i < parts) {
                next = next + Vec3{dice.Range(-4, 4), dice.Range(-4, 4), dice.Range(-3, 5)};
            }
            Vec3 step = next - last;
            Add_Streak(puffs, last + step * 0.5f, step, beam.Width, sqrtf(Dot(step, step)) * 0.62f, 0, 1.0f, 2);
            last = next;
        }
        Add_Lamp(lamps, b.X, b.Y, b.Z + 6, 70, 1.2f, 2.2f, 5.0f);
    }
    if (!IsPortrait) {
        Add_Weather(scene, view, puffs);
    }
    // The nearest and brightest lamps win.
    std::stable_sort(lamps.begin(), lamps.end(), [&](const Lamp& a, const Lamp& b) {
        float da = fabsf(a.Place[0] - scene.View.X) + fabsf(a.Place[1] - scene.View.Y);
        float db = fabsf(b.Place[0] - scene.View.X) + fabsf(b.Place[1] - scene.View.Y);
        return a.Color[0] * a.Place[3] / (100 + da) > b.Color[0] * b.Place[3] / (100 + db);
    });

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    float sun[16];
    Make_Sun(area, sun);
    glBindFramebuffer(GL_FRAMEBUFFER, ShadowFrame);
    glViewport(0, 0, ShadowSize, ShadowSize);
    glClear(GL_DEPTH_BUFFER_BIT);
    glUseProgram(ShadowProgram);
    glUniformMatrix4fv(Uniform(ShadowProgram, "uView"), 1, GL_FALSE, sun);
    Stream(instances);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);
    if (!batches.empty()) {
        Draw_Batches(batches);
    }

    const GLsizei ground_count = CHUNK * GROUND_STEPS * CHUNK * GROUND_STEPS * 6;
    auto draw_ground = [&](GLuint program) {
        GLint place = Uniform(program, "uChunk");
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, GroundIndices);
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        glEnableVertexAttribArray(2);
        for (int chunk = 0; chunk < CHUNKS * CHUNKS; chunk++) {
            float size = CHUNK * CELL_SIZE, x = chunk % CHUNKS * size, y = chunk / CHUNKS * size;
            if (x + size < area.X || x > area.X + area.W || y + size < area.Y || y > area.Y + area.H) {
                continue;
            }
            glUniform2f(place, x, y);
            glBindBuffer(GL_ARRAY_BUFFER, GroundBuffer[chunk]);
            glVertexAttribPointer(0, 3, GL_SHORT, GL_FALSE, sizeof(GroundVertex), (const void*)0);
            glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GroundVertex), (const void*)8);
            glVertexAttribPointer(2, 2, GL_BYTE, GL_TRUE, sizeof(GroundVertex), (const void*)6);
            glDrawElements(GL_TRIANGLES, ground_count, GL_UNSIGNED_SHORT, nullptr);
        }
        glDisableVertexAttribArray(1);
        glDisableVertexAttribArray(2);
    };
    glDisable(GL_POLYGON_OFFSET_FILL);

    glBindFramebuffer(GL_FRAMEBUFFER, TargetFrame);
    const float fine = TargetFrame != 0 && TargetFrame == SceneFrame ? Fineness : 1.0f;
    glViewport((GLint)(scene.Window.X * fine),
               (GLint)((height - scene.Window.Y - scene.Window.H) * fine),
               (GLsizei)(scene.Window.W * fine),
               (GLsizei)(scene.Window.H * fine));
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, ShadowTexture);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, SightTexture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, MAP_SIZE, MAP_SIZE, GL_RED, GL_UNSIGNED_BYTE, scene.Sight);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, WaterTexture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, NoiseTexture);

    static const float TEAM[16][3] = {
        {0.62f, 0.42f, 0.06f}, {0.06f, 0.30f, 0.62f}, {0.55f, 0.035f, 0.025f}, {0.07f, 0.36f, 0.08f},
        {0.68f, 0.20f, 0.03f}, {0.30f, 0.32f, 0.35f}, {0.05f, 0.08f, 0.50f},   {0.24f, 0.12f, 0.05f},
        {0.30f, 0.06f, 0.42f}, {0.62f, 0.42f, 0.06f}, {0.45f, 0.45f, 0.45f},   {0.62f, 0.42f, 0.06f},
        {0.62f, 0.42f, 0.06f}, {0.62f, 0.42f, 0.06f}, {0.62f, 0.42f, 0.06f},   {0.35f, 0.35f, 0.33f}};
    Common_Uniforms(ObjectProgram, scene, view, sun, lamps);
    for (int i = 0; i < 16; i++) {
        std::string name = "uTeams[" + std::to_string(i) + "]";
        glUniform3f(Uniform(ObjectProgram, name.c_str()), TEAM[i][0], TEAM[i][1], TEAM[i][2]);
    }
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D_ARRAY, SurfaceTexture);
    glActiveTexture(GL_TEXTURE0);
    if (!batches.empty()) {
        Draw_Batches(batches);
    }

    if (HasGround && !IsPortrait) {
        Common_Uniforms(GroundProgram, scene, view, sun, lamps);
        glUniform1i(Uniform(GroundProgram, "uTheater"), scene.Theater);
        draw_ground(GroundProgram);
    }

    glEnable(GL_BLEND);
    if (TargetFrame != 0 && TargetFrame == SceneFrame) {
        // The transparency marks machines and houses, smoke covers the mark.
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
    } else {
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    }
    glDepthMask(GL_FALSE);
    std::vector<DecalInstance> decals;
    // Contact shadows tie things to the ground.
    for (const Object* o : order) {
        const MeshEntry& mesh = Meshes[o->Mesh];
        if ((!strewn.empty() && o >= &strewn.front() && o <= &strewn.back()) || o->Z > 1.0f || o->Alpha < 0.99f || mesh.Radius > 20.0f || mesh.Height < 1.5f || o->Scale < 0.99f
            || (mesh.Height < 5.0f && mesh.Radius > 8.0f)) {
            continue; // Large buildings bring their own concrete, ore lies flat.
        }
        float size = std::min(mesh.Radius, 17.0f) * 1.25f;
        DecalInstance out = {{o->X - size, o->Y - size, size * 2, size * 2}, {0, 0, 0, 255}, {DECAL_SHADE, (uint8_t)(mesh.Radius < 7.0f ? 130 : 210)}, {0, 0}};
        decals.push_back(out);
    }
    if (!scene.Decals.empty() || !decals.empty()) {
        std::vector<DecalInstance> flat;
        for (const Decal& d : scene.Decals) {
            DecalInstance out = {{d.X, d.Y, d.Width, d.Height},
                                 {(uint8_t)d.Color, (uint8_t)(d.Color >> 8), (uint8_t)(d.Color >> 16), (uint8_t)(d.Color >> 24)},
                                 {d.Kind, d.Strength},
                                 {0, 0}};
            flat.push_back(out);
        }
        decals.insert(decals.begin(), flat.begin(), flat.end());
        Common_Uniforms(DecalProgram, scene, view, sun, lamps);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-2.0f, -4.0f);
        Stream(decals);
        for (int i = 1; i <= 3; i++) {
            glEnableVertexAttribArray(i);
            glVertexAttribDivisor(i, 1);
        }
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(DecalInstance), (const void*)0);
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(DecalInstance), (const void*)16);
        glVertexAttribPointer(3, 2, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(DecalInstance), (const void*)20);
        Quad_Corners();
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)decals.size());
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
    if (HasWater && !IsPortrait) {
        Common_Uniforms(WaterProgram, scene, view, sun, lamps);
        glUniform1i(Uniform(WaterProgram, "uWater"), 3);
        for (int i = 1; i <= 3; i++) {
            glDisableVertexAttribArray(i);
        }
        Quad_Corners();
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    if (!puffs.empty()) {
        Common_Uniforms(PuffProgram, scene, view, sun, lamps);
        glUniform3f(Uniform(PuffProgram, "uRight"), view.Right.X, view.Right.Y, view.Right.Z);
        glUniform3f(Uniform(PuffProgram, "uUp"), view.Up.X, view.Up.Y, view.Up.Z);
        glUniform3f(Uniform(PuffProgram, "uFrom"), view.Eye.X, view.Eye.Y, view.Eye.Z);
        Stream(puffs);
        for (int i = 1; i <= 3; i++) {
            glEnableVertexAttribArray(i);
            glVertexAttribDivisor(i, 1);
            glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(Puff), (const void*)(size_t)((i - 1) * 16));
        }
        Quad_Corners();
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)puffs.size());
    }
    for (int i = 1; i <= 3; i++) {
        glDisableVertexAttribArray(i);
        glVertexAttribDivisor(i, 0);
    }
    glDisable(GL_DEPTH_TEST);
    glViewport(0, 0, width, height);
}

void Draw_Bars(const Scene& scene, int width, int height)
{
    if (!scene.Bars.empty()) {
        struct FlatVertex
        {
            float X, Y;
            uint32_t Color;
        };
        std::vector<FlatVertex> bars;
        for (const Bar& b : scene.Bars) {
            FlatVertex v[4] = {{b.X0, b.Y0, b.Color}, {b.X1, b.Y0, b.Color}, {b.X0, b.Y1, b.Color}, {b.X1, b.Y1, b.Color}};
            const int pick[6] = {0, 1, 2, 2, 1, 3};
            for (int i : pick) {
                bars.push_back(v[i]);
            }
        }
        glUseProgram(BarProgram);
        glUniform2f(Uniform(BarProgram, "uSize"), (float)width, (float)height);
        Stream(bars);
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(FlatVertex), (const void*)0);
        glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(FlatVertex), (const void*)8);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)bars.size());
        glDisableVertexAttribArray(1);
    }
}

// The scene goes into textures first. Afterwards corners get darker, what shines gets a glow, and edges get crisp.
GLuint SceneBuffers[2], FlatFrame, FlatColor, FlatDepth;
GLuint HollowFrame, HollowTexture, ShineFrame[4], ShineTexture[4];
int PostWidth = 0, PostHeight = 0;
int Quality = 2; // 0: straight to the window, 1: without the darker corners, 2: everything.

bool Color_Target(GLuint& frame, GLuint& texture, int width, int height)
{
    if (frame == 0) {
        glGenFramebuffers(1, &frame);
        texture = Plain_Texture(GL_LINEAR);
    }
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER, frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

bool Prepare_Post(int width, int height)
{
    if (PostWidth == width && PostHeight == height) {
        return true;
    }
    glActiveTexture(GL_TEXTURE0);
    if (SceneFrame == 0) {
        glGenFramebuffers(1, &SceneFrame);
        glGenRenderbuffers(2, SceneBuffers);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, SceneFrame);
    for (int i = 0; i < 2; i++) {
        glBindRenderbuffer(GL_RENDERBUFFER, SceneBuffers[i]);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, i == 0 ? GL_RGBA8 : GL_DEPTH_COMPONENT24, width, height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, i == 0 ? GL_COLOR_ATTACHMENT0 : GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, SceneBuffers[i]);
    }
    bool good = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    good = Color_Target(FlatFrame, FlatColor, width, height) && good;
    if (FlatDepth == 0) {
        FlatDepth = Plain_Texture(GL_NEAREST);
    }
    glBindTexture(GL_TEXTURE_2D, FlatDepth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER, FlatFrame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, FlatDepth, 0);
    good = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && good;
    good = Color_Target(HollowFrame, HollowTexture, std::max(1, width / 2), std::max(1, height / 2)) && good;
    for (int i = 0; i < 4; i++) {
        good = Color_Target(ShineFrame[i], ShineTexture[i], std::max(1, width >> (i + 1)), std::max(1, height >> (i + 1))) && good;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    PostWidth = width;
    PostHeight = height;
    if (!good) {
        DBG_ERROR("Buffers for the picture are incomplete");
        Quality = 0;
    }
    return good;
}

void Draw_Post(const Scene& scene, int window_width, int window_height)
{
    const int width = (int)(window_width * Fineness), height = (int)(window_height * Fineness);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, SceneFrame);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, FlatFrame);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT | (Quality > 1 ? GL_DEPTH_BUFFER_BIT : 0), GL_NEAREST);
    const GLenum done[2] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT};
    glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 2, done);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glActiveTexture(GL_TEXTURE0);
    Quad_Corners();
    const Rect& w = scene.Window;
    const float part[4] = {w.X * Fineness / width, (window_height - w.Y - w.H) * Fineness / height, w.W * Fineness / width, w.H * Fineness / height};
    if (Quality > 1) {
        View view;
        Make_View(scene, view);
        glBindFramebuffer(GL_FRAMEBUFFER, HollowFrame);
        glViewport(0, 0, std::max(1, width / 2), std::max(1, height / 2));
        glUseProgram(HollowProgram);
        glUniform1i(Uniform(HollowProgram, "uDepth"), 0);
        glUniform4f(Uniform(HollowProgram, "uLens"), view.TanX, view.TanY, std::max(20.0f, view.Distance * 0.3f), view.Distance * 3.2f);
        glUniform4f(Uniform(HollowProgram, "uPart"), part[0], part[1], part[2], part[3]);
        glUniform1f(Uniform(HollowProgram, "uReach"), 9.0f * 0.5f / view.TanX);
        glBindTexture(GL_TEXTURE_2D, FlatDepth);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    glUseProgram(ShrinkProgram);
    glUniform1i(Uniform(ShrinkProgram, "uPicture"), 0);
    for (int i = 0; i < 4; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, ShineFrame[i]);
        glViewport(0, 0, std::max(1, width >> (i + 1)), std::max(1, height >> (i + 1)));
        glUniform1i(Uniform(ShrinkProgram, "uFirst"), i == 0);
        glUniform2f(Uniform(ShrinkProgram, "uTexel"), (float)(1 << i) / width, (float)(1 << i) / height);
        glUniform4f(Uniform(ShrinkProgram, "uPart"), i == 0 ? part[0] : 0, i == 0 ? part[1] : 0, i == 0 ? part[2] : 1, i == 0 ? part[3] : 1);
        glBindTexture(GL_TEXTURE_2D, i == 0 ? FlatColor : ShineTexture[i - 1]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    glUseProgram(GrowProgram);
    glUniform1i(Uniform(GrowProgram, "uPicture"), 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = 2; i >= 0; i--) {
        glBindFramebuffer(GL_FRAMEBUFFER, ShineFrame[i]);
        glViewport(0, 0, std::max(1, width >> (i + 1)), std::max(1, height >> (i + 1)));
        glUniform2f(Uniform(GrowProgram, "uTexel"), (float)(4 << i) / width, (float)(4 << i) / height);
        glBindTexture(GL_TEXTURE_2D, ShineTexture[i + 1]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    glDisable(GL_BLEND);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport((GLint)w.X, (GLint)(window_height - w.Y - w.H), (GLsizei)w.W, (GLsizei)w.H);
    glUseProgram(LensProgram);
    glUniform1i(Uniform(LensProgram, "uPicture"), 0);
    glUniform1i(Uniform(LensProgram, "uHollow"), 1);
    glUniform1i(Uniform(LensProgram, "uShine"), 2);
    glUniform4f(Uniform(LensProgram, "uPart"), part[0], part[1], part[2], part[3]);
    glUniform2f(Uniform(LensProgram, "uTexel"), 1.0f / width, 1.0f / height);
    glUniform2f(Uniform(LensProgram, "uSoft"), 2.0f / width, 2.0f / height);
    glUniform1f(Uniform(LensProgram, "uUse"), Quality > 1 ? 0.9f : 0.0f);
    View view;
    Make_View(scene, view);
    glUniform1i(Uniform(LensProgram, "uDepth"), 3);
    glUniform4f(Uniform(LensProgram, "uLens"), view.TanX, view.TanY, std::max(20.0f, view.Distance * 0.3f), view.Distance * 3.2f);
    glUniform1f(Uniform(LensProgram, "uStep"), std::max(1.0f, floorf(w.W * Fineness / 1100.0f)));
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, FlatDepth);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, HollowTexture);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, ShineTexture[0]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, FlatColor);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glViewport(0, 0, window_width, window_height);
}

struct DetailStep
{
    int Quality;
    float Fineness;
};
const DetailStep STEPS[] = {{2, 1.0f}, {2, 0.82f}, {2, 0.67f}, {1, 0.67f}, {1, 0.5f}};

// A device that cannot keep up gets a simpler picture instead of a jerky one: first fewer pixels, then fewer effects. The
// interface keeps all pixels of the window.
void Watch_Speed()
{
    const DetailStep* const steps = Detail == DETAIL_LOW ? STEPS + 3 : STEPS;
    const int count = Detail == DETAIL_LOW ? 2 : 5;
    static std::chrono::steady_clock::time_point last;
    static int frames = 0, step = 0, level = -1;
    static float sum = 0, before = 0;
    static bool done = false;
    if (level != Detail) { // The player has chosen: measure again.
        level = Detail;
        frames = step = 0;
        sum = before = 0;
        done = false;
    }
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    const float seconds = std::chrono::duration<float>(now - last).count();
    last = now;
    if (Quality == 0 || done || seconds > 0.25f) {
        return; // A pause, not a slow picture.
    }
    sum += seconds;
    if (++frames < 120) {
        return;
    }
    const float each = sum / frames;
    frames = 0;
    sum = 0;
    if (before > 0 && each > before * 0.93f) {
        // The simpler picture is no faster: the browser or the battery saver sets the pace. Take the step back.
        step--;
        done = true;
    } else if (each > 1.0f / 46.0f && step + 1 < count) {
        before = each;
        step++;
    } else {
        before = 0;
        return;
    }
    Quality = std::min(Quality, steps[step].Quality);
    Fineness = steps[step].Fineness;
    if (done) {
        Quality = steps[step].Quality;
    }
    DBG_INFO("%.0f pictures in a second, quality %d with %.0f%% of the pixels now", 1.0f / each, Quality, Fineness * 100);
}

// A picture is taken once and kept in one layer of the texture.
// Puts a picture with its smaller copies into the layer. Some phones lose layers when the graphics card draws into them or
// makes the copies itself, so all of that happens here.
void Keep_Portrait(int number, std::vector<uint8_t> pixels)
{
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, PortraitTexture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    for (int level = 0, w = PORTRAIT_WIDTH, h = PORTRAIT_HEIGHT; level < PORTRAIT_LEVELS; level++, w /= 2, h /= 2) {
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, level, 0, 0, number, w, h, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        for (int y = 0; y < h / 2; y++) {
            for (int x = 0; x < w / 2; x++) {
                const uint8_t* in = &pixels[(size_t)(y * 2 * w + x * 2) * 4];
                uint8_t* out = &pixels[(size_t)(y * (w / 2) + x) * 4]; // Never beyond what was read already.
                for (int i = 0; i < 4; i++) {
                    out[i] = (uint8_t)((in[i] + in[i + 4] + in[w * 4 + i] + in[w * 4 + i + 4] + 2) / 4);
                }
            }
        }
    }
}

// False if the picture stayed empty.
bool Draw_Portrait(int number)
{
    if (!Portraits[number].Pixels.empty()) {
        Keep_Portrait(number, Portraits[number].Pixels);
        return true;
    }
    static Scene scene;
    scene.Objects = Portraits[number].Objects;
    scene.Window = Rect{0, 0, (float)PORTRAIT_WIDTH, (float)PORTRAIT_HEIGHT};
    scene.Map = Rect{0, 0, MAP_SIZE * CELL_SIZE, MAP_SIZE * CELL_SIZE};
    scene.Theater = 0;
    scene.Time = 0;
    memset(scene.Sight, 255, sizeof(scene.Sight));
    const float middle = MAP_SIZE * CELL_SIZE / 2;
    for (Object& object : scene.Objects) {
        object.X += middle;
        object.Y += middle;
    }

    // Fit the outline into the free part of the card: a trial at first, then the right distance.
    scene.View = Camera{middle, middle, 100};
    const float left = PORTRAIT_WIDTH * 0.06f, right = PORTRAIT_WIDTH * 0.94f, top = PORTRAIT_HEIGHT * 0.05f, bottom = PORTRAIT_HEIGHT * 0.80f;
    for (int round = 0; round < 4; round++) {
        View view;
        Make_View(scene, view);
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (const Object& object : scene.Objects) {
            const MeshEntry& mesh = Meshes[object.Mesh];
            const float c = cosf(object.Angle), t = sinf(object.Angle);
            for (unsigned i = 0; i < mesh.IndexCount; i += 5) {
                uint32_t index;
                memcpy(&index, &IndexData[(size_t)(mesh.FirstIndex + i) * 4], 4);
                int16_t v[3];
                memcpy(v, &VertexData[(size_t)index * 12], 6);
                const float mx = v[0] / 64.0f, my = v[1] / 64.0f, mz = v[2] / 64.0f;
                float px, py;
                if (World_To_Window(scene, object.X + mx * c + my * t, object.Y - mx * t + my * c, object.Z + mz, px, py)) {
                    x0 = std::min(x0, px);
                    x1 = std::max(x1, px);
                    y0 = std::min(y0, py);
                    y1 = std::max(y1, py);
                }
            }
        }
        if (x1 <= x0 || y1 <= y0) {
            break;
        }
        const float grow = std::max((x1 - x0) / (right - left), (y1 - y0) / (bottom - top));
        const float unit = Pixels_Per_Unit(scene);
        scene.View.X += ((x0 + x1) / 2 - (left + right) / 2) / unit;
        scene.View.Y += ((y0 + y1) / 2 - (top + bottom) / 2) / (unit * sinf(PITCH));
        scene.View.Width *= grow;
    }

    TargetFrame = PortraitFrame;
    IsPortrait = true;
    glBindFramebuffer(GL_FRAMEBUFFER, PortraitFrame);
    glViewport(0, 0, PORTRAIT_WIDTH, PORTRAIT_HEIGHT);
    glDepthMask(GL_TRUE);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    Draw_Scene(scene, PORTRAIT_WIDTH, PORTRAIT_HEIGHT);
    TargetFrame = 0;
    IsPortrait = false;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, PortraitFrame);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, PortraitResolve);
    glBlitFramebuffer(0, 0, PORTRAIT_WIDTH, PORTRAIT_HEIGHT, 0, 0, PORTRAIT_WIDTH, PORTRAIT_HEIGHT, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, PortraitResolve);
    std::vector<uint8_t> pixels((size_t)PORTRAIT_WIDTH * PORTRAIT_HEIGHT * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, PORTRAIT_WIDTH, PORTRAIT_HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    size_t covered = 0;
    for (size_t i = 3; i < pixels.size(); i += 4) {
        covered += pixels[i] > 128;
    }
    Keep_Portrait(number, pixels);
    return covered > pixels.size() / 4 / 50;
}

void Draw_Portraits()
{
    if (PortraitsDone >= Portraits.size()) {
        return;
    }
    if (PortraitFrame == 0) {
        GLuint buffers[2];
        glGenTextures(1, &PortraitTexture);
        glBindTexture(GL_TEXTURE_2D_ARRAY, PortraitTexture);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, PORTRAIT_LEVELS, GL_RGBA8, PORTRAIT_WIDTH, PORTRAIT_HEIGHT, MAX_PORTRAITS);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, PORTRAIT_LEVELS - 1);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &PortraitResolve);
        glGenFramebuffers(1, &PortraitFrame);
        glGenRenderbuffers(2, buffers);
        glBindFramebuffer(GL_FRAMEBUFFER, PortraitFrame);
        for (int i = 0; i < 2; i++) {
            glBindRenderbuffer(GL_RENDERBUFFER, buffers[i]);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, i == 0 ? GL_RGBA8 : GL_DEPTH_COMPONENT24, PORTRAIT_WIDTH, PORTRAIT_HEIGHT);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, i == 0 ? GL_COLOR_ATTACHMENT0 : GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, buffers[i]);
        }
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            DBG_ERROR("Portrait buffer is incomplete");
        }
        glGenRenderbuffers(1, &PortraitPlain);
        glBindFramebuffer(GL_FRAMEBUFFER, PortraitResolve);
        glBindRenderbuffer(GL_RENDERBUFFER, PortraitPlain);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, PORTRAIT_WIDTH, PORTRAIT_HEIGHT);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, PortraitPlain);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    // Two per picture, so that a new list of buildings does not stop the game for a moment. An empty one gets more chances.
    static int tries = 0;
    for (int i = 0; i < 2 && PortraitsDone < Portraits.size(); i++) {
        if (!Draw_Portrait((int)PortraitsDone) && ++tries < 5) {
            return;
        }
        if (tries >= 5) {
            DBG_ERROR("Portrait %d stayed empty", (int)PortraitsDone);
        }
        PortraitsDone++;
        tries = 0;
    }
}

void Draw_Cards(const Scene& scene, int width, int height)
{
    glUseProgram(CardProgram);
    glUniform2f(Uniform(CardProgram, "uSize"), (float)width, (float)height);
    glUniform4f(Uniform(CardProgram, "uSource"), 0, 0, 1, 1);
    glUniform1i(Uniform(CardProgram, "uPortraits"), 0);
    glUniform1i(Uniform(CardProgram, "uLabels"), 1);
    glUniform1f(Uniform(CardProgram, "uLines"), (float)std::max(1, LabelCount));
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, LabelTexture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, PortraitTexture);
    for (const Card& card : scene.Cards) {
        if (card.Portrait < 0 || card.Portrait >= (int)PortraitsDone) {
            continue;
        }
        glUniform4f(Uniform(CardProgram, "uTarget"), card.Target.X, card.Target.Y, card.Target.W, card.Target.H);
        glUniform4f(Uniform(CardProgram, "uClip"), card.Clip.X, height - card.Clip.Y - card.Clip.H, card.Clip.X + card.Clip.W, height - card.Clip.Y);
        glUniform4f(Uniform(CardProgram, "uCard"), (float)card.Portrait, (float)card.Label, (float)card.State, card.Done);
        glUniform2f(Uniform(CardProgram, "uMood"), card.IsDark ? 1.0f : 0.0f, card.IsEvil ? 1.0f : 0.0f);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    // Back to the panels.
    glUseProgram(PanelProgram);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, PaletteTexture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, PixelTexture);
}

void Draw_Ink(const std::vector<InkVertex>& ink, int width, int height)
{
    glUseProgram(InkProgram);
    glUniform2f(Uniform(InkProgram, "uSize"), (float)width, (float)height);
    glUniform1i(Uniform(InkProgram, "uFont"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, FontTexture != 0 ? FontTexture : PixelTexture);
    Stream(ink);
    for (int i = 0; i < 3; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 0);
    }
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(InkVertex), (const void*)0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(InkVertex), (const void*)8);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(InkVertex), (const void*)16);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)ink.size());
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(2);
    // Back to the panels.
    Quad_Corners();
    glUseProgram(PanelProgram);
    glBindTexture(GL_TEXTURE_2D, PixelTexture);
}

void Draw_Chart(const Scene& scene, int width, int height)
{
    const Chart& chart = scene.Chart;
    glUseProgram(ChartProgram);
    glUniform2f(Uniform(ChartProgram, "uSize"), (float)width, (float)height);
    glUniform1i(Uniform(ChartProgram, "uPicture"), 0);
    const float k = 1.0f / MAP_SIZE;
    glUniform4f(Uniform(ChartProgram, "uSource"), chart.Source.X * k, chart.Source.Y * k, chart.Source.W * k, chart.Source.H * k);
    glUniform1f(Uniform(ChartProgram, "uCellsPerPixel"), chart.Source.W / std::max(1.0f, chart.Target.W));
    glUniform4f(Uniform(ChartProgram, "uTarget"), chart.Target.X, chart.Target.Y, chart.Target.W, chart.Target.H);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ChartTexture);
    if (chart.IsNew || ChartIsEmpty) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, MAP_SIZE, MAP_SIZE, GL_RGBA, GL_UNSIGNED_BYTE, chart.Pixels.data());
        ChartIsEmpty = false;
    }
    Quad_Corners();
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    Draw_Ink(scene.ChartInk, width, height);
}

// The building buttons and what they stand on.
void Draw_Shelf(const Scene& scene, int width, int height)
{
    if (!scene.Under.empty()) {
        Draw_Ink(scene.Under, width, height);
    }
    if (!scene.Cards.empty()) {
        Draw_Cards(scene, width, height);
    }
}

// Everything between the panels: buttons, plates, text and the small map.
void Draw_Desk(const Scene& scene, int width, int height)
{
    if (!scene.Ink.empty()) {
        Draw_Ink(scene.Ink, width, height);
    }
    if (scene.Chart.Target.W > 0 && scene.Chart.Pixels.size() == (size_t)MAP_SIZE * MAP_SIZE) {
        Draw_Chart(scene, width, height);
    }
}

void Draw_Panel(const Rect& source, const Rect& target, bool clear)
{
    glUniform4f(Uniform(PanelProgram, "uSource"), source.X, source.Y, source.W, source.H);
    glUniform4f(Uniform(PanelProgram, "uTarget"), target.X, target.Y, target.W, target.H);
    glUniform1f(Uniform(PanelProgram, "uSharp"), Clamp(target.W / std::max(1.0f, source.W) * 0.8f, 1.0f, 8.0f));
    glUniform1i(Uniform(PanelProgram, "uClear"), clear ? 1 : 0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void Upload_Pixels(GLuint texture, const uint8_t* pixels, int width, int height, int pitch)
{
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    static std::vector<uint8_t> packed;
    if (pitch != width) {
        packed.resize((size_t)width * height);
        for (int y = 0; y < height; y++) {
            memcpy(&packed[(size_t)y * width], pixels + (size_t)y * pitch, width);
        }
        pixels = packed.data();
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, height, 0, GL_RED, GL_UNSIGNED_BYTE, pixels);
}

void Draw_Painting(int width, int height)
{
    if (PaintingAlpha <= 0 || PaintingTexture == 0) {
        return;
    }
    glUseProgram(PaintingProgram);
    glUniform2f(Uniform(PaintingProgram, "uSize"), (float)width, (float)height);
    glUniform4f(Uniform(PaintingProgram, "uTarget"), PaintingTarget.X, PaintingTarget.Y, PaintingTarget.W, PaintingTarget.H);
    glUniform4f(Uniform(PaintingProgram, "uSource"), PaintingSource.X, PaintingSource.Y, PaintingSource.W, PaintingSource.H);
    glUniform1i(Uniform(PaintingProgram, "uPicture"), 0);
    glUniform1f(Uniform(PaintingProgram, "uAlpha"), std::min(1.0f, PaintingAlpha));
    PaintingAlpha = 0; // It has to be asked for in every picture.
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, PaintingTexture);
    Quad_Corners();
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    // Back to the panels.
    glUseProgram(PanelProgram);
    glBindTexture(GL_TEXTURE_2D, PixelTexture);
}

void Draw_Interface(const Interface& ui, const Scene* scene, int width, int height)
{
    glViewport(0, 0, width, height);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(PanelProgram);
    glUniform2f(Uniform(PanelProgram, "uSize"), (float)width, (float)height);
    glUniform1i(Uniform(PanelProgram, "uPixels"), 0);
    glUniform1i(Uniform(PanelProgram, "uPalette"), 1);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, PaletteTexture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, ui.Palette);
    glActiveTexture(GL_TEXTURE0);
    Upload_Pixels(PixelTexture, ui.Pixels, ui.Width, ui.Height, ui.Pitch);
    Quad_Corners();
    for (size_t i = 0; i < ui.Panels.size(); i++) {
        if (scene != nullptr && (int)i == scene->CardLayer) {
            Draw_Shelf(*scene, width, height);
        }
        if (scene != nullptr && (int)i == scene->InkLayer) {
            Draw_Desk(*scene, width, height);
        }
        Draw_Panel(ui.Panels[i].Source, ui.Panels[i].Target, ui.Panels[i].Clear);
    }
    if (scene != nullptr && scene->CardLayer >= (int)ui.Panels.size()) {
        Draw_Shelf(*scene, width, height);
    }
    if (scene != nullptr && scene->InkLayer >= (int)ui.Panels.size()) {
        Draw_Desk(*scene, width, height);
    }
    Draw_Painting(width, height);
    if (!ui.Ink.empty()) {
        Draw_Ink(ui.Ink, width, height);
    }
    if (ui.Cursor != nullptr) {
        Upload_Pixels(CursorTexture, ui.Cursor, ui.CursorWidth, ui.CursorHeight, ui.CursorPitch);
        Draw_Panel(Rect{0, 0, (float)ui.CursorWidth, (float)ui.CursorHeight}, ui.CursorTarget, true);
    }
    glDisable(GL_BLEND);
}
// The way back from squeeze.py. "at" moves behind the data.
bool Unpack_Vertices(const uint8_t*& at, size_t vertices, size_t indices)
{
    VertexData.resize(vertices * 12);
    for (int k = 0; k < 3; k++) { // Positions: differences, the sign in the lowest bit, low bytes before high bytes.
        const uint8_t *low = at, *high = at + vertices;
        uint16_t value = 0;
        for (size_t i = 0; i < vertices; i++) {
            const unsigned step = low[i] | high[i] << 8;
            value = (uint16_t)(value + ((step >> 1) ^ (0u - (step & 1))));
            memcpy(&VertexData[i * 12 + k * 2], &value, 2);
        }
        at += vertices * 2;
    }
    for (int k = 6; k < 12; k++) {
        for (size_t i = 0; i < vertices; i++) {
            VertexData[i * 12 + k] = at[i];
        }
        at += vertices;
    }
    // Triangles: how far back from the first vertex that was not used yet.
    IndexData.resize(indices * 4);
    const size_t part = indices / 3;
    uint32_t fresh = 0;
    for (size_t i = 0; i < indices; i++) {
        const uint8_t* plane = at + (i % 3) * part * 2 + i / 3;
        const uint32_t index = fresh - (plane[0] | plane[part] << 8);
        if (index >= vertices) {
            return false;
        }
        memcpy(&IndexData[i * 4], &index, 4);
        fresh = std::max(fresh, index + 1);
    }
    at += indices * 2;
    return true;
}

// The pictures of the surfaces, one channel after the other: differences to a guess from three neighbours.
void Unpack_Surfaces(const uint8_t* at)
{
    const size_t size = SurfaceSize;
    SurfaceData.resize(SurfaceLayers * size * size * 4);
    for (size_t channel = 0; channel < (size_t)SurfaceLayers * 4; channel++) {
        uint8_t* out = &SurfaceData[(channel / 4) * size * size * 4 + channel % 4];
        for (size_t y = 0; y < size; y++) {
            for (size_t x = 0; x < size; x++) {
                uint8_t* pixel = out + (y * size + x) * 4;
                const int a = x > 0 ? pixel[-4] : 0, b = y > 0 ? *(pixel - size * 4) : 0, c = x > 0 && y > 0 ? *(pixel - size * 4 - 4) : 0;
                const int low = std::min(a, b), high = std::max(a, b);
                *pixel = (uint8_t)(*at++ + (c >= high ? low : c <= low ? high : a + b - c));
            }
        }
    }
}
} // namespace

bool Load_Models(const void* data, size_t size)
{
    struct Head
    {
        char Magic[4];
        uint32_t Vertices, Indices, Meshes, Frames, Sprites, Effects, Vents, Layers, LayerSize;
    } head;
    if (size < sizeof(head)) {
        return false;
    }
    memcpy(&head, data, sizeof(head));
    if (memcmp(head.Magic, "ISM4", 4) != 0 || head.Layers > 64 || head.LayerSize > 4096 || head.Indices % 3 != 0) {
        return false;
    }
    const uint64_t need = sizeof(head) + (uint64_t)head.Vertices * 12 + (uint64_t)head.Indices * 2 + (uint64_t)head.Meshes * 16
                          + (uint64_t)head.Frames * 8 + (uint64_t)head.Sprites * 20 + (uint64_t)head.Effects * 32
                          + (uint64_t)head.Vents * sizeof(Vent)
                          + (uint64_t)head.Layers * head.LayerSize * head.LayerSize * 4;
    if (need != size) {
        return false;
    }
    const uint8_t* at = (const uint8_t*)data + sizeof(head);
    VertexCount = head.Vertices;
    if (!Unpack_Vertices(at, head.Vertices, head.Indices)) {
        return false;
    }
    Meshes.resize(head.Meshes);
    memcpy(Meshes.data(), at, Meshes.size() * sizeof(MeshEntry));
    at += Meshes.size() * sizeof(MeshEntry);
    Frames.resize(head.Frames);
    memcpy(Frames.data(), at, Frames.size() * sizeof(SpriteFrame));
    at += Frames.size() * sizeof(SpriteFrame);
    Sprites.resize(head.Sprites);
    for (Sprite& sprite : Sprites) {
        memcpy(sprite.Name, at, 12);
        sprite.Name[12] = '\0';
        memcpy(&sprite.First, at + 12, 4);
        memcpy(&sprite.Count, at + 16, 4);
        if ((uint64_t)sprite.First + sprite.Count > Frames.size()) {
            return false;
        }
        at += 20;
    }
    EffectTypes.resize(head.Effects);
    memcpy(EffectTypes.data(), at, EffectTypes.size() * sizeof(EffectEntry));
    at += EffectTypes.size() * sizeof(EffectEntry);
    Vents.resize(head.Vents);
    memcpy(Vents.data(), at, Vents.size() * sizeof(Vent));
    at += Vents.size() * sizeof(Vent);
    SurfaceLayers = head.Layers;
    SurfaceSize = head.LayerSize;
    Unpack_Surfaces(at);
    std::stable_sort(Vents.begin(), Vents.end(), [](const Vent& a, const Vent& b) { return a.Mesh < b.Mesh; });
    for (const MeshEntry& mesh : Meshes) {
        if ((uint64_t)mesh.FirstIndex + mesh.IndexCount > head.Indices) {
            return false;
        }
    }
    return true;
}

int Find_Sprite(const char* name)
{
    int low = 0, high = (int)Sprites.size() - 1;
    while (low <= high) {
        int middle = (low + high) / 2;
        int order = strcmp(name, Sprites[middle].Name);
        if (order == 0) {
            return middle;
        }
        if (order < 0) {
            high = middle - 1;
        } else {
            low = middle + 1;
        }
    }
    return -1;
}

const SpriteFrame* Get_Frame(int sprite, unsigned frame)
{
    if (sprite < 0 || sprite >= (int)Sprites.size() || frame >= Sprites[sprite].Count) {
        return nullptr;
    }
    return &Frames[Sprites[sprite].First + frame];
}

unsigned Frame_Count(int sprite)
{
    return sprite < 0 || sprite >= (int)Sprites.size() ? 0 : Sprites[sprite].Count;
}

float Mesh_Height(uint16_t mesh)
{
    return mesh < Meshes.size() ? Meshes[mesh].Height : 0.0f;
}

float Explosion_Size(unsigned effect)
{
    return effect < EffectTypes.size() && (int)EffectTypes[effect].Kind == FX_EXPLOSION && EffectTypes[effect].Smoke > 0.4f ? EffectTypes[effect].W : 0.0f;
}

float Mesh_Radius(uint16_t mesh)
{
    return mesh < Meshes.size() ? Meshes[mesh].Radius : 0.0f;
}

static void Upload_Painting()
{
    if (PaintingData.empty()) {
        return;
    }
    if (PaintingTexture == 0) {
        PaintingTexture = Plain_Texture(GL_LINEAR);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, PaintingTexture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, PaintingWidth, PaintingHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, PaintingData.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);
}

void Set_Painting(const uint8_t* pixels, int width, int height)
{
    PaintingAlpha = 0;
    if (pixels == nullptr) {
        std::vector<uint8_t>().swap(PaintingData);
        if (GraphicsReady && PaintingTexture != 0) { // Gives most of the memory back.
            glBindTexture(GL_TEXTURE_2D, PaintingTexture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
        }
        return;
    }
    PaintingData.assign(pixels, pixels + (size_t)width * height * 3);
    PaintingWidth = width;
    PaintingHeight = height;
    if (GraphicsReady) {
        Upload_Painting();
    }
}

void Show_Painting(const Rect& target, const Rect& source, float alpha)
{
    PaintingTarget = target;
    PaintingSource = source;
    PaintingAlpha = alpha;
}

static void Upload_Font()
{
    if (FontData.empty()) {
        return;
    }
    if (FontTexture == 0) {
        FontTexture = Plain_Texture(GL_LINEAR);
    }
    glBindTexture(GL_TEXTURE_2D, FontTexture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, FontWidth, FontHeight, 0, GL_RED, GL_UNSIGNED_BYTE, FontData.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 3); // Letters must not run into each other.
    glGenerateMipmap(GL_TEXTURE_2D);
}

void Set_Font(const uint8_t* pixels, int width, int height)
{
    FontData.assign(pixels, pixels + (size_t)width * height);
    FontWidth = width;
    FontHeight = height;
    if (GraphicsReady) {
        Upload_Font();
    }
}

static void Upload_Labels()
{
    if (LabelData.empty()) {
        return;
    }
    if (LabelTexture == 0) {
        LabelTexture = Plain_Texture(GL_LINEAR);
    }
    glBindTexture(GL_TEXTURE_2D, LabelTexture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, LabelWidth, LabelHeight * LabelCount, 0, GL_RED, GL_UNSIGNED_BYTE, LabelData.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);
}

void Set_Labels(const uint8_t* pixels, int width, int line_height, int count)
{
    LabelData.assign(pixels, pixels + (size_t)width * line_height * count);
    LabelWidth = width;
    LabelHeight = line_height;
    LabelCount = count;
    if (GraphicsReady) {
        Upload_Labels();
    }
}

int Make_Portrait(const std::vector<Object>& objects)
{
    if ((int)Portraits.size() >= MAX_PORTRAITS) {
        return -1;
    }
    for (const Object& object : objects) {
        if (object.Mesh >= Meshes.size()) {
            return -1;
        }
    }
    Portraits.push_back(Portrait{objects, {}});
    return (int)Portraits.size() - 1;
}

int Make_Portrait(const uint8_t* pixels)
{
    if ((int)Portraits.size() >= MAX_PORTRAITS) {
        return -1;
    }
    Portrait portrait;
    portrait.Pixels.resize((size_t)PORTRAIT_WIDTH * PORTRAIT_HEIGHT * 4);
    uint8_t* out = portrait.Pixels.data();
    for (int y = PORTRAIT_HEIGHT - 1; y >= 0; y--) {
        const uint8_t* in = pixels + (size_t)y * PORTRAIT_WIDTH * 3;
        for (int x = 0; x < PORTRAIT_WIDTH; x++, in += 3, out += 4) {
            memcpy(out, in, 3);
            out[3] = 255;
        }
    }
    Portraits.push_back(portrait);
    return (int)Portraits.size() - 1;
}

void Forget_Portraits()
{
    Portraits.clear();
    PortraitsDone = 0;
}

bool Init_Graphics()
{
    if (GraphicsReady) {
        return true;
    }
    if (!Load_GL()) {
        DBG_ERROR("OpenGL ES 3 functions are missing");
        Problem = "OpenGL ES 3 functions are missing";
        return false;
    }
    DBG_INFO("OpenGL: %s, %s", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));
    ObjectProgram = Build("object", OBJECT_VERTEX, OBJECT_FRAGMENT, true);
    ShadowProgram = Build("shadow", SHADOW_VERTEX, SHADOW_FRAGMENT, false);
    GroundProgram = Build("ground", GROUND_VERTEX, GROUND_FRAGMENT, true);
    WaterProgram = Build("water", WATER_VERTEX, WATER_FRAGMENT, true);
    DecalProgram = Build("decal", DECAL_VERTEX, DECAL_FRAGMENT, true);
    PuffProgram = Build("puff", PUFF_VERTEX, PUFF_FRAGMENT, true);
    BarProgram = Build("bar", BAR_VERTEX, BAR_FRAGMENT, false);
    PanelProgram = Build("panel", PANEL_VERTEX, PANEL_FRAGMENT, false);
    CardProgram = Build("card", PANEL_VERTEX, CARD_FRAGMENT, false);
    InkProgram = Build("ink", INK_VERTEX, INK_FRAGMENT, false);
    PaintingProgram = Build("painting", PANEL_VERTEX, PAINTING_FRAGMENT, false);
    ChartProgram = Build("chart", PANEL_VERTEX, CHART_FRAGMENT, false);
    HollowProgram = Build("hollow", POST_VERTEX, HOLLOW_FRAGMENT, false);
    ShrinkProgram = Build("shrink", POST_VERTEX, SHRINK_FRAGMENT, false);
    GrowProgram = Build("grow", POST_VERTEX, GROW_FRAGMENT, false);
    LensProgram = Build("lens", POST_VERTEX, LENS_FRAGMENT, false);
    if (!ObjectProgram || !ShadowProgram || !GroundProgram || !WaterProgram || !DecalProgram || !PuffProgram || !BarProgram
        || !PanelProgram || !CardProgram || !InkProgram || !PaintingProgram || !ChartProgram || !HollowProgram || !ShrinkProgram || !GrowProgram || !LensProgram) {
        return false;
    }

    glGenVertexArrays(1, &EmptyArray);
    glBindVertexArray(EmptyArray);
    glGenBuffers(1, &ModelBuffer);
    glGenBuffers(1, &ModelIndices);
    glGenBuffers(1, &StreamBuffer);
    glGenBuffers(1, &CornerBuffer);
    glGenBuffers(1, &GroundIndices);
    glGenBuffers(CHUNKS * CHUNKS, GroundBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, ModelBuffer);
    glBufferData(GL_ARRAY_BUFFER, VertexData.size(), VertexData.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ModelIndices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, IndexData.size(), IndexData.data(), GL_STATIC_DRAW);
    static const float corners[8] = {0, 0, 1, 0, 0, 1, 1, 1};
    glBindBuffer(GL_ARRAY_BUFFER, CornerBuffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);

    const int side = CHUNK * GROUND_STEPS;
    std::vector<uint16_t> index;
    for (int y = 0; y < side; y++) {
        for (int x = 0; x < side; x++) {
            uint16_t a = (uint16_t)(y * (side + 1) + x), b = a + 1, c = (uint16_t)(a + side + 1), d = c + 1;
            const uint16_t quad[6] = {a, b, c, c, b, d};
            index.insert(index.end(), quad, quad + 6);
        }
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, GroundIndices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, index.size() * 2, index.data(), GL_STATIC_DRAW);

    Make_Noise();
    SightTexture = Plain_Texture(GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, MAP_SIZE, MAP_SIZE, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
    WaterTexture = Plain_Texture(GL_LINEAR);
    ChartTexture = Plain_Texture(GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, MAP_SIZE, MAP_SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    ChartIsEmpty = true;
    PixelTexture = Plain_Texture(GL_NEAREST);
    CursorTexture = Plain_Texture(GL_NEAREST);
    PaletteTexture = Plain_Texture(GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    ShadowTexture = Plain_Texture(GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, ShadowSize, ShadowSize, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &ShadowFrame);
    glBindFramebuffer(GL_FRAMEBUFFER, ShadowFrame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, ShadowTexture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        DBG_ERROR("Shadow buffer is incomplete");
        Problem = "shadow buffer is incomplete";
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    PortraitFrame = 0;
    PortraitsDone = 0;
    SceneFrame = FlatFrame = FlatDepth = HollowFrame = 0;
    std::fill(ShineFrame, ShineFrame + 4, 0);
    PostWidth = PostHeight = 0;
    if (getenv("IRONSIGNAL_QUALITY") != nullptr) {
        Quality = atoi(getenv("IRONSIGNAL_QUALITY"));
    }
    if (getenv("IRONSIGNAL_FINENESS") != nullptr) {
        Fineness = Clamp((float)atof(getenv("IRONSIGNAL_FINENESS")), 0.25f, 1.0f);
    }
    LabelTexture = FontTexture = PaintingTexture = 0;
    Upload_Painting();
    Upload_Labels();
    Upload_Font();
    GraphicsReady = true;
    if (!GroundCells.empty()) {
        Upload_Ground();
    }
    return true;
}

const char* Graphics_Problem()
{
    return Problem.c_str();
}

void Forget_Graphics()
{
    GraphicsReady = false;
    HasGround = false;
}

void Set_Ground(const GroundCell* cells, int look)
{
    GroundLook = look;
    GroundCells.assign(cells, cells + MAP_SIZE * MAP_SIZE);
    if (GraphicsReady) {
        Upload_Ground();
    }
}

void Draw(const Scene* scene, const Interface& ui, int width, int height)
{
    if (!GraphicsReady) {
        return;
    }
    glBindVertexArray(EmptyArray);
    if (scene != nullptr) {
        Draw_Portraits();
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glDepthMask(GL_TRUE);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (scene != nullptr) {
        Watch_Speed();
        if (Quality > 0 && Prepare_Post((int)(width * Fineness), (int)(height * Fineness))) {
            TargetFrame = SceneFrame;
            glBindFramebuffer(GL_FRAMEBUFFER, SceneFrame);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            Draw_Scene(*scene, width, height);
            TargetFrame = 0;
            Draw_Post(*scene, width, height);
        } else {
            Draw_Scene(*scene, width, height);
        }
        Draw_Bars(*scene, width, height);
    }
    Draw_Interface(ui, scene, width, height);
    static int reports = 0;
    GLenum error = glGetError();
    if (error != 0 && reports < 10) {
        reports++;
        DBG_ERROR("OpenGL error 0x%x", (unsigned)error);
    }
}

void Set_Detail(int level)
{
    level = std::max((int)DETAIL_LOW, std::min(level, (int)DETAIL_HIGH));
    const int shadows = level == DETAIL_HIGH ? 4096 : level == DETAIL_MEDIUM ? 2048 : 1024;
    if (level == Detail && shadows == ShadowSize) {
        return;
    }
    Detail = level;
    if (getenv("IRONSIGNAL_QUALITY") == nullptr && getenv("IRONSIGNAL_FINENESS") == nullptr) {
        const DetailStep& step = STEPS[level == DETAIL_LOW ? 3 : 0];
        Quality = step.Quality;
        Fineness = step.Fineness;
    }
    ShadowSize = shadows;
    if (GraphicsReady) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, ShadowTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, ShadowSize, ShadowSize, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glActiveTexture(GL_TEXTURE0);
    }
}

bool Window_To_Ground(const Scene& scene, float px, float py, float& x, float& y)
{
    View view;
    Make_View(scene, view);
    float sx = (px - scene.Window.X) / scene.Window.W * 2.0f - 1.0f;
    float sy = 1.0f - (py - scene.Window.Y) / scene.Window.H * 2.0f;
    Vec3 d = view.Forward + view.Right * (sx * view.TanX) + view.Up * (sy * view.TanY);
    if (d.Z > -0.02f) {
        return false;
    }
    Vec3 p = view.Eye + d * (-view.Eye.Z / d.Z);
    x = p.X;
    y = p.Y;
    return true;
}

bool World_To_Window(const Scene& scene, float x, float y, float z, float& px, float& py)
{
    View view;
    Make_View(scene, view);
    Vec3 d = Vec3{x, y, z} - view.Eye;
    float depth = Dot(d, view.Forward);
    if (depth < 1.0f) {
        return false;
    }
    px = scene.Window.X + (Dot(d, view.Right) / (depth * view.TanX) + 1.0f) * 0.5f * scene.Window.W;
    py = scene.Window.Y + (1.0f - Dot(d, view.Up) / (depth * view.TanY)) * 0.5f * scene.Window.H;
    return true;
}

float Pixels_Per_Unit(const Scene& scene)
{
    return scene.Window.W / std::max(1.0f, scene.View.Width);
}
} // namespace Render3D
