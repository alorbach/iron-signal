#include "function.h"
#include "later.h"

#include <ctype.h>
#include <map>
#include <string>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#ifdef __ANDROID__
int IronSignal_Android_Fetch(char const* path);
#endif

namespace
{
struct LaterFile
{
    std::string Path; // On the server: music/map.aud
    int Seconds;
};

std::string Lower(char const* name)
{
    std::string out(name);
    for (size_t i = 0; i < out.size(); i++) {
        out[i] = (char)tolower((unsigned char)out[i]);
    }
    return out;
}

std::map<std::string, LaterFile> const& Files()
{
    static std::map<std::string, LaterFile> files;
    static bool is_read = false;
    if (is_read) {
        return files;
    }
    is_read = true;
    CCFileClass file("LATER.TXT");
    if (!file.Is_Available()) {
        return files;
    }
    std::string text(file.Size(), '\0');
    if (text.empty() || file.Read(&text[0], (int)text.size()) != (int)text.size()) {
        return files;
    }
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        char path[64];
        int seconds = 0;
        if (sscanf(text.substr(at, end - at).c_str(), "%63s %d", path, &seconds) >= 1 && strchr(path, '/') != NULL) {
            LaterFile entry = {path, seconds};
            files[strrchr(path, '/') + 1] = entry;
        }
        at = end + 1;
    }
    return files;
}
} // namespace

bool Later_Is_Known(char const* name, int* seconds)
{
    std::map<std::string, LaterFile>::const_iterator it = Files().find(Lower(name));
    if (it == Files().end()) {
        return false;
    }
    if (seconds != NULL) {
        *seconds = it->second.Seconds;
    }
    return true;
}

LaterState Later_Fetch(char const* name)
{
    if (CCFileClass(name).Is_Available()) {
        return LATER_HERE;
    }
    if (!Later_Is_Known(name)) {
        return LATER_NONE;
    }
    int state = LATER_NONE;
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
    char const* path = Files().find(Lower(name))->second.Path.c_str();
#if defined(__EMSCRIPTEN__)
    state = EM_ASM_INT({ return Module.fetchLater ? Module.fetchLater(UTF8ToString($0)) : 2; }, path);
#else
    state = IronSignal_Android_Fetch(path);
#endif
#endif
    if (state == LATER_HERE && !CCFileClass(name).Is_Available()) {
        return LATER_NONE;
    }
    return (LaterState)state;
}
