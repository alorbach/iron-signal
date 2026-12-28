// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "hud.h"
#include "sharptext.h"
#include "common/font.h"
#include <string.h>
#include <algorithm>
#include <list>
#include <string>

namespace
{
struct Line
{
    std::string Text;
    int X, Y, W, H; // The box on the screen.
    float Middle, Capital; // Middle and height of the capital letters, from Y.
    std::vector<uint8_t> Below, Printed; // Pixels before and after printing.
    int Ink;
    bool HasShadow;
};

// Newest last. Old lines stay: a dialog that closes may show them again.
std::list<Line> Lines;
const size_t MOST = 400;

struct Job // A text while it is printed.
{
    int X, Y, W, H;
    std::vector<uint8_t> Before;
} Current;

uint8_t* Pixels_Of(GraphicViewPortClass& view, int& pitch)
{
    pitch = view.Get_XAdd() + view.Get_Width() + view.Get_Pitch();
    return (uint8_t*)view.Get_Offset();
}

int Step_Down()
{
    return FontHeight + FontYSpacing;
}

// The same splitting as in Buffer_Print().
std::vector<std::string> Split(const char* text, int x, int width)
{
    std::vector<std::string> out(1);
    int at = x;
    for (; *text != '\0'; text++) {
        if (*text == '\r' || *text == '\n') {
            out.push_back("");
            at = x;
            continue;
        }
        const int step = Char_Pixel_Width(*text);
        if (at + step > width && at > x) {
            out.push_back("");
            at = x;
        }
        out.back() += *text;
        at += step;
    }
    return out;
}

// True if nothing covers the letters of this line.
bool Is_Seen(Line const& line, const uint8_t* pixels, int pitch)
{
    for (int y = 0; y < line.H; y++) {
        const uint8_t* now = pixels + (size_t)(line.Y + y) * pitch + line.X;
        const uint8_t *below = &line.Below[(size_t)y * line.W], *printed = &line.Printed[(size_t)y * line.W];
        for (int x = 0; x < line.W; x++) {
            if (below[x] != printed[x] && now[x] != printed[x]) {
                return false;
            }
        }
    }
    return true;
}

// Called by GraphicViewPortClass::Print() before and after the letters are drawn.
void Printing(GraphicViewPortClass& view, const char* text, int x, int y, bool is_done)
{
    if (text == NULL || *text == '\0' || FontPtr == NULL || !Hud_Ready() || view.Get_Graphic_Buffer() == NULL
        || view.Get_Graphic_Buffer()->Get_Width() != SeenBuff.Get_Width() || view.Get_Graphic_Buffer()->Get_Height() != SeenBuff.Get_Height()) {
        return;
    }
    const std::vector<std::string> rows = Split(text, x, view.Get_Width());
    int pitch;
    uint8_t* pixels = Pixels_Of(view, pitch);
    if (!is_done) {
        int w = 0;
        for (size_t i = 0; i < rows.size(); i++) {
            w = std::max(w, (int)String_Pixel_Width(rows[i].c_str()));
        }
        // Letters may be wider than their step.
        const int x0 = std::max(0, x), y0 = std::max(0, y), x1 = std::min(view.Get_Width(), x + w + 3),
                  y1 = std::min(view.Get_Height(), y + FontHeight + ((int)rows.size() - 1) * Step_Down());
        Current.X = x0;
        Current.Y = y0;
        Current.W = std::max(0, x1 - x0);
        Current.H = std::max(0, y1 - y0);
        Current.Before.resize((size_t)Current.W * Current.H);
        for (int row = 0; row < Current.H; row++) {
            memcpy(Current.Before.data() + (size_t)row * Current.W, pixels + (size_t)(y0 + row) * pitch + x0, Current.W);
        }
        // Below a text that is printed again lies what was there before the first time.
        const int left = x0 + view.Get_XPos(), top = y0 + view.Get_YPos();
        const uint8_t* screen = pixels - (size_t)view.Get_YPos() * pitch - view.Get_XPos();
        for (std::list<Line>::const_reverse_iterator line = Lines.rbegin(); line != Lines.rend(); ++line) {
            const int ax = std::max(left, line->X), ay = std::max(top, line->Y), bx = std::min(left + Current.W, line->X + line->W),
                      by = std::min(top + Current.H, line->Y + line->H);
            if (ax >= bx || ay >= by || !Is_Seen(*line, screen, pitch)) {
                continue;
            }
            for (int py = ay; py < by; py++) {
                for (int px = ax; px < bx; px++) {
                    const size_t of = (size_t)(py - line->Y) * line->W + px - line->X;
                    uint8_t& pixel = Current.Before[(size_t)(py - top) * Current.W + px - left];
                    if (line->Below[of] != line->Printed[of] && pixel == line->Printed[of]) {
                        pixel = line->Below[of];
                    }
                }
            }
        }
        return;
    }

    // Where the capital letters stand in the box.
    const uint8_t* font = (const uint8_t*)FontPtr;
    const int heights = font[12] | font[13] << 8;
    const int skip = font[heights + 'H' * 2], rows_h = font[heights + 'H' * 2 + 1];
    const int back = ColorXlat[0][0];
    for (size_t i = 0; i < rows.size(); i++) {
        Line line;
        line.Text = rows[i];
        const int top = y + (int)i * Step_Down();
        if (line.Text.find_first_not_of(' ') == std::string::npos || top < Current.Y || top + FontHeight > Current.Y + Current.H) {
            continue;
        }
        line.X = Current.X + view.Get_XPos();
        line.Y = top + view.Get_YPos();
        line.W = std::min(Current.W, (int)String_Pixel_Width(line.Text.c_str()) + 3);
        line.H = FontHeight;
        line.Middle = skip + rows_h * 0.5f;
        line.Capital = (float)rows_h;
        line.HasShadow = false;
        line.Below.resize((size_t)line.W * line.H);
        line.Printed.resize(line.Below.size());
        int count[256] = {0};
        for (int py = 0; py < line.H; py++) {
            for (int px = 0; px < line.W; px++) {
                const size_t of = (size_t)py * line.W + px;
                const uint8_t now = pixels[(size_t)(top + py) * pitch + Current.X + px];
                line.Printed[of] = now;
                line.Below[of] = Current.Before[(size_t)(top - Current.Y + py) * Current.W + px];
                if (back != 0 && now != line.Below[of]) {
                    line.Below[of] = (uint8_t)back; // Printed with a background, which stays.
                }
                count[now] += now != line.Below[of];
            }
        }
        line.Ink = -1;
        for (int color = 1; color < 256; color++) {
            const bool is_shadow = (color == ColorXlat[0][2] || color == ColorXlat[0][3]) && color != ColorXlat[0][1] && color != ColorXlat[0][8];
            if (count[color] > 0 && is_shadow) {
                line.HasShadow = true;
            } else if (count[color] > 0 && (line.Ink < 0 || count[color] > count[line.Ink])) {
                line.Ink = color;
            }
        }
        if (line.Ink < 0) {
            continue;
        }
        for (std::list<Line>::iterator old = Lines.begin(); old != Lines.end();) {
            old = old->X == line.X && old->Y == line.Y && old->W == line.W && old->Text == line.Text && old->Below == line.Below && old->Printed == line.Printed ? Lines.erase(old) : ++old;
        }
        Lines.push_back(line);
        if (Lines.size() > MOST) {
            Lines.pop_front();
        }
    }
}
} // namespace

void Sharp_Text_Init(void)
{
    Text_Printing = Printing;
}

void Sharp_Text_Replace(uint8_t* pixels, int width, int height, int pitch, const uint8_t* palette,
                        std::vector<Render3D::Panel> const& panels, std::vector<Render3D::InkVertex>& ink)
{
    std::vector<Line const*> seen;
    for (std::list<Line>::reverse_iterator line = Lines.rbegin(); line != Lines.rend(); ++line) {
        if (line->X + line->W > width || line->Y + line->H > height || !Is_Seen(*line, pixels, pitch)) {
            continue;
        }
        const float x = line->X + line->W * 0.5f, y = line->Y + line->H * 0.5f;
        bool is_wanted = false;
        for (size_t i = 0; i < panels.size(); i++) {
            Render3D::Rect const& part = panels[i].Source;
            is_wanted |= x >= part.X && y >= part.Y && x < part.X + part.W && y < part.Y + part.H;
        }
        if (!is_wanted) {
            continue;
        }
        seen.push_back(&*line);
    }
    // Only now, because the boxes of two lines may overlap.
    for (size_t n = 0; n < seen.size(); n++) {
        Line const* line = seen[n];
        for (int row = 0; row < line->H; row++) {
            uint8_t* now = pixels + (size_t)(line->Y + row) * pitch + line->X;
            for (int column = 0; column < line->W; column++) {
                const size_t of = (size_t)row * line->W + column;
                if (line->Below[of] != line->Printed[of]) {
                    now[column] = line->Below[of];
                }
            }
        }
    }
    for (size_t n = seen.size(); n-- > 0;) {
        Line const& line = *seen[n];
        const float x = line.X + line.W * 0.5f, y = line.Y + line.H * 0.5f;
        for (size_t i = panels.size(); i-- > 0;) {
            Render3D::Rect const &from = panels[i].Source, &to = panels[i].Target;
            if (x < from.X || y < from.Y || x >= from.X + from.W || y >= from.Y + from.H) {
                continue;
            }
            const float kx = to.W / from.W, ky = to.H / from.H;
            const float size = line.Capital * ky / 0.7f * 1.12f, left = to.X + (line.X - from.X) * kx, middle = to.Y + (line.Y + line.Middle - from.Y) * ky;
            const float room = (line.W - 3) * kx;
            bool is_covered = false;
            for (size_t k = i + 1; k < panels.size(); k++) {
                Render3D::Rect const& top = panels[k].Target;
                is_covered |= left < top.X + top.W && left + room > top.X && middle - size * 0.4f < top.Y + top.H && middle + size * 0.4f > top.Y;
            }
            if (is_covered) {
                break;
            }
            const uint8_t* c = palette + line.Ink * 4;
            const uint32_t color = 0xFF000000u | (uint32_t)c[2] << 16 | (uint32_t)c[1] << 8 | c[0];
            if (line.HasShadow) {
                const float d = std::max(1.0f, size * 0.05f);
                Hud_Fit_Text(ink, left + d, middle + d, size, room, 0xB0000000, line.Text.c_str());
            }
            Hud_Fit_Text(ink, left, middle, size, room, color, line.Text.c_str());
            break;
        }
    }
}
