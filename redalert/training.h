// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// The training, SCG00EA.INI and SCU00EA.INI ("Training=yes" in [Basic]): one step after the other explains how to play, with
// fingers or with a mouse. Whoever knows it already can skip it before and during the mission.
#ifndef REDALERT_TRAINING_H
#define REDALERT_TRAINING_H

#include "common/touch.h"
#include "ironsignal/render3d/render3d.h"
#include <string>

// Is the current mission the training?
bool Training_Is_On(void);

// Notices what the player has done. Once per frame, only for one player alone.
void Training_AI(void);

// The panel with the step, at the top of this field, and the marks on the battlefield and the buttons.
// Returns the lower edge of the panel, or the upper edge of the field without a panel.
float Training_Draw(Render3D::Rect const& field, float size, float seconds);

// A press or release in window pixels. True if it belongs to the panel. "id" is a finger, or -1 for the mouse.
bool Training_Press(TouchPhase phase, long long id, float x, float y);

// Goes on with the first mission: now (before the battle starts), or as soon as the game continues.
void Training_Skip(void);
// True once after Training_Skip(). The name of the scenario is then that of the first mission.
bool Training_Was_Skipped(void);

// For tests: step, panel buttons and the place of the mark as JSON, "null" without training.
std::string Training_Describe(void);

#endif
