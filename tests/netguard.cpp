#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "common/combuf.h"
#include "common/connect.h"
#include "common/mssleep.h"
#include "common/netguard.h"

/*
** Small generator of its own, so that a failure can be repeated.
*/
static uint32_t Seed = 1;

static int rnd(int range)
{
    Seed = Seed * 1664525u + 1013904223u;
    return (int)((Seed >> 8) % (uint32_t)range);
}

/*
** The event layout of Red Alert, see EventClass::EventLength.
*/
enum
{
    TYPE_ADDPLAYER = 28,
    TYPE_COUNT = 33,
    TYPE_FRAMEINFO = 25,
    TYPE_FRAMESYNC = 22,
    TYPE_MEGAMISSION = 2,
    HEADER = 5,
    INFO = HEADER + 7,
};

static unsigned char const Lengths[TYPE_COUNT] = {0, 4, 13, 15, 4, 4, 0, 0, 3, 0, 4, 5, 1, 1, 4, 6, 0,
                                                  10, 4, 4, 2, 4, 0, 0, 1, 7, 0, 8, 4, 4, 2, 0, 0};
static NetEventLayoutType const Layout =
    {1, HEADER, 4, TYPE_COUNT, Lengths, TYPE_FRAMESYNC, TYPE_FRAMEINFO, TYPE_MEGAMISSION, TYPE_ADDPLAYER, 257};

typedef std::vector<unsigned char> Bytes;

static Bytes make_info()
{
    Bytes packet(INFO, 0);
    packet[0] = TYPE_FRAMEINFO;
    return packet;
}

static void add_event(Bytes& packet, int type, int units = 1)
{
    packet.push_back((unsigned char)type);
    if (type == TYPE_MEGAMISSION) {
        packet.push_back((unsigned char)units);
    }
    for (int i = 0; i < Lengths[type] + (type == TYPE_MEGAMISSION ? (units - 1) * 4 : 0); i++) {
        packet.push_back((unsigned char)rnd(256));
    }
}

/*
** Reads a packet with the pointer arithmetic of Extract_Compressed_Events in redalert/queue.cpp. Returns the number of
** events, or -1 if the game would read behind the end of the packet or meet something that it cannot handle.
*/
static int model_of_parser(Bytes const& packet)
{
    int const size = (int)packet.size();
    int pos = 0;
    int count = 0;

    while (pos < size) {
        int const type = packet[pos];
        if (type >= TYPE_COUNT) {
            return -1;
        }
        int units = 1;
        if (type == TYPE_FRAMEINFO) {
            pos += HEADER - 1;
        } else if (type == TYPE_MEGAMISSION) {
            if (pos + 1 >= size) {
                return -1;
            }
            units = packet[pos + 1];
            pos++;
        }
        pos += 1 + Lengths[type] + (units - 1) * 4;
        if (pos > size) {
            return -1;
        }
        count += units;
    }
    return count;
}

static int check(char const* name, Bytes const& packet, int expected)
{
    int const result = Net_Check_Compressed_Events(packet.empty() ? NULL : &packet[0], (int)packet.size(), Layout);
    if (result != expected) {
        fprintf(stderr, "%s -> %d, expected %d\n", name, result, expected);
        return 1;
    }
    return 0;
}

int test_events()
{
    int ret = 0;
    Bytes packet = make_info();
    ret |= check("frame info only", packet, 1);

    for (int type = 0; type < TYPE_COUNT; type++) {
        packet = make_info();
        add_event(packet, type);
        bool const is_special = type == TYPE_FRAMEINFO || type == TYPE_FRAMESYNC || type == TYPE_ADDPLAYER;
        ret |= check("one event", packet, is_special ? -1 : 2);
        packet.pop_back();
        ret |= check("one event, cut", packet, Lengths[type] == 0 ? 1 : -1);
    }

    packet = make_info();
    add_event(packet, TYPE_MEGAMISSION, 200);
    add_event(packet, 1);
    ret |= check("run of missions", packet, 202);
    packet.resize(packet.size() - 6);
    ret |= check("run of missions, cut", packet, -1);

    packet = make_info();
    packet.push_back(TYPE_MEGAMISSION);
    ret |= check("missions without number", packet, -1);
    packet.push_back(0);
    packet.resize(packet.size() + 13);
    ret |= check("run of no missions", packet, -1);

    packet = make_info();
    packet.push_back(TYPE_COUNT);
    ret |= check("unknown event", packet, -1);

    packet = make_info();
    packet.resize(packet.size() + 256);
    ret |= check("as many events as possible", packet, 257);
    packet.push_back(0);
    ret |= check("too many events", packet, -1);

    ret |= check("empty packet", Bytes(), -1);
    packet = make_info();
    packet.pop_back();
    ret |= check("cut frame info", packet, -1);
    packet = make_info();
    packet[0] = TYPE_FRAMESYNC;
    ret |= check("starts with something else", packet, -1);
    return ret;
}

int test_events_fuzz()
{
    int accepted = 0;
    for (int round = 0; round < 300000; round++) {
        Bytes packet = make_info();
        int const events = rnd(6);
        for (int i = 0; i < events; i++) {
            add_event(packet, rnd(TYPE_COUNT), 1 + rnd(20));
        }
        for (int i = rnd(4); i > 0; i--) {
            switch (rnd(4)) {
            case 0:
                packet[rnd((int)packet.size())] = (unsigned char)rnd(256);
                break;
            case 1:
                packet[rnd((int)packet.size())] = (unsigned char)rnd(40);
                break;
            case 2:
                packet.resize(1 + rnd((int)packet.size()));
                break;
            case 3:
                packet.push_back((unsigned char)rnd(256));
                break;
            }
        }
        // A copy with exactly the right size lets the address sanitizer see every step too far.
        unsigned char* exact = new unsigned char[packet.size()];
        memcpy(exact, &packet[0], packet.size());
        int const result = Net_Check_Compressed_Events(exact, (int)packet.size(), Layout);
        delete[] exact;
        if (result != -1) {
            accepted++;
            if (model_of_parser(packet) != result) {
                fprintf(stderr, "round %d: accepted %d, the parser would see %d\n", round, result, model_of_parser(packet));
                return 1;
            }
        }
    }
    if (accepted < 30000) {
        fprintf(stderr, "only %d packets accepted, the test does not reach its goal\n", accepted);
        return 1;
    }
    return 0;
}

int test_text()
{
    int ret = 0;
    char name[8] = {'a', '\n', 'b', 127, '\x1b', 'c', 'd', 'e'};
    Net_Clean_Text(name, sizeof(name));
    if (strcmp(name, "a b  cd") != 0) {
        fprintf(stderr, "Net_Clean_Text -> '%s'\n", name);
        ret = 1;
    }

    struct
    {
        char const* text;
        bool ok;
    } const files[] = {{"SCM01EA.INI", true},
                       {"DOWNLOAD.TMP", true},
                       {"my_map-2.mpr", true},
                       {"", false},
                       {".", false},
                       {"..", false},
                       {"../x.ini", false},
                       {"a/b.ini", false},
                       {"a\\b.ini", false},
                       {"C:x.ini", false},
                       {"a..ini", false},
                       {"-x.ini", false},
                       {"a b.ini", false}};
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        char field[13];
        strncpy(field, files[i].text, sizeof(field));
        if (Net_Is_Plain_File_Name(field, sizeof(field)) != files[i].ok) {
            fprintf(stderr, "Net_Is_Plain_File_Name(\"%s\") is wrong\n", files[i].text);
            ret = 1;
        }
    }
    char const full[4] = {'a', 'b', 'c', 'd'};
    if (Net_Is_Plain_File_Name(full, sizeof(full))) {
        fprintf(stderr, "a name without an end was accepted\n");
        ret = 1;
    }
    if (Net_Hash("foobar", 6) != 0xbf9cf968u) {
        fprintf(stderr, "Net_Hash is not FNV-1a\n");
        ret = 1;
    }
    return ret;
}

/*
** Two connections with a bad line between them.
*/
class TestConnection : public ConnectionClass
{
public:
    enum
    {
        MAX_LENGTH = 100,
    };
    TestConnection()
        : ConnectionClass(8, 8, MAX_LENGTH, 0x1234, 0, 0xffffffff, 0xffffffff)
        , Damage(0)
    {
        Init();
    }

    void Flush(TestConnection& other)
    {
        std::vector<Bytes> wire;
        wire.swap(Wire);
        for (size_t i = 0; i < wire.size(); i++) {
            other.Take(wire[i]);
            if (rnd(100) < Damage) {
                Bytes bad = wire[i];
                for (int n = 1 + rnd(3); n > 0; n--) {
                    switch (rnd(3)) {
                    case 0:
                        if (!bad.empty()) {
                            bad[rnd((int)bad.size())] = (unsigned char)rnd(256);
                        }
                        break;
                    case 1:
                        bad.resize(rnd((int)bad.size() + 1));
                        break;
                    case 2:
                        bad.resize(bad.size() + rnd(300), (unsigned char)rnd(256));
                        break;
                    }
                }
                other.Take(bad);
            }
        }
    }

    void Take(Bytes const& packet)
    {
        // Like IPXManagerClass::Service: aligned, and too short packets do not get this far.
        if (packet.size() >= sizeof(CommHeaderType)) {
            char* exact = new char[packet.size()];
            memcpy(exact, &packet[0], packet.size());
            Receive_Packet(exact, (int)packet.size());
            delete[] exact;
        }
    }

    int Damage;

protected:
    virtual int Send(char* buf, int buflen, void*, int)
    {
        Wire.push_back(Bytes(buf, buf + buflen));
        return 1;
    }

private:
    std::vector<Bytes> Wire;
};

int test_connection(int damage)
{
    TestConnection a;
    TestConnection b;
    a.Damage = b.Damage = damage;
    int sent = 0;
    int received = 0;

    for (int round = 0; round < 20000; round++) {
        char message[TestConnection::MAX_LENGTH];
        memset(message, sent & 0xFF, sizeof(message));
        if (a.Send_Packet(message, 1 + sent % (int)sizeof(message), 1)) {
            sent++;
        }
        a.Service();
        b.Service();
        a.Flush(b);
        b.Flush(a);

        char buffer[TestConnection::MAX_LENGTH];
        int length = 0;
        while (b.Get_Packet(buffer, &length)) {
            if (length > (int)sizeof(buffer)) {
                fprintf(stderr, "packet of %d bytes in a buffer of %d\n", length, (int)sizeof(buffer));
                return 1;
            }
            if (damage == 0
                && (length != 1 + received % (int)sizeof(buffer) || (unsigned char)buffer[0] != (received & 0xFF))) {
                fprintf(stderr, "message %d is wrong\n", received);
                return 1;
            }
            received++;
        }
    }
    if (received < 1000 || (damage == 0 && received < sent - 8)) {
        fprintf(stderr, "sent %d, received only %d with %d %% damage\n", sent, received, damage);
        return 1;
    }
    return 0;
}

int main(int argc, char** argv)
{
    int ret = 0;

    ret |= test_events();
    ret |= test_events_fuzz();
    ret |= test_text();
    // The clock of the connections starts at zero, and nothing is sent at zero.
    while (ConnectionClass::Time() == 0) {
        ms_sleep(10);
    }
    ret |= test_connection(0);
    ret |= test_connection(30);
    if (NetCounters.BadLength == 0 || NetCounters.BadHeader == 0) {
        fprintf(stderr, "damaged packets were not counted\n");
        ret = 1;
    }

    return ret;
}
