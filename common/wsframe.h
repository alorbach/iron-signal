// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// The parts of RFC 6455 (WebSocket) that a client needs, plus the messages of the Iron Signal relay.
// No sockets in here, only bytes in and bytes out.
#ifndef WSFRAME_H
#define WSFRAME_H

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

enum
{
    WS_OP_CONTINUE = 0,
    WS_OP_TEXT = 1,
    WS_OP_BINARY = 2,
    WS_OP_CLOSE = 8,
    WS_OP_PING = 9,
    WS_OP_PONG = 10,

    WS_MAX_MESSAGE = 4096, // The relay never sends more than this.
    WS_MAX_HANDSHAKE = 8192,
};

struct WSUrlType
{
    bool IsSecure;
    std::string Host;
    std::string Port;
    std::string Path;
};

// Accepts "ws://host[:port][/path]" and "wss://...". IPv6 addresses need square brackets.
bool WS_Parse_Url(char const* url, WSUrlType& result);

// Sec-WebSocket-Accept value that belongs to a key.
std::string WS_Accept_Key(std::string const& key);

std::string WS_Handshake_Request(WSUrlType const& url, std::string const& key);

// Returns the length of the response header, 0 if more data is needed, -1 if the server refused.
int WS_Check_Handshake(char const* data, size_t length, std::string const& key);

// Appends one masked client frame.
void WS_Append_Frame(std::vector<uint8_t>& out, int opcode, void const* data, size_t length, uint32_t mask);

// Reassembles messages from server frames.
class WSReaderClass
{
public:
    WSReaderClass(void);
    void Reset(void);

    // Returns false when the server breaks the protocol. The connection has to be closed then.
    bool Feed(void const* data, size_t length);

    // Fetches the next complete message. Control frames are returned like messages.
    bool Next(int& opcode, std::vector<uint8_t>& message);

private:
    struct MessageType
    {
        int Opcode;
        std::vector<uint8_t> Data;
    };
    bool Parse(void);

    std::vector<uint8_t> Buffer;
    std::vector<uint8_t> Partial;
    int PartialOpcode; // -1 = no fragmented message is open.
    bool IsBroken;
    std::vector<MessageType> Ready;
};

/*
** Relay protocol, version 1. Every WebSocket message is binary and starts with a type byte.
**
** Client to relay
**   HELLO  version, flags, code length, code, title length, title
**   DATA   destination (0 = everybody else in the room), payload
** Relay to client
**   WELCOME  version, own number, highest number of players, code length, code
**   REFUSED  reason, readable text
**   JOINED   number
**   LEFT     number
**   DATA     sender, payload
**
** Only in a match that the server counts (entered with a ticket), all numbers little endian:
** Client to server
**   CHECK    frame u32, checksum u64, count, then for each player: number, state, fouls, value u32
**   RESULT   frame u32, checksum u64, count, then for each player: number, outcome
**   QUIT     reason
** Server to client
**   AWAY     number, seconds until LEFT
**   BACK     number
**   DESYNC   frame u32, numbers of those who differ from the majority
**   VERDICT  JSON text; the server hangs up afterwards
*/
enum
{
    RELAY_VERSION = 1,

    RELAY_HELLO = 1,
    RELAY_DATA = 2,
    RELAY_WELCOME = 3,
    RELAY_REFUSED = 4,
    RELAY_JOINED = 5,
    RELAY_LEFT = 6,
    RELAY_AWAY = 7,
    RELAY_BACK = 8,
    RELAY_CHECK = 9,
    RELAY_DESYNC = 10,
    RELAY_RESULT = 11,
    RELAY_QUIT = 12,
    RELAY_VERDICT = 13,

    RELAY_FLAG_CREATE = 1,
    RELAY_FLAG_PUBLIC = 2,
    RELAY_FLAG_RESUME = 4, // We can come back after a lost connection.

    RELAY_MAX_PAYLOAD = 1024,
    RELAY_MAX_CODE = 32,
    RELAY_MAX_TITLE = 32,
};

std::vector<uint8_t> Relay_Make_Hello(int flags, std::string const& code, std::string const& title);

struct RelayStandingType
{
    uint8_t Number;
    uint8_t State; // 1 = defeated, 2 = resigned
    uint8_t Fouls;
    uint32_t Value;
};
std::vector<uint8_t> Relay_Make_Check(uint32_t frame, uint64_t checksum, std::vector<RelayStandingType> const& players);

struct RelayOutcomeType
{
    uint8_t Number;
    uint8_t Outcome; // 0 = open, 1 = won, 2 = lost, 3 = draw
};
std::vector<uint8_t> Relay_Make_Result(uint32_t frame, uint64_t checksum, std::vector<RelayOutcomeType> const& players);
std::vector<uint8_t> Relay_Make_Quit(int reason);

struct RelayWelcomeType
{
    int Number;
    int MaxPlayers;
    std::string Code;
};
bool Relay_Parse_Welcome(std::vector<uint8_t> const& message, RelayWelcomeType& result);

#endif
