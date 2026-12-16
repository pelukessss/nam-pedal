// Host test of the MIDI parser (midi_parser.h).
//
//   g++ -std=c++17 -Wall -Wextra -I. tools/midi_test.cpp -o /tmp/midi_test
//   /tmp/midi_test

#include "midi_parser.h"
#include <cstdio>
#include <vector>

using namespace t3k_pedal::midi;

static int failures = 0;
#define CHECK(c)                                        \
    do                                                  \
    {                                                   \
        if(!(c))                                        \
        {                                               \
            printf("FAIL line %d: %s\n", __LINE__, #c); \
            failures++;                                 \
        }                                               \
    } while(0)

static std::vector<Message> Feed(std::initializer_list<int> bytes)
{
    static Parser        p;
    std::vector<Message> out;
    for(int b : bytes)
    {
        Message m;
        if(p.Feed((uint8_t)b, m))
            out.push_back(m);
    }
    return out;
}

static bool IsPc(const Message& m, int ch, int n)
{
    return m.kind == Message::Kind::PROGRAM_CHANGE && m.channel == ch && m.number == n;
}
static bool IsCc(const Message& m, int ch, int n, int v)
{
    return m.kind == Message::Kind::CONTROL_CHANGE && m.channel == ch && m.number == n
           && m.value == v;
}

int main()
{
    // Program Change 3 on channel 1, then on channel 16.
    auto r = Feed({0xC0, 3, 0xCF, 7});
    CHECK(r.size() == 2 && IsPc(r[0], 1, 3) && IsPc(r[1], 16, 7));

    // Running status: two more PCs and two CCs without repeating the status.
    r = Feed({0xC0, 1, 2, 0xB0, 80, 127, 81, 0});
    CHECK(r.size() == 4 && IsPc(r[0], 1, 1) && IsPc(r[1], 1, 2)
          && IsCc(r[2], 1, 80, 127) && IsCc(r[3], 1, 81, 0));

    // A clock byte in the middle of a CC doesn't break it.
    r = Feed({0xB2, 80, 0xF8, 64});
    CHECK(r.size() == 1 && IsCc(r[0], 3, 80, 64));

    // SysEx data is skipped, then a PC works.
    r = Feed({0xF0, 0x43, 0x10, 5, 0x7F, 0xF7, 0xC0, 4});
    CHECK(r.size() == 1 && IsPc(r[0], 1, 4));

    // Data after SysEx without a new status is ignored (no running status).
    r = Feed({0xF0, 1, 0xF7, 9, 9});
    CHECK(r.empty());

    // Notes and pitch bend pass without producing messages; a PC follows.
    r = Feed({0x90, 60, 100, 0x80, 60, 0, 0xE0, 0, 64, 0xD0, 10, 0xC1, 2});
    CHECK(r.size() == 1 && IsPc(r[0], 2, 2));

    printf(failures ? "FAILED: %d\n" : "OK\n", failures);
    return failures ? 1 : 0;
}
