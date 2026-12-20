// Host test of the settings log in storage.cpp, with the QSPI flash
// simulated in a buffer (erase sets 0xFF, programming can only clear bits).
//
//   g++ -std=c++17 -Wall -Wextra -I. -Itools/host -DT3K_HOST_TEST
//       tools/storage_test.cpp storage.cpp ui.cpp canvas.cpp fonts.cpp
//       -o /tmp/storage_test
//   /tmp/storage_test

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

const uint8_t* SimMapped(uint32_t addr);

#include "flash_raw.h"
#include "storage.h"

using namespace t3k_pedal;

static std::vector<uint8_t> sim(8 * 1024 * 1024, 0xFF);
static int                  erases = 0, writes = 0;
static int                  cut_after_bytes = -1; // power cut simulation

const uint8_t* SimMapped(uint32_t addr)
{
    return sim.data() + (addr - flash_raw::kMappedBase);
}

bool flash_raw::Write(uint32_t offset, bool erase, const uint8_t* data, uint32_t size)
{
    if(erase)
    {
        memset(&sim[offset], 0xFF, kSectorSize);
        erases++;
    }
    for(uint32_t i = 0; i < size; i++)
    {
        if(cut_after_bytes == 0)
            return false;
        if(cut_after_bytes > 0)
            cut_after_bytes--;
        sim[offset + i] &= data[i];
    }
    writes++;
    return true;
}

static int failures = 0;
#define CHECK(c)                                              \
    do                                                        \
    {                                                         \
        if(!(c))                                              \
        {                                                     \
            printf("FAIL line %d: %s\n", __LINE__, #c);       \
            failures++;                                       \
        }                                                     \
    } while(0)

static uint32_t Crc32(const uint8_t* p, uint32_t n)
{
    uint32_t crc = 0xFFFFFFFFu;
    while(n--)
    {
        crc ^= *p++;
        for(int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static storage::Record Make(int n)
{
    storage::Record r;
    memset(static_cast<void*>(&r), 0, sizeof(r));
    r.glob    = Globals();
    r.current = n % kNumPresets;
    for(int i = 0; i < kNumPresets; i++)
        r.presets[i] = Preset::Default(i, 4);
    r.presets[0].gain = (int8_t)(n % 40 - 20);
    snprintf(r.presets[1].name, sizeof(r.presets[1].name), "Save %d", n);
    snprintf(r.presets[2].name, sizeof(r.presets[2].name), "Ventiquattro caratt %04u", (unsigned)n % 10000u);
    for(int i = 0; i < kNumPresets; i++)
        r.model_key[i][0] = r.model_key[i][1] = 0x1000u + (uint32_t)n;
    return r;
}

int main()
{
    storage::Record r;
    CHECK(!storage::Load(r)); // blank flash

    // Records written by firmware 0.6 and earlier (names of 16 characters)
    // are still read: version 2 with its keys, version 1 with its keys at 0.
    for(int version = 1; version <= 2; version++)
    {
        const storage::Record cur = Make(7);
        storage::v2::Record   old;
        memset(static_cast<void*>(&old), 0, sizeof(old));
        old.magic   = 0x50334B54;
        old.version = (uint16_t)version;
        old.seq     = 1;
        old.glob    = cur.glob;
        old.current = cur.current;
        for(int i = 0; i < kNumPresets; i++)
        {
            const Preset&        a = cur.presets[i];
            storage::v2::Preset& b = old.presets[i];
            snprintf(b.name, sizeof(b.name), "%.16s", a.name);
            b.color = a.color, b.model[0] = (uint8_t)(i % 4), b.model[1] = a.model[1];
            b.level_b = a.level_b, b.gain = a.gain, b.volume = a.volume;
            b.bass = a.bass, b.mid = a.mid, b.treble = a.treble;
            b.eq_on = a.eq_on, b.gate_on = a.gate_on, b.gate_thr = a.gate_thr;
            b.gate_att = a.gate_att, b.gate_rel = (uint16_t)(100 + 5 * i);
            b.gate_hys = a.gate_hys, b.gate_src = a.gate_src, b.in_trim = (int8_t)-i;
            old.model_key[i][0] = old.model_key[i][1] = 0x1007u;
        }
        snprintf(old.presets[2].name, sizeof(old.presets[2].name), "Sedici caratteri");
        const uint32_t crc_at = version == 2 ? offsetof(storage::v2::Record, crc)
                                             : offsetof(storage::v2::Record, model_key);
        old.size = (uint16_t)(crc_at + 4);
        uint8_t bytes[storage::kSlotSize];
        memset(bytes, 0xFF, sizeof(bytes));
        memcpy(bytes, &old, crc_at);
        const uint32_t crc = Crc32(bytes, crc_at);
        memcpy(bytes + crc_at, &crc, 4);
        const uint32_t base = storage::kBase - flash_raw::kMappedBase;
        memcpy(&sim[base], bytes, sizeof(bytes));
        storage::Record back;
        CHECK(storage::Load(back));
        CHECK(back.version == version);
        CHECK(strcmp(back.presets[1].name, "Save 7") == 0);
        CHECK(strcmp(back.presets[2].name, "Sedici caratteri") == 0);
        CHECK(back.current == cur.current);
        for(int i = 0; i < kNumPresets; i++)
        {
            CHECK(back.presets[i].model[0] == i % 4);
            CHECK(back.presets[i].gate_rel == 100 + 5 * i);
            CHECK(back.presets[i].in_trim == -i);
            CHECK(back.presets[i].gain == cur.presets[i].gain);
            CHECK(back.model_key[i][1] == (version == 2 ? 0x1007u : 0u));
        }
        memset(&sim[base], 0xFF, storage::kSlotSize);
    }

    // Many saves: wraps the 64 KB log several times.
    const int kSaves = 1000;
    for(int n = 1; n <= kSaves; n++)
    {
        storage::Record w = Make(n);
        CHECK(storage::Save(w));
        storage::Record back;
        CHECK(storage::Load(back));
        CHECK(back.seq == w.seq);
        CHECK(strcmp(back.presets[1].name, w.presets[1].name) == 0);
        CHECK(strcmp(back.presets[2].name, w.presets[2].name) == 0 && strlen(back.presets[2].name) == 24);
        CHECK(back.current == w.current);
        CHECK(back.version == 3 && back.model_key[7][1] == w.model_key[7][1]);
    }
    printf("%d saves: %d sector erases (expected about %d)\n", kSaves, erases,
           kSaves / 8);

    // Power cut in the middle of a save: the previous record survives.
    storage::Record before;
    CHECK(storage::Load(before));
    cut_after_bytes = 100;
    storage::Record w = Make(5000);
    storage::Save(w);
    cut_after_bytes = -1;
    storage::Record after;
    CHECK(storage::Load(after));
    CHECK(after.seq == before.seq);
    CHECK(strcmp(after.presets[1].name, before.presets[1].name) == 0);

    // And the next save after the cut works and wins.
    storage::Record w2 = Make(5001);
    CHECK(storage::Save(w2));
    CHECK(storage::Load(after));
    CHECK(strcmp(after.presets[1].name, "Save 5001") == 0);

    // Garbage in the log area is skipped.
    const uint32_t base = storage::kBase - flash_raw::kMappedBase;
    for(int i = 0; i < 64; i++)
        sim[base + 4096 * 15 + 777 + i] = (uint8_t)i;
    storage::Record w3 = Make(6000);
    for(int i = 0; i < 200; i++)
        CHECK(storage::Save(w3));
    CHECK(storage::Load(after));
    CHECK(after.seq == w3.seq);

    // Nothing written outside the log.
    for(uint32_t i = 0; i < sim.size(); i++)
        if(i < base || i >= base + storage::kSize)
            if(sim[i] != 0xFF)
            {
                CHECK(false);
                break;
            }

    // A damaged record is brought back into range by Ui::Restore.
    storage::Record junk;
    memset(static_cast<void*>(&junk), 0xAB, sizeof(junk));
    Ui ui;
    ui.Init(4, [](int) { return "m"; }, 0);
    ui.Restore(junk.presets, junk.glob, junk.current);
    for(int i = 0; i < kNumPresets; i++)
    {
        const Preset& p = ui.PresetAt(i);
        CHECK(strlen(p.name) <= (size_t)kNameMax);
        CHECK(p.model[0] < 4 && p.model[1] < 4);
        CHECK(p.gain >= -20 && p.gain <= 20 && p.gate_rel <= 500 && p.gate_thr <= -20);
    }
    CHECK(ui.Current() >= 0 && ui.Current() < kNumPresets);
    CHECK(ui.Glob().midi_ch >= 1 && ui.Glob().midi_ch <= 16);

    printf("sizeof(Record) = %zu of %lu\n", sizeof(storage::Record),
           (unsigned long)storage::kSlotSize);
    printf(failures ? "FAILED: %d\n" : "OK\n", failures);
    return failures ? 1 : 0;
}
