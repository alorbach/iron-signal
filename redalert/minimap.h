// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// The small map in the corner. It shows the explored land and the own side from the start; the enemy appears on it with a
// working radar, as in the original.
#ifndef REDALERT_MINIMAP_H
#define REDALERT_MINIMAP_H

#include "ironsignal/render3d/render3d.h"

// Where the map goes inside of this field: in the middle (0), or at its right edge (1), always at the top.
Render3D::Rect Mini_Map_Fit(Render3D::Rect const& field, int align);

// Adds the map to the picture. "line" is the width of a thin line in pixels.
void Mini_Map_Draw(Render3D::Scene& scene, Render3D::Rect const& at, float line, float seconds);
// Not on the screen.
uint32_t Bright_Color(int number); // Of a side, by the number of its colour; light enough for dark ground.
void Mini_Map_Hide(void);
bool Mini_Map_Is_Shown(void);

// All of the map or the surroundings of the view.
void Mini_Map_Zoom(void);
bool Mini_Map_Is_Zoomed(void);

bool Mini_Map_Hit(float x, float y, float margin);
// Moves the view there, in window pixels.
void Mini_Map_Look(float x, float y);
// Sends the selection there.
void Mini_Map_Order(float x, float y);

#endif
