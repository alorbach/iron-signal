// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "video3d.h"

const Video3DGame* Video3D_Game = nullptr;
bool Video3D_Active = false;
std::string Video3D_Problem;
bool Video3D_Battle = false;
Video3DLayout Video3D_Layout;

static bool Inside(const Render3D::Rect& r, float x, float y)
{
    return x >= r.X && y >= r.Y && x < r.X + r.W && y < r.Y + r.H;
}

static void Convert(const Render3D::Rect& from, const Render3D::Rect& to, float x, float y, float& ox, float& oy)
{
    ox = to.X + (x - from.X) * to.W / (from.W > 0 ? from.W : 1);
    oy = to.Y + (y - from.Y) * to.H / (from.H > 0 ? from.H : 1);
}

void Video3D_To_Game(float px, float py, float& x, float& y)
{
    x = px;
    y = py;
    const std::vector<Render3D::Panel>& areas = Video3D_Layout.Areas;
    for (size_t i = areas.size(); i-- > 0;) {
        if (Inside(areas[i].Target, px, py) || i == 0) {
            const Render3D::Rect& s = areas[i].Source;
            Convert(areas[i].Target, s, px, py, x, y);
            x = x < s.X ? s.X : x > s.X + s.W - 1 ? s.X + s.W - 1 : x;
            y = y < s.Y ? s.Y : y > s.Y + s.H - 1 ? s.Y + s.H - 1 : y;
            return;
        }
    }
}

void Video3D_To_Window(float x, float y, float& px, float& py)
{
    px = x;
    py = y;
    const std::vector<Render3D::Panel>& areas = Video3D_Layout.Areas;
    for (size_t i = areas.size(); i-- > 0;) {
        if (Inside(areas[i].Source, x, y) || i == 0) {
            Convert(areas[i].Source, areas[i].Target, x, y, px, py);
            return;
        }
    }
}

bool Video3D_On_Map(float px, float py)
{
    if (!Video3D_Battle) {
        return false;
    }
    for (size_t i = Video3D_Layout.Areas.size(); i-- > 1;) {
        if (Inside(Video3D_Layout.Areas[i].Target, px, py)) {
            return false;
        }
    }
    return true;
}
