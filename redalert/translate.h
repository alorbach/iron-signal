// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// The game is written in English. If the system speaks German, texts are replaced while they are loaded; the list is
// ironsignal/text/. Only what is shown changes, never the simulation, so players with different languages can meet.
#ifndef REDALERT_TRANSLATE_H
#define REDALERT_TRANSLATE_H

// True if the argument was -LANG:DE or -LANG:EN, which overrules the system.
bool Language_Option(char const* argument);

// Reads the list. "strings" is CONQUER.ENG; returns it, or a translated copy.
char const* Language_Init(char const* strings);

// Is the list in use?
bool Language_Is_German(void);

// The text in the language of the player, or the same text if there is no translation.
char const* Translated(char const* text);

// Replaces a text of a mission, such as "SCG01EA.INI" and "Briefing".
void Translate_Block(char const* mission, char const* section, char* text, int size);

#endif
