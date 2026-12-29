// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// The own campaign. Its missions carry "OwnCampaign=yes" in [Basic]. They need no films, score animations or world map:
// after a victory the next mission of the same side follows, or a message when there is none yet.

#include "function.h"
#include "translate.h"
#include "campaign.h"
#include "msgbox.h"
#include "sheet.h"
#include "minimap.h"
#include "artwork.h"
#include "scene3d.h"
#include "quickstart.h"
#include "training.h"
#include "common/paths.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

// What the INI file of the mission says. It is read when the name changes, because a loaded game does not go through it.
static struct
{
    char Name[32];
    bool IsOwn;
    bool IsTraining;
    int RescuePoint;  // Waypoint that the civilians of the player have to reach, or -1.
    int RescueRadius; // In cells.
    int RescueCount;  // So many are needed.
    int RescueFlag;   // The way out counts only after this flag of the mission, and for soldiers; or -1.
    int RescueUntil;  // Minutes until everybody has entered the map. Before that nobody counts as missing.
    char Ending[2][500]; // What the last mission of a side tells after the victory, for both decisions.

    int ConvoyPoint;   // Waypoint of the harbour that the hostile transport ships must not reach, or -1.
    int ConvoyRadius;  // In cells.
    int ConvoyAllowed; // So many may get through.
    int ConvoyUntil;   // Minutes until all of them have entered the map.

    int PrisonerPoint;  // Waypoint where the professor has to be brought alive, or -1.
    int PrisonerRadius; // In cells.
    int PrisonerFlag;   // Goes up when he is caught.

    int ShieldFlag; // Goes up when the player uses the iron shield; or -1.

    int ChoiceWhen;     // The player has to decide as soon as this flag is up; or -1.
    int ChoiceFlag[2];  // The decision raises one of these flags.
    HousesType Traitor; // The second decision turns this ally into an enemy.
    char ChoiceButton[2][32];
    char ChoiceText[500];
} Goal;

static bool Is_Flag(int number)
{
    return (number >= 0 && number < ARRAY_SIZE(Scen.GlobalFlags));
}

// The texts of the INI files use "@" for a new line.
static void Break_Lines(char* text)
{
    for (; *text != '\0'; text++) {
        *text = *text == '@' ? '\r' : *text;
    }
}

static void Read_Goal(void)
{
    if (stricmp(Goal.Name, Scen.ScenarioName) == 0) {
        return;
    }
    memset(&Goal, 0, sizeof(Goal));
    snprintf(Goal.Name, sizeof(Goal.Name), "%s", Scen.ScenarioName);
    Goal.RescuePoint = Goal.ConvoyPoint = Goal.PrisonerPoint = Goal.ChoiceWhen = -1;
    CCFileClass file(Scen.ScenarioName);
    CCINIClass ini;
    if (file.Is_Available() && ini.Load(file, false)) {
        Goal.IsOwn = ini.Get_Bool("Basic", "OwnCampaign", false);
        Goal.IsTraining = Goal.IsOwn && ini.Get_Bool("Basic", "Training", false);
        char text[64];
        ini.Get_String("Basic", "Rescue", "", text, sizeof(text));
        Goal.RescueFlag = -1;
        ini.Get_TextBlock("Ending", Goal.Ending[0], sizeof(Goal.Ending[0]));
        Translate_Block(Scen.ScenarioName, "Ending", Goal.Ending[0], sizeof(Goal.Ending[0]));
        ini.Get_TextBlock("Ending2", Goal.Ending[1], sizeof(Goal.Ending[1]));
        Translate_Block(Scen.ScenarioName, "Ending2", Goal.Ending[1], sizeof(Goal.Ending[1]));
        Break_Lines(Goal.Ending[0]);
        Break_Lines(Goal.Ending[1]);
        if (sscanf(text, "%d,%d,%d,%d,%d", &Goal.RescuePoint, &Goal.RescueRadius, &Goal.RescueCount, &Goal.RescueFlag, &Goal.RescueUntil) < 3
            || Goal.RescueFlag >= ARRAY_SIZE(Scen.GlobalFlags)
            || Goal.RescuePoint < 0 || Goal.RescuePoint >= WAYPT_COUNT) {
            Goal.RescuePoint = -1;
        }
        ini.Get_String("Basic", "Convoy", "", text, sizeof(text));
        if (sscanf(text, "%d,%d,%d,%d", &Goal.ConvoyPoint, &Goal.ConvoyRadius, &Goal.ConvoyAllowed, &Goal.ConvoyUntil) != 4
            || Goal.ConvoyPoint < 0 || Goal.ConvoyPoint >= WAYPT_COUNT) {
            Goal.ConvoyPoint = -1;
        }
        ini.Get_String("Basic", "Prisoner", "", text, sizeof(text));
        if (sscanf(text, "%d,%d,%d", &Goal.PrisonerPoint, &Goal.PrisonerRadius, &Goal.PrisonerFlag) != 3 || Goal.PrisonerPoint < 0
            || Goal.PrisonerPoint >= WAYPT_COUNT) {
            Goal.PrisonerPoint = -1;
        }
        Goal.ShieldFlag = ini.Get_Int("Basic", "ShieldFlag", -1);
        ini.Get_String("Basic", "Choice", "", text, sizeof(text));
        if (sscanf(text, "%d,%d,%d", &Goal.ChoiceWhen, &Goal.ChoiceFlag[0], &Goal.ChoiceFlag[1]) != 3 || !Is_Flag(Goal.ChoiceWhen)
            || !Is_Flag(Goal.ChoiceFlag[0]) || !Is_Flag(Goal.ChoiceFlag[1])) {
            Goal.ChoiceWhen = -1;
        }
        Goal.Traitor = ini.Get_HousesType("Basic", "Traitor", HOUSE_NONE);
        ini.Get_String("Basic", "Choice1", "Yes", Goal.ChoiceButton[0], sizeof(Goal.ChoiceButton[0]));
        ini.Get_String("Basic", "Choice2", "No", Goal.ChoiceButton[1], sizeof(Goal.ChoiceButton[1]));
        ini.Get_TextBlock("Choice", Goal.ChoiceText, sizeof(Goal.ChoiceText));
        Translate_Block(Scen.ScenarioName, "Choice", Goal.ChoiceText, sizeof(Goal.ChoiceText));
        Break_Lines(Goal.ChoiceText);
    }
}

bool Campaign_Is_Own(void)
{
    if (Session.Type != GAME_NORMAL) {
        return (false);
    }
    Read_Goal();
    return (Goal.IsOwn);
}

bool Campaign_Is_Training(void)
{
    return (Campaign_Is_Own() && Goal.IsTraining);
}

static void Report(char const* text)
{
    Session.Messages.Add_Message(
        NULL, 0, text, PCOLOR_GREEN, TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW, Rule.MessageDelay * TICKS_PER_MINUTE);
}

// People have to reach a place.
static void Rescue_AI(void)
{
    static int shown = 0; // How many had arrived at the last report. Only for the message.

    if (Goal.RescuePoint == -1 || Scen.Waypoint[Goal.RescuePoint] == -1) {
        return;
    }
    COORDINATE const point = Cell_Coord(Scen.Waypoint[Goal.RescuePoint]);
    int alive = 0;
    int safe = 0;
    bool const open = Goal.RescueFlag < 0 || Scen.GlobalFlags[Goal.RescueFlag];
    for (int index = 0; index < Infantry.Count(); index++) {
        InfantryClass const* person = Infantry.Ptr(index);
        if ((person->Class->IsCivilian || Goal.RescueFlag >= 0) && person->Owner() == PlayerPtr->Class->House && person->Strength > 0) {
            alive++; // Also those who sit in a vehicle.
            safe += open && !person->IsInLimbo && Distance(person->Coord, point) <= Goal.RescueRadius * CELL_LEPTON_W;
        }
    }
    if (safe != shown) {
        if (safe > shown) {
            char text[64];
            snprintf(text, sizeof(text), Translated("Safe: %d of %d"), safe, Goal.RescueCount);
            Report(text);
        }
        shown = safe;
    }
    if (safe >= Goal.RescueCount) {
        PlayerPtr->Flag_To_Win();
    } else if (alive < Goal.RescueCount && Frame >= Goal.RescueUntil * TICKS_PER_MINUTE) {
        PlayerPtr->Flag_To_Lose();
    }
}

// Transport ships of the enemy must not reach their harbour. The state lies in the ships alone, so saved games need nothing more.
static void Convoy_AI(void)
{
    static int seen = 0; // Only for the messages.
    static int arrived = 0;
    static int last = 0;

    if (Goal.ConvoyPoint == -1 || Scen.Waypoint[Goal.ConvoyPoint] == -1) {
        return;
    }
    COORDINATE const harbour = Cell_Coord(Scen.Waypoint[Goal.ConvoyPoint]);
    int afloat = 0;
    int safe = 0;
    for (int index = 0; index < Vessels.Count(); index++) {
        VesselClass const* ship = Vessels.Ptr(index);
        if (*ship == VESSEL_TRANSPORT && !PlayerPtr->Is_Ally(ship->Owner()) && ship->Strength > 0) {
            afloat++;
            safe += Distance(ship->Coord, harbour) <= Goal.ConvoyRadius * CELL_LEPTON_W;
        }
    }
    if ((int)Frame != last + TICKS_PER_SECOND) { // The mission begins again, or a saved game goes on. Nothing has happened since then.
        seen = afloat;
        arrived = safe;
    }
    last = Frame;
    char text[80];
    if (afloat < seen) {
        snprintf(text, sizeof(text), Translated("Transport sunk. Still at sea: %d"), afloat - safe);
        Report(text);
    }
    if (safe > arrived) {
        snprintf(text, sizeof(text), Translated("Transports in the harbour: %d. Allowed: %d"), safe, Goal.ConvoyAllowed);
        Report(text);
    }
    seen = afloat;
    arrived = safe;
    if (safe > Goal.ConvoyAllowed) {
        PlayerPtr->Flag_To_Lose();
    } else if (afloat == safe && Frame >= Goal.ConvoyUntil * TICKS_PER_MINUTE) {
        PlayerPtr->Flag_To_Win();
    }
}

// The professor gives up when soldiers stand next to him and nobody protects him any more. Then he has to be brought to a place.
static void Prisoner_AI(void)
{
    if (Goal.PrisonerPoint == -1 || Scen.Waypoint[Goal.PrisonerPoint] == -1) {
        return;
    }
    InfantryClass* man = NULL;
    for (int index = 0; index < Infantry.Count(); index++) {
        if (*Infantry.Ptr(index) == INFANTRY_EINSTEIN && Infantry.Ptr(index)->Strength > 0) {
            man = Infantry.Ptr(index);
        }
    }
    if (man == NULL) {
        PlayerPtr->Flag_To_Lose();
        return;
    }
    if (man->IsInLimbo) {
        return; // He sits in a vehicle.
    }
    if (man->Owner() == PlayerPtr->Class->House) {
        if (Distance(man->Coord, Cell_Coord(Scen.Waypoint[Goal.PrisonerPoint])) <= Goal.PrisonerRadius * CELL_LEPTON_W) {
            PlayerPtr->Flag_To_Win();
        }
        return;
    }
    bool caught = false;
    for (int index = 0; index < Infantry.Count(); index++) {
        InfantryClass const* other = Infantry.Ptr(index);
        if (other->IsInLimbo || other->Strength <= 0 || !other->Is_Weapon_Equipped()) {
            continue;
        }
        int const distance = Distance(other->Coord, man->Coord);
        if (other->Owner() == PlayerPtr->Class->House) {
            caught |= distance <= 2 * CELL_LEPTON_W;
        } else if (!PlayerPtr->Is_Ally(other->Owner()) && distance <= 5 * CELL_LEPTON_W) {
            return;
        }
    }
    if (!caught) {
        return;
    }
    COORDINATE const place = man->Coord;
    int const strength = man->Strength;
    delete man;
    man = new InfantryClass(INFANTRY_EINSTEIN, PlayerPtr->Class->House);
    ScenarioInit++; // Nothing may keep him from standing where he stood.
    man->Unlimbo(place, DIR_S);
    ScenarioInit--;
    man->Strength = strength;
    Scen.Set_Global_To(Goal.PrisonerFlag, true);
    Report(Translated("The professor gives up. Bring him to the meeting point."));
}

// The player decides how the story goes on.
static void Choice_AI(void)
{
    // Tests: "1" or "2" answers, "ask" shows the question at once.
    char const* const wanted = Quick_Start_Is_Unattended() ? getenv("IRONSIGNAL_CHOICE") : NULL;
    bool const is_shown = wanted != NULL && strcmp(wanted, "ask") == 0;
    if (is_shown && Goal.ChoiceWhen != -1) {
        Scen.GlobalFlags[Goal.ChoiceWhen] = true;
    }
    if (Goal.ChoiceWhen == -1 || !Scen.GlobalFlags[Goal.ChoiceWhen] || Scen.GlobalFlags[Goal.ChoiceFlag[0]] || Scen.GlobalFlags[Goal.ChoiceFlag[1]]) {
        return;
    }
    int answer = 0;
    if (Quick_Start_Is_Unattended() && !is_shown) {
        answer = wanted != NULL && atoi(wanted) == 2;
    } else {
        Map.Help_Text(TXT_NONE);
        Set_Video_Cursor_Clip(false);
        Speak_Story(Scen.ScenarioName, "WAHL");
        Sheet_Next_Art("CHOICE");
        answer = WWMessageBox().Process(Goal.ChoiceText, Translated(Goal.ChoiceButton[0]), Translated(Goal.ChoiceButton[1]), NULL, true) == 1;
        Stop_Story();
        Set_Video_Cursor_Clip(true);
        Keyboard->Clear();
        Map.Flag_To_Redraw(true);
    }
    Scen.Set_Global_To(Goal.ChoiceFlag[answer], true);
    if (answer == 1 && Goal.Traitor != HOUSE_NONE) {
        PlayerPtr->Make_Enemy(Goal.Traitor);
    }
}

void Campaign_AI(void)
{
    Training_AI();
    if (Frame % TICKS_PER_SECOND != 0 || !Campaign_Is_Own() || PlayerPtr->IsToWin || PlayerPtr->IsToLose) {
        return;
    }
    Rescue_AI();
    Convoy_AI();
    Prisoner_AI();
    Choice_AI();
}

void Campaign_Shield_Used(HouseClass const* house)
{
    if (house == PlayerPtr && Campaign_Is_Own() && Goal.ShieldFlag != -1) {
        Scen.Set_Global_To(Goal.ShieldFlag, true);
    }
}

bool Campaign_Is_Prisoner(InfantryClass const* person)
{
    return (*person == INFANTRY_EINSTEIN && Campaign_Is_Own() && Goal.PrisonerPoint != -1);
}

// Tells the start page which mission was won, see lobby/js/progress.js. In the browser it listens at once, in the app it reads
// the file as soon as it is in front again.
static void Record_Victory(void)
{
    int const level = Scen.Difficulty == DIFF_EASY ? 0 : Scen.Difficulty == DIFF_HARD ? 2 : 1;
    char line[32];
    snprintf(line, sizeof(line), "%c%02d %d %d", tolower(Scen.ScenarioName[2]), Scen.Scenario, level, (int)(Frame / TICKS_PER_MINUTE));
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (Module.onMissionWon) Module.onMissionWon(UTF8ToString($0)); }, line);
#else
    FILE* const file = fopen(PathsClass::Concatenate_Paths(Paths.User_Path(), "progress.txt").c_str(), "a");
    if (file != NULL) {
        fprintf(file, "%s\n", line);
        fclose(file);
    }
#endif
}

bool Campaign_Next(void)
{
    bool is_over = false;
    char name[_MAX_FNAME + _MAX_EXT];
    char message[1000];

    if (!Quick_Start_Is_Unattended() && !Session.Play && !Goal.IsTraining) {
        Record_Victory();
    }
    snprintf(name, sizeof(name), "SC%c%02dEA.INI", Scen.ScenarioName[2], Scen.Scenario + 1);
    Read_Goal();
    char const* const ending = Goal.Ending[Goal.ChoiceWhen != -1 && Scen.GlobalFlags[Goal.ChoiceFlag[1]] ? 1 : 0];
    bool const more = CCFileClass(name).Is_Available();
    snprintf(message,
             sizeof(message),
             "%s%sMission accomplished: %s.\r\rTime: %d minutes\rOwn losses: %d units, %d buildings%s",
             ending,
             ending[0] != '\0' ? "\r\r" : "",
             Scen.Description,
             (int)(Frame / TICKS_PER_MINUTE),
             (int)PlayerPtr->UnitsLost,
             (int)PlayerPtr->BuildingsLost,
             more || ending[0] != '\0' ? "" : "\r\rThe next mission is still being built.");
    GamePalette.Set();
    Show_Mouse();
    if (ending[0] != '\0' && !Quick_Start_Is_Unattended()) {
        Speak_Story(Scen.ScenarioName, ending == Goal.Ending[1] ? "ENDE2" : "ENDE");
    }
    if (Quick_Start_Is_Unattended()) {
        // Nobody reads it.
    } else if (Sheet_Ready()) {
        Sheet sheet;
        snprintf(message, sizeof(message), Translated("Mission %d accomplished"), Scen.Scenario);
        sheet.Kicker = Goal.IsTraining ? Translated("Training finished") : message;
        sheet.Title = Scen.Description;
        sheet.Text = ending;
        sheet.Tone = SHEET_GOOD;
        sheet.IsWide = ending[0] != '\0';
        const bool is_other = ending == Goal.Ending[1];
        sheet.Art = ending[0] == '\0' ? Artwork_Of_Side("WIN") : Artwork_Of_Side(is_other ? "END2" : "END");
        const int numbers[3] = {(int)(Frame / TICKS_PER_MINUTE), (int)PlayerPtr->UnitsLost, (int)PlayerPtr->BuildingsLost};
        const char* const names[3] = {"Minutes", "Units lost", "Buildings lost"};
        for (int i = 0; i < 3; i++) {
            sheet.Facts.push_back(SheetFact{std::to_string(numbers[i]), Translated(names[i])});
        }
        sheet.Add(1, Translated(!more ? "Main menu" : Goal.IsTraining ? "Start the first mission" : "Next mission"), SheetRow::MAIN, true);
        if (more) {
            sheet.Add(2, Translated("Main menu"));
            sheet.Cancel = 2;
        }
        sheet.HasSettings = true;
        is_over = Sheet_Ask(sheet) == 2;
    } else {
        WWMessageBox().Process(message, Translated(more ? "Next mission" : "Main menu"));
    }
    Stop_Story();
    Hide_Mouse();
    if (more) {
        Scen.Set_Scenario_Name(name);
    }
    return (more && !is_over);
}

bool Battle_Report(SheetTone tone)
{
    Scene3D_Show(false);
    SeenPage.Clear(); // Otherwise words of the battle stay on the picture.
    HidPage.Clear();
    GamePalette.Set();
    Show_Mouse();
    Sheet sheet;
    char text[80];
    snprintf(text, sizeof(text), Translated("%s, %d minutes"), Scen.Description, (int)(Frame / TICKS_PER_MINUTE));
    sheet.Kicker = text;
    sheet.Title = Translated(tone == SHEET_GOOD ? "Victory" : tone == SHEET_BAD ? "Defeat" : "Draw");
    sheet.Tone = tone;
    sheet.IsWide = true;
    if (tone != SHEET_SIDE) {
        sheet.Art = Artwork_Of_Side(tone == SHEET_GOOD ? "WIN" : "LOSE");
    }
    sheet.Table.push_back(SheetLine{0, false, {Translated("Player"), Translated("Units destroyed"), Translated("Buildings destroyed"), Translated("Units lost"), Translated("Ore")}});
    for (int index = 0; index < Session.Players.Count() + Session.Options.AIPlayers && index < MAX_PLAYERS; index++) {
        HouseClass const* house = HouseClass::As_Pointer((HousesType)(HOUSE_MULTI1 + index));
        if (house == NULL) {
            continue;
        }
        int units = 0, buildings = 0;
        for (int other = 0; other < HOUSE_COUNT; other++) {
            units += other != house->Class->House ? house->UnitsKilled[other] : 0;
            buildings += other != house->Class->House ? house->BuildingsKilled[other] : 0;
        }
        const bool is_me = house == PlayerPtr && Session.Type == GAME_SKIRMISH;
        const std::string name = is_me ? Translated("You") : house->IniName[0] != '\0' ? house->IniName : Text_String(TXT_COMPUTER);
        sheet.Table.push_back(SheetLine{Bright_Color(house->RemapColor), house->IsDefeated != 0,
            {name, std::to_string(units), std::to_string(buildings), std::to_string(house->UnitsLost), std::to_string(house->HarvestedCredits)}});
    }
    if (Session.Type == GAME_SKIRMISH) {
        sheet.Add(1, Translated("Play again"));
        sheet.Add(2, Translated("Main menu"), SheetRow::MAIN);
    } else {
        sheet.Add(2, Translated("Continue"), SheetRow::MAIN, true);
    }
    sheet.Cancel = 2;
    sheet.HasSettings = true;
    const bool again = Sheet_Ask(sheet) == 1;
    Hide_Mouse();
    return (again);
}

PlayerColorType Side_Color(HousesType house)
{
    if (house == HOUSE_GOOD) {
        return (PCOLOR_GREEN); // Allied settlers of the campaign.
    }
    if (house == HOUSE_UKRAINE && toupper(Scen.ScenarioName[2]) == 'U') {
        return (PCOLOR_GOLD); // Krail's own troops, when the player leads the Regime himself.
    }
    return (house == HOUSE_USSR || house == HOUSE_UKRAINE || house == HOUSE_BAD ? PCOLOR_RED : PCOLOR_LTBLUE);
}
