// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Tells the match server how a match goes: checksums to compare, the state of the players and the result. The server
// does not know the game and believes nobody; it compares what the players say. See online/wertung.md. Everything in here
// does nothing in a game without a match server.
#ifndef MATCHREPORT_H
#define MATCHREPORT_H

#include <stdint.h>

enum MatchQuitType
{
    MATCH_QUIT_LEFT = 0,      // Left on purpose.
    MATCH_QUIT_CLOSED = 1,    // The program was closed.
    MATCH_QUIT_DIFFERENT = 2, // Our game differs from that of the others.
};

// At the first frame, when all connections are made.
void Match_Begin(void);

// Every frame, before any order of this frame is executed.
void Match_Frame(uint64_t checksum);

// The game is decided. Has to be called at the same point of the simulation by all players.
void Match_End(bool is_draw);

// We leave before the end. Only the first reason counts.
void Match_Quit(MatchQuitType reason);

#endif
