// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Reads the state of the battle for the 3D renderer. Nothing in here may change the simulation.
#ifndef SCENE3D_H
#define SCENE3D_H

// Loads the models and announces the renderer to the video code. Call before Set_Video_Mode.
void Scene3D_Init(void);

// True when the battlefield is drawn in 3D.
bool Scene3D_Active(void);

// The map was drawn (true) or another full screen page took over (false).
void Scene3D_Show(bool battle);
bool Scene3D_Shows_Battle(void);

// A dialog box was drawn at this place of the screen.
void Scene3D_Dialog(int x, int y, int w, int h);
// It is no longer shown, even if the map was not drawn again.
void Scene3D_Close_Dialog(void);

// Adjusts the visible part of the map to the zoom level. Call after the engine set its own size.
void Scene3D_Fit_View(void);
void Scene3D_Fit_View(int middle_x, int middle_y); // In leptons.
// steps > 0 moves closer.
void Scene3D_Zoom(float steps);
void Scene3D_Set_Width(float cells);
// The battle is over: slowly shows as much of the map as possible. The next battle starts as near as before.
void Scene3D_Zoom_Out(void);
// Moves the view by window pixels.
void Scene3D_Pan(float dx, float dy);
// At the right edge of the map the view goes a little further, until nothing is left below the small map.
bool Scene3D_Has_More_Right(void);
// Window pixels in a second for keys, mouse and the edge of the screen, after the option "scroll rate".
float Scene3D_Scroll_Speed(void);

// It is being destroyed: a vehicle leaves a burnt wreck for a moment, a building collapses.
void Scene3D_Lost(TechnoClass const* techno);

// How much the picture may cost: 0 low, 1 medium, 2 high, -1 for what fits the device.
extern int Scene3D_Detail;
int Scene3D_Used_Detail(void);

// Place of an object in the window, for tests.
// The window pixel of the free place for the pending building that is closest to the middle of the view.
bool Scene3D_Suggest_Place(float& px, float& py, bool may_scroll);
bool Scene3D_Window_Place(ObjectClass const* object, int& x, int& y);
// The window pixel of a place on the ground. It may lie outside of the window; false if it is behind the camera.
bool Scene3D_Coord_To_Window(COORDINATE coord, float& x, float& y);

// Position on the ground below a pixel of the game screen, 0 if there is none.
COORDINATE Scene3D_Pixel_To_Coord(int x, int y);
// Object below a pixel of the game screen.
ObjectClass* Scene3D_Object_At(int x, int y);
// Selection frame in tactical pixels, and the test whether an object lies inside.
void Scene3D_Set_Band(int x1, int y1, int x2, int y2);
void Scene3D_Clear_Band(void);
bool Scene3D_Band_Used(void);
bool Scene3D_In_Band(ObjectClass const* object);

#endif
