// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "netguard.h"

NetCountersType NetCounters;

unsigned int Net_Dropped_Packets(void)
{
    return (NetCounters.BadLength + NetCounters.BadMagic + NetCounters.BadHeader + NetCounters.UnknownSender
            + NetCounters.BadLobby + NetCounters.BadEvents + NetCounters.BadEventData + NetCounters.Overflow);
}

int Net_Check_Compressed_Events(void const* packet, int length, NetEventLayoutType const& layout)
{
    unsigned char const* bytes = (unsigned char const*)packet;
    int const info_size = layout.HeaderSize + layout.EventLength[layout.FrameInfo];
    int pos = 0;
    int count = 0;

    /*
    ** Every packet starts with a FRAMEINFO event. It carries the frame number and the sender for all other events.
    */
    if (length < info_size || bytes[0] != layout.FrameInfo) {
        return (-1);
    }

    while (pos < length) {
        int const type = bytes[pos];
        int const left = length - pos;
        int size;

        if (type >= layout.EventCount || type == layout.FrameSync || type == layout.AddPlayer) {
            return (-1); // ADDPLAYER carries a pointer and is not used by any game mode.
        }

        if (type == layout.FrameInfo) {
            if (pos != 0) {
                return (-1);
            }
            size = info_size;
            count++;
        } else if (type == layout.MegaMission) {
            if (left < layout.TypeSize + 1) {
                return (-1);
            }
            int const units = bytes[pos + layout.TypeSize];
            if (units < 1) {
                return (-1);
            }
            size = layout.TypeSize + 1 + layout.EventLength[type] + (units - 1) * layout.WhomSize;
            count += units;
        } else {
            size = layout.TypeSize + layout.EventLength[type];
            count++;
        }

        if (size > left || count > layout.MaxEvents) {
            return (-1);
        }
        pos += size;
    }

    return (count);
}

void Net_Clean_Text(char* text, size_t size)
{
    if (size == 0) {
        return;
    }
    text[size - 1] = '\0';
    for (size_t index = 0; index < size && text[index] != '\0'; index++) {
        if ((unsigned char)text[index] < ' ' || text[index] == 127) {
            text[index] = ' ';
        }
    }
}

bool Net_Is_Plain_File_Name(char const* name, size_t size)
{
    size_t length = 0;
    int dots = 0;

    for (; length < size && name[length] != '\0'; length++) {
        char const c = name[length];
        if (c == '.') {
            dots++;
        } else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'
                     || c == '-')) {
            return (false);
        }
    }
    return (length > 0 && length < size && name[0] != '.' && name[0] != '-' && dots <= 1);
}

uint32_t Net_Hash(void const* data, size_t length, uint32_t hash)
{
    unsigned char const* bytes = (unsigned char const*)data;

    for (size_t index = 0; index < length; index++) {
        hash = (hash ^ bytes[index]) * 16777619u;
    }
    return (hash);
}
