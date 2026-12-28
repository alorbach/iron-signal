// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "function.h"
#include "relaydlg.h"
#include "netauto.h"
#include "netsafe.h"
#include "wsrelay.h"
#include "wspudp.h"
#include "edit.h"
#include "msgbox.h"
#include "textbtn.h"
#include "common/framelimit.h"
#include "common/paths.h"

static char const* const SECTION = "MultiPlayer";

static void Load_Settings(void)
{
    INIClass ini;
    CDFileClass file(CONFIG_FILE_NAME);

    if (NetConfig.RelayUrl[0] == '\0' && ini.Load(file)) {
        ini.Get_String(SECTION, "Relay", "ws://127.0.0.1:8765", NetConfig.RelayUrl, sizeof(NetConfig.RelayUrl));
    }
}

static void Save_Settings(void)
{
    INIClass ini;
    CDFileClass file(CONFIG_FILE_NAME);

    if (ini.Load(file)) {
        ini.Put_String(SECTION, "Relay", NetConfig.RelayUrl);
        ini.Save(file);
    }
}

bool Relay_Dialog(void)
{
    int const w = 220 * RESFACTOR;
    int const h = 100 * RESFACTOR;
    int const x = (320 * RESFACTOR - w) / 2;
    int const y = (200 * RESFACTOR - h) / 2;
    int const margin = 18 * RESFACTOR;
    int const line = 9 * RESFACTOR;
    int const button_w = 56 * RESFACTOR;

    enum
    {
        BUTTON_URL = 100,
        BUTTON_CODE,
        BUTTON_CREATE,
        BUTTON_JOIN,
        BUTTON_CANCEL,
    };

    Load_Settings();

    char url[sizeof(NetConfig.RelayUrl)];
    char code[sizeof(NetConfig.RoomCode)];
    strcpy(url, NetConfig.RelayUrl);
    strcpy(code, NetConfig.RoomCode);

    TextPrintType const style = TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW;
    EditClass urledit(BUTTON_URL, url, 100, style, x + margin, y + 31 * RESFACTOR, w - 2 * margin, line);
    EditClass codeedit(BUTTON_CODE,
                       code,
                       12,
                       style,
                       x + margin,
                       y + 55 * RESFACTOR,
                       button_w * 2,
                       line,
                       (EditClass::EditStyle)(EditClass::ALPHANUMERIC | EditClass::UPPERCASE));
    int const button_y = y + h - 24 * RESFACTOR;
    int const gap = (w - 2 * margin - 3 * button_w) / 2;
    TextButtonClass createbtn(BUTTON_CREATE, "New room", TPF_BUTTON, x + margin, button_y, button_w, line);
    TextButtonClass joinbtn(BUTTON_JOIN, "Join room", TPF_BUTTON, x + margin + button_w + gap, button_y, button_w, line);
    TextButtonClass cancelbtn(
        BUTTON_CANCEL, TXT_CANCEL, TPF_BUTTON, x + margin + 2 * (button_w + gap), button_y, button_w, line);

    ControlClass* commands = &createbtn;
    joinbtn.Add_Tail(*commands);
    cancelbtn.Add_Tail(*commands);
    urledit.Add_Tail(*commands);
    codeedit.Add_Tail(*commands);

    Set_Logic_Page(SeenBuff);
    Keyboard->Clear();

    bool is_dirty = true;
    while (true) {
        if (AllSurfaces.SurfacesRestored) {
            AllSurfaces.SurfacesRestored = false;
            is_dirty = true;
        }
        Call_Back();
        if (is_dirty) {
            is_dirty = false;
            Hide_Mouse();
            Load_Title_Page(true);
            CCPalette.Set();
            Dialog_Box(x, y, w, h);
            Draw_Caption(TXT_NETWORK, x, y, w);
            Fancy_Text_Print(
                "Relay address", x + margin, y + 22 * RESFACTOR, GadgetClass::Get_Color_Scheme(), TBLACK, TPF_TEXT);
            Fancy_Text_Print("Invite code (to join a room)",
                             x + margin,
                             y + 46 * RESFACTOR,
                             GadgetClass::Get_Color_Scheme(),
                             TBLACK,
                             TPF_TEXT);
            commands->Flag_List_To_Redraw();
            Show_Mouse();
        }

        KeyNumType const input = commands->Input();
        bool const is_join = input == (BUTTON_JOIN | KN_BUTTON);
        if (input == KN_ESC || input == (BUTTON_CANCEL | KN_BUTTON)) {
            return (false);
        }
        if (is_join || input == (BUTTON_CREATE | KN_BUTTON)) {
            WSUrlType parts;
            if (!WS_Parse_Url(url, parts)) {
                WWMessageBox().Process("The address has to look like ws://name:8765");
                is_dirty = true;
            } else if (is_join && code[0] == '\0') {
                WWMessageBox().Process("Please enter the invite code.");
                is_dirty = true;
            } else {
                strcpy(NetConfig.RelayUrl, url);
                strcpy(NetConfig.RoomCode, is_join ? code : "");
                Save_Settings();
                return (true);
            }
        }
        Frame_Limiter();
    }
}

WinsockInterfaceClass* Net_Open_Transport(void)
{
    WinsockInterfaceClass* transport = Create_Packet_Transport();
    if (transport == NULL || transport->Get_Protocol() != PROTOCOL_RELAY) {
        return (transport);
    }

    RelayInterfaceClass* relay = (RelayInterfaceClass*)transport;
    while (relay->Get_State() != RelayInterfaceClass::RELAY_ONLINE
           && relay->Get_State() != RelayInterfaceClass::RELAY_FAILED) {
        relay->Message_Handler();
        Call_Back();
        if (Keyboard->Check() && Keyboard->Get() == KN_ESC) {
            delete relay;
            return (NULL);
        }
        Frame_Limiter();
    }

    if (relay->Get_State() == RelayInterfaceClass::RELAY_FAILED) {
        char text[200];
        snprintf(text, sizeof(text), "No connection to the relay. %s", relay->Get_Error());
        Net_Log("RELAY failed: %s", relay->Get_Error());
        delete relay;
        Net_Auto_Finish("NORELAY", 6);
        WWMessageBox().Process(text);
        return (NULL);
    }

    Net_Log("ROOM %s number=%d", relay->Get_Room_Code(), relay->Get_Number());
    if (NetConfig.RoomCode[0] == '\0' && !Net_Auto_Is_Active()) {
        char text[200];
        snprintf(text, sizeof(text), "Your invite code is %s. Give it to the other players.", relay->Get_Room_Code());
        WWMessageBox().Process(text);
    }
    return (transport);
}
