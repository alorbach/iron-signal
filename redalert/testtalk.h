// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// "-TESTTALK" writes what is on the screen as lines "STATE {json}" to the standard output, so that tests can touch the
// real buttons and see what comes of it. See ironsignal/tests/ui_test.js. The game itself behaves as always.
#ifndef TESTTALK_H
#define TESTTALK_H

extern bool TestTalk;

// "-TESTQUICK" draws coarse pictures, and only one for every twelve steps of the game, for long tests without a graphics card.
extern bool TestQuick;

// "-TESTEND:300" wins the mission or the skirmish at that frame, "-TESTEND:-300" loses it. Without effect with other people.
extern int TestEnd;
void Test_End_AI(void);

// Called for every picture.
void Test_Talk(void);

#endif
