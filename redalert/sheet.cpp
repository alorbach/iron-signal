// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "sheet.h"
#include "hud.h"
#include "scene3d.h"
#include "gamedlg.h"
#include "artwork.h"
#include "translate.h"
#include "common/framelimit.h"
#include <SDL.h>
#include <math.h>
#include <algorithm>

typedef Render3D::Rect Area; // The game has a class Rect of its own.

extern bool Touch_Is_Used; // video_sdl2.cpp
void Get_Window_Pixels(int& w, int& h, float& unit);

namespace
{
Sheet* Now = NULL;
Sheet Banner; // Of Sheet_Announce().
Uint32 Opened = 0;
Uint32 Closed = 0; // When the last one was answered.

std::vector<Area> Places; // Of the rows, in the last picture.
Area Panel;
int Marked = -1;  // The row the keys stand on.
int Held = -1;    // The row that is pressed.
bool IsHeldOutside = false;
bool HasKeys = false; // Only then the mark is shown.
float PointX = -1, PointY = -1;
long long FingerId = -1;
int Answer = 0;

std::string NextArt;
std::string Shown;          // The painting that the renderer has.
float ShownAspect = 1;
Uint32 ShownSince = 0;
float Pause = 0;            // Seconds that the painting stands alone before the sheet comes.

void Hang_Painting(std::string const& name)
{
    if (name == Shown) {
        return;
    }
    Artwork art;
    if (Artwork_Read(name, art)) {
        Render3D::Set_Painting(art.Pixels.data(), art.Width, art.Height);
        ShownAspect = (float)art.Width / art.Height;
        ShownSince = SDL_GetTicks();
        Shown = name;
    } else if (!Shown.empty()) {
        Render3D::Set_Painting(NULL, 0, 0);
        Shown.clear();
    }
}

bool Inside(Area const& r, float x, float y)
{
    return x >= r.X && y >= r.Y && x < r.X + r.W && y < r.Y + r.H;
}

uint32_t Faded(uint32_t color, float part)
{
    const uint32_t alpha = (uint32_t)((color >> 24) * std::max(0.0f, std::min(1.0f, part)) + 0.5f);
    return (color & 0xFFFFFF) | alpha << 24;
}

bool Is_Regime(void)
{
    return PlayerPtr != NULL && ((1 << PlayerPtr->ActLike) & HOUSEF_SOVIET) != 0;
}

uint32_t Accent(SheetTone tone)
{
    return tone == SHEET_GOOD ? HUD_GREEN : tone == SHEET_BAD || Is_Regime() ? 0xFF4A52F0 : HUD_BRASS;
}

// Splits at line ends and where the width is used up. An empty line stands for a new paragraph.
std::vector<std::string> Lines_Of(std::string const& text, float size, float width)
{
    std::vector<std::string> lines;
    std::string line, word;
    for (size_t i = 0; i <= text.size(); i++) {
        const char c = i < text.size() ? text[i] : '\r';
        const bool is_end = c == '\r' || c == '\n' || c == '@';
        if (c != ' ' && !is_end) {
            word += c;
            continue;
        }
        if (!word.empty()) {
            const std::string longer = line.empty() ? word : line + " " + word;
            if (!line.empty() && Hud_Text_Width(longer.c_str(), size) > width) {
                lines.push_back(line);
                line = word;
            } else {
                line = longer;
            }
            word.clear();
        }
        if (is_end) {
            if (!line.empty() || (!lines.empty() && !lines.back().empty())) {
                lines.push_back(line);
            }
            line.clear();
        }
    }
    while (!lines.empty() && lines.back().empty()) {
        lines.pop_back();
    }
    return lines;
}

// A band from one side to the other whose ends disappear.
void Soft_Band(float x, float y, float w, float h, uint32_t color)
{
    Hud_Gradient(Area{x, y, w * 0.25f, h}, color & 0xFFFFFF, color, color & 0xFFFFFF, color);
    Hud_Gradient(Area{x + w * 0.25f, y, w * 0.5f, h}, color, color, color, color);
    Hud_Gradient(Area{x + w * 0.75f, y, w * 0.25f, h}, color, color & 0xFFFFFF, color, color & 0xFFFFFF);
}

// The painting fills the window. Its subject is on the right, the sheet stands on the left.
void Draw_Painting(float W, float H)
{
    const float time = (SDL_GetTicks() - ShownSince) / 1000.0f;
    const float near = 1.0f / (1.0f + 0.06f * (1 - expf(-time / 14))); // Comes a little closer.
    const float aspect = W / H;
    const float w = near * std::min(1.0f, aspect / ShownAspect), h = near * std::min(1.0f, ShownAspect / aspect);
    Render3D::Show_Painting(Area{0, 0, W, H}, Area{(1 - w) * 0.75f, (1 - h) * 0.5f, w, h}, time / 0.4f);
}

// Behind a sheet when there is no battlefield: a wall of the headquarters.
void Draw_Wall(float W, float H, float time)
{
    if (Is_Regime()) {
        Hud_Gradient(Area{0, 0, W, H}, 0xFF120E10, 0xFF1A1216, 0xFF08060A, 0xFF0C080C);
        for (int i = 0; i < 9; i++) { // Glowing gaps between leaning plates.
            const float x = W * (i / 8.0f * 1.2f - 0.1f), lean = H * 0.32f, wide = H * 0.05f;
            const uint32_t glow = 0x283020D0 + ((uint32_t)(22 * (1 + sinf(time * 0.9f + i * 1.7f))) << 24);
            Hud_Quad(x + lean - wide, 0, x + lean, 0, x, H, x - wide, H, glow & 0xFFFFFF, glow, glow, glow & 0xFFFFFF);
            Hud_Quad(x + lean, 0, x + lean + wide, 0, x + wide, H, x, H, glow, glow & 0xFFFFFF, glow & 0xFFFFFF, glow);
            const float line = std::max(1.0f, H * 0.003f);
            Hud_Quad(x + lean, 0, x + lean + line, 0, x + line, H, x, H, 0xC04A52F0, 0xC04A52F0, 0x604A52F0, 0x604A52F0);
        }
    } else {
        Hud_Gradient(Area{0, 0, W, H}, 0xFF2C3428, 0xFF343C30, 0xFF141A14, 0xFF10140F);
        const float step = H / 9, line = std::max(1.0f, H * 0.0015f);
        for (float x = fmodf(W / 2, step); x < W; x += step) { // The grid of a field map.
            Hud_Gradient(Area{x, 0, line, H}, 0x305CB4DC, 0x305CB4DC, 0x105CB4DC, 0x105CB4DC);
        }
        for (float y = step / 2; y < H; y += step) {
            Hud_Gradient(Area{0, y, W, line}, 0x205CB4DC, 0x205CB4DC, 0x205CB4DC, 0x205CB4DC);
        }
        Hud_Gradient(Area{0, 0, W, H * 0.6f}, 0x305CB4DC, 0x005CB4DC, 0x005CB4DC, 0x005CB4DC); // The lamp in the corner.
    }
}

void Draw_Row(SheetRow const& row, Area const& at, float size, float show, uint32_t accent, bool is_marked)
{
    const int index = (int)(&row - &Now->Rows[0]);
    const bool is_over = !Touch_Is_Used && Held < 0 && Inside(at, PointX, PointY), is_down = Held == index;
    const float cut = size * 0.28f, y = at.Y + at.H / 2;
    if (row.Type == SheetRow::SLIDER) {
        // The name on the left, a bar with one part for each step on the right.
        const float space = at.W * 0.44f, wide = Hud_Text_Width(row.Text.c_str(), size);
        Hud_Text(at.X, y, wide > space ? size * space / wide : size, Faded(HUD_INK, show), row.Text.c_str());
        const float x0 = at.X + at.W * 0.46f, w = at.W * 0.54f, gap = size * 0.18f, part = (w + gap) / row.Most;
        for (int i = 0; i < (int)row.Steps.size(); i++) {
            const bool is_on = i + 1 == row.Value;
            const uint32_t color = is_on ? accent : is_marked || is_over ? 0xFF6C6460 : 0xFF4C4642;
            const Area field = {x0 + i * part, y - at.H * 0.36f, part - gap, at.H * 0.72f};
            Hud_Box(field, size * 0.2f, Faded(color, show), Faded(color, show));
            const float room = field.W - size * 0.3f, natural = Hud_Text_Width(row.Steps[i].c_str(), size * 0.9f);
            Hud_Text(field.X + field.W / 2, y, natural > room ? size * 0.9f * room / natural : size * 0.9f,
                     Faded(is_on && !Is_Regime() ? 0xFF100C0A : HUD_INK, show), row.Steps[i].c_str(), 0);
        }
        for (int i = 0; i < row.Most && row.Steps.empty(); i++) {
            const bool is_on = i < row.Value;
            const float h = at.H * (0.28f + 0.30f * (i + 1) / row.Most);
            const uint32_t color = is_on ? accent : is_marked || is_over ? 0xFF6C6460 : 0xFF4C4642;
            Hud_Box(Area{x0 + i * part, y - h / 2, part - gap, h}, size * 0.1f, Faded(color, show), Faded(color, show));
        }
        return;
    }
    const float line = std::max(1.0f, floorf(size * 0.07f + 0.5f));
    const Area inner = {at.X + line, at.Y + line, at.W - 2 * line, at.H - 2 * line};
    uint32_t rim = 0xFF6A625C, above = 0xFF4A433E, below = 0xFF38322E, ink = HUD_INK;
    if (row.Type == SheetRow::MAIN) {
        rim = above = accent;
        below = Now->Tone == SHEET_GOOD ? 0xFF48A858 : Is_Regime() || Now->Tone == SHEET_BAD ? 0xFF2C34C8 : 0xFF3C8CB8;
        ink = Is_Regime() && Now->Tone != SHEET_GOOD ? 0xFFFFFFFF : 0xFF100C0A;
    } else if (row.Type == SheetRow::DANGER) {
        rim = 0xFF4048B8;
        above = 0xFF28243C;
        below = 0xFF201C30;
        ink = 0xFF9098FF;
    }
    if (is_marked) {
        rim = 0xFFFFFFFF;
    }
    if (is_down) {
        std::swap(above, below);
    }
    Hud_Box(at, cut, Faded(rim, show), Faded(rim, show));
    Hud_Box(inner, std::max(0.0f, cut - line * 0.6f), Faded(above, show), Faded(below, show));
    if (is_over || is_down) {
        Hud_Box(inner, std::max(0.0f, cut - line * 0.6f), Faded(is_down ? 0x30000000 : 0x24FFFFFF, show), Faded(is_down ? 0x18000000 : 0x10FFFFFF, show));
    }
    const float room = at.W - size * 0.8f, natural = Hud_Text_Width(row.Text.c_str(), size);
    Hud_Text(at.X + at.W / 2, y, natural > room ? size * room / natural : size, Faded(ink, show), row.Text.c_str(), 0);
}

void Draw_Sheet(float W, float H, float unit, float time)
{
    Sheet const& sheet = *Now;
    const uint32_t accent = Accent(sheet.Tone);
    const float show = std::max(0.0f, std::min(1.0f, time / 0.16f));
    const bool has_art = !sheet.Art.empty() && sheet.Art == Shown;

    // Large letters first; smaller ones if the sheet gets too high.
    float size = Touch_Is_Used ? std::max(3.6f * unit, H / 19) : std::max(H / 38, 17 * unit / 6.3f);
    float pad, gap, inner, row_h, title, kicker, height, facts, table;
    std::vector<std::string> lines;
    size_t rows;
    for (int attempt = 0;; attempt++) {
        pad = size * 1.3f;
        gap = size * 0.5f;
        title = size * 1.55f;
        kicker = size * 0.8f;
        row_h = size * (Touch_Is_Used ? 2.35f : 1.95f);
        facts = sheet.Facts.empty() ? 0 : size * 3.1f;
        table = sheet.Table.empty() ? 0 : sheet.Table.size() * size * 1.6f + gap * 1.4f;
        float width = std::min(W * 0.94f, size * (sheet.IsWide ? 38 : 27));
        if (has_art) {
            width = std::min(width, W * 0.52f);
        }
        inner = width - 2 * pad;
        lines = Lines_Of(sheet.Text, size, inner);
        rows = 0;
        int used = 0;
        for (size_t i = 0; i < sheet.Rows.size(); i++) {
            if (sheet.Rows[i].IsWide || used >= sheet.Columns || used == 0) {
                rows++;
                used = 0;
            }
            used = sheet.Rows[i].IsWide ? sheet.Columns : used + 1;
        }
        height = 2 * pad;
        height += sheet.Kicker.empty() ? 0 : kicker * 1.5f;
        height += sheet.Title.empty() ? 0 : title * 1.35f;
        for (size_t i = 0; i < lines.size(); i++) {
            height += size * (lines[i].empty() ? 0.65f : 1.32f);
        }
        height += lines.empty() || rows + sheet.Facts.size() == 0 ? 0 : gap * 1.8f;
        height += facts + table;
        height += rows * (row_h + gap) - (rows > 0 ? gap : 0);
        if (height <= H * 0.95f || attempt >= 24) {
            Panel = Area{has_art ? W * 0.045f : (W - width) / 2, (H - height) / 2, width, height};
            break;
        }
        size *= 0.96f;
    }
    const float slide = (1 - show) * size;
    const Area panel = {Panel.X, Panel.Y + slide, Panel.W, Panel.H};
    const float line = std::max(1.0f, floorf(size * 0.06f + 0.5f)), cut = size * 0.7f;
    Hud_Box(Area{panel.X - line, panel.Y - line, panel.W + 2 * line, panel.H + 2 * line}, cut + line * 0.4f, Faded(0xFF7C746C, show), Faded(0xFF3C3632, show));
    Hud_Box(panel, cut, Faded(has_art ? 0xD8302A26 : 0xF4302A26, show), Faded(has_art ? 0xE4181412 : 0xF8181412, show));
    Hud_Box(Area{panel.X + cut, panel.Y, panel.W - 2 * cut, line * 3}, 0, Faded(accent, show), Faded(accent, show));

    const float x = panel.X + pad;
    float y = panel.Y + pad;
    if (!sheet.Kicker.empty()) {
        Hud_Text(x, y + kicker * 0.5f, kicker, Faded(accent, show), sheet.Kicker.c_str());
        y += kicker * 1.5f;
    }
    if (!sheet.Title.empty()) {
        const float natural = Hud_Text_Width(sheet.Title.c_str(), title);
        Hud_Text(x, y + title * 0.5f, natural > inner ? title * inner / natural : title, Faded(0xFFFFFFFF, show), sheet.Title.c_str());
        y += title * 1.35f;
    }
    for (size_t i = 0; i < lines.size(); i++) { // A long text appears line by line.
        const float part = lines.size() > 4 ? (time - 0.10f - i * 0.05f) / 0.2f : show;
        Hud_Text(x, y + size * 0.62f, size, Faded(HUD_INK, part), lines[i].c_str());
        y += size * (lines[i].empty() ? 0.65f : 1.32f);
    }
    y += lines.empty() ? 0 : gap * 1.8f;
    for (size_t i = 0; i < sheet.Facts.size(); i++) {
        const float w = (inner + gap) / sheet.Facts.size(), left = x + i * w;
        Hud_Box(Area{left, y, w - gap, facts - gap * 1.4f}, size * 0.2f, Faded(0x18FFFFFF, show), Faded(0x0CFFFFFF, show));
        Hud_Text(left + size * 0.5f, y + size * 0.85f, size * 1.25f, Faded(0xFFFFFFFF, show), sheet.Facts[i].Value.c_str());
        const float room = w - gap - size, natural = Hud_Text_Width(sheet.Facts[i].Name.c_str(), size * 0.8f);
        Hud_Text(left + size * 0.5f, y + size * 1.82f, size * 0.8f * std::min(1.0f, room / std::max(1.0f, natural)), Faded(HUD_DIM, show), sheet.Facts[i].Name.c_str());
    }
    y += facts;
    for (size_t i = 0; i < sheet.Table.size(); i++) {
        SheetLine const& entry = sheet.Table[i];
        const float h = size * 1.6f, top = y + i * h, name = inner * 0.3f, wide = (inner - name) / std::max<size_t>(1, entry.Cells.size() - 1);
        float letters = size * (entry.Color == 0 ? 0.8f : 1.0f);
        for (size_t k = 1; k < entry.Cells.size() && entry.Color == 0; k++) { // The heads of the columns have one size.
            letters = std::min(letters, letters * (wide - size * 0.5f) / std::max(1.0f, Hud_Text_Width(entry.Cells[k].c_str(), letters)));
        }
        if (i % 2 == 1) {
            Hud_Box(Area{x, top, inner, h}, size * 0.15f, Faded(0x14FFFFFF, show), Faded(0x14FFFFFF, show));
        }
        if (entry.Color != 0) {
            Hud_Box(Area{x + size * 0.4f, top + h * 0.28f, h * 0.44f, h * 0.44f}, size * 0.12f, Faded(entry.Color, show), Faded(entry.Color, show));
        }
        const uint32_t ink = Faded(entry.Color == 0 || entry.IsDim ? HUD_DIM : HUD_INK, show);
        for (size_t k = 0; k < entry.Cells.size(); k++) {
            const float room = k == 0 ? name - size * 1.6f : wide - size * 0.5f, natural = Hud_Text_Width(entry.Cells[k].c_str(), letters);
            const float fit = letters * std::min(1.0f, room / std::max(1.0f, natural));
            if (k == 0) {
                Hud_Text(x + size * 1.5f, top + h / 2, fit, ink, entry.Cells[k].c_str());
            } else {
                Hud_Text(x + name + k * wide - size * 0.4f - Hud_Text_Width(entry.Cells[k].c_str(), fit), top + h / 2, fit, ink, entry.Cells[k].c_str());
            }
        }
    }
    y += table;

    Places.clear();
    int used = 0;
    const float column = (inner + gap) / sheet.Columns;
    for (size_t i = 0; i < sheet.Rows.size(); i++) {
        const bool is_wide = sheet.Rows[i].IsWide;
        if (used > 0 && (is_wide || used >= sheet.Columns)) {
            y += row_h + gap;
            used = 0;
        }
        const Area place = {x + used * column, y, is_wide ? inner : column - gap, row_h};
        Places.push_back(place);
        Draw_Row(sheet.Rows[i], place, size, show, accent, HasKeys && (int)i == Marked);
        used = is_wide ? sheet.Columns : used + 1;
    }
}

void Draw_Banner(float W, float H, float unit, float time)
{
    const uint32_t accent = Accent(Now->Tone);
    const float show = std::min(1.0f, time / 0.35f), grow = 1 + 0.25f * (1 - show) * (1 - show);
    float size = std::max(H * 0.115f, Touch_Is_Used ? 7 * unit : 0.0f);
    const float natural = Hud_Text_Width(Now->Title.c_str(), size);
    size *= std::min(1.0f, W * 0.86f / std::max(1.0f, natural));
    const float y = H * 0.42f, half = size * (Now->Text.empty() ? 1.0f : 1.35f), line = std::max(1.0f, size * 0.03f);
    Soft_Band(0, y - half, W, 2 * half, Faded(0xD0100C0A, show));
    Soft_Band(W * 0.5f * (1 - show), y - half, W * show, line, accent);
    Soft_Band(W * 0.5f * (1 - show), y + half - line, W * show, line, accent);
    const float up = Now->Text.empty() ? 0 : size * 0.32f;
    Hud_Text(W / 2, y - up, size * grow, Faded(accent, show), Now->Title.c_str(), 0);
    if (!Now->Text.empty()) {
        Hud_Text(W / 2, y + size * 0.62f, size * 0.42f, Faded(HUD_INK, (time - 0.25f) / 0.3f), Now->Text.c_str(), 0);
    }
}

int Row_At(float x, float y)
{
    for (size_t i = 0; i < Places.size(); i++) {
        if (Inside(Places[i], x, y)) {
            return (int)i;
        }
    }
    return -1;
}

void Set_Value(int index, int value)
{
    SheetRow& row = Now->Rows[index];
    value = Bound(value, row.Least, row.Most);
    if (value != row.Value) {
        row.Value = value;
        if (Now->Changed != NULL) {
            Now->Changed(row.Id, value);
        }
    }
}

void Slide(int index, float x)
{
    Area const& at = Places[index];
    const float x0 = at.X + at.W * 0.46f, w = at.W * 0.54f;
    Set_Value(index, (int)ceilf((x - x0) / w * Now->Rows[index].Most));
}

void Point(bool is_down, bool is_up, float x, float y)
{
    if (Now == NULL || Now == &Banner || Places.size() != Now->Rows.size()) {
        return;
    }
    if ((SDL_GetTicks() - Opened) / 1000.0f < Pause) { // Nobody presses what is not there yet. A touch brings it.
        Pause = is_down ? 0 : Pause;
        return;
    }
    HasKeys = HasKeys && !is_down;
    if (is_down) {
        Held = Row_At(x, y);
        IsHeldOutside = !Inside(Panel, x, y);
    }
    if (Held >= 0 && Now->Rows[Held].Type == SheetRow::SLIDER) {
        Slide(Held, x);
    } else if (is_up && Held >= 0 && Row_At(x, y) == Held) {
        Answer = Now->Rows[Held].Id;
        Sound_Effect(VOC_CLICK);
    } else if (is_up && IsHeldOutside && Now->CancelsOutside && !Inside(Panel, x, y)) {
        Answer = Now->Cancel;
    }
    if (is_up) {
        Held = -1;
        IsHeldOutside = false;
    }
}

void Press_Key(KeyNumType key)
{
    if ((SDL_GetTicks() - Opened) / 1000.0f < Pause) {
        Pause = 0;
        return;
    }
    const int count = (int)Now->Rows.size();
    if (key == KN_ESC && Now->Cancel != 0) {
        Answer = Now->Cancel;
    } else if ((key == KN_RETURN || key == KN_SPACE) && Marked >= 0 && Now->Rows[Marked].Type != SheetRow::SLIDER) {
        Answer = Now->Rows[Marked].Id;
    } else if ((key == KN_LEFT || key == KN_RIGHT) && Marked >= 0 && Now->Rows[Marked].Type == SheetRow::SLIDER) {
        HasKeys = true;
        Set_Value(Marked, Now->Rows[Marked].Value + (key == KN_RIGHT ? 1 : -1));
    } else if (key == KN_LEFT || key == KN_RIGHT || key == KN_UP || key == KN_DOWN || key == KN_TAB) {
        HasKeys = true;
        Marked = count > 0 ? (Marked + (key == KN_LEFT || key == KN_UP ? count - 1 : 1)) % count : -1;
    }
}
} // namespace

bool Sheet_Ready(void)
{
    return Scene3D_Active() && Hud_Ready();
}

void Sheet_Next_Art(std::string const& name)
{
    NextArt = name;
}

bool Sheet_Is_Open(void)
{
    return Now != NULL;
}

void Sheet_Announce(char const* title, char const* text, SheetTone tone)
{
    Banner = Sheet();
    Banner.Title = title;
    Banner.Text = text;
    Banner.Tone = tone;
    Now = &Banner;
    Opened = SDL_GetTicks();
}

void Sheet_Close(void)
{
    Now = NULL;
}

static const int SETTINGS = 0x4000; // The button that every sheet can have.

int Sheet_Ask(Sheet& sheet)
{
    if (sheet.HasSettings) {
        int narrow = 0; // At the end of the sheet. Beside a single one there is room.
        for (size_t i = sheet.Rows.size(); i > 0 && !sheet.Rows[i - 1].IsWide; i--) {
            narrow++;
        }
        sheet.Add(SETTINGS, Translated("Settings"), SheetRow::BUTTON, narrow % sheet.Columns == 0);
    }
    // Another sheet may lie below, for example a warning during the match.
    Sheet* const before = Now;
    const int before_marked = Marked;
    Now = &sheet;
    Opened = SDL_GetTicks();
    if (Closed != 0 && Opened - Closed < 100) { // One follows the other without a new entrance.
        Opened -= 160;
    }
    if (sheet.Art.empty()) {
        sheet.Art = NextArt;
    }
    NextArt.clear();
    const std::string before_art = Shown;
    const float before_pause = Pause;
    Hang_Painting(!sheet.Art.empty() ? sheet.Art : Scene3D_Shows_Battle() ? "" : "HOME");
    Pause = !sheet.Art.empty() && sheet.Art == Shown && before_art != Shown ? 1.1f : 0;
    Scene3D_Close_Dialog();
    Places.clear();
    Held = -1;
    FingerId = -1;
    IsHeldOutside = HasKeys = false;
    Marked = -1;
    for (size_t i = 0; i < sheet.Rows.size() && Marked < 0; i++) {
        Marked = sheet.Rows[i].Type == SheetRow::MAIN ? (int)i : -1;
    }
    Marked = Marked < 0 && !sheet.Rows.empty() ? 0 : Marked;
    int answer = 0;
    Answer = 0;
    Keyboard->Clear();
    while (Get_Mouse_State()) {
        Show_Mouse();
    }
    while (answer == 0) {
        if (!sheet.IsLive) {
            Call_Back();
        } else if (Main_Loop()) {
            break;
        }
        while (Keyboard->Check() != KN_NONE) {
            Press_Key(Keyboard->Get());
        }
        answer = Answer;
        if (answer == SETTINGS) {
            answer = 0;
            Sheet_Next_Art(sheet.Art.c_str());
            GameControlsClass().Process();
        }
        Frame_Limiter();
    }
    Now = before;
    Hang_Painting(before != NULL && before != &Banner ? before_art : "");
    Pause = before_pause;
    Closed = SDL_GetTicks();
    Marked = before_marked;
    Answer = 0;
    Places.clear();
    Keyboard->Clear();
    return answer;
}

void Sheet_Draw(std::vector<Render3D::InkVertex>& ink, bool battle)
{
    if (Now == NULL) {
        return;
    }
    int width, height;
    float unit;
    Get_Window_Pixels(width, height, unit);
    const float W = (float)width, H = (float)height, time = (SDL_GetTicks() - Opened) / 1000.0f;
    Hud_Draw_Into(&ink);
    if (Now == &Banner) {
        Draw_Banner(W, H, unit, time);
    } else {
        const bool has_art = !Now->Art.empty() && Now->Art == Shown;
        if (has_art) {
            Draw_Painting(W, H);
            const float dark = std::max(0.0f, std::min(1.0f, (time - Pause) / 0.4f));
            Hud_Gradient(Area{0, 0, W * 0.7f, H}, Faded(0xB0080604, dark), Faded(0x00080604, dark), Faded(0xB0080604, dark), Faded(0x00080604, dark));
        } else if (battle) {
            const float dark = std::min(1.0f, time / 0.16f);
            Hud_Gradient(Area{0, 0, W, H}, Faded(0x90100C0A, dark), Faded(0x90100C0A, dark), Faded(0xC0080604, dark), Faded(0xC0080604, dark));
        } else {
            Draw_Wall(W, H, time);
            if (!Shown.empty()) { // Dark, because the sheet stands in the middle.
                Draw_Painting(W, H);
                Hud_Gradient(Area{0, 0, W, H}, 0x90080604, 0x70080604, 0xB0080604, 0xA0080604);
            }
        }
        if (time >= Pause) {
            Draw_Sheet(W, H, unit, time - Pause);
        }
    }
    Hud_Draw_Into(NULL);
}

std::string Sheet_Describe(std::string (*quoted)(char const* text))
{
    if (Now == NULL) {
        return "null";
    }
    static const char* const kinds[] = {"button", "main", "danger", "slider"};
    char line[160];
    std::string out = "{\"title\":" + quoted(Now->Title.c_str()) + ",\"kicker\":" + quoted(Now->Kicker.c_str()) + ",\"text\":" + quoted(Now->Text.c_str());
    snprintf(line, sizeof(line), ",\"tone\":%d,\"banner\":%s,\"cancel\":%d,\"outside\":%s,\"rows\":[", (int)Now->Tone, Now == &Banner ? "true" : "false",
             Now->Cancel, Now->CancelsOutside ? "true" : "false");
    out += line;
    for (size_t i = 0; Now != &Banner && i < Now->Rows.size() && i < Places.size(); i++) {
        SheetRow const& row = Now->Rows[i];
        out += (i > 0 ? ",{\"text\":" : "{\"text\":") + quoted(row.Text.c_str());
        snprintf(line, sizeof(line), ",\"id\":%d,\"kind\":\"%s\",\"value\":%d,\"most\":%d,\"box\":[%d,%d,%d,%d]}", row.Id, kinds[row.Type], row.Value, row.Most,
                 (int)Places[i].X, (int)Places[i].Y, (int)Places[i].W, (int)Places[i].H);
        out += line;
    }
    return out + "]}";
}

void Sheet_Mouse(int button, bool release, float x, float y)
{
    PointX = x;
    PointY = y;
    if (button <= 0) {
        Point(button == 0 && !release, button == 0 && release, x, y);
    }
}

void Sheet_Finger(TouchPhase phase, long long id, float x, float y)
{
    if (phase == TOUCH_DOWN && FingerId < 0) {
        FingerId = id;
    }
    if (id == FingerId) {
        Point(phase == TOUCH_DOWN, phase == TOUCH_UP, x, y);
        FingerId = phase == TOUCH_UP ? -1 : FingerId;
    }
}
