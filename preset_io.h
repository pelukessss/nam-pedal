// Presets over USB serial, for the companion app (app/).
//
// The app reads and writes the 8 presets and the global settings as text
// lines, in the same style as the bank directory ('B'):
//
//   'P'  (single byte) prints the presets:
//          T3K-PRESETS-BEGIN
//          version=1 presets=8 current=3 models=5 fw=0.18 namemax=24 maxmodels=64
//          global master=0 incal=0 bright=80 byp=0 ch=2 ccb=80 ccc=81 pc=1 out=1
//          preset n=1 color=0 m1=0 m2=3 k1=12345 k2=678 lvl2=0 gain=0 vol=0 ...
//            ... name=4372756e6368   (name last, Latin-1 bytes in hex)
//          T3K-PRESETS-END
//
//   Lines starting with '#' and ending with '\n' write them:
//          #BEGIN                  start from the presets as saved now
//          #G master=... (fields as in "global", all optional)
//          #P n=1 ...    (fields as in "preset", n required, others optional)
//          #END                    apply and save; answers T3K-WRITE-OK or
//                                  T3K-WRITE-ERR <reason>
//
// namemax (firmware 0.7) is the longest name the pedal takes; without it
// (firmware 0.6) it is 16. A longer name is refused (T3K-WRITE-ERR).
//
// maxmodels (firmware 0.18) is how many bank entries the pedal reads; without
// it, 16. Entries past it are ignored.
//
// A preset names its models by key (k1, k2: ModelKey of the bank entry) and
// by index (m1, m2, 0-based). The key wins when an entry of the bank has
// it, so a preset keeps its models when the bank is reordered; the index
// is the fallback for entries without ids.

#pragma once
#include <cstdint>
#include "ui.h"

namespace t3k_pedal {
namespace preset_io {

constexpr int kProtocolVersion = 1;
// Bank entries the firmware reads (the model library). MAX_MODELS in the app
// (app/src/lib/presets.ts) must match. Preset::model is a uint8_t: 255 at most.
constexpr int kMaxModels       = 64;
constexpr int kMaxLine         = 256; // a full #P line with a 24-character name is 219

// Identity of a bank entry from its two TONE3000 (or app-made local) ids;
// 0 when both are 0 (an entry packed without ids). FNV-1a over the 8 bytes,
// little-endian; never 0 otherwise. The app computes the same.
uint32_t ModelKey(uint32_t nam_id, uint32_t block2_id);

// What a write builds up between #BEGIN and #END.
struct Staging
{
    bool     open = false;
    Preset   presets[kNumPresets];
    uint32_t key[kNumPresets][2];
    Globals  glob;
};

// One line of the dump, without the trailing newline. Returns its length.
int FormatHeader(char* out, int size, int current, int num_models,
                 const char* fw_version);
int FormatGlobals(char* out, int size, const Globals& g);
int FormatPreset(char* out, int size, int index, const Preset& p, uint32_t k1,
                 uint32_t k2);

// Applies one '#' line to st. Returns false with a short reason in err on
// a line it can't take (unknown command, field out of range, #P before
// #BEGIN). #BEGIN and #END only set st.open: the caller fills st from the
// current state on #BEGIN and applies it on #END.
enum class Cmd : uint8_t
{
    NONE,
    BEGIN,
    END,
    GLOBALS,
    PRESET,
};
bool ParseLine(const char* line, Staging& st, Cmd& cmd, char* err, int err_size);

// Index of the bank entry for a channel: the entry whose key matches when
// key is not 0 and one does, else index. keys has num_models entries.
int ResolveModel(uint32_t key, int index, const uint32_t* keys, int num_models);

} // namespace preset_io
} // namespace t3k_pedal
