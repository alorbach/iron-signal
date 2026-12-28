// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Packet transport through an Iron Signal relay (WebSocket). It takes the place of the UDP transport below the
// connection manager. A room on the relay behaves like a private LAN: a broadcast reaches everybody in the room
// and the room number of a player takes the place of his network address.
//
// Native clients speak ws:// only. TLS is up to a reverse proxy in front of the relay; browsers can use wss://.
#ifndef WSRELAY_H
#define WSRELAY_H

#include "wsproto.h"
#include "wsframe.h"

struct NetConfigType
{
    char RelayUrl[256];  // Empty = LAN.
    char RoomCode[RELAY_MAX_CODE + 1]; // Empty = create a new room.
    char RoomTitle[RELAY_MAX_TITLE + 1];
    bool IsRoomPublic;   // List a new room in the relay's lobby list.
    unsigned short LanPort; // 0 = default port.
    std::vector<std::string> LanPeers; // More "address:port" targets for LAN broadcasts.
};
extern NetConfigType NetConfig;

// Creates the transport that NetConfig asks for.
WinsockInterfaceClass* Create_Packet_Transport(void);

class RelayInterfaceClass : public WinsockInterfaceClass
{
public:
    enum RelayStateType
    {
        RELAY_IDLE,
        RELAY_CONNECTING, // TCP connection is being made.
        RELAY_HANDSHAKE,  // Waiting for the HTTP response.
        RELAY_ENTERING,   // Waiting for the relay to accept us into the room.
        RELAY_ONLINE,
        RELAY_FAILED,
    };

    RelayInterfaceClass(void);
    virtual ~RelayInterfaceClass(void);

    // Starts to connect. Call Message_Handler until the state is RELAY_ONLINE or RELAY_FAILED.
    bool Connect(char const* url, char const* code, char const* title, bool is_public);
    void Disconnect(void);

    RelayStateType Get_State(void) const
    {
        return (State);
    }
    char const* Get_Room_Code(void) const
    {
        return (RoomCode.c_str());
    }
    char const* Get_Error(void) const
    {
        return (Error.c_str());
    }
    int Get_Number(void) const
    {
        return (Number);
    }

    virtual bool Open_Socket(SOCKET socketnum);
    virtual void Close_Socket(void);
    virtual bool Start_Listening(void);
    virtual void Stop_Listening(void);
    virtual void WriteTo(void* buffer, int buffer_len, void* address);
    virtual void Broadcast(void* buffer, int buffer_len);
#if defined _WIN32 && !defined SDL_BUILD
    virtual int Message_Handler(HWND, UINT, UINT, LONG)
    {
        Poll();
        return (1);
    }
#else
    virtual int Message_Handler(void);
#endif
    virtual bool Is_Peer_Lost(void const* address);
    virtual int Seconds_To_Wait(void);

    // Is this a match that the server counts?
    bool Is_Match(void) const
    {
        return (IsMatch);
    }

    // For CHECK, RESULT and QUIT. They are kept while the connection is lost.
    void Send_Control(std::vector<uint8_t> const& message);

    // The server's verdict as JSON. Empty until it has arrived.
    char const* Get_Verdict(void) const
    {
        return (Verdict.c_str());
    }

    // The number of the player behind an address of this transport, 0 = not one of ours.
    static int Address_Number(void const* address);

    virtual ProtocolEnum Get_Protocol(void)
    {
        return (PROTOCOL_RELAY);
    };

    // Called by the browser glue.
    void On_Open(void);
    void On_Message(void const* data, size_t length);
    void On_Close(char const* reason);

private:
    bool Open_Connection(void);
    void Poll(void);
    void Poll_Resume(void);
    void Fail(char const* reason);
    void Send_Payload(int number, void const* buffer, int length);
    void Send_Message(std::vector<uint8_t> const& message);
    void Flush(void);
    void Handle_Message(std::vector<uint8_t> const& message);

    RelayStateType State;
    std::string Error;
    std::string RoomCode;
    std::string RoomTitle;
    bool IsRoomPublic;
    int Number;
    bool IsPresent[256]; // Who is in the room?
    unsigned int Deadline;

    /*
    ** A lost connection to a match is made again with the same ticket. The game only sees that no packets arrive.
    */
    std::string Address;
    std::string EntryCode; // The code or ticket that we came in with.
    std::string Verdict;
    bool IsMatch;
    bool IsResuming;             // The connection is lost and we try to get it back.
    bool IsHeard[256];           // Who has been named since we came back?
    bool IsListening;            // IsHeard is being filled.
    unsigned int HeardDeadline;
    unsigned int ResumeDeadline; // The server gives our place away then.
    unsigned int RetryTime;
    unsigned int LastData;       // When did the last packet of another player arrive on this connection? 0 = none yet.
    unsigned int AwayUntil[256]; // For players who have lost their connection, otherwise 0.
    std::vector<std::vector<uint8_t>> Controls;

#ifdef __EMSCRIPTEN__
    int Handle;
#else
    WSUrlType Url;
    std::string Key;
    std::string Response;
    std::vector<uint8_t> OutBytes;
    WSReaderClass Reader;
#endif
};

#endif
