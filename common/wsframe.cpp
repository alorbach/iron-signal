// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "wsframe.h"
#include "sha.h"
#include <string.h>

static std::string Base64(uint8_t const* data, size_t length)
{
    static char const digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;

    for (size_t index = 0; index < length; index += 3) {
        size_t const left = length - index;
        uint32_t const bits = ((uint32_t)data[index] << 16) | (left > 1 ? (uint32_t)data[index + 1] << 8 : 0)
                              | (left > 2 ? (uint32_t)data[index + 2] : 0);
        out += digits[(bits >> 18) & 63];
        out += digits[(bits >> 12) & 63];
        out += left > 1 ? digits[(bits >> 6) & 63] : '=';
        out += left > 2 ? digits[bits & 63] : '=';
    }
    return (out);
}

bool WS_Parse_Url(char const* url, WSUrlType& result)
{
    std::string text(url);

    if (text.compare(0, 5, "ws://") == 0) {
        result.IsSecure = false;
        text.erase(0, 5);
    } else if (text.compare(0, 6, "wss://") == 0) {
        result.IsSecure = true;
        text.erase(0, 6);
    } else {
        return (false);
    }

    for (size_t index = 0; index < text.size(); index++) {
        if ((unsigned char)text[index] <= ' ' || text[index] == 127) {
            return (false);
        }
    }

    size_t const slash = text.find('/');
    std::string host = text.substr(0, slash);
    result.Path = slash == std::string::npos ? "/" : text.substr(slash);
    result.Port = result.IsSecure ? "443" : "80";

    if (!host.empty() && host[0] == '[') {
        size_t const end = host.find(']');
        if (end == std::string::npos) {
            return (false);
        }
        result.Host = host.substr(1, end - 1);
        host.erase(0, end + 1);
        if (!host.empty() && host[0] != ':') {
            return (false);
        }
        if (!host.empty()) {
            result.Port = host.substr(1);
        }
    } else {
        size_t const colon = host.find(':');
        result.Host = host.substr(0, colon);
        if (colon != std::string::npos) {
            result.Port = host.substr(colon + 1);
        }
    }

    if (result.Host.empty() || result.Port.empty() || result.Port.size() > 5) {
        return (false);
    }
    int port = 0;
    for (size_t index = 0; index < result.Port.size(); index++) {
        if (result.Port[index] < '0' || result.Port[index] > '9') {
            return (false);
        }
        port = port * 10 + (result.Port[index] - '0');
    }
    return (port > 0 && port < 65536);
}

std::string WS_Accept_Key(std::string const& key)
{
    std::string const text = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    uint8_t digest[20];
    SHAEngine sha;

    sha.Hash(text.data(), (int32_t)text.size());
    sha.Result(digest);
    return (Base64(digest, sizeof(digest)));
}

std::string WS_Handshake_Request(WSUrlType const& url, std::string const& key)
{
    bool const is_ipv6 = url.Host.find(':') != std::string::npos;

    return ("GET " + url.Path + " HTTP/1.1\r\nHost: " + (is_ipv6 ? "[" + url.Host + "]" : url.Host) + ":" + url.Port
            + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + key
            + "\r\nSec-WebSocket-Version: 13\r\n\r\n");
}

static char Lower(char c)
{
    return (c >= 'A' && c <= 'Z' ? (char)(c + 32) : c);
}

int WS_Check_Handshake(char const* data, size_t length, std::string const& key)
{
    std::string const text(data, length < WS_MAX_HANDSHAKE ? length : WS_MAX_HANDSHAKE);
    size_t const end = text.find("\r\n\r\n");

    if (end == std::string::npos) {
        return (length >= WS_MAX_HANDSHAKE ? -1 : 0);
    }
    if (text.compare(0, 12, "HTTP/1.1 101") != 0) {
        return (-1);
    }

    size_t pos = text.find("\r\n") + 2;
    while (pos < end) {
        size_t const stop = text.find("\r\n", pos);
        std::string const line = text.substr(pos, stop - pos);
        size_t const colon = line.find(':');
        if (colon != std::string::npos) {
            std::string name = line.substr(0, colon);
            for (size_t index = 0; index < name.size(); index++) {
                name[index] = Lower(name[index]);
            }
            if (name == "sec-websocket-accept") {
                size_t const first = line.find_first_not_of(" \t", colon + 1);
                size_t const last = line.find_last_not_of(" \t");
                if (first != std::string::npos && line.substr(first, last - first + 1) == WS_Accept_Key(key)) {
                    return ((int)end + 4);
                }
                return (-1);
            }
        }
        pos = stop + 2;
    }
    return (-1);
}

void WS_Append_Frame(std::vector<uint8_t>& out, int opcode, void const* data, size_t length, uint32_t mask)
{
    uint8_t const* bytes = (uint8_t const*)data;
    uint8_t const key[4] = {(uint8_t)(mask >> 24), (uint8_t)(mask >> 16), (uint8_t)(mask >> 8), (uint8_t)mask};

    out.push_back((uint8_t)(0x80 | opcode));
    if (length < 126) {
        out.push_back((uint8_t)(0x80 | length));
    } else {
        out.push_back(0x80 | 126);
        out.push_back((uint8_t)(length >> 8));
        out.push_back((uint8_t)length);
    }
    out.insert(out.end(), key, key + 4);
    for (size_t index = 0; index < length; index++) {
        out.push_back(bytes[index] ^ key[index & 3]);
    }
}

WSReaderClass::WSReaderClass(void)
{
    Reset();
}

void WSReaderClass::Reset(void)
{
    Buffer.clear();
    Partial.clear();
    PartialOpcode = -1;
    IsBroken = false;
    Ready.clear();
}

bool WSReaderClass::Feed(void const* data, size_t length)
{
    if (IsBroken) {
        return (false);
    }
    uint8_t const* bytes = (uint8_t const*)data;
    Buffer.insert(Buffer.end(), bytes, bytes + length);
    IsBroken = !Parse();
    return (!IsBroken);
}

bool WSReaderClass::Parse(void)
{
    size_t pos = 0;

    while (Buffer.size() - pos >= 2) {
        uint8_t const* head = &Buffer[pos];
        size_t const left = Buffer.size() - pos;
        bool const is_final = (head[0] & 0x80) != 0;
        int const opcode = head[0] & 15;
        size_t size = head[1] & 127;
        size_t offset = 2;

        if ((head[0] & 0x70) != 0 || (head[1] & 0x80) != 0 || size == 127) {
            return (false); // Extensions, masked server frames and frames above 64 KiB are not allowed.
        }
        if (size == 126) {
            if (left < 4) {
                break;
            }
            size = ((size_t)head[2] << 8) | head[3];
            offset = 4;
        }
        if (size > WS_MAX_MESSAGE) {
            return (false);
        }
        if (left < offset + size) {
            break;
        }

        uint8_t const* body = head + offset;
        if (opcode >= 8) {
            if (!is_final || size > 125 || opcode > WS_OP_PONG) {
                return (false);
            }
            MessageType message;
            message.Opcode = opcode;
            message.Data.assign(body, body + size);
            Ready.push_back(message);
        } else {
            if (opcode > WS_OP_BINARY || (opcode == WS_OP_CONTINUE) != (PartialOpcode != -1)) {
                return (false);
            }
            if (opcode != WS_OP_CONTINUE) {
                PartialOpcode = opcode;
            }
            if (Partial.size() + size > WS_MAX_MESSAGE) {
                return (false);
            }
            Partial.insert(Partial.end(), body, body + size);
            if (is_final) {
                MessageType message;
                message.Opcode = PartialOpcode;
                message.Data.swap(Partial);
                Ready.push_back(message);
                PartialOpcode = -1;
            }
        }
        pos += offset + size;
    }

    Buffer.erase(Buffer.begin(), Buffer.begin() + pos);
    return (true);
}

bool WSReaderClass::Next(int& opcode, std::vector<uint8_t>& message)
{
    if (Ready.empty()) {
        return (false);
    }
    opcode = Ready.front().Opcode;
    message.swap(Ready.front().Data);
    Ready.erase(Ready.begin());
    return (true);
}

std::vector<uint8_t> Relay_Make_Hello(int flags, std::string const& code, std::string const& title)
{
    std::string const short_code = code.substr(0, RELAY_MAX_CODE);
    std::string const short_title = title.substr(0, RELAY_MAX_TITLE);
    std::vector<uint8_t> out;

    out.push_back(RELAY_HELLO);
    out.push_back(RELAY_VERSION);
    out.push_back((uint8_t)flags);
    out.push_back((uint8_t)short_code.size());
    out.insert(out.end(), short_code.begin(), short_code.end());
    out.push_back((uint8_t)short_title.size());
    out.insert(out.end(), short_title.begin(), short_title.end());
    return (out);
}

static void Append(std::vector<uint8_t>& out, uint64_t value, int bytes)
{
    for (int index = 0; index < bytes; index++) {
        out.push_back((uint8_t)(value >> (8 * index)));
    }
}

std::vector<uint8_t> Relay_Make_Check(uint32_t frame, uint64_t checksum, std::vector<RelayStandingType> const& players)
{
    std::vector<uint8_t> out;
    out.push_back(RELAY_CHECK);
    Append(out, frame, 4);
    Append(out, checksum, 8);
    out.push_back((uint8_t)players.size());
    for (size_t index = 0; index < players.size(); index++) {
        out.push_back(players[index].Number);
        out.push_back(players[index].State);
        out.push_back(players[index].Fouls);
        Append(out, players[index].Value, 4);
    }
    return (out);
}

std::vector<uint8_t> Relay_Make_Result(uint32_t frame, uint64_t checksum, std::vector<RelayOutcomeType> const& players)
{
    std::vector<uint8_t> out;
    out.push_back(RELAY_RESULT);
    Append(out, frame, 4);
    Append(out, checksum, 8);
    out.push_back((uint8_t)players.size());
    for (size_t index = 0; index < players.size(); index++) {
        out.push_back(players[index].Number);
        out.push_back(players[index].Outcome);
    }
    return (out);
}

std::vector<uint8_t> Relay_Make_Quit(int reason)
{
    std::vector<uint8_t> out;
    out.push_back(RELAY_QUIT);
    out.push_back((uint8_t)reason);
    return (out);
}

bool Relay_Parse_Welcome(std::vector<uint8_t> const& message, RelayWelcomeType& result)
{
    if (message.size() < 5 || message[0] != RELAY_WELCOME || message[1] != RELAY_VERSION || message[2] == 0
        || message[4] > RELAY_MAX_CODE || message.size() != (size_t)5 + message[4]) {
        return (false);
    }
    result.Number = message[2];
    result.MaxPlayers = message[3];
    result.Code.assign(message.begin() + 5, message.end());
    return (true);
}
