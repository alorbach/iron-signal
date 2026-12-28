// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#ifndef QUICKSTART_H
#define QUICKSTART_H

// Remembers a request of the form "<map file>[:<computer players>]" from the command line.
void Quick_Start_Request(char const* text);

// Sets up the session for the requested skirmish. Returns false when there is nothing to start.
bool Quick_Start_Apply(void);

// What the start page wants: "-SINGLE:campaign:<side>:<difficulty>[:<mission>]", "-SINGLE:training:<side>:<difficulty>" for the
// mission before the first one, "-SINGLE:skirmish:<map file>:<side>:<computer
// players>:<credits>:<difficulty>" or "-SINGLE:load". Sides are NORDWACHT and REGIME, difficulties 0 (easy) to 2 (hard).
void Single_Start_Request(char const* text);
enum SingleStartType
{
    SINGLE_NONE, // The menus of the game decide.
    SINGLE_PLAY, // The session is set up.
    SINGLE_LOAD, // The player picks a saved game.
};
// Leaves the program when the requested game is over.
SingleStartType Single_Start_Apply(void);

// The start page or a measurement has chosen what to play, so the main menu of the game does not come.
bool Quick_Start_Is_Chosen(void);

// Replaces the country of a player if the measurement asks for it.
void Quick_Start_Side(int player, HousesType& side);

// The team of a player if the measurement asks for teams, 0 = none.
int Quick_Start_Team(int player);

// Writes a status line for every house to the debug log, every 15 seconds of game time.
void Quick_Start_Report(void);

// Ends a measurement with one line for every player, see ironsignal/tests/balance.py.
void Quick_Start_Result(char const* how = "time");

// Nobody is there to close a message.
bool Quick_Start_Is_Unattended(void);

// Set by IRONSIGNAL_BLIND in an unattended game with "-FASTTEST": nothing is drawn, which makes measurements several times faster.
bool Quick_Start_Is_Blind(void);

// Set by "-FASTTEST": the game logic runs as fast as possible.
extern bool QuickStartFast;

// Set by "-WATCH": the computer plays all sides.
extern bool QuickStartShelf;
extern bool QuickStartWatch;

#endif
