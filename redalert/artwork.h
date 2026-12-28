// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Paintings of the own data set: ironsignal/art, packed as ART-NAME.JPG. Everything works without them as well.
#ifndef REDALERT_ARTWORK_H
#define REDALERT_ARTWORK_H

#include <stdint.h>
#include <string>
#include <vector>

struct Artwork
{
    std::vector<uint8_t> Pixels; // RGB from the top left.
    int Width = 0, Height = 0;
};

// False if there is no such picture.
bool Artwork_Read(std::string const& name, Artwork& art);

// The name with the side of the player: "WIN" is "WIN-G" or "WIN-U".
std::string Artwork_Of_Side(char const* name);
// The picture of the mission that is being played, or nothing.
std::string Artwork_Of_Mission(void);

#endif
