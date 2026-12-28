// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Connects the window (video_sdl2.cpp), the 3D renderer and the game.
#ifndef COMMON_VIDEO3D_H
#define COMMON_VIDEO3D_H

#include "ironsignal/render3d/render3d.h"
#include "touch.h"
#include <string>

// How the 8 bit screen is spread over the window.
struct Video3DLayout
{
    std::vector<Render3D::Panel> Panels; // What is drawn.
    std::vector<Render3D::Panel> Areas;  // Where the pointer counts; later entries lie on top.
};

struct Video3DGame
{
    // Called for every picture. Returns the scene, or null while no battle is on the screen.
    Render3D::Scene* (*Picture)(int width, int height, Video3DLayout& layout);
    // Gestures on the battlefield, in window pixels.
    void (*Pan)(float dx, float dy);
    void (*Zoom)(float factor, float x, float y);
    // Pixels in a second, as fast as the player has set it.
    float (*Speed)();
    // True while a building or a target is being placed.
    bool (*Placing)();
    // A finger, in window pixels. Returns true if it belongs to a button of the game.
    bool (*Finger)(TouchPhase phase, long long id, float x, float y);
    // See TouchTarget.
    bool (*Framing)(bool finished);
    bool (*Double)(float x, float y);
    // The mouse, in window pixels; button 0 left, 1 right, -1 only moves. Returns true if the click belongs to the game's interface.
    bool (*Mouse)(int button, bool release, float x, float y);
    // True while something of the game covers the window and takes every touch and click, also without a battle.
    bool (*Covered)();
    // Replaces the text on a copy of the 8 bit screen by sharp letters.
    void (*Letters)(uint8_t* pixels, int width, int height, int pitch, const uint8_t* palette, const Video3DLayout& layout,
                    std::vector<Render3D::InkVertex>& ink);
};

// Set by the game before the window is created, if models are available.
extern const Video3DGame* Video3D_Game;
// Why there is no 3D view, empty if nothing went wrong.
extern std::string Video3D_Problem;
// True when the window really uses OpenGL.
extern bool Video3D_Active;
// True while a scene is on the screen.
extern bool Video3D_Battle;

extern Video3DLayout Video3D_Layout;

// A click at this window pixel; button 0 is the left one, 1 the right one.
void Touch_Click(int button, float px, float py);

// True while the mouse scrolls the map with the right button held: from where it was pressed to where it is.
bool Mouse_Is_Scrolling(float& x0, float& y0, float& x1, float& y1);

// True if this window pixel shows the battlefield and no button.
bool Video3D_On_Map(float px, float py);

// Window pixels to the 640 x 400 screen of the game and back.
void Video3D_To_Game(float px, float py, float& x, float& y);
void Video3D_To_Window(float x, float y, float& px, float& py);

#endif
