//
// Copyright 2020 Electronic Arts Inc.
//
// TiberianDawn.DLL and RedAlert.dll and corresponding source code is free
// software: you can redistribute it and/or modify it under the terms of
// the GNU General Public License as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.

// TiberianDawn.DLL and RedAlert.dll and corresponding source code is distributed
// in the hope that it will be useful, but with permitted additional restrictions
// under Section 7 of the GPL. See the GNU General Public License in LICENSE.TXT
// distributed with this program. You should have received a copy of the
// GNU General Public License along with permitted additional restrictions
// with this program. If not, see https://github.com/electronicarts/CnC_Remastered_Collection

/***************************************************************************
 **   C O N F I D E N T I A L --- W E S T W O O D   A S S O C I A T E S   **
 ***************************************************************************
 *                                                                         *
 *                 Project Name : Westwood Win32 Library                   *
 *                                                                         *
 *                    File Name : DDRAW.CPP                                *
 *                                                                         *
 *                   Programmer : Philip W. Gorrow                         *
 *                                                                         *
 *                   Start Date : October 10, 1995                         *
 *                                                                         *
 *                  Last Update : October 10, 1995   []                    *
 *                                                                         *
 *-------------------------------------------------------------------------*
 * Functions:                                                              *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

/*=========================================================================*/
/* The following PRIVATE functions are in this file:                       */
/*=========================================================================*/

/*= = = = = = = = = = = = = = = = = = = = = = = = = = = = = = = = = = = = =*/

#include "gbuffer.h"
#include "palette.h"
#include "video.h"
#include "video3d.h"
#ifdef __EMSCRIPTEN__
#include <emscripten/html5.h>
#endif
#include "wwkeyboard.h"
#include "wwmouse.h"
#include "settings.h"
#include "debugstring.h"

#include <SDL.h>

extern WWKeyboardClass* Keyboard;
static SDL_Window* window;
static SDL_Renderer* renderer;
static SDL_Palette* palette;
static Uint32 pixel_format;
static SDL_Rect render_dst;

static struct
{
    int GameW;
    int GameH;
    bool Clip;
    float ScaleX{1.0f};
    float ScaleY{1.0f};
    void* Raw;
    int W;
    int H;
    int HotX;
    int HotY;
    float X;
    float Y;
    SDL_Cursor* Pending;
    SDL_Cursor* Current;
    SDL_Surface* Surface;
} hwcursor;

#define ARRAY_SIZE(x) int(sizeof(x) / sizeof(x[0]))
#define MAKEFORMAT(f)                                                                                                  \
    {                                                                                                                  \
        SDL_PIXELFORMAT_##f, #f                                                                                        \
    }
Uint32 SettingsPixelFormat()
{
    /*
    ** Known good RGB formats for both the surface and texture.
    */
    static struct
    {
        Uint32 format;
        std::string name;
    } formats[] = {
        MAKEFORMAT(ARGB8888),
        MAKEFORMAT(RGBA8888),
        MAKEFORMAT(ABGR8888),
        MAKEFORMAT(BGRA8888),
        MAKEFORMAT(RGB24),
        MAKEFORMAT(BGR24),
        MAKEFORMAT(RGB888),
        MAKEFORMAT(BGR888),
        MAKEFORMAT(RGB555),
        MAKEFORMAT(BGR555),
        MAKEFORMAT(RGB565),
        MAKEFORMAT(BGR565),
    };

    std::string str = Settings.Video.PixelFormat;

    for (auto& c : str) {
        c = toupper(c);
    }

    for (int i = 0; i < ARRAY_SIZE(formats); i++) {
        if (str.compare(formats[i].name) == 0) {
            return formats[i].format;
        }
    }

    return SDL_PIXELFORMAT_UNKNOWN;
}

static void Update_HWCursor();

// Phones have no pointer until a mouse moves. Without this the pointer would rest in the corner and scroll the map away.
// In a browser the page knows what kind of device this is, see Set_Video_Mode().
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
bool Touch_Is_Used = true;
#else
bool Touch_Is_Used = false;
#endif
float Touch_X = 0;
float Touch_Y = 0;

/*
** Size of the picture in pixels and roughly how many of them make a millimetre on a phone.
*/
void Get_Window_Pixels(int& w, int& h, float& unit)
{
    SDL_GL_GetDrawableSize(window, &w, &h);
    float dpi = 0;
    if (SDL_GetDisplayDPI(SDL_GetWindowDisplayIndex(window), &dpi, nullptr, nullptr) == 0 && dpi > 60) {
        int ww, wh;
        SDL_GetWindowSize(window, &ww, &wh);
        unit = dpi / 25.4f;
#ifdef __EMSCRIPTEN__
        // Browsers always claim 96 points per inch. Phones have about 160.
        unit = 160 / 25.4f * w / (ww > 0 ? ww : 1);
#endif
    } else {
        unit = h / 65.0f;
    }
}

#ifdef __EMSCRIPTEN__
// Decided by js/engine.js: 1 for phones and tablets, 0 for computers.
EM_JS(int, Page_Is_For_Fingers, (), { return window.IronSignalEngine && window.IronSignalEngine.forFingers ? 1 : 0; });
EM_JS(int, Page_Fills_Screen, (), {
    return document.fullscreenElement || document.webkitFullscreenElement || matchMedia('(display-mode: fullscreen)').matches ? 1 : 0;
});
EM_JS(int, Page_Can_Fill_Screen, (), { return window.IronSignalEngine && window.IronSignalEngine.canFillScreen ? 1 : 0; });
EM_JS(void, Page_Fill_Screen, (), {
    if (window.IronSignalEngine) window.IronSignalEngine.fillScreen();
});
// The pointer as a picture with two pixels for each point. A style sheet of its own, SDL sets the style of the element.
EM_JS(void, Page_Pointer, (int number, const unsigned char* pixels, int size, int x, int y), {
    const known = Module.ironSignalPointers ||= [];
    if (!Module.ironSignalPointerStyle) {
        document.adoptedStyleSheets = [...document.adoptedStyleSheets, Module.ironSignalPointerStyle = new CSSStyleSheet()];
    }
    let rule = 'none';
    if (number >= 0) {
        rule = known[number];
        if (!rule) {
            const picture = scale => {
                const whole = new OffscreenCanvas(size, size), at = whole.getContext('2d');
                at.putImageData(new ImageData(new Uint8ClampedArray(HEAPU8.subarray(pixels, pixels + size * size * 4)), size, size), 0, 0);
                const canvas = document.createElement('canvas');
                canvas.width = canvas.height = size / 2 * scale;
                const out = canvas.getContext('2d');
                out.imageSmoothingQuality = 'high';
                out.drawImage(whole, 0, 0, canvas.width, canvas.height);
                return canvas.toDataURL();
            };
            const place = `${x / 2} ${y / 2}, default`;
            const one = `url(${picture(1)})`, both = `image-set(${one} 1x, url(${picture(2)}) 2x) ${place}`;
            rule = known[number] = CSS.supports('cursor', both) ? both : `${one} ${place}`;
        }
    }
    Module.ironSignalPointerStyle.replaceSync(`#canvas { cursor: ${rule} !important; }`);
});
#endif

bool Video_Has_Edges()
{
#ifdef __EMSCRIPTEN__
    return Page_Fills_Screen() != 0;
#else
    return true;
#endif
}

bool Video_Can_Fill_Screen()
{
#ifdef __EMSCRIPTEN__
    return Page_Can_Fill_Screen() != 0;
#else
    return false;
#endif
}

void Video_Fill_Screen()
{
#ifdef __EMSCRIPTEN__
    Page_Fill_Screen();
#endif
}

/*
** The pointers of the 3D view, see ironsignal/assetgen/pointers.py.
*/
static struct
{
    const uint8_t* Data;
    int Frames, Pictures, Size;
    int Frame;
    int Shown; // Picture, -1 for none, -2 before the first one.
    int Width; // Of the window, the pointers grow with it.
    std::vector<SDL_Cursor*> Made;
} pointers = {nullptr, 0, 0, 0, 0, -2, 0, {}};

void Set_Video_Pointers(const unsigned char* data)
{
    pointers.Data = nullptr;
    if (data != nullptr) {
        uint32_t head[3];
        memcpy(head, data, sizeof(head));
        pointers.Data = data + sizeof(head);
        pointers.Frames = (int)head[0];
        pointers.Pictures = (int)head[1];
        pointers.Size = (int)head[2];
    }
}

void Set_Video_Pointer(int frame)
{
    pointers.Frame = frame;
}

// Lets the system draw the pointer. Returns false if there are no pictures for it.
static bool Show_Pointer(bool is_shown, int width)
{
    if (pointers.Data == nullptr || Keyboard->Is_Gamepad_Active()) {
        return false;
    }
    const uint8_t* row = pointers.Data + 4 * (pointers.Frame >= 0 && pointers.Frame < pointers.Frames ? pointers.Frame : 0);
    const int number = is_shown ? row[0] | row[1] << 8 : -1;
    if (number == pointers.Shown && width == pointers.Width) {
        return true;
    }
    const uint8_t* pixels = pointers.Data + 4 * pointers.Frames + (size_t)std::max(0, number) * pointers.Size * pointers.Size * 4;
#ifdef __EMSCRIPTEN__
    Page_Pointer(number, pixels, pointers.Size, row[2], row[3]);
#else
    if (width != pointers.Width) {
        for (SDL_Cursor* cursor : pointers.Made) {
            SDL_FreeCursor(cursor);
        }
        pointers.Made.assign(pointers.Pictures, nullptr);
    }
    if (number >= 0) {
        SDL_Cursor*& cursor = pointers.Made[number];
        if (cursor == nullptr) {
            const int size = std::max(32, std::min(96, width / 45));
            SDL_Surface* whole = SDL_CreateRGBSurfaceWithFormatFrom((void*)pixels, pointers.Size, pointers.Size, 32, pointers.Size * 4, SDL_PIXELFORMAT_RGBA32);
            SDL_Surface* part = SDL_CreateRGBSurfaceWithFormat(0, size, size, 32, SDL_PIXELFORMAT_RGBA32);
            SDL_SoftStretchLinear(whole, nullptr, part, nullptr);
            cursor = SDL_CreateColorCursor(part, row[2] * size / pointers.Size, row[3] * size / pointers.Size);
            SDL_FreeSurface(part);
            SDL_FreeSurface(whole);
        }
        if (cursor == nullptr) {
            pointers.Data = nullptr;
            return false;
        }
        SDL_SetCursor(cursor);
    }
    SDL_ShowCursor(number >= 0 ? SDL_ENABLE : SDL_DISABLE);
#endif
    pointers.Shown = number;
    pointers.Width = width;
    return true;
}

static SDL_GLContext context3d = nullptr;

/*
** Creates the window for the 3D renderer. On failure the classic 2D output is used instead.
*/
static bool Open_Window_3D(int w, int h, int flags)
{
#ifdef __EMSCRIPTEN__
    // The page decides about the size, the canvas follows it.
    double css_w = 0, css_h = 0;
    if (emscripten_get_element_css_size("#canvas", &css_w, &css_h) == EMSCRIPTEN_RESULT_SUCCESS && css_w > 0 && css_h > 0) {
        w = (int)css_w;
        h = (int)css_h;
    }
    flags = SDL_WINDOW_RESIZABLE;
#endif
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    for (int samples = 4; samples >= 0; samples -= 4) {
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, samples ? 1 : 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, samples);
        window = SDL_CreateWindow("Iron Signal",
                                  SDL_WINDOWPOS_UNDEFINED,
                                  SDL_WINDOWPOS_UNDEFINED,
                                  w,
                                  h,
                                  flags | SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI);
        if (window == nullptr) {
            continue;
        }
        context3d = SDL_GL_CreateContext(window);
        if (context3d != nullptr && Render3D::Init_Graphics()) {
            SDL_GL_SetSwapInterval(1);
            return true;
        }
        DBG_WARN("3D output with %d samples is not available: %s", samples, SDL_GetError());
        Video3D_Problem = context3d == nullptr ? SDL_GetError() : Render3D::Graphics_Problem();
        if (context3d != nullptr) {
            SDL_GL_DeleteContext(context3d);
            context3d = nullptr;
            Render3D::Forget_Graphics();
        }
        SDL_DestroyWindow(window);
        window = nullptr;
    }
    return false;
}

static void Update_HWCursor_Settings()
{
    /*
    ** Update mouse scaling settings.
    */
    int win_w, win_h;
    if (context3d != nullptr) {
        SDL_GetWindowSize(window, &win_w, &win_h);
    } else {
        SDL_GetRendererOutputSize(renderer, &win_w, &win_h);
    }
    hwcursor.ScaleX = win_w / (float)hwcursor.GameW;
    hwcursor.ScaleY = win_h / (float)hwcursor.GameH;

    /*
    ** Update screen boxing settings.
    */
    float ar = (float)hwcursor.GameW / hwcursor.GameH;
    if (Settings.Video.Boxing) {
        size_t colonPos = Settings.Video.BoxingAspectRatio.find(":");
        std::string arW;
        std::string arH;

        /*
        ** If we don't have a valid string for aspect ratio, default back to 4:3.
        */
        if (colonPos == std::string::npos) {
            arW = "4";
            arH = "3";
        } else {
            size_t arLen = Settings.Video.BoxingAspectRatio.length();
            arW = Settings.Video.BoxingAspectRatio.substr(0, colonPos);
            arH = Settings.Video.BoxingAspectRatio.substr(colonPos + 1, arLen - colonPos);
        }

        ar = std::stof(arW) / std::stof(arH);

        render_dst.w = win_w;
        render_dst.h = render_dst.w / ar;
        if (render_dst.h > win_h) {
            render_dst.h = win_h;
            render_dst.w = render_dst.h * ar;
        }
        render_dst.x = (win_w - render_dst.w) / 2;
        render_dst.y = (win_h - render_dst.h) / 2;
    } else {
        render_dst.w = win_w;
        render_dst.h = win_h;
        render_dst.x = 0;
        render_dst.y = 0;
    }

    /*
    ** Ensure cursor clip is in the desired state.
    */
    Set_Video_Cursor_Clip(hwcursor.Clip);

    /*
    ** Update visible cursor scaling.
    */
    Update_HWCursor();
}

class SurfaceMonitorClassDummy : public SurfaceMonitorClass
{

public:
    SurfaceMonitorClassDummy()
    {
    }

    virtual void Restore_Surfaces()
    {
    }

    virtual void Set_Surface_Focus(bool in_focus)
    {
    }

    virtual void Release()
    {
    }
};

SurfaceMonitorClassDummy AllSurfacesDummy;           // List of all direct draw surfaces
SurfaceMonitorClass& AllSurfaces = AllSurfacesDummy; // List of all direct draw surfaces

/***********************************************************************************************
 * Set_Video_Mode -- Initializes Direct Draw and sets the required Video Mode                  *
 *                                                                                             *
 * INPUT:           int width           - the width of the video mode in pixels                *
 *                  int height          - the height of the video mode in pixels               *
 *                  int bits_per_pixel  - the number of bits per pixel the video mode supports *
 *                                                                                             *
 * OUTPUT:     none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/26/1995 PWG : Created.                                                                 *
 *=============================================================================================*/
bool Set_Video_Mode(int w, int h, int bits_per_pixel)
{
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, Video3D_Game != nullptr ? "0" : "1");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
    SDL_ShowCursor(SDL_DISABLE);
    if (Video3D_Game != nullptr) {
        // The pointer of the system is exact and never late. Captured, it would only move in steps of the old screen.
        Settings.Mouse.RawInput = false;
    }
#ifdef __EMSCRIPTEN__
    Touch_Is_Used = Page_Is_For_Fingers() != 0;
#endif

    int win_w = w;
    int win_h = h;
    int win_flags = 0;
    Uint32 requested_pixel_format = SettingsPixelFormat();

    if (!Settings.Video.Windowed) {
        /*
        ** Native fullscreen if no proper width and height set.
        */
        if (Settings.Video.Width < w || Settings.Video.Height < h) {
            win_w = Settings.Video.Width = 0;
            win_h = Settings.Video.Height = 0;
            win_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
        } else {
            win_w = Settings.Video.Width;
            win_h = Settings.Video.Height;
            win_flags |= SDL_WINDOW_FULLSCREEN;
        }
    } else if (Settings.Video.WindowWidth > w || Settings.Video.WindowHeight > h) {
        win_w = Settings.Video.WindowWidth;
        win_h = Settings.Video.WindowHeight;
    } else {
        Settings.Video.WindowWidth = win_w;
        Settings.Video.WindowHeight = win_h;
    }

    Video3D_Active = Video3D_Game != nullptr && Open_Window_3D(win_w, win_h, win_flags);
    if (Video3D_Active) {
        // Clicks need the real place of the pointer, not a sum of movements.
        Settings.Mouse.RawInput = false;
        pixel_format = SDL_PIXELFORMAT_ARGB8888;
        if (palette == nullptr) {
            palette = SDL_AllocPalette(256);
        }
        hwcursor.GameW = w;
        hwcursor.GameH = h;
        hwcursor.X = w / 2;
        hwcursor.Y = h / 2;
        Update_HWCursor_Settings();
        if (Settings.Mouse.ControllerEnabled) {
            SDL_Init(SDL_INIT_GAMECONTROLLER);
            Keyboard->Open_Controller();
        }
        return true;
    }

    window =
        SDL_CreateWindow("Vanilla Conquer", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, win_w, win_h, win_flags);
    if (window == nullptr) {
        DBG_ERROR("SDL_CreateWindow failed: %s", SDL_GetError());
        Reset_Video_Mode();
        return false;
    }

    DBG_INFO("Created SDL2 %s window in %dx%d", (win_flags ? "fullscreen" : "windowed"), win_w, win_h);

    pixel_format = SDL_GetWindowPixelFormat(window);
    if (pixel_format == SDL_PIXELFORMAT_UNKNOWN || SDL_BITSPERPIXEL(pixel_format) < 16) {
        DBG_ERROR("SDL2 window pixel format unsupported: %s (%d bpp)",
                  SDL_GetPixelFormatName(pixel_format),
                  SDL_BITSPERPIXEL(pixel_format));
        Reset_Video_Mode();
        return false;
    }

    DBG_INFO("  pixel format: %s (%d bpp)", SDL_GetPixelFormatName(pixel_format), SDL_BITSPERPIXEL(pixel_format));

    DBG_INFO("SDL2 drivers available: (user preference '%s')", Settings.Video.Driver.c_str());
    int renderer_index = -1;
    for (int i = 0; i < SDL_GetNumRenderDrivers(); i++) {
        SDL_RendererInfo info;
        if (SDL_GetRenderDriverInfo(i, &info) == 0) {
            if (Settings.Video.Driver.compare(info.name) == 0) {
                renderer_index = i;
            }

            DBG_INFO(" %s%s", info.name, (i == renderer_index ? " (selected)" : ""));
        }
    }

    renderer = SDL_CreateRenderer(window, renderer_index, SDL_RENDERER_TARGETTEXTURE);
    if (renderer == nullptr) {
        DBG_ERROR("SDL_CreateRenderer failed: %s", SDL_GetError());
        Reset_Video_Mode();
        return false;
    }

    SDL_RendererInfo info;
    if (SDL_GetRendererInfo(renderer, &info) != 0) {
        DBG_ERROR("SDL_GetRendererInfo failed: %s", SDL_GetError());
        Reset_Video_Mode();
        return false;
    }

    DBG_INFO("Initialized SDL2 driver '%s'", info.name);
    DBG_INFO("  flags:");
    if (info.flags & SDL_RENDERER_SOFTWARE) {
        DBG_INFO("    SDL_RENDERER_SOFTWARE");
    }
    if (info.flags & SDL_RENDERER_ACCELERATED) {
        DBG_INFO("    SDL_RENDERER_ACCELERATED");
    }
    if (info.flags & SDL_RENDERER_PRESENTVSYNC) {
        DBG_INFO("    SDL_RENDERER_PRESENT_VSYNC");
    }
    if (info.flags & SDL_RENDERER_TARGETTEXTURE) {
        DBG_INFO("    SDL_RENDERER_TARGETTEXTURE");
    }

    DBG_INFO("  max texture size: %dx%d", info.max_texture_width, info.max_texture_height);

    DBG_INFO("  %d texture formats supported: (user preference '%s')",
             info.num_texture_formats,
             SDL_GetPixelFormatName(requested_pixel_format));

    /*
    ** Pick the first pixel format or the user requested one. It better be RGB.
    */
    pixel_format = SDL_PIXELFORMAT_UNKNOWN;
    for (int i = 0; i < info.num_texture_formats; i++) {
        if ((pixel_format == SDL_PIXELFORMAT_UNKNOWN && i == 0) || info.texture_formats[i] == requested_pixel_format) {
            pixel_format = info.texture_formats[i];
        }
    }

    for (int i = 0; i < info.num_texture_formats; i++) {
        DBG_INFO("    %s%s",
                 SDL_GetPixelFormatName(info.texture_formats[i]),
                 (pixel_format == info.texture_formats[i] ? " (selected)" : ""));
    }

#ifdef __ANDROID__
    // The flat view cannot be scrolled or zoomed with fingers, so nobody should end up in it without knowing why.
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Iron Signal: no 3D graphics", Video3D_Problem.c_str(), window);
#endif

    /*
    ** Set requested scaling algorithm.
    */
    if (!SDL_SetHintWithPriority(SDL_HINT_RENDER_SCALE_QUALITY, Settings.Video.Scaler.c_str(), SDL_HINT_OVERRIDE)) {
        DBG_WARN("  scaler '%s' is unsupported");
    } else {
        DBG_INFO("  scaler set to '%s'", Settings.Video.Scaler.c_str());
    }

    if (palette == nullptr) {
        palette = SDL_AllocPalette(256);
    }

    /*
    ** Set mouse scaling options.
    */
    hwcursor.GameW = w;
    hwcursor.GameH = h;
    hwcursor.X = w / 2;
    hwcursor.Y = h / 2;
    Update_HWCursor_Settings();

    /*
    ** Init gamepad.
    */
    if (Settings.Mouse.ControllerEnabled) {
        SDL_Init(SDL_INIT_GAMECONTROLLER);
        Keyboard->Open_Controller();
    }

    return true;
}

void Toggle_Video_Fullscreen()
{
    Settings.Video.Windowed = !Settings.Video.Windowed;

    if (!Settings.Video.Windowed) {
        if (Settings.Video.Width == 0 || Settings.Video.Height == 0) {
            SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN_DESKTOP);
        } else {
            SDL_SetWindowSize(window, Settings.Video.Width, Settings.Video.Height);
            SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN);
        }
    } else {
        SDL_SetWindowFullscreen(window, 0);
        SDL_SetWindowSize(window, Settings.Video.WindowWidth, Settings.Video.WindowHeight);
    }

    Update_HWCursor_Settings();
}

void Get_Video_Scale(float& x, float& y)
{
    x = hwcursor.ScaleX;
    y = hwcursor.ScaleY;
}

void Set_Video_Cursor_Clip(bool clipped)
{
    hwcursor.Clip = clipped;

    if (window) {
        int relative;

        if (Settings.Video.Windowed) {
            SDL_SetWindowGrab(window, hwcursor.Clip ? SDL_TRUE : SDL_FALSE);
            relative = SDL_SetRelativeMouseMode(
                Settings.Mouse.ControllerEnabled || (Settings.Mouse.RawInput && hwcursor.Clip) ? SDL_TRUE : SDL_FALSE);

            /*
            ** When grabbing with raw input, move in-game cursor where the real cursor was and vice versa.
            */
            if (Settings.Mouse.RawInput) {
                if (hwcursor.Clip) {
                    int x, y;
                    SDL_GetMouseState(&x, &y);
                    hwcursor.X = x / hwcursor.ScaleX;
                    hwcursor.Y = y / hwcursor.ScaleY;
                } else {
                    SDL_WarpMouseInWindow(window, hwcursor.X * hwcursor.ScaleX, hwcursor.Y * hwcursor.ScaleY);
                }
            }
        } else {
            SDL_SetWindowGrab(window, SDL_TRUE);
            relative = SDL_SetRelativeMouseMode(Settings.Mouse.RawInput ? SDL_TRUE : SDL_FALSE);
        }

        if (relative < 0) {
            DBG_ERROR("Raw input not supported, disabling.");
            Settings.Mouse.RawInput = false;
        }
    }
}

void Move_Video_Mouse(float xrel, float yrel)
{
    if (Keyboard->Is_Gamepad_Active() || hwcursor.Clip || !Settings.Video.Windowed) {
        hwcursor.X += xrel * (Settings.Mouse.Sensitivity / 100.0f);
        hwcursor.Y += yrel * (Settings.Mouse.Sensitivity / 100.0f);
    }

    if (hwcursor.X >= hwcursor.GameW) {
        hwcursor.X = hwcursor.GameW - 1;
    } else if (hwcursor.X < 0) {
        hwcursor.X = 0;
    }

    if (hwcursor.Y >= hwcursor.GameH) {
        hwcursor.Y = hwcursor.GameH - 1;
    } else if (hwcursor.Y < 0) {
        hwcursor.Y = 0;
    }
}

/*
** Window coordinates (points, not pixels) to the coordinates of the game screen.
*/
void Window_To_Pixels(int wx, int wy, float& px, float& py)
{
    int w, h, pw, ph;
    SDL_GetWindowSize(window, &w, &h);
    SDL_GL_GetDrawableSize(window, &pw, &ph);
    px = (wx + 0.5f) * pw / (w > 0 ? w : 1);
    py = (wy + 0.5f) * ph / (h > 0 ? h : 1);
}

void Window_To_Game(int wx, int wy, int& x, int& y)
{
    float px, py, gx, gy;
    Window_To_Pixels(wx, wy, px, py);
    Video3D_To_Game(px, py, gx, gy);
    x = (int)gx;
    y = (int)gy;
}

void Get_Video_Mouse(int& x, int& y)
{
    if (Touch_Is_Used && Video3D_Active) {
        /*
        ** The place of the last touch. Never exactly at the edge, that would scroll the map.
        */
        float gx, gy;
        Video3D_To_Game(Touch_X, Touch_Y, gx, gy);
        x = gx < 2 ? 2 : gx > hwcursor.GameW - 3 ? hwcursor.GameW - 3 : (int)gx;
        y = gy < 2 ? 2 : gy > hwcursor.GameH - 3 ? hwcursor.GameH - 3 : (int)gy;
    } else if (Keyboard->Is_Gamepad_Active() || (Settings.Mouse.RawInput && (hwcursor.Clip || !Settings.Video.Windowed))) {
        x = hwcursor.X;
        y = hwcursor.Y;
    } else if (Video3D_Active) {
        int wx, wy;
        SDL_GetMouseState(&wx, &wy);
        Window_To_Game(wx, wy, x, y);
    } else {
        float scale_x, scale_y;
        Get_Video_Scale(scale_x, scale_y);
        SDL_GetMouseState(&x, &y);
        x /= scale_x;
        y /= scale_y;
    }
}

/***********************************************************************************************
 * Reset_Video_Mode -- Resets video mode and deletes Direct Draw Object                        *
 *                                                                                             *
 * INPUT:		none                                                                            *
 *                                                                                             *
 * OUTPUT:     none                                                                            *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/26/1995 PWG : Created.                                                                 *
 *=============================================================================================*/
void Reset_Video_Mode(void)
{
    if (hwcursor.Pending) {
        SDL_FreeCursor(hwcursor.Pending);
        hwcursor.Pending = nullptr;
    }

    if (hwcursor.Current) {
        SDL_FreeCursor(hwcursor.Current);
        hwcursor.Current = nullptr;
    }

    if (hwcursor.Surface) {
        SDL_FreeSurface(hwcursor.Surface);
        hwcursor.Surface = nullptr;
    }

    if (renderer != nullptr) {
        SDL_DestroyRenderer(renderer);
        renderer = nullptr;
    }
    if (context3d != nullptr) {
        SDL_GL_DeleteContext(context3d);
        context3d = nullptr;
        Render3D::Forget_Graphics();
        Video3D_Active = false;
    }

    SDL_FreePalette(palette);
    palette = nullptr;

    SDL_DestroyWindow(window);
    window = nullptr;

    Keyboard->Close_Controller();
}

static void Update_HWCursor()
{
    float scale_x = 1.0f;
    float scale_y = 1.0f;
    int scaled_w = hwcursor.W;
    int scaled_h = hwcursor.H;

    /*
    ** Pre-scale cursor *only* if we are not emulating a hw cursor.
    */
    if (Settings.Video.HardwareCursor && !Video3D_Active) {
        scale_x = hwcursor.ScaleX;
        scale_y = hwcursor.ScaleY;
        scaled_w *= scale_x;
        scaled_h *= scale_y;
    }

    /*
    ** Allocate or reallocate surface if it has the wrong size.
    */
    if (hwcursor.Surface == nullptr || hwcursor.Surface->w != scaled_w || hwcursor.Surface->h != scaled_h) {
        if (hwcursor.Surface) {
            SDL_FreeSurface(hwcursor.Surface);
        }

        /*
        ** Real HW cursor needs to be scaled up. Emulated can use original cursor data.
        */
        if (Settings.Video.HardwareCursor && !Video3D_Active) {
            hwcursor.Surface = SDL_CreateRGBSurfaceWithFormat(0, scaled_w, scaled_h, 8, SDL_PIXELFORMAT_INDEX8);
        } else {
            hwcursor.Surface =
                SDL_CreateRGBSurfaceFrom(hwcursor.Raw, hwcursor.W, hwcursor.H, 8, hwcursor.W, 0, 0, 0, 0);
        }

        SDL_SetSurfacePalette(hwcursor.Surface, palette);
        SDL_SetColorKey(hwcursor.Surface, SDL_TRUE, 0);
    }

    /*
    ** Prepare HW cursor by scaling up and creating the SDL version.
    */
    if (Settings.Video.HardwareCursor && !Video3D_Active) {
        uint8_t* src = (uint8_t*)hwcursor.Raw;
        uint8_t* dst = (uint8_t*)hwcursor.Surface->pixels;
        int src_pitch = hwcursor.W;
        int dst_pitch = hwcursor.Surface->pitch;

        for (int y = 0; y < scaled_h; y++) {
            for (int x = 0; x < scaled_w; x++) {
                dst[dst_pitch * y + x] = src[src_pitch * (int)(y / scale_y) + (int)(x / scale_x)];
            }
        }

        if (hwcursor.Pending) {
            SDL_FreeCursor(hwcursor.Pending);
        }

        /*
        ** Queue new cursor to be set during frame flip.
        */
        hwcursor.Pending =
            SDL_CreateColorCursor(hwcursor.Surface, hwcursor.HotX * hwcursor.ScaleX, hwcursor.HotY * hwcursor.ScaleY);
    }
}

void Set_Video_Cursor(void* cursor, int w, int h, int hotx, int hoty)
{
    hwcursor.Raw = cursor;
    hwcursor.W = w;
    hwcursor.H = h;
    hwcursor.HotX = hotx;
    hwcursor.HotY = hoty;

    Update_HWCursor();
}

/***********************************************************************************************
 * Get_Free_Video_Memory -- returns amount of free video memory                                *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   bytes of available video RAM                                                      *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/29/95 12:52PM ST : Created                                                            *
 *=============================================================================================*/
unsigned int Get_Free_Video_Memory(void)
{
    return 1000000000;
}

/***********************************************************************************************
 * Get_Video_Hardware_Caps -- returns bitmask of direct draw video hardware support            *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   hardware flags                                                                    *
 *                                                                                             *
 * WARNINGS: Must call Set_Video_Mode 1st to create the direct draw object                     *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    1/12/96 9:14AM ST : Created                                                              *
 *=============================================================================================*/
unsigned Get_Video_Hardware_Capabilities(void)
{
    return VIDEO_BLITTER;
}

/***********************************************************************************************
 * Wait_Vert_Blank -- Waits for the start (leading edge) of a vertical blank                   *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *=============================================================================================*/
void Wait_Vert_Blank(void)
{
}

/***********************************************************************************************
 * Set_Palette -- set a direct draw palette                                                    *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    ptr to 768 rgb palette bytes                                                      *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    10/11/95 3:33PM ST : Created                                                             *
 *=============================================================================================*/
void Set_DD_Palette(void* rpalette)
{
    SDL_Color colors[256];

    unsigned char* rcolors = (unsigned char*)rpalette;
    for (int i = 0; i < 256; i++) {
        colors[i].r = (unsigned char)rcolors[i * 3] << 2;
        colors[i].g = (unsigned char)rcolors[i * 3 + 1] << 2;
        colors[i].b = (unsigned char)rcolors[i * 3 + 2] << 2;
        colors[i].a = 0xFF;
    }

    /*
    ** First color is transparent. This needs to be set so that hardware cursor has transparent
    ** surroundings when converting from 8-bit to 32-bit.
    */
    colors[0].a = 0;

    SDL_SetPaletteColors(palette, colors, 0, 256);

    /*
    ** Cursor needs to be updated when palette changes.
    */
    Update_HWCursor();
}

/***********************************************************************************************
 * Wait_Blit -- waits for the DirectDraw blitter to become idle                                *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07-25-95 03:53pm ST : Created                                                             *
 *=============================================================================================*/

void Wait_Blit(void)
{
}

/***********************************************************************************************
 * SMC::SurfaceMonitorClass -- constructor for surface monitor class                           *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/3/95 3:23PM ST : Created                                                              *
 *=============================================================================================*/

SurfaceMonitorClass::SurfaceMonitorClass()
{
    SurfacesRestored = false;
}

/*
** VideoSurfaceDDraw
*/
class VideoSurfaceSDL2;
static VideoSurfaceSDL2* frontSurface = nullptr;

class VideoSurfaceSDL2 : public VideoSurface
{
public:
    VideoSurfaceSDL2(int w, int h, GBC_Enum flags)
        : flags(flags)
        , windowSurface(nullptr)
        , texture(nullptr)
    {
        surface = SDL_CreateRGBSurface(0, w, h, 8, 0, 0, 0, 0);
        SDL_SetSurfacePalette(surface, palette);

        if (flags & GBC_VISIBLE) {
            windowSurface = SDL_CreateRGBSurfaceWithFormat(0, w, h, SDL_BITSPERPIXEL(pixel_format), pixel_format);
            if (renderer != nullptr)
                texture = SDL_CreateTexture(renderer, windowSurface->format->format, SDL_TEXTUREACCESS_STREAMING, w, h);
            frontSurface = this;
        }
    }

    virtual ~VideoSurfaceSDL2()
    {
        if (frontSurface == this) {
            frontSurface = nullptr;
        }

        SDL_FreeSurface(surface);

        if (texture) {
            SDL_DestroyTexture(texture);
        }

        if (windowSurface) {
            SDL_FreeSurface(windowSurface);
        }
    }

    virtual void* GetData() const
    {
        return surface->pixels;
    }
    virtual int GetPitch() const
    {
        return surface->pitch;
    }
    virtual bool IsAllocated() const
    {
        return false;
    }

    virtual void AddAttachedSurface(VideoSurface* surface)
    {
    }

    virtual bool IsReadyToBlit()
    {
        return true;
    }

    virtual bool LockWait()
    {
        return (SDL_LockSurface(surface) == 0);
    }

    virtual bool Unlock()
    {
        SDL_UnlockSurface(surface);
        return true;
    }

    virtual void Blt(const Rect& destRect, VideoSurface* src, const Rect& srcRect, bool mask)
    {
        SDL_BlitSurface(((VideoSurfaceSDL2*)src)->surface, (SDL_Rect*)(&srcRect), surface, (SDL_Rect*)&destRect);
    }

    virtual void FillRect(const Rect& rect, unsigned char color)
    {
        SDL_Rect rectSDL = {rect.X, rect.Y, rect.Width + 1, rect.Height + 1};
        SDL_FillRect(surface, &rectSDL, color);
    }

    void Render_3D()
    {
        // Tests on machines without a graphics chip draw fewer pictures.
        static const char* pause = getenv("IRONSIGNAL_PICTURE_MS");
        static Uint32 last_picture = 0;
        if (pause != nullptr && SDL_GetTicks() - last_picture < (Uint32)atoi(pause)) {
            return;
        }

        int width, height;
        SDL_GL_GetDrawableSize(window, &width, &height);
        if (width <= 0 || height <= 0) {
            return;
        }

        Video3DLayout layout;
        Render3D::Scene* scene = Video3D_Game->Picture(width, height, layout);
        Video3D_Layout = layout;
        Video3D_Battle = scene != nullptr;

        Render3D::Interface ui;
        ui.Pixels = (const uint8_t*)surface->pixels;
        ui.Width = surface->w;
        ui.Height = surface->h;
        ui.Pitch = surface->pitch;
        ui.Palette = (const uint8_t*)palette->colors;
        ui.Panels = layout.Panels;
        static std::vector<uint8_t> copy;
        copy.assign(ui.Pixels, ui.Pixels + (size_t)ui.Pitch * ui.Height);
        ui.Pixels = copy.data();
        Video3D_Game->Letters(copy.data(), ui.Width, ui.Height, ui.Pitch, ui.Palette, layout, ui.Ink);
        ui.Cursor = nullptr;
        ui.CursorWidth = ui.CursorHeight = ui.CursorPitch = 0;
        ui.CursorTarget = Render3D::Rect{0, 0, 0, 0};
        float turn[4];
        const bool is_shown = !Get_Mouse_State() && !Touch_Is_Used && !Mouse_Is_Scrolling(turn[0], turn[1], turn[2], turn[3]);
        if (Show_Pointer(is_shown, width)) {
            // The system draws it.
        } else if (is_shown && hwcursor.Surface != nullptr && hwcursor.Raw != nullptr) {
            int x, y;
            float px, py;
            Get_Video_Mouse(x, y);
            Video3D_To_Window(x + 0.5f, y + 0.5f, px, py);
            if (!Keyboard->Is_Gamepad_Active() && !Settings.Mouse.RawInput) {
                int wx, wy, w, h;
                SDL_GetMouseState(&wx, &wy);
                SDL_GetWindowSize(window, &w, &h);
                px = (float)wx * width / w;
                py = (float)wy * height / h;
            }
            float scale = height / 400.0f < width / 640.0f ? height / 400.0f : width / 640.0f;
            ui.Cursor = (const uint8_t*)hwcursor.Raw;
            ui.CursorWidth = ui.CursorPitch = hwcursor.W;
            ui.CursorHeight = hwcursor.H;
            ui.CursorTarget = Render3D::Rect{
                px - hwcursor.HotX * scale, py - hwcursor.HotY * scale, hwcursor.W * scale, hwcursor.H * scale};
        }
        Render3D::Draw(scene, ui, width, height);
        SDL_GL_SwapWindow(window);
        last_picture = SDL_GetTicks();
    }

    void RenderSurface()
    {
        if (Video3D_Active) {
            Render_3D();
            return;
        }

        void* pixels;
        int pitch;

        SDL_BlitSurface(surface, NULL, windowSurface, NULL);

        if (Settings.Video.HardwareCursor && !Video3D_Active) {
            /*
            ** Swap cursor before a frame is drawn. This reduces flickering when it's done only once per frame.
            */
            if (hwcursor.Pending) {
                SDL_SetCursor(hwcursor.Pending);

                if (hwcursor.Current) {
                    SDL_FreeCursor(hwcursor.Current);
                }

                hwcursor.Current = hwcursor.Pending;
                hwcursor.Pending = nullptr;
            }

            /*
            ** Update hardware cursor visibility.
            */
            SDL_ShowCursor(!Get_Mouse_State());
        } else if (!Get_Mouse_State() && hwcursor.Surface != nullptr) {
            /*
            ** Draw software emulated cursor.
            */
            int x, y;
            SDL_Rect dst;

            Get_Video_Mouse(x, y);

            dst.x = x - hwcursor.HotX;
            dst.y = y - hwcursor.HotY;
            dst.w = hwcursor.Surface->w;
            dst.h = hwcursor.Surface->h;

            SDL_BlitSurface(hwcursor.Surface, nullptr, windowSurface, &dst);
        }

        SDL_UpdateTexture(texture, NULL, windowSurface->pixels, windowSurface->pitch);
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, NULL, &render_dst);
        SDL_RenderPresent(renderer);
    }

private:
    SDL_Surface* surface;
    SDL_Surface* windowSurface;
    SDL_Texture* texture;
    GBC_Enum flags;
};

void Video_Render_Frame()
{
    if (frontSurface) {
        frontSurface->RenderSurface();
    }
}

/*
** Video
*/

Video::Video()
{
}

Video::~Video()
{
}

Video& Video::Shared()
{
    static Video video;
    return video;
}

VideoSurface* Video::CreateSurface(int w, int h, GBC_Enum flags)
{
    return new VideoSurfaceSDL2(w, h, flags);
}

// The first language of the system that the game knows decides.
bool System_Speaks(const char* language)
{
    bool is_first = false;
#if SDL_VERSION_ATLEAST(2, 0, 14)
    SDL_Locale* list = SDL_GetPreferredLocales();
    for (SDL_Locale* at = list; at != nullptr && at->language != nullptr; at++) {
        is_first = SDL_strcasecmp(at->language, language) == 0;
        if (is_first || SDL_strcasecmp(at->language, "en") == 0) {
            break;
        }
    }
    SDL_free(list);
#endif
    return is_first;
}
