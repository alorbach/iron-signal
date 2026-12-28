// Iron Signal: the sounds that go on all the time: wind, sea, fire, and the engines of what moves in view.
// Only listens to the game; nothing in here changes it.
#include "function.h"
#include <math.h>

enum LoopPlace
{
    PLACE_LAND,
    PLACE_SEA,
    PLACE_BATTLE,
    PLACE_FIRE,
    PLACE_WORKSHOP,
    PLACE_TRACKS,
    PLACE_NORTH,
    PLACE_REGIME,
    PLACE_ROTOR,
    PLACE_COUNT
};
static_assert(PLACE_COUNT <= LOOP_PLACES, "the mixer has too few places for loops");

/*
**	Many machines of one kind make one sound: more of them are louder, and it comes from where they are.
*/
struct Crowd
{
    float Count = 0;
    float Side = 0;

    void Add(COORDINATE coord, float weight)
    {
        int half = max((int)Map.TacLeptonWidth / 2, 1);
        Count += weight;
        Side += weight * ((int)Coord_X(coord) - ((int)Coord_X(Map.TacticalCoord) + half)) / half;
    }
    float Volume(float full) const
    {
        return 1.0f - expf(-Count * 1.6f / full);
    }
    int Pan(void) const
    {
        return Count > 0 ? Bound(int(Side / Count * 0x5000), -0x7FFF, 0x7FFF) : 0;
    }
};

static int BattleNoise = -10000; // Frame of the last shot or explosion outside of the view.

void Ambience_Battle(void)
{
    BattleNoise = Frame;
}

static bool Can_Hear(ObjectClass const* object)
{
    if (!object->IsActive || object->IsInLimbo) {
        return (false);
    }
    CELL cell = Coord_Cell(object->Center_Coord());
    return (Map.In_View(cell) && Map[cell].Is_Mapped(PlayerPtr));
}

static void Play(LoopPlace place, char const* name, float volume, int pan = 0)
{
    void const* sample = MFCD::Retrieve(name);
    int full = Options.Volume * 256; // As a number of its own: min() and fixed point numbers drop fractions of a float.
    if (sample != NULL) {
        Loop_Sample(place, sample, int((volume < 1.0f ? volume : 1.0f) * full), pan);
    }
}

void Ambience_AI(void)
{
    if (Debug_Quiet || !SoundOn || SampleType == SAMPLE_NONE || Options.Volume == 0 || PlayerPtr == NULL) {
        return;
    }

    static int _pause = 0;
    static float _water = 0;
    static float _trees = 0;
    static float _fire = 0;
    static float _workshop = 0;
    static bool _forest = false;
    static Crowd _tracks, _north, _regime, _rotor;

    /*
    **	The land does not change quickly, so looking at it now and then is enough.
    */
    if (--_pause <= 0) {
        _pause = 6;

        int cells = 0;
        int water = 0;
        int left = Coord_XCell(Map.TacticalCoord);
        int top = Coord_YCell(Map.TacticalCoord);
        for (int y = top; y < min(top + Lepton_To_Cell(Map.TacLeptonHeight), MAP_CELL_H); y += 2) {
            for (int x = left; x < min(left + Lepton_To_Cell(Map.TacLeptonWidth), MAP_CELL_W); x += 2) {
                CellClass const& cell = Map[XY_Cell(x, y)];
                if (cell.Is_Mapped(PlayerPtr)) {
                    cells++;
                    water += cell.Land_Type() == LAND_WATER;
                }
            }
        }
        _water = (float)water / max(cells, 1);

        int trees = 0;
        for (int index = 0; index < Terrains.Count(); index++) {
            trees += Can_Hear(Terrains.Ptr(index));
        }
        _trees = trees * 25.0f / max(cells, 25);
        _forest = _trees > (_forest ? 0.4f : 0.7f);

        int fires = 0;
        for (int index = 0; index < Anims.Count(); index++) {
            AnimClass const* anim = Anims.Ptr(index);
            AnimType type = *anim;
            if ((type == ANIM_ON_FIRE_MED || type == ANIM_ON_FIRE_BIG || type == ANIM_FIRE_MED || type == ANIM_FIRE_MED2) && Can_Hear(anim)) {
                fires++;
            }
        }
        _fire = 1.0f - expf(-fires / 3.0f);

        _workshop = 0;
        for (int index = 0; index < Buildings.Count(); index++) {
            BuildingClass const* building = Buildings.Ptr(index);
            if ((*building == STRUCT_REPAIR || *building == STRUCT_WEAP) && ((1 << building->House->ActLike) & HOUSEF_ALLIES) != 0
                && Can_Hear(building)) {
                _workshop = 1;
            }
        }

        _tracks = _north = _regime = _rotor = Crowd();
        for (int index = 0; index < Units.Count(); index++) {
            UnitClass const* unit = Units.Ptr(index);
            if (!Can_Hear(unit) || (unit->Cloak == CLOAKED && !unit->House->Is_Ally(PlayerPtr))) {
                continue;
            }
            float weight = unit->IsDriving ? 1.0f : 0.12f;
            COORDINATE coord = unit->Center_Coord();
            (((1 << unit->House->ActLike) & HOUSEF_SOVIET) != 0 ? _regime : _north).Add(coord, weight);
            if (unit->IsDriving && unit->Class->Speed == SPEED_TRACK) {
                _tracks.Add(coord, 1.0f);
            }
        }
        for (int index = 0; index < Aircraft.Count(); index++) {
            AircraftClass const* aircraft = Aircraft.Ptr(index);
            if (Can_Hear(aircraft) && !aircraft->Class->IsFixedWing && aircraft->Height > 0) {
                _rotor.Add(aircraft->Center_Coord(), 1.0f);
            }
        }
    }

    char const* land = _forest ? "AMB_FOREST.AUD" : "AMB_WIND.AUD";
    if (Scen.Theater == THEATER_SNOW) {
        land = "AMB_SNOW.AUD";
    } else if (Scen.Theater == THEATER_INTERIOR) {
        land = "AMB_FACTORY.AUD";
    }
    Play(PLACE_LAND, land, 1.0f - 0.6f * _water);
    if (Scen.Theater != THEATER_INTERIOR) {
        Play(PLACE_SEA, "AMB_COAST.AUD", _water > 0.02f ? 0.25f + _water * 1.5f : 0);
    }
    Play(PLACE_BATTLE, "AMB_BATTLE.AUD", Frame >= BattleNoise && Frame - BattleNoise < TICKS_PER_SECOND * 6 ? 1.0f : 0);
    Play(PLACE_FIRE, "AMB_FIRE.AUD", _fire);
    Play(PLACE_WORKSHOP, "AMB_WORKSHOP.AUD", _workshop);
    Play(PLACE_TRACKS, "TRACKS.AUD", _tracks.Volume(6), _tracks.Pan());
    Play(PLACE_NORTH, "ENG_NORTH.AUD", _north.Volume(6), _north.Pan());
    Play(PLACE_REGIME, "ENG_REGIME.AUD", _regime.Volume(6), _regime.Pan());
    Play(PLACE_ROTOR, "ROTOR.AUD", _rotor.Volume(2.5f), _rotor.Pan());
}
