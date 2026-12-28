// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "translate.h"
#include "common/endianness.h"
#include <stdlib.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>

extern bool System_Speaks(char const* language); // video_sdl2.cpp

static std::map<std::string, std::string> Texts;
static std::string Wanted;

bool Language_Option(char const* argument)
{
    if (strnicmp(argument, "-LANG:", 6) != 0) {
        return false;
    }
    Wanted = argument + 6;
    return true;
}

char const* Language_Init(char const* strings)
{
    if (Wanted.empty() && getenv("IRONSIGNAL_LANG") != NULL) {
        Wanted = getenv("IRONSIGNAL_LANG");
    }
    CCFileClass file("GERMAN.TXT"); // Only among the own data.
    if (strings == NULL || !(Wanted.empty() ? System_Speaks("de") : stricmp(Wanted.c_str(), "DE") == 0) || !file.Is_Available()) {
        return strings;
    }
    std::string all(file.Size(), '\0');
    if (file.Read(&all[0], (int)all.size()) != (int)all.size()) {
        return strings;
    }
    for (size_t at = 0; at < all.size();) {
        size_t end = all.find('\n', at);
        end = end == std::string::npos ? all.size() : end;
        const size_t middle = all.find('\t', at);
        if (middle < end) {
            Texts[all.substr(at, middle - at)] = all.substr(middle + 1, end - middle - 1);
        }
        at = end + 1;
    }

    // The same layout as the file: 16 bit offsets, then the texts.
    unsigned short first;
    memcpy(&first, strings, sizeof(first));
    const unsigned count = le16toh(first) / 2;
    static std::vector<char> table;
    table.assign(count * 2, 0);
    for (unsigned i = 0; i < count; i++) {
        unsigned short offset;
        memcpy(&offset, strings + i * 2, sizeof(offset));
        char const* text = Translated(strings + le16toh(offset));
        if (table.size() + strlen(text) + 1 > 0xFFFF) {
            return strings;
        }
        offset = htole16((unsigned short)table.size());
        memcpy(&table[i * 2], &offset, sizeof(offset));
        table.insert(table.end(), text, text + strlen(text) + 1);
    }
    return table.data();
}

bool Language_Is_German(void)
{
    return !Texts.empty();
}

char const* Translated(char const* text)
{
    if (Texts.empty() || text == NULL) {
        return text;
    }
    std::map<std::string, std::string>::const_iterator found = Texts.find(text);
    return found != Texts.end() ? found->second.c_str() : text;
}

void Translate_Block(char const* mission, char const* section, char* text, int size)
{
    std::string key = std::string("@") + mission;
    key = key.substr(0, key.find('.')) + "." + section;
    std::map<std::string, std::string>::const_iterator found = Texts.find(key);
    if (found != Texts.end() && text[0] != '\0') {
        strncpy(text, found->second.c_str(), size - 1);
        text[size - 1] = '\0';
    }
}
