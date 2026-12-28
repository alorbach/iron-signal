// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Network games from the command line, without the menus. Used by automated tests and handy for starting directly
// from an invite link.
//
//   -RELAY:<ws url>            play over a relay instead of the LAN
//   -ROOM:<code>|NEW           enter a room on the relay or create one
//   -ROOMTITLE:<text>          create a public room with this title
//   -LANPORT:<port>            own UDP port
//   -LANPEER:<ip>:<port>       also look for players at this address, may be repeated
//   -NETNAME:<name>            player name
//   -NETHOST:<map>:<humans>:<computers>   create a game, start it when this many human players are there
//   -NETJOIN                   join the first open game
//   -RANKED                    fixed rules: no change of speed or teams, no saved games; the same for all players
//   -NETCHEAT:<name>           play foul: orders, money, money-stay; only in a build with TEST_CHEATS
//   -NETSIDE:NORDWACHT|REGIME  own side
//   -NETCOLOR:<0 to 7>         own colour, the host gives another one if it is taken
//   -NETRULES:credits=5000,units=0,tech=10,speed=3,bases=1,ore=1,crates=0,shroud=0
//                              what the host sets for the game, all are optional; speed: 0 fast to 7 slow
//   -NETSEED:<number>          first random number, from the lobby server; only the one of the host counts
//   -NETALLY:<name>,<name>     the other players of the own team
//   -NETTEAMS:<n>:<name>,...  the teams (1 and up) of all players; the same for everybody, for the starting places
//   -NETLOBBY                  a match of the online lobby: show the score at the end, then go back to the lobby
//   -NETLOG:<file>             write a line with state hashes for every frame
//   -NETSCRIPT:<seed>          give orders like a player
//   -NETFRAMES:<n>             leave the game at this frame
//   -NETRESIGN:<n>             give up at this frame
//   -NETKEEPGOING              ignore different states; for tests with damaged packets
//   -NETTIMEOUT:<seconds>      give up when no game has started by then
#ifndef NETAUTO_H
#define NETAUTO_H

// Handles one argument of the command line in its original spelling. Returns false if it is not for us.
bool Net_Auto_Option(char const* argument);

// Is this a network game that was started from the command line?
bool Net_Auto_Is_Active(void);

// Should the game go on although the states differ?
bool Net_Auto_Keeps_Going(void);

// For tests: a changed game that goes on although it knows that it is the odd one out.
bool Net_Auto_Denies_Difference(void);

// Selects the network game if one was asked for. Returns true once.
bool Net_Auto_Apply(void);

enum NetAutoActionType
{
    NET_AUTO_NOTHING,
    NET_AUTO_NEW,
    NET_AUTO_JOIN,
    NET_AUTO_START,
};

// What to press in the join dialog and in the dialog for a new game.
NetAutoActionType Net_Auto_Join_Dialog(bool is_idle, int games, bool is_open);
NetAutoActionType Net_Auto_New_Dialog(int& transmit);

// The first random number of the game: the one of the lobby server, if there is one.
int Net_Auto_Seed(int seed);

// The team of a player, 0 = none. Known only in games of the online lobby.
int Net_Auto_Team(char const* name);

// Ends the program and shows the start page again, where there is one.
void Leave_Game(char const* reason, int status);

// Called when the host turned us down.
void Net_Auto_Rejected(int why, char const* text);

// Builds a small base and trains soldiers for the player, through the event queue like a human being. For testing missions.
void Net_Auto_Build_Base(void);

// Called once per frame after the events were executed.
void Net_Auto_Frame(void);

// Writes a summary and ends the program. Does nothing in a normal game.
void Net_Auto_Finish(char const* reason, int status);

#endif
