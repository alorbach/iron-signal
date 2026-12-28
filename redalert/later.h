// Music and the texts that are read aloud are large, so the small packages leave them out and name them in LATER.TXT, see
// ironsignal/assetgen/light.py. The browser and the app fetch them when the game asks for them.
#ifndef LATER_H
#define LATER_H

enum LaterState
{
    LATER_COMING, // Still on its way.
    LATER_HERE,   // Can be opened like every other file.
    LATER_NONE,   // There is none, or no connection.
};

// Is the file named in LATER.TXT? Tells how long the recording is.
bool Later_Is_Known(char const* name, int* seconds = 0);

// Asks for a file. Call it again until the file is no longer on its way.
LaterState Later_Fetch(char const* name);

#endif
