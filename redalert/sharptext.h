// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Menus and dialogs print their text on the 640 x 400 screen. This remembers every text with the pixels below it. As
// long as those pixels can still be seen, the coarse letters are taken away and drawn again in the resolution of the
// window. Text that was painted over or moved simply stays as it is.
#ifndef REDALERT_SHARPTEXT_H
#define REDALERT_SHARPTEXT_H

#include "ironsignal/render3d/render3d.h"
#include <stdint.h>
#include <vector>

void Sharp_Text_Init(void);

// "pixels" is a copy of the screen, "palette" 256 x RGBA. "panels" are the parts of it whose text is wanted.
void Sharp_Text_Replace(uint8_t* pixels, int width, int height, int pitch, const uint8_t* palette,
                        std::vector<Render3D::Panel> const& panels, std::vector<Render3D::InkVertex>& ink);

#endif
