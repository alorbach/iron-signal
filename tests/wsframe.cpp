#include <stdio.h>
#include <string.h>
#include "common/wsframe.h"

static uint32_t Seed = 1;

static int rnd(int range)
{
    Seed = Seed * 1664525u + 1013904223u;
    return (int)((Seed >> 8) % (uint32_t)range);
}

static int expect(bool ok, char const* what)
{
    if (!ok) {
        fprintf(stderr, "failed: %s\n", what);
    }
    return ok ? 0 : 1;
}

int test_url()
{
    int ret = 0;
    WSUrlType url;

    ret |= expect(WS_Parse_Url("ws://example.org", url) && url.Host == "example.org" && url.Port == "80" && url.Path == "/"
                      && !url.IsSecure,
                  "simple address");
    ret |= expect(WS_Parse_Url("wss://a.b:8443/x?y=1", url) && url.Host == "a.b" && url.Port == "8443"
                      && url.Path == "/x?y=1" && url.IsSecure,
                  "full address");
    ret |= expect(WS_Parse_Url("ws://[::1]:8765/", url) && url.Host == "::1" && url.Port == "8765", "IPv6 address");

    char const* const bad[] = {"",
                               "http://a",
                               "ws://",
                               "ws://:80",
                               "ws://a:",
                               "ws://a:0",
                               "ws://a:65536",
                               "ws://a:8x",
                               "ws://[::1",
                               "ws://[::1]x",
                               "ws://a/\r\nX: y",
                               "ws://a b"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        ret |= expect(!WS_Parse_Url(bad[i], url), bad[i]);
    }
    return ret;
}

int test_handshake()
{
    int ret = 0;
    // Example of RFC 6455, section 1.3.
    std::string const key = "dGhlIHNhbXBsZSBub25jZQ==";
    ret |= expect(WS_Accept_Key(key) == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=", "accept key");

    std::string const good = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                             "SEC-WebSocket-accept:  s3pPLMBiTxaQ9kYGzzhZRbK+xOo= \r\n\r\n";
    ret |= expect(WS_Check_Handshake(good.data(), good.size(), key) == (int)good.size(), "good handshake");
    std::string const more = good + "\x82";
    ret |= expect(WS_Check_Handshake(more.data(), more.size(), key) == (int)good.size(), "handshake with more data");
    for (size_t length = 0; length < good.size(); length++) {
        ret |= expect(WS_Check_Handshake(good.data(), length, key) == 0, "cut handshake");
    }
    ret |= expect(WS_Check_Handshake(good.data(), good.size(), "AAAAAAAAAAAAAAAAAAAAAA==") == -1, "wrong key");
    std::string const refused = "HTTP/1.1 503 Service Unavailable\r\n\r\n";
    ret |= expect(WS_Check_Handshake(refused.data(), refused.size(), key) == -1, "refused");
    std::string const endless(WS_MAX_HANDSHAKE, 'x');
    ret |= expect(WS_Check_Handshake(endless.data(), endless.size(), key) == -1, "endless handshake");
    return ret;
}

static std::vector<uint8_t> server_frame(int head, std::string const& data)
{
    std::vector<uint8_t> out;
    out.push_back((uint8_t)head);
    if (data.size() < 126) {
        out.push_back((uint8_t)data.size());
    } else {
        out.push_back(126);
        out.push_back((uint8_t)(data.size() >> 8));
        out.push_back((uint8_t)data.size());
    }
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

static void append(std::vector<uint8_t>& stream, std::vector<uint8_t> const& frame)
{
    stream.insert(stream.end(), frame.begin(), frame.end());
}

int test_frames()
{
    int ret = 0;

    // Example of RFC 6455, section 5.7: a masked "Hello".
    std::vector<uint8_t> out;
    WS_Append_Frame(out, WS_OP_TEXT, "Hello", 5, 0x37fa213d);
    uint8_t const hello[] = {0x81, 0x85, 0x37, 0xfa, 0x21, 0x3d, 0x7f, 0x9f, 0x4d, 0x51, 0x58};
    ret |= expect(out.size() == sizeof(hello) && memcmp(&out[0], hello, sizeof(hello)) == 0, "masked frame");

    // A long message, a message in three parts with a ping in between, and a close frame, in pieces of every size.
    std::string const large(300, 'z');
    std::vector<uint8_t> stream = server_frame(0x82, large);
    append(stream, server_frame(0x02, "ab"));
    append(stream, server_frame(0x89, "ping"));
    append(stream, server_frame(0x00, ""));
    append(stream, server_frame(0x80, "cd"));
    append(stream, server_frame(0x88, ""));
    for (size_t step = 1; step <= stream.size(); step++) {
        WSReaderClass reader;
        std::string seen;
        for (size_t pos = 0; pos < stream.size(); pos += step) {
            size_t const length = stream.size() - pos < step ? stream.size() - pos : step;
            ret |= expect(reader.Feed(&stream[pos], length), "stream accepted");
            int opcode;
            std::vector<uint8_t> message;
            while (reader.Next(opcode, message)) {
                seen += (char)('0' + opcode);
                seen.append(message.begin(), message.end());
            }
        }
        ret |= expect(seen == "2" + large + "9ping2abcd8", "stream contents");
        if (ret != 0) {
            break;
        }
    }

    struct
    {
        char const* name;
        std::vector<uint8_t> data;
    } const bad[] = {{"continuation without a start", server_frame(0x80, "x")},
                     {"reserved bit", server_frame(0xC2, "x")},
                     {"unknown type", server_frame(0x83, "x")},
                     {"control frame in parts", server_frame(0x09, "x")},
                     {"long control frame", server_frame(0x89, std::string(126, 'x'))},
                     {"message above the limit", server_frame(0x82, std::string(WS_MAX_MESSAGE + 1, 'x'))},
                     {"masked server frame", out}};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        WSReaderClass reader;
        ret |= expect(!reader.Feed(&bad[i].data[0], bad[i].data.size()), bad[i].name);
        ret |= expect(!reader.Feed("\x82", 1), "stays closed");
    }

    // The limit also holds for the sum of all parts.
    WSReaderClass reader;
    std::vector<uint8_t> const part = server_frame(0x02, std::string(3000, 'x'));
    std::vector<uint8_t> const next = server_frame(0x00, std::string(3000, 'x'));
    ret |= expect(reader.Feed(&part[0], part.size()) && !reader.Feed(&next[0], next.size()), "sum of parts");
    return ret;
}

int test_relay_messages()
{
    int ret = 0;
    std::vector<uint8_t> const hello = Relay_Make_Hello(RELAY_FLAG_CREATE, "AB", "t");
    uint8_t const expected[] = {RELAY_HELLO, RELAY_VERSION, 1, 2, 'A', 'B', 1, 't'};
    ret |= expect(hello.size() == sizeof(expected) && memcmp(&hello[0], expected, sizeof(expected)) == 0, "hello");

    uint8_t const welcome[] = {RELAY_WELCOME, RELAY_VERSION, 3, 8, 2, 'A', 'B'};
    std::vector<uint8_t> message(welcome, welcome + sizeof(welcome));
    RelayWelcomeType result;
    ret |= expect(Relay_Parse_Welcome(message, result) && result.Number == 3 && result.MaxPlayers == 8 && result.Code == "AB",
                  "welcome");
    for (size_t length = 0; length < sizeof(welcome); length++) {
        ret |= expect(!Relay_Parse_Welcome(std::vector<uint8_t>(welcome, welcome + length), result), "cut welcome");
    }

    // The server reads these, see match.go. All numbers are little endian.
    std::vector<uint8_t> const check = Relay_Make_Check(0x100, 0x0807060504030201ull, {{2, 1, 3, 0x01020304}});
    uint8_t const expected_check[] = {RELAY_CHECK, 0, 1, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 1, 2, 1, 3, 4, 3, 2, 1};
    ret |= expect(check == std::vector<uint8_t>(expected_check, expected_check + sizeof(expected_check)), "check");
    std::vector<uint8_t> const outcome = Relay_Make_Result(0x100, 0x0807060504030201ull, {{1, 1}, {2, 2}});
    uint8_t const expected_result[] = {RELAY_RESULT, 0, 1, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 2, 1, 1, 2, 2};
    ret |= expect(outcome == std::vector<uint8_t>(expected_result, expected_result + sizeof(expected_result)), "result");
    ret |= expect(Relay_Make_Quit(2) == std::vector<uint8_t>({RELAY_QUIT, 2}), "quit");
    return ret;
}

int test_fuzz()
{
    for (int round = 0; round < 50000; round++) {
        std::vector<uint8_t> stream;
        for (int i = rnd(6); i >= 0; i--) {
            append(stream, server_frame(rnd(4) ? 0x82 : rnd(256), std::string(rnd(4) ? rnd(20) : rnd(400), 'x')));
        }
        for (int i = rnd(4); i > 0; i--) {
            stream[rnd((int)stream.size())] = (uint8_t)rnd(256);
        }
        WSReaderClass reader;
        size_t pos = 0;
        while (pos < stream.size()) {
            size_t length = 1 + rnd(200);
            length = length < stream.size() - pos ? length : stream.size() - pos;
            std::vector<uint8_t> const exact(stream.begin() + pos, stream.begin() + pos + length);
            if (!reader.Feed(&exact[0], exact.size())) {
                break;
            }
            pos += length;
            int opcode;
            std::vector<uint8_t> message;
            while (reader.Next(opcode, message)) {
                RelayWelcomeType result;
                Relay_Parse_Welcome(message, result);
                if (message.size() > WS_MAX_MESSAGE) {
                    return expect(false, "message above the limit");
                }
            }
        }
        WS_Check_Handshake((char const*)&stream[0], stream.size(), "key");
    }
    return 0;
}

int main(int argc, char** argv)
{
    int ret = 0;

    ret |= test_url();
    ret |= test_handshake();
    ret |= test_frames();
    ret |= test_relay_messages();
    ret |= test_fuzz();

    return ret;
}
