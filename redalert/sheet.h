// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Sheets: the pause menu, questions, briefings and reports in the resolution of the window, for fingers, mouse and keys.
// Where the 3D view or its letters are missing, the classic dialogs do the same.
#ifndef REDALERT_SHEET_H
#define REDALERT_SHEET_H

#include "common/touch.h"
#include "ironsignal/render3d/render3d.h"
#include <string>
#include <vector>

enum SheetTone
{
    SHEET_SIDE, // The colour of the player's side.
    SHEET_GOOD,
    SHEET_BAD,
};

// The containers would confuse swap() of the game with that of the library.
namespace SheetParts
{
struct SheetRow
{
    enum Kind
    {
        BUTTON,
        MAIN,   // What most people want.
        DANGER, // Something gets lost.
        SLIDER,
    };
    int Id; // Above 0.
    std::string Text;
    Kind Type;
    bool IsWide; // Takes the whole width instead of one column.
    int Value, Least, Most; // Of a slider.
    std::vector<std::string> Steps; // Their names, if it is a choice of a few.
};

struct SheetFact // A number with its name.
{
    std::string Value, Name;
};

struct SheetLine // Of a table. The first cell stands on the left, the others on the right in columns.
{
    uint32_t Color; // A mark before the first cell; 0 for the head of the table.
    bool IsDim;
    std::vector<std::string> Cells;
};
} // namespace SheetParts
using SheetParts::SheetFact;
using SheetParts::SheetLine;
using SheetParts::SheetRow;

struct Sheet
{
    std::string Kicker, Title, Text; // The kicker is a small line above the title. "\r" and "@" start a new line of the text.
    std::vector<SheetFact> Facts;
    std::vector<SheetLine> Table;
    std::vector<SheetRow> Rows;
    int Columns = 2;
    int Cancel = 0;            // The answer to Escape.
    bool CancelsOutside = false; // Also to a click beside the sheet.
    bool IsWide = false;       // Space for a long text.
    bool IsLive = false;       // A match with other people goes on behind it.
    bool HasSettings = false;  // A button leads to the settings and back.
    std::string Art;           // A painting behind it, see artwork.h.
    SheetTone Tone = SHEET_SIDE;
    void (*Changed)(int id, int value) = nullptr; // A slider was moved.

    void Add(int id, char const* text, SheetRow::Kind type = SheetRow::BUTTON, bool is_wide = false)
    {
        Rows.push_back(SheetRow{id, text, type, is_wide, 0, 0, 0});
    }
    void Add_Slider(int id, char const* text, int value, int least, int most)
    {
        Rows.push_back(SheetRow{id, text, SheetRow::SLIDER, true, value, least, most});
    }
};

bool Sheet_Ready(void);

// Waits for an answer and returns its number. 0 if the match ended behind it.
int Sheet_Ask(Sheet& sheet);

// Large letters across the picture until Sheet_Close(). Does not wait.
void Sheet_Announce(char const* title, char const* text, SheetTone tone);
void Sheet_Close(void);

// The painting for the next sheet, for those that a message box asks for.
void Sheet_Next_Art(std::string const& name);

bool Sheet_Is_Open(void);

// For tests: title, tone and rows with their places in the window as JSON, "null" without a sheet.
std::string Sheet_Describe(std::string (*quoted)(char const* text));

// For the window: the picture, and the pointer in window pixels.
void Sheet_Draw(std::vector<Render3D::InkVertex>& ink, bool battle);
void Sheet_Mouse(int button, bool release, float x, float y);
void Sheet_Finger(TouchPhase phase, long long id, float x, float y);

#endif
