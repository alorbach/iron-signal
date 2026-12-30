# Rule changes

This page is for people who want to know exactly what differs from the original game. How to play is explained in the
[player's guide](docs/guide.md) ([deutsch](docs/anleitung.md)).

Iron Signal keeps the rules of the original game. This list names every deliberate
difference and how to switch it back. Both sides of a network game must use the same
RULES.INI; the game refuses to start otherwise.

| Change | Reason | Original behaviour |
| --- | --- | --- |
| Maps with two or three starting points use only these. | The original adds random places until there are four, so one side may start at the edge of the map or beside the ore of the other. | `RandomStarts=yes` in `[General]` of RULES.INI |
| In games of the online lobby partners of a team start side by side, their opponents as far away as possible. | The original spreads all players as far as it can and does not know the teams at the start, so partners often started at opposite ends of the map. | Pick no teams in the lobby and form alliances in the game |
| The computer gathers its attackers outside the enemy base and lets them attack together, and waits (at most twice `AttackInterval`) while the enemy is clearly stronger. | In the original every unit leaves on its own and they are shot one after the other. | `StrikeForce=no` in `[AI]` of RULES.INI |
| In a skirmish a computer without income for two minutes and without money sells its base piece by piece, builds soldiers and attacks with them. | In the original both sides stand still behind their defenses once the ore is gone: 1 of 16 battles between computers came to an end within an hour of game time. | `LastStand=no` in `[AI]` of RULES.INI |
| In a skirmish the computer places the middle of a building at the spot it picked. | The original places the left upper corner there, so every base grows to the right and downwards and one starting place gets nearer to its ore than the other. | `EvenPlacement=no` in `[AI]` of RULES.INI |
| Schwarzkern (country USSR) pays the full price in skirmishes and network games. | In the original its country builds 10 percent cheaper; Eisenwacht (country Greece) has no advantage of its own. Between computers Eisenwacht won 43 and Schwarzkern 69 battles with it, 63 and 52 without it (144 battles each on three maps). The campaign never had it. | `Cost=.9` in `[USSR]` of RULES.INI |
| The rocket soldier (E3) costs 200 instead of 300. | He was worth the least of all soldiers, and it makes up for the medium tank, which fired twice as fast as in the original until then. Between computers Eisenwacht won 52 and Schwarzkern 48 of 143 battles on three maps. | `Cost=300` in `[E3]` of RULES.INI |
| Units that block each other's way for some seconds make room: one steps aside or looks for another way. An order whose goal stays out of reach ends after 45 seconds (12 seconds right beside the goal), and harvesters go back to work. | In the original they may stand face to face for the rest of the game. In 48 battles between computers units stood still on their way for more than 20 seconds 309 times before and 7 times now, never longer than 28 seconds. | `DissolveJams=no` in `[AI]` of RULES.INI |
| In skirmishes and network games the computer does not place a building where it would close the last way out of its base. | In the original it walls its own factories and units in. | `KeepWays=no` in `[AI]` of RULES.INI |
| Refinery, advanced power plant, tech center, service depot, train station and some civilian houses close every cell on which their model stands. The way of the harvester to its dock stays open. | In the original some of these cells were open, so vehicles drove through walls and tanks. | none, the cells are listed in `redalert/bdata.cpp` |
| In a network game the iron curtain and the chronosphere work on the unit that the order names. | The original asks for the unit below the mouse, which is a different one for every player and separates their games. | none |
| No unit is faster in a formation than on its own. | The speed comes with the order, so a changed game could send tanks across the map at any speed. | none |

Only the picture: vehicles that would overlap are drawn up to a quarter of a cell apart and beside walls a little more,
and wrecks sink into the ground under vehicles that drive over them. The rules know nothing of it.

## Things on the maps

The own maps for several players use parts of the original engine that its multiplayer maps left out. They are the same for
everybody: each map is symmetrical, and every place can be reached by land when all its bridges are down.

- Bridges break as in the original: a hit damages them, the stronger the likelier, and another one like it brings them down (`BridgeStrength` in
  `[General]`). Whoever stands on the part that falls is lost. In the original this only worked for the long bridges.
- Oil derricks and hospitals belong to nobody at first. An engineer takes them at once, without shooting at them before. A
  derrick earns 50 every ten seconds (`DerrickIncome` in `[General]`), a hospital gives soldiers of its owner within five
  cells two points of health every second (`HospitalHealing`). 0 switches either off.
- Units do not shoot at buildings that belong to nobody unless they are told to. A captured hospital does not keep a beaten
  player in the game.
- An idle engineer of the computer goes for the nearest of them.
- Lava on the volcano map is water to the rules, but shipyards cannot be built there.

What a landscape looks like (city, ruins, desert, volcano, autumn, night) changes nothing in the rules.

## Ranked matches

Matches that count (`-RANKED`) have fixed rules on top of these:

- Teams are made at the start and stay as they are. Nobody can change the speed or save the game.
- Who leaves or is lost for good is out and his base is destroyed, unless a partner is still there: then the computer takes
  over for him. The match ends when no opponent is left.
- When the games of the players differ, nobody can play on. With three or more players the majority goes on without the
  one who differs.

The online server judges a match that was broken off: whoever leaves on purpose has lost, a short loss of the connection does no harm, and
whoever breaks off too often loses the match for it as well. Very short matches do not count.

## Same chances on touch and computer

These do not change the simulation:

- At the same zoom every window shows the same amount of ground, whatever its shape. The
  zoom limits are the same everywhere.
- Touch players get buttons for the keys of computer players: groups 1 to 4 (the first one always
  shows, and a tap stores the selection in it while it is empty; the plus stores the selection as
  the next free one, or puts whole groups together under their lowest number; holding a number
  replaces it), home, select all and, behind
  the three dots, stop, guard, scatter, force attack and force move. The buttons press the same
  keys, so the orders are the same.
- Selecting never takes units in unexplored land. In the original a frame or "select all in view"
  marked enemies there and gave them away.

## Several units at once

More clicks or taps on the picture of a unit order more of them, also of different kinds. The number on the picture says how
many still wait; a right click, or holding on touch, takes one off again before it puts the present one on hold. The interface
orders the next unit when the factory is free, up to 20 for each kind of factory. Building times, prices and the rule of one
unit at a time stay as they are, and it is the same on touch and on the computer. In the original every unit needs a click of
its own when the one before is done. Buildings still come one by one.

## Mouse and keyboard

Orders are given as in the original: the left button selects and orders, a short click with the right button clears the
selection or cancels. These are additions; none of them changes the rules:

- Holding the right button and moving the mouse scrolls the map, as in later games of this kind. The middle button drags it.
- The arrow keys scroll the map. In the original they scrolled the building buttons, which now follow page up and page down.
- The edge of the screen scrolls the map as in the original, in a browser only while the game fills the screen.
- The wheel zooms towards the pointer. A double click on an own unit selects all of its kind in view, as on a phone.
- Where the small map lies on the battlefield, the view goes a little past the right edge of the map, so that no land stays
  hidden below it.

## Small map without a radar building

- The small map is there from the start of every game. It shows the explored land, ore, and the units and buildings of the
  player and of allies. In the original it stays dark until a radar building stands and has power.
- Enemies appear on it only with a working radar building that is not jammed, as in the original.
- Red rings mark places where own units or buildings lose strength.
- It is the same on touch and on the computer: a tap or left click looks there; a right click also sends the selected units.
  On touch, units are sent by looking there first and tapping the ground.
