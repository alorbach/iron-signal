// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "scene3d.h"
#include "sheet.h"
#include "testtalk.h"
#include "touchbar.h"
#include "training.h"
#include <SDL.h>
#include <stdio.h>
#include <string>

bool TestTalk = false;
bool TestQuick = false;
int TestEnd = 0;

void Test_End_AI(void)
{
    if (TestEnd == 0 || Frame != abs(TestEnd) || (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH)) {
        return;
    }
    const bool wins = TestEnd > 0;
    TestEnd = 0; // The next battle lasts.
    if (Session.Type == GAME_NORMAL) {
        if (wins) {
            PlayerPtr->Flag_To_Win();
        } else {
            PlayerPtr->Flag_To_Lose();
        }
        return;
    }
    for (int index = 0; index < Session.MaxPlayers; index++) {
        HouseClass* house = HouseClass::As_Pointer((HousesType)(HOUSE_MULTI1 + index));
        if (house != NULL && !house->IsDefeated && (house == PlayerPtr) != wins) {
            house->MPlayer_Defeated();
        }
    }
}

static std::string Quoted(char const* text)
{
    std::string out = "\"";
    for (; *text != '\0'; text++) {
        const unsigned char c = (unsigned char)*text;
        if (c == '"' || c == '\\') {
            out += '\\';
        }
        if (c < 32) {
            out += ' ';
        } else if (c < 127) {
            out += (char)c;
        } else { // The game writes in code page 437 or Latin-1; tests compare plain letters only.
            out += '?';
        }
    }
    return out + "\"";
}

template <class LIST> static void Add_Own(std::string& out, LIST& list)
{
    char line[160];
    for (int index = 0; index < list.Count(); index++) {
        TechnoClass* const own = list.Ptr(index);
        int x, y;
        if (own->IsInLimbo || own->Strength <= 0 || !own->Is_Owned_By_Player() || !Scene3D_Window_Place(own, x, y)) {
            continue;
        }
        snprintf(line, sizeof(line), "%s[\"%s\",%d,%d,%d,%d,%d]", out[out.size() - 1] == '[' ? "" : ",", own->Class_Of().IniName, x, y,
                 Coord_XCell(own->Coord), Coord_YCell(own->Coord), own->Is_Selected_By_Player() ? 1 : 0);
        out += line;
    }
}

void Test_Talk(void)
{
    static Uint32 last = 0;
    static int pictures = 0;
    pictures++;
    if (!TestTalk || (last != 0 && SDL_GetTicks() - last < 150)) {
        return;
    }
    last = SDL_GetTicks();
    char line[256];
    const bool is_battle = Scene3D_Shows_Battle() && PlayerPtr != NULL;
    snprintf(line, sizeof(line), "{\"pictures\":%d,\"frame\":%d,\"battle\":%s,\"scenario\":", pictures, (int)Frame, is_battle ? "true" : "false");
    std::string out = line;
    out += Quoted(Scen.ScenarioName) + ",\"sheet\":" + Sheet_Describe(Quoted);
    out += ",\"buttons\":" + Touch_Bar_Describe();
    if (is_battle) {
        snprintf(line, sizeof(line), ",\"view\":[%d,%d,%.2f],\"placing\":%s,\"money\":%d,\"objects\":%d,\"own\":[",
                 Coord_XCell(Map.TacticalCoord), Coord_YCell(Map.TacticalCoord), Map.TacLeptonWidth / (float)CELL_LEPTON_W,
                 Map.PendingObject != NULL ? "true" : "false", (int)PlayerPtr->Available_Money(), Logic.Count());
        out += line;
        Add_Own(out, Units);
        Add_Own(out, Infantry);
        Add_Own(out, Buildings);
        out += "],\"training\":" + Training_Describe();
    }
    printf("STATE %s}\n", out.c_str());
    fflush(stdout);
}
