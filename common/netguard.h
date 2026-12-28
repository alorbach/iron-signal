// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Checks for data that arrives from the network. Everything in here is free of game state, so that it can be
// tested on its own. Rule: a packet that fails a check is dropped and counted, it never ends the program.
#ifndef NETGUARD_H
#define NETGUARD_H

#include <stddef.h>
#include <stdint.h>

struct NetCountersType
{
    unsigned int Received;       // Packets handed to the connection layer.
    unsigned int BadLength;      // Shorter than their header or longer than a buffer.
    unsigned int BadMagic;       // Not one of our packets.
    unsigned int BadHeader;      // Unknown packet code or a sequence number that is out of the window.
    unsigned int UnknownSender;  // Game packet from an address without a connection.
    unsigned int BadLobby;       // Malformed lobby packet.
    unsigned int BadEvents;      // Malformed event list inside a game packet.
    unsigned int BadEventData;   // Well formed event list, but an event with impossible contents.
    unsigned int Overflow;       // Dropped because a receive queue was full.
};

extern NetCountersType NetCounters;

unsigned int Net_Dropped_Packets(void);

// Memory layout of the compressed event list, see Add_Compressed_Events in redalert/queue.cpp.
struct NetEventLayoutType
{
    int TypeSize;                      // Size of the event type field.
    int HeaderSize;                    // Size of the event up to its data (type, frame, id).
    int WhomSize;                      // Size of one more object in a run of MEGAMISSION events.
    int EventCount;                    // Number of event types.
    unsigned char const* EventLength;  // Data length for every event type.
    int FrameSync;                     // Values of the event types with a special layout.
    int FrameInfo;
    int MegaMission;
    int AddPlayer;
    int MaxEvents;                     // Highest number of events in one packet.
};

// Walks through a packet in exactly the way the game's parser does. Returns the number of events that the parser
// would store, or -1 if the packet has to be dropped.
int Net_Check_Compressed_Events(void const* packet, int length, NetEventLayoutType const& layout);

// Forces a zero at the end of a text field and replaces control characters.
void Net_Clean_Text(char* text, size_t size);

// True for a plain "NAME.EXT" without any path or shell characters.
bool Net_Is_Plain_File_Name(char const* name, size_t size);

// 32 bit FNV-1a. Stable across platforms; used for checksums of rules and data.
uint32_t Net_Hash(void const* data, size_t length, uint32_t hash = 2166136261u);

#endif
