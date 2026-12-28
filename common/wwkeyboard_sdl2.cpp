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

#include "video3d.h"
#include "touch.h"
#include "macros.h"
#include "wwkeyboard_sdl2.h"
#include "video.h"
#include "sdl_keymap.h"
#include "settings.h"
#include <cmath>
#include <SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

// video_sdl2.cpp
void Window_To_Game(int wx, int wy, int& x, int& y);
void Get_Window_Pixels(int& w, int& h, float& unit);
void Window_To_Pixels(int wx, int wy, float& px, float& py);
extern bool Touch_Is_Used;
extern WWKeyboardClass* Keyboard;
extern float Touch_X;
extern float Touch_Y;

static void Touch_Button(int button, bool release, float px, float py)
{
    float x, y;
    Video3D_To_Game(px, py, x, y);
    Keyboard->Put_Touch_Click(button == 0 ? VK_LBUTTON : VK_RBUTTON, (int)x, (int)y, release);
}

static void Touch_Hover(float px, float py)
{
    Touch_X = px;
    Touch_Y = py;
}

void Touch_Click(int button, float px, float py)
{
    Touch_Hover(px, py);
    Touch_Button(button, false, px, py);
    Touch_Button(button, true, px, py);
}

static void Touch_Pan(float dx, float dy)
{
    if (Video3D_Battle) {
        Video3D_Game->Pan(dx, dy);
    }
}

static void Touch_Zoom(float factor, float x, float y)
{
    if (Video3D_Battle) {
        Video3D_Game->Zoom(factor, x, y);
    }
}

static bool Touch_Placing()
{
    return Video3D_Battle && Video3D_Game->Placing();
}

static bool Touch_Framing(bool finished)
{
    return Video3D_Battle && Video3D_Game->Framing(finished);
}

static bool Touch_Double(float px, float py)
{
    return Video3D_Battle && Video3D_Game->Double(px, py);
}

// Tells the interface of the battle about the mouse. True if it takes the click.
static bool Mouse_On_Interface(int button, bool release, int wx, int wy)
{
    if (!Video3D_Active || (!Video3D_Battle && !Video3D_Game->Covered())) {
        return false;
    }
    float x, y;
    Window_To_Pixels(wx, wy, x, y);
    return Video3D_Game->Mouse(button, release, x, y);
}

static TouchGestures& Gestures()
{
    static const TouchTarget target = {Touch_Button, Touch_Hover, Touch_Pan, Touch_Zoom, Video3D_On_Map, Touch_Placing,
                                       Touch_Framing, Touch_Double};
    static TouchGestures gestures(target);
    return gestures;
}

bool Touch_Is_Holding(float& x, float& y)
{
    return Gestures().Is_Holding(x, y);
}

// The mouse on the battlefield. The right button held and moved scrolls the map: the farther from the start, the faster. A
// short click still does what the right button always did, so it only counts when the button comes up. The middle button
// takes hold of the map.
static struct
{
    int Button; // 0 for none.
    bool IsMoving;
    float X0, Y0, X, Y; // Start and present place.
    float RestX, RestY; // Less than a pixel is kept for the next picture.
    Uint32 Last;
} Drag = {0, false, 0, 0, 0, 0, 0, 0, 0};

static bool Swallow_Release = false; // The left button did a double click.

static void Drag_By(float dx, float dy)
{
    Drag.RestX += dx;
    Drag.RestY += dy;
    const float x = truncf(Drag.RestX), y = truncf(Drag.RestY);
    if (x != 0 || y != 0) {
        Drag.RestX -= x;
        Drag.RestY -= y;
        Video3D_Game->Pan(x, y);
    }
}

// Below this distance the hand only trembled.
static float Drag_Threshold()
{
    int w, h;
    float unit;
    Get_Window_Pixels(w, h, unit);
    return h / 150.0f + 2;
}

static void Drag_Update()
{
    const Uint32 now = SDL_GetTicks();
    const float seconds = (now - Drag.Last > 100 ? 100 : now - Drag.Last) / 1000.0f;
    Drag.Last = now;
    if (Drag.Button == 0) {
        return;
    }
    if (!Video3D_Battle || Touch_Is_Used) {
        Drag.Button = 0;
    } else if (Drag.Button == SDL_BUTTON_RIGHT && Drag.IsMoving) {
        const float dx = Drag.X - Drag.X0, dy = Drag.Y - Drag.Y0, length = hypotf(dx, dy), start = Drag_Threshold() * 0.5f;
        if (length > start) {
            int w, h;
            float unit;
            Get_Window_Pixels(w, h, unit);
            const float speed = std::fmin((length - start) / (0.22f * h), 2.5f) * Video3D_Game->Speed() * seconds / length;
            Drag_By(-dx * speed, -dy * speed);
        }
    }
}

bool Mouse_Is_Scrolling(float& x0, float& y0, float& x1, float& y1)
{
    x0 = Drag.X0;
    y0 = Drag.Y0;
    x1 = Drag.X;
    y1 = Drag.Y;
    return Drag.Button == SDL_BUTTON_RIGHT && Drag.IsMoving;
}

static void Drag_Motion(float x, float y)
{
    if (Drag.Button == SDL_BUTTON_MIDDLE) {
        Drag_By(x - Drag.X, y - Drag.Y);
    }
    Drag.X = x;
    Drag.Y = y;
    if (Drag.Button != 0 && hypotf(x - Drag.X0, y - Drag.Y0) > Drag_Threshold()) {
        Drag.IsMoving = true;
    }
}

// True if the button belongs to this and not to the game.
static bool Drag_Button(int button, bool release, float x, float y)
{
    if (!Video3D_Battle || Touch_Is_Used) {
        return false;
    }
    if (release) {
        if (Drag.Button != button) {
            return button == SDL_BUTTON_MIDDLE;
        }
        Drag.Button = 0;
        if (button == SDL_BUTTON_RIGHT && !Drag.IsMoving) {
            Touch_Button(1, false, Drag.X0, Drag.Y0);
            Touch_Button(1, true, Drag.X0, Drag.Y0);
        }
        return true;
    }
    if ((button != SDL_BUTTON_RIGHT && button != SDL_BUTTON_MIDDLE) || Drag.Button != 0 || !Video3D_On_Map(x, y) || Keyboard->Down(VK_LBUTTON)) {
        return button == SDL_BUTTON_MIDDLE;
    }
    Drag.Button = button;
    Drag.IsMoving = false;
    Drag.X0 = Drag.X = x;
    Drag.Y0 = Drag.Y = y;
    Drag.RestX = Drag.RestY = 0;
    return true;
}

#ifdef __EMSCRIPTEN__
// Browsers follow a touch with mouse events of their own. js/engine.js knows what really touched the page last.
EM_JS(int, Page_Mouse_Is_Real, (), { return !window.IronSignalEngine || window.IronSignalEngine.mouseIsReal ? 1 : 0; });
static bool Is_Real_Mouse(Uint32 which)
{
    return which != SDL_TOUCH_MOUSEID && Page_Mouse_Is_Real() != 0;
}
#else
static bool Is_Real_Mouse(Uint32 which)
{
    return which != SDL_TOUCH_MOUSEID;
}
#endif

void Focus_Loss();
void Focus_Restore();
void Process_Network();

WWKeyboardClassSDL2::~WWKeyboardClassSDL2()
{
}

void WWKeyboardClassSDL2::Fill_Buffer_From_System(void)
{
#ifdef NETWORKING
    Process_Network();
#endif
    SDL_Event event;

    while (!Is_Buffer_Full() && SDL_PollEvent(&event)) {
        unsigned short key;
        switch (event.type) {
        case SDL_QUIT:
            exit(0);
            break;
        case SDL_KEYDOWN:
            Put_Key_Message(event.key.keysym.scancode, false);
            break;
        case SDL_KEYUP:
            if (event.key.keysym.scancode == SDL_SCANCODE_RETURN && Down(VK_MENU)) {
                Toggle_Video_Fullscreen();
            } else {
                Put_Key_Message(event.key.keysym.scancode, true);
            }
            break;
        case SDL_FINGERDOWN:
        case SDL_FINGERMOTION:
        case SDL_FINGERUP:
            if (Video3D_Active) {
                int w, h;
                float unit;
                Get_Window_Pixels(w, h, unit);
                Touch_Is_Used = true;
                Gestures().Set_Unit(unit);
                TouchPhase phase = event.type == SDL_FINGERDOWN ? TOUCH_DOWN : event.type == SDL_FINGERUP ? TOUCH_UP : TOUCH_MOVE;
                long long id = (long long)event.tfinger.fingerId;
                float x = event.tfinger.x * w, y = event.tfinger.y * h;
                if ((!Video3D_Battle && !Video3D_Game->Covered()) || !Video3D_Game->Finger(phase, id, x, y)) {
                    Gestures().Finger(phase, id, x, y, event.tfinger.timestamp); // Right even when pictures are slow.
                }
            }
            break;
        case SDL_MOUSEMOTION:
            if (!Is_Real_Mouse(event.motion.which)) {
                break;
            }
            if (event.motion.xrel != 0 || event.motion.yrel != 0) {
                Touch_Is_Used = false;
            }
            if (Video3D_Active) {
                float px, py;
                Window_To_Pixels(event.motion.x, event.motion.y, px, py);
                Drag_Motion(px, py);
            }
            Mouse_On_Interface(-1, false, event.motion.x, event.motion.y);
            Move_Video_Mouse(static_cast<float>(event.motion.xrel), static_cast<float>(event.motion.yrel));
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP: {
            int x, y;

            if (!Is_Real_Mouse(event.button.which)) {
                break;
            }
            Touch_Is_Used = Touch_Is_Used && !Video3D_Active;
            if (event.button.button != SDL_BUTTON_MIDDLE
                && Mouse_On_Interface(event.button.button == SDL_BUTTON_RIGHT ? 1 : 0, event.type == SDL_MOUSEBUTTONUP, event.button.x, event.button.y)) {
                break;
            }
            if (Video3D_Active) {
                const bool release = event.type == SDL_MOUSEBUTTONUP;
                float px, py;
                Window_To_Pixels(event.button.x, event.button.y, px, py);
                if (Drag_Button(event.button.button, release, px, py)) {
                    break;
                }
                if (event.button.button == SDL_BUTTON_LEFT) { // Twice on an own unit: all of its kind in view.
                    if (release && Swallow_Release) {
                        Swallow_Release = false;
                        break;
                    }
                    if (!release && event.button.clicks == 2 && Video3D_Battle && Video3D_On_Map(px, py) && Touch_Double(px, py)) {
                        Swallow_Release = true;
                        break;
                    }
                }
            }
            switch (event.button.button) {
            case SDL_BUTTON_LEFT:
            default:
                key = VK_LBUTTON;
                break;
            case SDL_BUTTON_RIGHT:
                key = VK_RBUTTON;
                break;
            case SDL_BUTTON_MIDDLE:
                key = VK_MBUTTON;
                break;
            }

            if (Settings.Mouse.RawInput || Is_Gamepad_Active()) {
                Get_Video_Mouse(x, y);
            } else if (Video3D_Active) {
                Window_To_Game(event.button.x, event.button.y, x, y);
            } else {
                float scale_x = 1.0f, scale_y = 1.0f;
                Get_Video_Scale(scale_x, scale_y);
                x = event.button.x / scale_x;
                y = event.button.y / scale_y;
            }

            Put_Mouse_Message(key, x, y, event.type == SDL_MOUSEBUTTONDOWN ? false : true);
        } break;
        case SDL_WINDOWEVENT:
            switch (event.window.event) {
            case SDL_WINDOWEVENT_EXPOSED:
            case SDL_WINDOWEVENT_RESTORED:
            case SDL_WINDOWEVENT_FOCUS_GAINED:
                Focus_Restore();
                break;
            case SDL_WINDOWEVENT_HIDDEN:
            case SDL_WINDOWEVENT_MINIMIZED:
            case SDL_WINDOWEVENT_FOCUS_LOST:
                Focus_Loss();
                Gestures().Cancel();
                Drag.Button = 0;
                for (int key : {VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN}) { // Its release goes to another window.
                    if (Down(key)) {
                        Put_Key_Message(key, true);
                    }
                }
                break;
            }
            break;
        case SDL_MOUSEWHEEL:
            if (event.wheel.y > 0) { // scroll up
                Put_Key_Message(VK_MOUSEWHEEL_UP, false);
            } else if (event.wheel.y < 0) { // scroll down
                Put_Key_Message(VK_MOUSEWHEEL_DOWN, false);
            }
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            if (GameController != nullptr) {
                const SDL_GameController* removedController = SDL_GameControllerFromInstanceID(event.jdevice.which);
                if (removedController == GameController) {
                    SDL_GameControllerClose(GameController);
                    GameController = nullptr;
                }
            }
            break;
        case SDL_CONTROLLERDEVICEADDED:
            if (GameController == nullptr) {
                GameController = SDL_GameControllerOpen(event.jdevice.which);
            }
            break;
        case SDL_CONTROLLERAXISMOTION:
            Handle_Controller_Axis_Event(event.caxis);
            break;
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP:
            Handle_Controller_Button_Event(event.cbutton);
            break;
        }
    }
    Gestures().Update(SDL_GetTicks());
    Drag_Update();
    if (Is_Gamepad_Active()) {
        Process_Controller_Axis_Motion();
    }
}

bool WWKeyboardClassSDL2::Is_Gamepad_Active()
{
    return GameController != nullptr;
}

void WWKeyboardClassSDL2::Open_Controller()
{
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) {
            GameController = SDL_GameControllerOpen(i);
        }
    }
}

void WWKeyboardClassSDL2::Close_Controller()
{
    if (SDL_GameControllerGetAttached(GameController)) {
        SDL_GameControllerClose(GameController);
        GameController = nullptr;
    }
}

void WWKeyboardClassSDL2::Process_Controller_Axis_Motion()
{
    const uint32_t currentTime = SDL_GetTicks();
    const float deltaTime = currentTime - LastControllerTime;
    LastControllerTime = currentTime;

    if (ControllerLeftXAxis != 0 || ControllerLeftYAxis != 0) {
        const int16_t xSign = (ControllerLeftXAxis > 0) - (ControllerLeftXAxis < 0);
        const int16_t ySign = (ControllerLeftYAxis > 0) - (ControllerLeftYAxis < 0);

        float movX = std::pow(std::abs(ControllerLeftXAxis), CONTROLLER_AXIS_SPEEDUP) * xSign * deltaTime
                     * Settings.Mouse.ControllerPointerSpeed / CONTROLLER_SPEED_MOD * ControllerSpeedBoost;
        float movY = std::pow(std::abs(ControllerLeftYAxis), CONTROLLER_AXIS_SPEEDUP) * ySign * deltaTime
                     * Settings.Mouse.ControllerPointerSpeed / CONTROLLER_SPEED_MOD * ControllerSpeedBoost;

        Move_Video_Mouse(movX, movY);
    }
}

void WWKeyboardClassSDL2::Handle_Controller_Axis_Event(const SDL_ControllerAxisEvent& motion)
{
    AnalogScrollActive = false;
    ScrollDirType directionX = SDIR_NONE;
    ScrollDirType directionY = SDIR_NONE;

    if (motion.axis == SDL_CONTROLLER_AXIS_LEFTX) {
        if (std::abs(motion.value) > CONTROLLER_L_DEADZONE)
            ControllerLeftXAxis = motion.value;
        else
            ControllerLeftXAxis = 0;
    } else if (motion.axis == SDL_CONTROLLER_AXIS_LEFTY) {
        if (std::abs(motion.value) > CONTROLLER_L_DEADZONE)
            ControllerLeftYAxis = motion.value;
        else
            ControllerLeftYAxis = 0;
    } else if (motion.axis == SDL_CONTROLLER_AXIS_RIGHTX) {
        if (std::abs(motion.value) > CONTROLLER_R_DEADZONE)
            ControllerRightXAxis = motion.value;
        else
            ControllerRightXAxis = 0;
    } else if (motion.axis == SDL_CONTROLLER_AXIS_RIGHTY) {
        if (std::abs(motion.value) > CONTROLLER_R_DEADZONE)
            ControllerRightYAxis = motion.value;
        else
            ControllerRightYAxis = 0;
    } else if (motion.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
        if (std::abs(motion.value) > CONTROLLER_TRIGGER_R_DEADZONE)
            ControllerSpeedBoost = 1 + (static_cast<float>(motion.value) / 32767) * CONTROLLER_TRIGGER_SPEEDUP;
        else
            ControllerSpeedBoost = 1;
    }

    if (ControllerRightXAxis != 0) {
        AnalogScrollActive = true;
        directionX = ControllerRightXAxis > 0 ? SDIR_E : SDIR_W;
    }
    if (ControllerRightYAxis != 0) {
        AnalogScrollActive = true;
        directionY = ControllerRightYAxis > 0 ? SDIR_S : SDIR_N;
    }

    if (directionX == SDIR_E && directionY == SDIR_N) {
        ScrollDirection = SDIR_NE;
    } else if (directionX == SDIR_E && directionY == SDIR_S) {
        ScrollDirection = SDIR_SE;
    } else if (directionX == SDIR_W && directionY == SDIR_N) {
        ScrollDirection = SDIR_NW;
    } else if (directionX == SDIR_W && directionY == SDIR_S) {
        ScrollDirection = SDIR_SW;
    } else if (directionX == SDIR_E) {
        ScrollDirection = SDIR_E;
    } else if (directionX == SDIR_W) {
        ScrollDirection = SDIR_W;
    } else if (directionY == SDIR_S) {
        ScrollDirection = SDIR_S;
    } else if (directionY == SDIR_N) {
        ScrollDirection = SDIR_N;
    }
}

void WWKeyboardClassSDL2::Handle_Controller_Button_Event(const SDL_ControllerButtonEvent& button)
{
    bool keyboardPress = false;
    bool mousePress = false;
    unsigned short key;
    SDL_Scancode scancode;

    switch (button.button) {
    case SDL_CONTROLLER_BUTTON_A:
        mousePress = true;
        key = VK_LBUTTON;
        break;
    case SDL_CONTROLLER_BUTTON_B:
        mousePress = true;
        key = VK_RBUTTON;
        break;
    case SDL_CONTROLLER_BUTTON_X:
        keyboardPress = true;
        scancode = SDL_SCANCODE_G;
        break;
    case SDL_CONTROLLER_BUTTON_Y:
        keyboardPress = true;
        scancode = SDL_SCANCODE_F;
        break;
    case SDL_CONTROLLER_BUTTON_BACK:
        keyboardPress = true;
        scancode = SDL_SCANCODE_ESCAPE;
        break;
    case SDL_CONTROLLER_BUTTON_START:
        keyboardPress = true;
        scancode = SDL_SCANCODE_RETURN;
        break;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
        keyboardPress = true;
        scancode = SDL_SCANCODE_LCTRL;
        break;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
        keyboardPress = true;
        scancode = SDL_SCANCODE_LALT;
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
        keyboardPress = true;
        scancode = SDL_SCANCODE_1;
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
        keyboardPress = true;
        scancode = SDL_SCANCODE_2;
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        keyboardPress = true;
        scancode = SDL_SCANCODE_3;
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
        keyboardPress = true;
        scancode = SDL_SCANCODE_4;
        break;
    default:
        break;
    }

    if (keyboardPress) {
        Put_Key_Message(scancode, button.state == SDL_RELEASED);
    } else if (mousePress) {
        int x, y;
        Get_Video_Mouse(x, y);
        Put_Mouse_Message(key, x, y, button.state == SDL_RELEASED);
    }
}

bool WWKeyboardClassSDL2::Is_Analog_Scroll_Active()
{
    return AnalogScrollActive;
}

unsigned char WWKeyboardClassSDL2::Get_Scroll_Direction()
{
    return ScrollDirection;
}

KeyASCIIType WWKeyboardClassSDL2::To_ASCII(unsigned short key)
{
    if (key & WWKEY_RLS_BIT) {
        return KA_NONE;
    }

    key &= 0xFF; // drop all mods

    if (key > ARRAY_SIZE(sdl_keymap) / 2 - 1) {
        return KA_NONE;
    }

    if (SDL_GetModState() & KMOD_SHIFT) {
        return sdl_keymap[key + ARRAY_SIZE(sdl_keymap) / 2];
    } else {
        return sdl_keymap[key];
    }
}

WWKeyboardClass* CreateWWKeyboardClass(void)
{
    return new WWKeyboardClassSDL2;
}
