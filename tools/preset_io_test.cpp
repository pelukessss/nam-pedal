// Host test of the serial preset protocol in preset_io.cpp: the dump lines
// parse back to the same presets, bad lines change nothing, and model keys
// follow a reordered bank.
//
//   g++ -std=c++17 -Wall -Wextra -I. -Itools/host tools/preset_io_test.cpp
//       preset_io.cpp ui.cpp canvas.cpp fonts.cpp -o /tmp/preset_io_test
//   /tmp/preset_io_test

#include <cstdio>
#include <cstring>
#include <string>

#include "preset_io.h"

using namespace t3k_pedal;
using namespace t3k_pedal::preset_io;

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

static bool Line(Staging& st, const std::string& l, Cmd* cmd_out = nullptr)
{
    Cmd  cmd;
    char err[48] = "";
    const bool ok = ParseLine(l.c_str(), st, cmd, err, sizeof(err));
    if(cmd_out)
        *cmd_out = cmd;
    return ok;
}

// "preset n=..." dump line to a "#P n=..." write line.
static std::string ToWrite(const char* dump)
{
    return std::string("#P") + (dump + strlen("preset"));
}

int main()
{
    // Key: 0 without ids, stable, and the value the app computes
    // (app/src/lib/presets.ts, modelKey(476289, 1234)).
    CHECK(ModelKey(0, 0) == 0);
    CHECK(ModelKey(476289, 1234) == ModelKey(476289, 1234));
    CHECK(ModelKey(476289, 1234) != ModelKey(1234, 476289));
    printf("ModelKey(476289, 1234) = %lu\n", (unsigned long)ModelKey(476289, 1234));

    // Round trip: every preset of a staging area through dump and write.
    Staging a;
    for(int i = 0; i < kNumPresets; i++)
    {
        a.presets[i]          = Preset::Default(i, 5);
        a.presets[i].gain     = (int8_t)(i * 3 - 10);
        a.presets[i].gate_rel = (uint16_t)(5 + 55 * i);
        a.presets[i].in_trim  = (int8_t)(-i);
        a.key[i][0]           = 1000u + i;
        a.key[i][1]           = 0;
    }
    CHECK(kNameMax == 24);
    snprintf(a.presets[2].name, sizeof(a.presets[2].name), "Citt\xE0 & Co.");
    snprintf(a.presets[5].name, sizeof(a.presets[5].name), "Ventiquattro caratteri X"); // 24
    // The longest line: every field at its widest, a 24-character name.
    a.presets[7].gain = -20, a.presets[7].volume = -30, a.presets[7].level_b = -12;
    a.presets[7].bass = a.presets[7].mid = a.presets[7].treble = a.presets[7].in_trim = -12;
    a.presets[7].gate_thr = -100, a.presets[7].gate_att = 200, a.presets[7].gate_rel = 500;
    a.presets[7].model[0] = a.presets[7].model[1] = 255;
    snprintf(a.presets[7].name, sizeof(a.presets[7].name), "%s", "WWWWWWWWWWWWWWWWWWWWWWWW");
    a.key[7][0] = a.key[7][1] = 4294967295u;
    a.glob.midi_ch = 2;

    Staging b;
    for(int i = 0; i < kNumPresets; i++)
        b.presets[i] = Preset::Default(0, 1);
    CHECK(!Line(b, "#P n=1 gain=3")); // before #BEGIN
    Cmd cmd;
    CHECK(Line(b, "#BEGIN", &cmd) && cmd == Cmd::BEGIN && b.open);
    char buf[kMaxLine + 64];
    FormatGlobals(buf, sizeof(buf), a.glob);
    CHECK(strlen(buf) < (size_t)kMaxLine);
    CHECK(Line(b, std::string("#G") + (buf + strlen("global"))));
    for(int i = 0; i < kNumPresets; i++)
    {
        FormatPreset(buf, sizeof(buf), i, a.presets[i], a.key[i][0], a.key[i][1]);
        CHECK(strlen(buf) < (size_t)kMaxLine);
        CHECK(Line(b, ToWrite(buf)));
    }
    CHECK(Line(b, "#END", &cmd) && cmd == Cmd::END && !b.open);
    for(int i = 0; i < kNumPresets; i++)
    {
        CHECK(memcmp(&a.presets[i], &b.presets[i], sizeof(Preset)) == 0);
        CHECK(a.key[i][0] == b.key[i][0]);
    }
    CHECK(memcmp(&a.glob, &b.glob, sizeof(Globals)) == 0);
    FormatPreset(buf, sizeof(buf), 0, a.presets[0], 7, 8);
    printf("%s\n", buf);

    // Bad lines change nothing.
    Staging c = b;
    CHECK(Line(c, "#BEGIN"));
    CHECK(!Line(c, "#P n=2 gain=21"));          // out of range
    CHECK(!Line(c, "#P n=9 gain=0"));           // no such preset
    CHECK(!Line(c, "#P gain=0 n=2"));           // n not first
    CHECK(!Line(c, "#P n=2 wat=1"));            // unknown field
    CHECK(!Line(c, "#P n=2 name=41424"));       // odd hex
    CHECK(!Line(c, "#P n=2 name=0a41"));        // control character
    CHECK(!Line(c, "#P n=2 name=" + std::string(50, '4'))); // 25 bytes
    CHECK(!Line(c, "#G ch=17"));
    CHECK(!Line(c, "#X"));
    CHECK(memcmp(&c.presets[1], &b.presets[1], sizeof(Preset)) == 0);
    CHECK(c.glob.midi_ch == b.glob.midi_ch);

    // A partial line changes only its fields; a new index drops the old key
    // unless a key comes with it.
    CHECK(Line(c, "#P n=2 gain=5 name=4c656164"));
    CHECK(c.presets[1].gain == 5 && strcmp(c.presets[1].name, "Lead") == 0);
    CHECK(c.presets[1].volume == b.presets[1].volume);
    CHECK(c.key[1][0] == 1001u);
    CHECK(Line(c, "#P n=2 m1=3"));
    CHECK(c.presets[1].model[0] == 3 && c.key[1][0] == 0);
    CHECK(Line(c, "#P n=2 k1=42 m1=4"));
    CHECK(c.presets[1].model[0] == 4 && c.key[1][0] == 42);
    CHECK(Line(c, "#P n=2 name=" + std::string(48, '4'))); // 24 bytes
    CHECK(strcmp(c.presets[1].name, "DDDDDDDDDDDDDDDDDDDDDDDD") == 0);
    CHECK(Line(c, "#P n=2 name="));
    CHECK(strcmp(c.presets[1].name, "Senza nome") == 0);

    // The header tells the app the longest name.
    FormatHeader(buf, sizeof(buf), 0, 4, "0.7");
    CHECK(strstr(buf, " namemax=24") != nullptr);
    CHECK(strstr(buf, " maxmodels=64") != nullptr);

    // Keys follow a reordered bank; unknown keys fall back to the index.
    const uint32_t keys[4] = {ModelKey(10, 0), ModelKey(20, 5), ModelKey(30, 0), 0};
    CHECK(ResolveModel(ModelKey(20, 5), 0, keys, 4) == 1);
    CHECK(ResolveModel(ModelKey(30, 0), 3, keys, 4) == 2);
    CHECK(ResolveModel(ModelKey(99, 0), 3, keys, 4) == 3);
    CHECK(ResolveModel(0, 2, keys, 4) == 2);

    printf(failures ? "%d FAILURES\n" : "OK\n", failures);
    return failures ? 1 : 0;
}
