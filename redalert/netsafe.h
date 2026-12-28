// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Safety net of network games: checks for data from other players that need to know the game, the checksum of rules
// and data, and the log that helps to find the reason when two games drift apart.
#ifndef NETSAFE_H
#define NETSAFE_H

#include "common/netguard.h"

struct GlobalPacketType;
class EventClass;

// Raise this number whenever the packets or the rules of the simulation change. Only equal numbers may play together.
enum
{
    IRON_NET_PROTOCOL = 2,
};

// Checksum of everything besides the map that the simulation depends on. Never 0 (that is what an old client sends).
unsigned int Net_Data_Checksum(void);

// Puts the text fields of a lobby packet in order. Returns false if the packet has impossible contents.
bool Net_Clean_Lobby_Packet(GlobalPacketType& packet);

// Checks a packet from the private channel. "id" is the house that belongs to the connection.
bool Net_Check_Game_Packet(void const* packet, int length, int id);

// Checks the contents of an event right before it is executed. All players do this at the same frame with the same
// game state, so an event is skipped either by everybody or by nobody.
bool Net_Event_Is_Sane(EventClass const& event);

// May the player give this order? Asked at the same point as Net_Event_Is_Sane and with the same result for all players.
// Orders that no unchanged game would send are counted.
bool Net_Event_Is_Allowed(EventClass const& event);
int Net_Fouls(HousesType house);
void Net_Clear_Fouls(void);

// 64 bit checksum of the simulation. It covers whatever influences the course of the game, but nothing that differs
// between the players on purpose, such as the view of the map.
uint64_t Net_State_Checksum(void);

// Remembers the state of every house for the current frame, and writes it to the file set by -NETLOG.
void Net_Record_Frame(unsigned int crc);

// Reports that player "id" had a different state at "frame".
void Net_Report_Desync(int frame, int id, unsigned int own_crc, unsigned int their_crc);

void Net_Open_Log(char const* name);
void Net_Log(char const* format, ...);

#endif
