// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "wsrelay.h"
#include "wspudp.h"
#include "netguard.h"
#include "debugstring.h"
#include "internet.h"
#include <chrono>
#include <random>
#include <stdio.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/websocket.h>
#elif !defined _WIN32
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#endif

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

NetConfigType NetConfig;

#ifdef NETWORKING

enum
{
    CONNECT_TIMEOUT = 15000,         // Milliseconds until we are in the room or give up.
    MAX_OUT_BYTES = 128 * 1024,      // Above this, packets are dropped. The connection layer sends them again.
    MAX_IN_PACKETS = 1024,
    RESUME_TIME = 45000,             // The server keeps our place that long.
    RESUME_RETRY = 1500,
    HEAR_TIME = 2000,                // After coming back, the others are named within this time.
    MAX_CONTROLS = 256,
    SILENCE = 10000,                 // Players in a match talk all the time. After this the line must be dead.
};

static unsigned int Now(void)
{
    return ((unsigned int)std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch())
                .count());
}

WinsockInterfaceClass* Create_Packet_Transport(void)
{
    if (NetConfig.RelayUrl[0] != '\0') {
        RelayInterfaceClass* relay = new RelayInterfaceClass;
        relay->Connect(NetConfig.RelayUrl, NetConfig.RoomCode, NetConfig.RoomTitle, NetConfig.IsRoomPublic);
        return (relay);
    }

    UDPInterfaceClass* udp = new UDPInterfaceClass;
    udp->Set_Port(NetConfig.LanPort);
    for (size_t index = 0; index < NetConfig.LanPeers.size(); index++) {
        udp->Add_Peer(NetConfig.LanPeers[index].c_str());
    }
    return (udp);
}

RelayInterfaceClass::RelayInterfaceClass(void)
    : State(RELAY_IDLE)
    , IsRoomPublic(false)
    , Number(0)
    , Deadline(0)
    , IsMatch(false)
    , IsResuming(false)
    , IsListening(false)
    , HeardDeadline(0)
    , ResumeDeadline(0)
    , RetryTime(0)
    , LastData(0)
#ifdef __EMSCRIPTEN__
    , Handle(0)
#endif
{
    memset(IsPresent, 0, sizeof(IsPresent));
    memset(IsHeard, 0, sizeof(IsHeard));
    memset(AwayUntil, 0, sizeof(AwayUntil));
}

RelayInterfaceClass::~RelayInterfaceClass(void)
{
    Disconnect();
    Discard_In_Buffers();
}

void RelayInterfaceClass::Fail(char const* reason)
{
    if (State != RELAY_FAILED) {
        DBG_LOG("Relay: %s", reason);
        Disconnect();
        unsigned int const now = Now();
        if (IsMatch && Verdict.empty()) {
            if (!IsResuming) {
                IsResuming = true;
                IsListening = false;
                ResumeDeadline = now + RESUME_TIME;
                RetryTime = now;
            } else {
                RetryTime = now + RESUME_RETRY;
            }
            if ((int)(ResumeDeadline - now) > 0) {
                return; // Poll_Resume tries again.
            }
        }
        IsResuming = false;
        Error = reason;
        State = RELAY_FAILED;
        memset(IsPresent, 0, sizeof(IsPresent));
    }
}

bool RelayInterfaceClass::Open_Socket(SOCKET)
{
    return (State == RELAY_ONLINE);
}

void RelayInterfaceClass::Close_Socket(void)
{
}

bool RelayInterfaceClass::Start_Listening(void)
{
    return (State == RELAY_ONLINE);
}

void RelayInterfaceClass::Stop_Listening(void)
{
}

/*
** The address of a player is his number in the room. The bytes are placed where the UDP transport has the IP
** address, so that the address class works for both.
*/
int RelayInterfaceClass::Address_Number(void const* address)
{
    unsigned char const* bytes = (unsigned char const*)address;
    return (bytes[4] == 'R' && bytes[5] == 'L' && bytes[6] == 'Y' ? bytes[7] : 0);
}

bool RelayInterfaceClass::Is_Peer_Lost(void const* address)
{
    return (!IsResuming && (State != RELAY_ONLINE || !IsPresent[Address_Number(address)]));
}

int RelayInterfaceClass::Seconds_To_Wait(void)
{
    unsigned int const now = Now();
    int longest = IsResuming ? (int)(ResumeDeadline - now) : 0;
    for (int number = 1; number < 256; number++) {
        if (IsPresent[number] && AwayUntil[number] != 0 && (int)(AwayUntil[number] - now) > longest) {
            longest = (int)(AwayUntil[number] - now);
        }
    }
    return (longest > 0 ? (longest + 999) / 1000 : 0);
}

void RelayInterfaceClass::Send_Control(std::vector<uint8_t> const& message)
{
    if (!IsMatch) {
        return;
    }
    if (State == RELAY_ONLINE) {
        Send_Message(message);
    } else if (IsResuming && Controls.size() < MAX_CONTROLS) {
        Controls.push_back(message);
    }
}

/*
** Tries to get back into the match, and forgets players who have left while we were away.
*/
void RelayInterfaceClass::Poll_Resume(void)
{
    unsigned int const now = Now();

    if (IsResuming && State == RELAY_IDLE && (int)(now - RetryTime) >= 0) {
        Deadline = now + CONNECT_TIMEOUT;
        Open_Connection();
    }
    if (IsMatch && Verdict.empty() && State == RELAY_ONLINE && LastData != 0 && (int)(now - LastData) > SILENCE) {
        /*
        ** A phone that changes its network does not always notice that the old connection is dead. If it is
        ** the others who are silent, a new connection does no harm.
        */
        bool is_expected = false;
        for (int number = 1; number < 256; number++) {
            is_expected = is_expected || (IsPresent[number] && AwayUntil[number] == 0);
        }
        if (is_expected) {
            Fail("Nothing arrives any more.");
        }
        LastData = 0;
    }
    if (IsListening && (int)(now - HeardDeadline) >= 0) {
        IsListening = false;
        memcpy(IsPresent, IsHeard, sizeof(IsPresent));
    }
}

void RelayInterfaceClass::WriteTo(void* buffer, int buffer_len, void* address)
{
    int const number = Address_Number(address);
    if (number != 0) {
        Send_Payload(number, buffer, buffer_len);
    }
}

void RelayInterfaceClass::Broadcast(void* buffer, int buffer_len)
{
    Send_Payload(0, buffer, buffer_len);
}

void RelayInterfaceClass::Send_Payload(int number, void const* buffer, int length)
{
    if (State != RELAY_ONLINE || length <= 0 || length > RELAY_MAX_PAYLOAD) {
        return;
    }
    std::vector<uint8_t> message;
    message.reserve(length + 2);
    message.push_back(RELAY_DATA);
    message.push_back((uint8_t)number);
    message.insert(message.end(), (uint8_t const*)buffer, (uint8_t const*)buffer + length);
    Send_Message(message);
}

void RelayInterfaceClass::Handle_Message(std::vector<uint8_t> const& message)
{
    if (message.empty()) {
        return;
    }

    if (State == RELAY_ENTERING) {
        RelayWelcomeType welcome;
        if (Relay_Parse_Welcome(message, welcome)) {
            Number = welcome.Number;
            RoomCode = welcome.Code;
            State = RELAY_ONLINE;
            LastData = 0;
            if (IsResuming) {
                IsResuming = false;
                IsListening = true;
                HeardDeadline = Now() + HEAR_TIME;
                memset(IsHeard, 0, sizeof(IsHeard));
                memset(AwayUntil, 0, sizeof(AwayUntil));
                std::vector<std::vector<uint8_t>> waiting;
                waiting.swap(Controls);
                for (size_t index = 0; index < waiting.size(); index++) {
                    Send_Message(waiting[index]);
                }
            }
            IsMatch = RoomCode.compare(0, 2, "m_") == 0;
            DBG_LOG("Relay: entered room %s as number %d", RoomCode.c_str(), Number);
        } else if (message[0] == RELAY_REFUSED && message.size() > 2) {
            std::string text(message.begin() + 2, message.end());
            text += '\0';
            Net_Clean_Text(&text[0], text.size());
            IsMatch = false; // It makes no sense to ask again.
            Fail(("The relay refused: " + std::string(text.c_str())).c_str());
        } else {
            Fail("The relay speaks a different protocol version.");
        }
        return;
    }

    switch (message[0]) {
    case RELAY_JOINED:
        if (message.size() == 2) {
            IsPresent[message[1]] = true;
            IsHeard[message[1]] = true;
            AwayUntil[message[1]] = 0;
        }
        break;

    case RELAY_LEFT:
        if (message.size() == 2) {
            IsPresent[message[1]] = false;
            IsHeard[message[1]] = false;
            AwayUntil[message[1]] = 0;
        }
        break;

    case RELAY_AWAY:
        if (message.size() == 3) {
            IsHeard[message[1]] = true;
            AwayUntil[message[1]] = (Now() + message[2] * 1000u) | 1;
        }
        break;

    case RELAY_BACK:
        if (message.size() == 2) {
            IsHeard[message[1]] = true;
            AwayUntil[message[1]] = 0;
        }
        break;

    case RELAY_VERDICT:
        Verdict.assign(message.begin() + 1, message.end());
        break;

    case RELAY_DATA: {
        LastData = Now() | 1;
        size_t const length = message.size() - (message.size() < 2 ? message.size() : 2);
        if (length == 0 || length > RELAY_MAX_PAYLOAD || message[1] == 0) {
            NetCounters.BadLength++;
        } else if (InBuffers.Count() >= MAX_IN_PACKETS) {
            NetCounters.Overflow++;
        } else {
            WinsockBufferType* packet = new WinsockBufferType;
            memset(packet->Address, 0, sizeof(packet->Address));
            packet->Address[4] = 'R';
            packet->Address[5] = 'L';
            packet->Address[6] = 'Y';
            packet->Address[7] = message[1];
            packet->IsBroadcast = false;
            packet->BufferLen = (int)length;
            memcpy(packet->Buffer, &message[2], length);
            InBuffers.Add(packet);
        }
        break;
    }

    default:
        break;
    }
}

#if !defined _WIN32 || defined SDL_BUILD
int RelayInterfaceClass::Message_Handler(void)
{
    Poll();
    return (0);
}
#endif

void RelayInterfaceClass::On_Open(void)
{
    std::vector<uint8_t> const hello = Relay_Make_Hello(
        (EntryCode.empty() ? RELAY_FLAG_CREATE : RELAY_FLAG_RESUME) | (IsRoomPublic ? RELAY_FLAG_PUBLIC : 0),
        EntryCode,
        RoomTitle);
    State = RELAY_ENTERING;
    Send_Message(hello);
}

void RelayInterfaceClass::On_Message(void const* data, size_t length)
{
    if (length > WS_MAX_MESSAGE || (State != RELAY_ENTERING && State != RELAY_ONLINE)) {
        return;
    }
    Handle_Message(std::vector<uint8_t>((uint8_t const*)data, (uint8_t const*)data + length));
}

void RelayInterfaceClass::On_Close(char const* reason)
{
    if (State != RELAY_IDLE) {
        Fail(reason);
    }
}

bool RelayInterfaceClass::Connect(char const* url, char const* code, char const* title, bool is_public)
{
    Disconnect();
    Error.clear();
    Verdict.clear();
    Controls.clear();
    IsMatch = false;
    IsResuming = false;
    Address = url;
    EntryCode = code;
    RoomCode = code;
    RoomTitle = title;
    IsRoomPublic = is_public;
    Deadline = Now() + CONNECT_TIMEOUT;
    return (Open_Connection());
}

#ifdef __EMSCRIPTEN__

/*
** Browser: the WebSocket API does all the work. The callbacks run while the game sleeps in Asyncify.
*/
static EM_BOOL Web_Open(int, EmscriptenWebSocketOpenEvent const*, void* relay)
{
    ((RelayInterfaceClass*)relay)->On_Open();
    return (EM_TRUE);
}

static EM_BOOL Web_Message(int, EmscriptenWebSocketMessageEvent const* event, void* relay)
{
    if (!event->isText) {
        ((RelayInterfaceClass*)relay)->On_Message(event->data, event->numBytes);
    }
    return (EM_TRUE);
}

static EM_BOOL Web_Error(int, EmscriptenWebSocketErrorEvent const*, void* relay)
{
    ((RelayInterfaceClass*)relay)->On_Close("The relay can not be reached.");
    return (EM_TRUE);
}

static EM_BOOL Web_Close(int, EmscriptenWebSocketCloseEvent const*, void* relay)
{
    ((RelayInterfaceClass*)relay)->On_Close("The relay closed the connection.");
    return (EM_TRUE);
}

bool RelayInterfaceClass::Open_Connection(void)
{
    WSUrlType parsed;

    if (!WS_Parse_Url(Address.c_str(), parsed)) {
        Fail("The relay address is not valid.");
        return (false);
    }

    EmscriptenWebSocketCreateAttributes attributes;
    emscripten_websocket_init_create_attributes(&attributes);
    attributes.url = Address.c_str();
    attributes.protocols = NULL;
    attributes.createOnMainThread = EM_TRUE;
    Handle = emscripten_websocket_new(&attributes);
    if (Handle <= 0) {
        Handle = 0;
        Fail("The browser refused the relay address. A page from https needs a wss:// relay.");
        return (false);
    }
    State = RELAY_CONNECTING;
    emscripten_websocket_set_onopen_callback(Handle, this, Web_Open);
    emscripten_websocket_set_onmessage_callback(Handle, this, Web_Message);
    emscripten_websocket_set_onerror_callback(Handle, this, Web_Error);
    emscripten_websocket_set_onclose_callback(Handle, this, Web_Close);
    return (true);
}

void RelayInterfaceClass::Disconnect(void)
{
    if (Handle != 0) {
        emscripten_websocket_set_onopen_callback(Handle, NULL, NULL);
        emscripten_websocket_set_onmessage_callback(Handle, NULL, NULL);
        emscripten_websocket_set_onerror_callback(Handle, NULL, NULL);
        emscripten_websocket_set_onclose_callback(Handle, NULL, NULL);
        emscripten_websocket_close(Handle, 1000, "");
        emscripten_websocket_delete(Handle);
        Handle = 0;
    }
    State = RELAY_IDLE;
}

void RelayInterfaceClass::Send_Message(std::vector<uint8_t> const& message)
{
    size_t waiting = 0;
    emscripten_websocket_get_buffered_amount(Handle, &waiting);
    if (waiting < MAX_OUT_BYTES) {
        emscripten_websocket_send_binary(Handle, (void*)&message[0], message.size());
    }
}

void RelayInterfaceClass::Flush(void)
{
}

void RelayInterfaceClass::Poll(void)
{
    /*
    ** Several loops in the game wait for the network without sleeping. Packets only arrive while the browser has
    ** control, so hand it over from time to time.
    */
    static double last_yield = 0;
    double const now = emscripten_get_now();
    if (now - last_yield > 8) {
        emscripten_sleep(0);
        last_yield = emscripten_get_now();
    }
    Poll_Resume();
    if (State != RELAY_IDLE && State != RELAY_ONLINE && State != RELAY_FAILED && (int)(Now() - Deadline) > 0) {
        Fail("The relay does not answer.");
    }
}

#else // __EMSCRIPTEN__

bool RelayInterfaceClass::Open_Connection(void)
{
    if (!WS_Parse_Url(Address.c_str(), Url)) {
        Fail("The relay address is not valid.");
        return (false);
    }
    if (Url.IsSecure) {
        Fail("This client can not use wss://. Ask for the relay's ws:// address.");
        return (false);
    }
    if (!Init()) {
        Fail("The network is not available.");
        return (false);
    }

    std::random_device random;
    uint8_t nonce[16];
    for (size_t index = 0; index < sizeof(nonce); index++) {
        nonce[index] = (uint8_t)random();
    }
    /*
    ** Any 24 characters that are base64 for 16 bytes will do.
    */
    static char const digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    Key.clear();
    for (int index = 0; index < 21; index++) {
        Key += digits[(nonce[index & 15] + index * 7) & 63];
    }
    Key += "A==";

    struct addrinfo hints;
    struct addrinfo* list = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(Url.Host.c_str(), Url.Port.c_str(), &hints, &list) != 0 || list == NULL) {
        Fail("The relay's name can not be resolved.");
        return (false);
    }

    /*
    ** The connection is made in the background. Only an address family that this machine does not have is skipped.
    */
    for (struct addrinfo* entry = list; entry != NULL && Socket == INVALID_SOCKET; entry = entry->ai_next) {
        SOCKET const fd = socket(entry->ai_family, SOCK_STREAM, 0);
        if (fd == INVALID_SOCKET) {
            continue;
        }
#ifdef _WIN32
        u_long opt = 1;
#else
        int opt = 1;
#endif
        ioctlsocket(fd, FIONBIO, &opt);
        int yes = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (char*)&yes, sizeof(yes));
#ifdef SO_NOSIGPIPE
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, (char*)&yes, sizeof(yes));
#endif
        if (::connect(fd, entry->ai_addr, (socklen_t)entry->ai_addrlen) == 0 || LastSocketError == WSAEINPROGRESS
            || LastSocketError == WSAEWOULDBLOCK) {
            Socket = fd;
        } else {
            closesocket(fd);
        }
    }
    freeaddrinfo(list);
    if (Socket == INVALID_SOCKET) {
        Fail("The relay can not be reached.");
        return (false);
    }

    std::string const request = WS_Handshake_Request(Url, Key);
    OutBytes.assign(request.begin(), request.end());
    Response.clear();
    Reader.Reset();
    State = RELAY_CONNECTING;
    return (true);
}

void RelayInterfaceClass::Disconnect(void)
{
    if (Socket != INVALID_SOCKET) {
        if (State == RELAY_ONLINE || State == RELAY_ENTERING) {
            uint8_t const code[2] = {1000 >> 8, 1000 & 255};
            WS_Append_Frame(OutBytes, WS_OP_CLOSE, code, sizeof(code), 0);
            Flush();
        }
        closesocket(Socket);
        Socket = INVALID_SOCKET;
    }
    OutBytes.clear();
    State = RELAY_IDLE;
}

void RelayInterfaceClass::Send_Message(std::vector<uint8_t> const& message)
{
    static std::minstd_rand mask(std::random_device{}());

    if (OutBytes.size() < MAX_OUT_BYTES) {
        WS_Append_Frame(OutBytes, WS_OP_BINARY, &message[0], message.size(), (uint32_t)mask());
        Flush();
    }
}

void RelayInterfaceClass::Flush(void)
{
    size_t done = 0;
    while (done < OutBytes.size()) {
        int const count = (int)send(Socket, (char const*)&OutBytes[done], (int)(OutBytes.size() - done), MSG_NOSIGNAL);
        if (count <= 0) {
            break; // A broken connection shows up when reading.
        }
        done += count;
    }
    OutBytes.erase(OutBytes.begin(), OutBytes.begin() + done);
}

void RelayInterfaceClass::Poll(void)
{
    Poll_Resume();
    if (State == RELAY_IDLE || State == RELAY_FAILED) {
        return;
    }

    if (State != RELAY_ONLINE && (int)(Now() - Deadline) > 0) {
        Fail("The relay does not answer.");
        return;
    }

    if (State == RELAY_CONNECTING) {
        fd_set ready;
        struct timeval tv = {0, 0};
        FD_ZERO(&ready);
        FD_SET(Socket, &ready);
        if (select((int)Socket + 1, NULL, &ready, NULL, &tv) <= 0) {
            return;
        }
        int error = 0;
        socklen_t size = sizeof(error);
        getsockopt(Socket, SOL_SOCKET, SO_ERROR, (char*)&error, &size);
        if (error != 0) {
            Fail("The relay can not be reached.");
            return;
        }
        State = RELAY_HANDSHAKE;
    }

    Flush();

    /*
    ** Leave data in the socket while the game does not read its packets. TCP will slow down the sender.
    */
    while (InBuffers.Count() < MAX_IN_PACKETS / 2) {
        char data[4096];
        int const count = (int)recv(Socket, data, sizeof(data), 0);
        if (count == 0) {
            Fail("The relay closed the connection.");
            return;
        }
        if (count < 0) {
            if (LastSocketError != WSAEWOULDBLOCK && LastSocketError != WSAEINTR) {
                Fail("The connection to the relay is broken.");
            }
            return;
        }

        bool is_ok = true;
        if (State == RELAY_HANDSHAKE) {
            Response.append(data, count);
            int const length = WS_Check_Handshake(Response.data(), Response.size(), Key);
            if (length < 0) {
                Fail("There is no Iron Signal relay at this address.");
                return;
            }
            if (length == 0) {
                continue;
            }
            On_Open();
            is_ok = Reader.Feed(Response.data() + length, Response.size() - length);
            Response.clear();
        } else {
            is_ok = Reader.Feed(data, count);
        }

        int opcode;
        std::vector<uint8_t> message;
        while (Reader.Next(opcode, message)) {
            if (opcode == WS_OP_PING) {
                WS_Append_Frame(OutBytes, WS_OP_PONG, message.empty() ? NULL : &message[0], message.size(), 0);
                Flush();
            } else if (opcode == WS_OP_CLOSE) {
                Fail("The relay closed the connection.");
                return;
            } else if (opcode == WS_OP_BINARY) {
                Handle_Message(message);
                if (State == RELAY_FAILED) {
                    return;
                }
            }
        }
        if (!is_ok) {
            Fail("The relay sent invalid data.");
            return;
        }
    }
}

#endif // __EMSCRIPTEN__

#endif // NETWORKING
