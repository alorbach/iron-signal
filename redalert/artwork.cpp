// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "artwork.h"
#include "campaign.h"
#include "common/debugstring.h"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_FAILURE_USERMSG
#include "ironsignal/render3d/stb_image.h"

bool Artwork_Read(std::string const& name, Artwork& art)
{
    if (name.empty()) {
        return false;
    }
    CCFileClass file(("ART-" + name + ".JPG").c_str()); // The browser loads them one by one, see js/engine.js.
    if (!file.Is_Available()) {
        return false;
    }
    std::vector<uint8_t> data(file.Size());
    const int size = file.Read(data.data(), (int)data.size());
    int parts;
    uint8_t* pixels = stbi_load_from_memory(data.data(), size, &art.Width, &art.Height, &parts, 3);
    if (pixels == NULL) {
        DBG_WARN("Picture %s: %s", name.c_str(), stbi_failure_reason());
        return false;
    }
    art.Pixels.assign(pixels, pixels + (size_t)art.Width * art.Height * 3);
    stbi_image_free(pixels);
    return true;
}

std::string Artwork_Of_Side(char const* name)
{
    const bool is_regime = PlayerPtr != NULL && ((1 << PlayerPtr->ActLike) & HOUSEF_SOVIET) != 0;
    return std::string(name) + (is_regime ? "-U" : "-G");
}

std::string Artwork_Of_Mission(void)
{
    if (!Campaign_Is_Own()) {
        return "";
    }
    if (Campaign_Is_Training()) {
        return "HOME";
    }
    char name[8];
    snprintf(name, sizeof(name), "%c%02d", toupper(Scen.ScenarioName[2]), Scen.Scenario % 100);
    return name;
}
