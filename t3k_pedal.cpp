// t3k_pedal — Neural Amp Modeler firmware, adapted from the TONE3000 × Daisy
// DIY Pedal firmware (MIT, see LICENSE) to the NAM pedal of the common Daisy
// Seed3 platform: ST7789 LCD, three encoders, two footswitches, bypass relay,
// watchdog. The audio engine, preset bank and USB commands are TONE3000's.
//
// Inference uses the A2-Lite Cortex-M7 engine from tone-3000/nam-a2-engine
// (git submodule at nam-a2-engine/): dependency-free C with Thumb-2/FPv5
// assembly kernels.  Engine code runs from ITCM, captures and engine instances live in
// DTCM, and the ring buffers in AXI SRAM, as the engine's README recommends.
//
// Presets are read from a bank in QSPI flash at MODEL_BANK_ADDR, written by
// the companion app (app/) or pack_models.py independently of the firmware.
// Each preset is one or two blocks:
//   block 1: an A2-Lite NAM capture (.namb)
//   block 2: another A2-Lite capture (e.g. pedal -> amp), or a cabinet IR
//
// Signal chain (gain staging mirrors the TONE3000 plugin, with the pedal's
// known analog levels standing in for the plugin's calibration setting):
//
//   input -> noise gate -> INPUT knob
//     -> [input calibration]  NAM 1  [calibrated hand-off | loudness normalize]
//     -> ( [input calibration]  NAM 2  [loudness normalize]
//        | cab IR, normalized to unity in-band gain )
//     -> 3-band EQ -> OUTPUT knob
//
//   input calibration   gain = kInputLevelDbu - capture input_level_dbu, so
//                       a capture with calibration data is hit at the level
//                       its creator used. Captures without it pass at unity.
//   calibrated hand-off NAM 1 into NAM 2 only, when NAM 1 carries
//                       output_level_dbu: gain = output_level_dbu -
//                       kInputLevelDbu, so NAM 2's calibration lands on the
//                       true level of plugging device A into device B.
//   loudness normalize  the last NAM block always: capture loudness ->
//                       -18 dB target (unity without data).
//
// Interface (step 2): the screens, pages and gestures of the spec, in ui.*.
//
// Audio (step 4): input calibration -> preset input -> gate (threshold,
// attack, release, hysteresis, Misura) -> model gain -> NAM [-> NAM 2 | IR]
// -> EQ -> volume x CH 2 level x master. Gain, volume, master, inputs and EQ
// ramp in kRampMs; a model change (CH 1/CH 2, preset) fades out and back in
// around the load. The open points of the spec are constants in
// t3k_pedal.h (gate position, ramp and fade times).
//
// MIDI (step 5): Program Change, CC bypass and CC canale in, Program Change
// or THRU out, in midi.* (see HandleMidi).
//
// Storage (step 3): presets, global settings and the last preset used live
// in the last 256 KB of the QSPI chip (storage.*, written through flash_raw.*
// from ITCM), outside the TONE3000 bank and the firmware; the pedal starts on
// the last preset used.

#include "daisy_seed.h"
#include "t3k_pedal.h"
#include "eq3band.h"
#include "dsp.h"
#include "controls.h"
#include "st7789.h"
#include "canvas.h"
#include "fonts.h"
#include "preset_io.h"
#include "ui.h"
#include "model_icons.h"
#include "model_faces.h"
#include "watchdog.h"
#include "storage.h"
#include "midi.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstring>

extern "C"
{
#include "nam_a2lite.h"
}
#include "namb_reader.h"

#include "daisyconvol/daisyconvol.h"
#include "daisyconvol_daisy/seed.h"

using namespace daisy;
using namespace t3k_pedal;

#ifdef LOGGING
#define LOG(fmt, ...) hw.PrintLine(fmt, ##__VA_ARGS__)
#else
#define LOG(fmt, ...) \
    do                \
    {                 \
    } while(0)
#endif

// ── Preset bank ───────────────────────────────────────────────────────────
//
// The bank lives at 0x90600000, past the firmware's QSPI region.  The
// companion app and pack_models.py target this address.
//
// Layout (all little-endian):
//   Header (64 bytes):
//     u32 magic        0x504D414E "NAMP"
//     u32 version      2
//     u32 num_presets
//     u32 icon_magic   "ICID" (0x44494349) when an icon table follows (else 0)
//     u32 icon_table   offset from bank start to u8 icon_num[num_presets]
//     u32 meta_magic   "META" (0x4154454D) when a capture table follows (else 0)
//     u32 meta_table   offset from bank start to the capture records
//     u32 meta_size    bytes per record (128 or more)
//     u32 reserved[8]
//   PresetEntry[num_presets] (64 bytes each):
//     char name[32]        null-padded ASCII
//     u32  nam_offset      block 1: offset from bank start to the .namb
//     u32  nam_size        block 1: .namb byte count (0 = empty preset)
//     u32  nam2_offset     block 2 as NAM: .namb offset (0 = none)
//     u32  nam2_size       block 2 as NAM: .namb byte count
//     u32  ir_offset       block 2 as IR: float32 sample offset (0 = none)
//     u32  ir_num_samples  block 2 as IR: sample count
//     u32  nam_model_id    TONE3000 model id of block 1 (0 = unknown)
//     u32  block2_model_id TONE3000 model id of block 2, NAM or IR (0 = unknown)
//   data blobs (4-byte aligned)
//   icon table (optional): icon_num[i] is the picture of entry i for PLAY,
//     a number from model_icons.cpp (the app's built-in pictures), 0 = none.
//     Banks without it leave icon_magic 0; the bank stays version 2, and
//     older firmware ignores the two words. (Banks from before firmware 0.8
//     carried photos, "ICN1" / "ICN2": they now show no picture.)
//   capture table (optional, firmware 0.10): one record per entry, block 1
//     then block 2, each char make[24], model[24], author[16] (ASCII,
//     NUL-padded, "" = unknown), for the "Capture" page; from firmware 0.11,
//     records of 136 bytes or more add u8 chain[2] at byte 128 (CaptureChain
//     in ui.h: amp, amp + cab, pedal, preamp, IR). Older firmware ignores the
//     three words.
//
// The model ids are bookkeeping for the companion app (the 'B' serial command
// below reports them so the app can rebuild its preset state from a plugged-in
// pedal); the firmware never acts on them.

static constexpr uint32_t MODEL_BANK_ADDR    = 0x90600000UL;
static constexpr uint32_t MODEL_BANK_MAGIC   = 0x504D414E; // "NAMP"
static constexpr uint32_t MODEL_BANK_VERSION = 2;
// Writable size of the bank region (the bootloader's DFU ends at 0x907BFFFF).
static constexpr uint32_t MODEL_BANK_SIZE    = 0x1C0000;
static constexpr uint32_t MODEL_ICON_MAGIC   = 0x44494349; // "ICID"
static constexpr uint32_t MODEL_META_MAGIC   = 0x4154454D; // "META"
static constexpr uint32_t kMetaBlockSize     = 64; // make[24] model[24] author[16]
static constexpr uint32_t kMetaChainOff      = 128; // u8 chain[2], records of 130+ bytes

// Maximum IR length supported.  At 48 kHz: 4096 samples ≈ 85 ms.  Must match
// DAISYCONVOL_MAX_IR in the Makefile and MAX_IR_TAPS in pack_models.py and the
// app; longer IRs in the bank are truncated at load.
static constexpr uint32_t kMaxIrLen = 4096;

struct ModelBankHeader
{
    uint32_t magic;
    uint32_t version;
    uint32_t num_presets;
    uint32_t icon_magic;
    uint32_t icon_table;
    uint32_t meta_magic;
    uint32_t meta_table;
    uint32_t meta_size;
    uint32_t reserved[8];
};
static_assert(sizeof(ModelBankHeader) == 64,
              "ModelBankHeader must be 64 bytes");

struct PresetEntry
{
    char     name[32];
    uint32_t nam_offset;     // block 1 .namb offset from bank start
    uint32_t nam_size;       // block 1 .namb size in bytes (0 = empty preset)
    uint32_t nam2_offset;    // block 2 .namb offset (0 = no second NAM)
    uint32_t nam2_size;      // block 2 .namb size in bytes
    uint32_t ir_offset;       // block 2 IR float32 data offset (0 = no IR)
    uint32_t ir_num_samples;  // block 2 IR length in float32 samples
    uint32_t nam_model_id;    // TONE3000 model id, block 1 (0 = unknown)
    uint32_t block2_model_id; // TONE3000 model id, block 2 (0 = unknown)
};
static_assert(sizeof(PresetEntry) == 64, "PresetEntry must be 64 bytes");

// ── Hardware objects ──────────────────────────────────────────────────────

static constexpr const char* kFirmwareVersion = "0.19";

static DaisySeed hw;
static St7789    lcd;
static GPIO      relay;

// Whole-callback cycle counts against the 1 ms block deadline (48 frames at
// 48 kHz, 480,000 cycles at 480 MHz). An overrun is audible as a dropout.
static constexpr uint32_t kBlockBudgetCycles = 480000;
static volatile uint32_t  cb_count           = 0; // also the watchdog's sign of life
static volatile uint32_t  cb_cycles          = 0; // last block
static volatile uint32_t  cb_max_cycles      = 0;
static volatile uint32_t  cb_overruns        = 0;

// Refresh the watchdog during long main-loop work (preset loading). It only
// refreshes while the audio callback keeps running.
static inline void KeepAlive()
{
    watchdog::KickIfAlive(cb_count);
}

// Currently loaded preset (index into the bank).
static volatile int current_preset = 0;

// Peak levels for the IN and OUT meters: the callback raises them, the main
// loop reads and clears them each frame. IN is after the input calibration,
// OUT after volume, channel level and master.
static volatile float peak_in  = 0.0f;
static volatile float peak_out = 0.0f;

static NAM_DTCM Eq3Band eq;

// USB serial commands. Single bytes, acted on in the main loop outside the
// ISR context:
//   'D'  reset into the Daisy bootloader (DFU) — used by the app and
//        `make program-dfu PORT=` / `pack_models.py --port` before flashing
//   'B'  print the preset bank directory (see PrintBankDirectory) — used by
//        the app's "Sync from pedal"
//   'P'  print the presets and global settings (preset_io.h)
// and lines that start with '#' and end with '\n', which write the presets
// (preset_io.h). Bytes inside such a line are never taken as single-byte
// commands, so a name can't trigger DFU.
static volatile bool dfu_requested     = false;
static volatile bool bank_requested    = false;
static volatile bool presets_requested = false;

// Received '#' lines, from the receive callback to the main loop.
static constexpr int kRxLines = 16;
static char          rx_lines[kRxLines][preset_io::kMaxLine + 1];
static volatile int  rx_head = 0, rx_tail = 0; // written by ISR / main loop
static char          rx_cur[preset_io::kMaxLine + 1];
static int           rx_len      = -1; // -1: not inside a '#' line
static volatile bool rx_overflow = false;

static void OnUsbReceive(uint8_t* buf, uint32_t* len)
{
    for(uint32_t i = 0; i < *len; i++)
    {
        const char c = (char)buf[i];
        if(rx_len >= 0)
        {
            if(c == '\n')
            {
                rx_cur[rx_len] = '\0';
                const int next = (rx_head + 1) % kRxLines;
                if(next == rx_tail)
                    rx_overflow = true;
                else
                {
                    memcpy(rx_lines[rx_head], rx_cur, rx_len + 1);
                    rx_head = next;
                }
                rx_len = -1;
            }
            else if(rx_len < preset_io::kMaxLine)
                rx_cur[rx_len++] = c;
            else
                rx_overflow = true; // the line is cut; #END reports it
            continue;
        }
        if(c == '#')
        {
            rx_cur[0] = '#';
            rx_len    = 1;
        }
        else if(c == 'D')
        {
            dfu_requested = true;
            return;
        }
        else if(c == 'B')
            bank_requested = true;
        else if(c == 'P')
            presets_requested = true;
    }
}

// Targets written by the main loop; the audio callback ramps to them in
// kRampMs (see Ramp) so encoder steps don't click.
static volatile float cal_gain      = 1.0f; // input calibration (Sistema)
static volatile float trim_gain     = 1.0f; // preset input
static volatile float gain          = 1.0f; // model gain
static volatile float volume        = 1.0f; // preset volume x CH 2 level x master
static volatile float eq_db[3]      = {0.0f, 0.0f, 0.0f}; // bass, mid, treble; 0 when off
// true while the relay puts the pedal in circuit. The callback runs the
// chain only then; in bypass the relay routes the input jack to the output
// jack and the DSP output is not heard.
static volatile bool  effect_active = false;
// Anti-pop: the main loop sets out_target to 0 before switching the relay
// and back to 1 once the contacts have settled; the callback ramps
// out_level to it in kMuteRampMs.
static constexpr float kMuteRampMs = t3k_pedal::kChannelFadeMs;
static volatile float  out_target  = 0.0f;
static volatile float  out_level   = 0.0f;

// A2-Lite engine memory for the two NAM blocks, placed as the engine's README
// recommends: captures and instances (head buffer, scratch, layer
// descriptors) in DTCM; the ~100 KB of ring buffers per instance in AXI SRAM
// behind the D-cache.  Block 2's instance is only used when a preset chains
// two captures.
static constexpr int                 kNumNamBlocks = 2;
static NAM_DTCM nam_a2lite_weights_t nam_weights[kNumNamBlocks];
static NAM_DTCM nam_a2lite_t         nam_inst[kNumNamBlocks];
static nam_a2lite_state_t            nam_state[kNumNamBlocks];
// Per-block gain staging, computed at preset load (see StageChain):
//   nam_pre_gain   into the model: input calibration
//   nam_post_gain  out of the model: calibrated hand-off or loudness normalize
static volatile float                nam_pre_gain[kNumNamBlocks]  = {1.0f, 1.0f};
static volatile float                nam_post_gain[kNumNamBlocks] = {1.0f, 1.0f};
static volatile bool                 nam2_loaded  = false; // block 2 is a NAM capture
static volatile bool                 model_loaded = false;

static constexpr size_t kMaxBlockSize = NAM_A2LITE_MAX_BUFFER_SIZE;
static NAM_DTCM float   mono_in[kMaxBlockSize];
static NAM_DTCM float   mono_out[kMaxBlockSize];

// Cabinet IR convolution: daisyConvol's zero-latency partitioned convolver.
//
// The engine needs a power-of-two block, so it runs 16-sample blocks, three
// per 48-frame callback (see IrProcess); its default geometry for a 4096-sample
// IR is then 16 x 16 + 30 x 128 partitions, all inside the callback. Arenas
// as its README recommends: the per-callback state (fast) and the FFT tables
// in DTCM, the stage-1 spectra and delay line (medium, 60 KB) in AXI SRAM.
using daisyconvol::ConvEngine;
static constexpr size_t kConvBlock = 16;
static_assert(kMaxBlockSize % kConvBlock == 0,
              "the audio block must be a multiple of the convolver block");

static constexpr ConvEngine::Config MakeConvConfig()
{
    ConvEngine::Config c;
    c.block_size       = kConvBlock;
    c.max_ir_len       = kMaxIrLen;
    c.allow_background = false; // cabinets only: no main-loop stage
    c.get_cycles       = daisyconvol_daisy::CycleCount;
    return c;
}
static constexpr ConvEngine::Config kConvConfig = MakeConvConfig();
static_assert(ConvEngine::FastFloats(kConvConfig) > 0, "invalid convolver config");
static_assert(ConvEngine::SlowFloats(kConvConfig) == 0, "cabinet IRs need no SDRAM");

alignas(32) static NAM_DTCM float conv_fast[ConvEngine::FastFloats(kConvConfig)];
alignas(32) static float conv_medium[ConvEngine::MediumFloats(kConvConfig)];
alignas(32) static NAM_DTCM uint8_t
                  conv_fft_tables[ConvEngine::FftTableBytes(kConvConfig)];
static ConvEngine conv;
static bool       conv_ready  = false; // Init succeeded
static volatile bool  g_ir_loaded = false; // block 2 is a cabinet IR
static volatile float g_ir_gain   = 1.0f;  // gain staging, see IrGain

// ── Noise gate ────────────────────────────────────────────────────────────
//
// The spec's gate (pages Gate and Gate e ingresso): threshold, attack,
// release, hysteresis and what it measures.
//   - Power envelope over ~5 ms of the measured signal.
//   - Opens when the envelope reaches the threshold, closes when it falls
//     below threshold - hysteresis: no chatter on a decaying note.
//   - Gain moves linearly: 0 -> 1 in "attack", 1 -> 0 in "release".
//   - "Misura": Ingresso = the pedal's input (after the calibration),
//     Blocco = the signal entering the gate (after the preset input, or the
//     model's output when the gate sits after the model; kGateAfterModel).
//   - Off: the gain goes back to 1 at the attack rate.
// Parameters are written by the main loop (GateParams) and picked up once
// per block.

static GateParams gate_params; // main loop -> callback
static NAM_DTCM NoiseGate gate;
// The pedal's input after the calibration, for "Misura: Ingresso".
static NAM_DTCM float     det_in[NAM_A2LITE_MAX_BUFFER_SIZE];

// ── Capture metadata and gain staging ─────────────────────────────────────
//
// .namb metadata block (format v1, bytes 32..79 of the file):
//   32 u8 version major, 33 minor, 34 patch
//   35 u8 flags            0x01 loudness, 0x02 input level, 0x04 output level
//   36 f64 sample_rate
//   44 f64 loudness         dB, as measured by the trainer
//   52 f64 input_level_dbu  "send level": dBu at the gear for 0 dBFS
//   60 f64 output_level_dbu "return level": dBu that produced 0 dBFS back
//   68 reserved[12]
static constexpr size_t  kNambMetaSize      = 80;
static constexpr size_t  kNambMetaFlagsOff  = 35;
static constexpr size_t  kNambLoudnessOff   = 44;
static constexpr size_t  kNambInputDbuOff   = 52;
static constexpr size_t  kNambOutputDbuOff  = 60;
static constexpr uint8_t kMetaHasLoudness   = 0x01;
static constexpr uint8_t kMetaHasInputDbu   = 0x02;
static constexpr uint8_t kMetaHasOutputDbu  = 0x04;

struct CaptureMeta
{
    bool  has_loudness = false;
    bool  has_input    = false;
    bool  has_output   = false;
    float loudness     = 0.0f; // dB
    float input_dbu    = 0.0f;
    float output_dbu   = 0.0f;
};
static CaptureMeta nam_meta[kNumNamBlocks];

static float ReadF64(const uint8_t* p)
{
    double v;
    memcpy(&v, p, sizeof(v));
    return (float)v;
}

// Pull the gain-staging fields out of a .namb, applying the same sanity
// ranges as the plugin: a flagged value outside them counts as absent.
static CaptureMeta ReadCaptureMeta(const uint8_t* data, uint32_t size)
{
    CaptureMeta m;
    if(size < kNambMetaSize)
        return m;
    const uint8_t flags = data[kNambMetaFlagsOff];
    if(flags & kMetaHasLoudness)
    {
        m.loudness     = ReadF64(data + kNambLoudnessOff);
        m.has_loudness = std::isfinite(m.loudness) && m.loudness > -100.0f
                         && m.loudness <= 0.0f;
    }
    if(flags & kMetaHasInputDbu)
    {
        m.input_dbu = ReadF64(data + kNambInputDbuOff);
        m.has_input = std::isfinite(m.input_dbu) && m.input_dbu >= -60.0f
                      && m.input_dbu <= 60.0f;
    }
    if(flags & kMetaHasOutputDbu)
    {
        m.output_dbu = ReadF64(data + kNambOutputDbuOff);
        m.has_output = std::isfinite(m.output_dbu) && m.output_dbu >= -60.0f
                       && m.output_dbu <= 60.0f;
    }
    return m;
}

static constexpr float kTargetLoudnessDb = -18.0f;

static inline float DbToGain(float db)
{
    return powf(10.0f, db / 20.0f);
}

// Input calibration: hit the capture at the level its creator used.
static float InputCalibrationDb(const CaptureMeta& m)
{
    return m.has_input ? (kInputLevelDbu - m.input_dbu) : 0.0f;
}

// Loudness normalization: capture loudness -> target. No clamp on the gain:
// the only limit is the sanity range ReadCaptureMeta applies to the loudness
// itself (-100..0 dB), which bounds it to -18..+82 dB.
static float NormalizeDb(const CaptureMeta& m)
{
    return m.has_loudness ? (kTargetLoudnessDb - m.loudness) : 0.0f;
}

// Compute every NAM block's pre/post gain for the loaded preset. Called from
// LoadPreset once both blocks are known, before audio resumes.
//
// Post-model gain is calibrated hand-off OR normalization, never both (as
// in the plugin): the hand-off applies only to a NAM feeding another NAM
// and only when it carries output_level_dbu; the last NAM block always
// normalizes, so overall level doesn't swing with each capture's metadata.
static void StageChain()
{
    const int last_nam = nam2_loaded ? 1 : 0;
    for(int slot = 0; slot <= last_nam; slot++)
    {
        const CaptureMeta& m   = nam_meta[slot];
        const float        pre = InputCalibrationDb(m);
        float              post;
        const char*        post_why;
        if(slot < last_nam && m.has_output)
        {
            post     = m.output_dbu - kInputLevelDbu; // no clamp: physical level
            post_why = "hand-off";
        }
        else
        {
            post     = NormalizeDb(m);
            post_why = m.has_loudness ? "normalize" : "normalize (no loudness: unity)";
        }
        nam_pre_gain[slot]  = DbToGain(pre);
        nam_post_gain[slot] = DbToGain(post);
        (void)post_why; // only read by LOG
        LOG("  NAM %d staging: in %+.1f dB (%s)  out %+.1f dB (%s)",
            slot + 1,
            pre,
            m.has_input ? "calibrated" : "no input level: unity",
            post,
            post_why);
    }
}

// Cabinet IR gain: unity in-band.
//
// The kernel is scaled so its mean power response over the guitar band
// (100 Hz – 5 kHz, log-spaced, i.e. pink-weighted) is 0 dB. A cab then
// leaves the loudness of the normalized NAM block essentially unchanged, so
// a NAM-only preset and a NAM -> IR preset sit at the same level and the
// -18 dB loudness target holds through the whole chain.
//
// This deliberately differs from the plugin's IR block (unit-energy
// normalization followed by a fixed -18 dB cab pad). A unit-energy cab
// kernel has ~+7 dB of in-band gain (its energy is concentrated in the
// bottom fifth of the spectrum), so the plugin's pad lands the block ~11 dB
// below unity, which its ±24 dB block / main Out knobs absorb. The pedal's
// OUTPUT only attenuates, so that convention would leave every IR preset
// ~10 dB under its NAM-only neighbours with no way to make it up.
//
// Measured directly: a 64-point DFT of the kernel at log-spaced frequencies
// (256K MACs for a 4096-sample IR, a few ms once per preset load). Applied
// to the convolver's output, one multiply per sample.
static constexpr float kIrBandLoHz   = 100.0f;
static constexpr float kIrBandHiHz   = 5000.0f;
static constexpr int   kIrBandPoints = 64;
static constexpr float kIrGainMaxDb  = 24.0f; // sanity clamp either way

static float IrGain(const float* taps, uint32_t n, float sample_rate)
{
    double acc = 0.0;
    for(int k = 0; k < kIrBandPoints; k++)
    {
        const double f = kIrBandLoHz
                         * pow((double)(kIrBandHiHz / kIrBandLoHz),
                               (double)k / (kIrBandPoints - 1));
        const double w  = 2.0 * M_PI * f / sample_rate;
        const double cw = cos(w), sw = sin(w);
        // Recurrence for cos(w·i), sin(w·i): no per-tap transcendental.
        double c = 1.0, s = 0.0, re = 0.0, im = 0.0;
        for(uint32_t i = 0; i < n; i++)
        {
            re += taps[i] * c;
            im += taps[i] * s;
            const double c2 = c * cw - s * sw;
            s               = s * cw + c * sw;
            c               = c2;
        }
        acc += re * re + im * im;
    }
    const double mean_h2 = acc / kIrBandPoints;
    float        db      = 0.0f;
    if(mean_h2 > 0.0 && std::isfinite(mean_h2))
        db = (float)(-10.0 * log10(mean_h2));
    db = fmaxf(-kIrGainMaxDb, fminf(kIrGainMaxDb, db));
    LOG("  IR staging: in-band (%.0f-%.0f Hz) gain %+.1f dB -> normalize %+.1f dB",
        kIrBandLoHz,
        kIrBandHiHz,
        (float)(10.0 * log10(mean_h2)),
        db);
    return DbToGain(db);
}

// ── Model loading ─────────────────────────────────────────────────────────

// Validate a .namb capture in place and load it into NAM block `slot`: parse
// the container (zero-copy: weights point into XIP QSPI), check its CRC,
// confirm it is an A2-Lite capture, pack the weights, and bind + clear the
// instance.  Nothing is written into the engine unless every check passes.
// Does not prewarm.  Must not run while the audio callback is processing:
// callers clear model_loaded first.
static bool LoadCapture(int slot, const uint8_t* data, uint32_t size)
{
    namb_model_t  m;
    namb_status_t st = namb_parse(data, size, &m);
    if(st == NAMB_OK)
        st = namb_verify_crc(data, size);
    if(st == NAMB_OK)
        st = namb_check_a2lite(&m);
    if(st != NAMB_OK)
    {
        LOG("  namb: %s (not an A2-Lite .namb?)", namb_status_str(st));
        return false;
    }
    LOG("  weights: count=%lu  channels=%u  layers=%u",
        (unsigned long)m.weight_count,
        (unsigned)m.channels,
        (unsigned)m.num_layers);

    if(nam_a2lite_load_weights(&nam_weights[slot], m.weights, (int)m.weight_count) != 0)
    {
        LOG("  nam_a2lite_load_weights failed (weight count mismatch)");
        return false;
    }
    nam_a2lite_init(&nam_inst[slot], &nam_weights[slot], &nam_state[slot]);
    nam_meta[slot] = ReadCaptureMeta(data, size);
    LOG("  meta: loudness %s%.1f dB  in %s%.1f dBu  out %s%.1f dBu",
        nam_meta[slot].has_loudness ? "" : "(none) ",
        nam_meta[slot].loudness,
        nam_meta[slot].has_input ? "" : "(none) ",
        nam_meta[slot].input_dbu,
        nam_meta[slot].has_output ? "" : "(none) ",
        nam_meta[slot].output_dbu);
    return true;
}

// Load a cabinet IR from the bank into the convolver (computes its partition
// spectra and clears the engine's delay lines). Audio must not be calling
// IrProcess meanwhile: LoadPreset runs with the chain bypassed.
static bool LoadIr(uint32_t ir_offset, uint32_t ir_num_samples)
{
    uint32_t taps = ir_num_samples;
    if(taps > kMaxIrLen)
    {
        LOG("  IR: %lu taps truncated to %lu",
            (unsigned long)taps,
            (unsigned long)kMaxIrLen);
        taps = kMaxIrLen;
    }

    // IR float32 data sits directly in XIP QSPI (4-byte aligned by packer).
    const float* ir_src
        = reinterpret_cast<const float*>(MODEL_BANK_ADDR + ir_offset);

    if(!conv_ready || !conv.SetIR(ir_src, taps))
    {
        LOG("  IR: rejected (convolver not ready, or non-finite samples)");
        return false;
    }
    g_ir_gain = IrGain(ir_src, taps, hw.AudioSampleRate());
    LOG("  IR: %lu taps (%.1f ms)", (unsigned long)taps, (float)taps / 48.0f);
    return true;
}

// Load the preset at the given index from the QSPI bank.
// Returns true on success; on failure the audio callback stays in bypass.
static bool LoadPreset(uint32_t idx)
{
    const ModelBankHeader* bank
        = reinterpret_cast<const ModelBankHeader*>(MODEL_BANK_ADDR);

    if(bank->magic != MODEL_BANK_MAGIC)
    {
        LOG("  no preset bank at 0x%08lX (magic=0x%08lX)",
            (unsigned long)MODEL_BANK_ADDR,
            (unsigned long)bank->magic);
        return false;
    }
    if(bank->version != MODEL_BANK_VERSION)
    {
        LOG("  bank version %lu, firmware needs %lu: reflash the presets",
            (unsigned long)bank->version,
            (unsigned long)MODEL_BANK_VERSION);
        return false;
    }
    if(bank->num_presets == 0)
    {
        LOG("  preset bank is empty");
        return false;
    }

    if(idx >= bank->num_presets)
        idx = 0;

    const PresetEntry* entries = reinterpret_cast<const PresetEntry*>(
        reinterpret_cast<const uint8_t*>(bank) + sizeof(ModelBankHeader));
    const PresetEntry& e = entries[idx];

    // Bank data in QSPI is 4-byte aligned: MODEL_BANK_ADDR is aligned, the
    // header and entries are multiples of 4 bytes, and the packer pads blobs
    // to 4-byte boundaries.
    const uint8_t* base = reinterpret_cast<const uint8_t*>(MODEL_BANK_ADDR);

    LOG("  preset %lu/%lu: \"%s\"",
        (unsigned long)(idx + 1),
        (unsigned long)bank->num_presets,
        e.name);

    // The companion app always writes 4 entries (one per rotary position)
    // and marks unassigned presets with a zero-size block 1. Treat those as
    // "no model": the caller leaves model_loaded=false and audio passes through.
    if(e.nam_size == 0)
    {
        LOG("  preset is empty (no model assigned)");
        return false;
    }

    // ── Block 1: NAM ──────────────────────────────────────────────────────
    LOG("  NAM: %lu bytes", (unsigned long)e.nam_size);
    if(!LoadCapture(0, base + e.nam_offset, e.nam_size))
        return false;
    KeepAlive();

    // ── Block 2: NAM or cabinet IR ────────────────────────────────────────
    // Clear both regardless of what the new preset carries.
    nam2_loaded = false;
    g_ir_loaded = false;

    if(e.nam2_size != 0)
    {
        LOG("  NAM 2: %lu bytes", (unsigned long)e.nam2_size);
        if(!LoadCapture(1, base + e.nam2_offset, e.nam2_size))
            return false;
        nam2_loaded = true;
        KeepAlive();
    }
    else if(e.ir_offset != 0 && e.ir_num_samples > 0)
    {
        if(!LoadIr(e.ir_offset, e.ir_num_samples))
            return false;
        g_ir_loaded = true;
        KeepAlive();
    }
    else
    {
        LOG("  block 2: none");
    }

    StageChain();

    LOG("  prewarming (%d samples)...", NAM_A2LITE_PREWARM_SAMPLES);
#ifdef LOGGING
    uint32_t t0 = System::GetNow();
#endif
    // ~6,300 samples of silence per capture: tens of ms each, so refresh the
    // watchdog between them.
    nam_a2lite_prewarm(&nam_inst[0]);
    KeepAlive();
    if(nam2_loaded)
    {
        nam_a2lite_prewarm(&nam_inst[1]);
        KeepAlive();
    }
    LOG("  preset ready (%lu ms)", (unsigned long)(System::GetNow() - t0));
    return true;
}

// ── UI helpers ────────────────────────────────────────────────────────────

static uint32_t GetBankNumPresets()
{
    const ModelBankHeader* bank
        = reinterpret_cast<const ModelBankHeader*>(MODEL_BANK_ADDR);
    if(bank->magic != MODEL_BANK_MAGIC || bank->version != MODEL_BANK_VERSION)
        return 0;
    return bank->num_presets;
}

// Picture number of bank entry i (model_icons.h), 0 = none.
static int BankIconNum(uint32_t i)
{
    const ModelBankHeader* bank
        = reinterpret_cast<const ModelBankHeader*>(MODEL_BANK_ADDR);
    const uint32_t table = bank->icon_table;
    if(GetBankNumPresets() == 0 || bank->icon_magic != MODEL_ICON_MAGIC || i >= bank->num_presets
       || table < sizeof(ModelBankHeader) || table + bank->num_presets > MODEL_BANK_SIZE)
        return 0;
    return reinterpret_cast<const uint8_t*>(MODEL_BANK_ADDR + table)[i];
}

static bool PrintRawLine(const char* s); // with PrintPresets, below

// Answer the 'B' serial command: the bank directory as text, one preset per
// line, between fixed begin/end markers so a reader can find it in a stream
// that may also carry LOGGING output. Always available (StartLog is called
// unconditionally). The name is the last field so it needs no escaping.
//
//   T3K-BANK-BEGIN
//   version=2 presets=4 current=2
//   preset=1 nam=1 nam_id=476289 block2=ir block2_id=1234 icon=1 name=Plexi
//   preset=2 nam=0 nam_id=0 block2=none block2_id=0 icon=0 name=(empty)
//   ...
//   T3K-BANK-END
//
// A missing or unreadable bank reports `error=...` in place of the entries.
static void PrintBankDirectory()
{
    char line[160];
    const ModelBankHeader* bank
        = reinterpret_cast<const ModelBankHeader*>(MODEL_BANK_ADDR);
    if(!PrintRawLine("T3K-BANK-BEGIN"))
        return; // no host reading
    if(bank->magic != MODEL_BANK_MAGIC)
        PrintRawLine("error=no bank");
    else if(bank->version != MODEL_BANK_VERSION)
    {
        snprintf(line, sizeof(line), "error=bank version %lu, firmware needs %lu",
                 (unsigned long)bank->version, (unsigned long)MODEL_BANK_VERSION);
        PrintRawLine(line);
    }
    else
    {
        snprintf(line, sizeof(line), "version=%lu presets=%lu current=%d",
                 (unsigned long)bank->version, (unsigned long)bank->num_presets,
                 current_preset + 1);
        PrintRawLine(line);
        const PresetEntry* entries = reinterpret_cast<const PresetEntry*>(
            reinterpret_cast<const uint8_t*>(bank) + sizeof(ModelBankHeader));
        for(uint32_t i = 0; i < bank->num_presets && i < (uint32_t)preset_io::kMaxModels; i++)
        {
            const PresetEntry& e = entries[i];
            char               name[sizeof(e.name) + 1];
            memcpy(name, e.name, sizeof(e.name));
            name[sizeof(e.name)] = '\0';
            const char* block2 = e.nam2_size != 0 ? "nam"
                                 : (e.ir_offset != 0 && e.ir_num_samples > 0) ? "ir"
                                                                               : "none";
            snprintf(line, sizeof(line), "preset=%lu nam=%d nam_id=%lu block2=%s block2_id=%lu icon=%d name=%s",
                     (unsigned long)(i + 1),
                     e.nam_size != 0 ? 1 : 0,
                     (unsigned long)e.nam_model_id,
                     block2,
                     (unsigned long)e.block2_model_id,
                     BankIconNum(i),
                     name);
            if(!PrintRawLine(line))
                return;
        }
    }
    PrintRawLine("T3K-BANK-END");
}

// Name of preset idx from the bank, for the screen. "(vuoto)" for a preset
// without a model, "(nessun banco)" when no bank is flashed.
static void GetPresetName(int idx, char* out, size_t size)
{
    const ModelBankHeader* bank
        = reinterpret_cast<const ModelBankHeader*>(MODEL_BANK_ADDR);
    if(GetBankNumPresets() == 0 || idx < 0 || (uint32_t)idx >= bank->num_presets)
    {
        snprintf(out, size, "(nessun banco)");
        return;
    }
    const PresetEntry& e = reinterpret_cast<const PresetEntry*>(
        reinterpret_cast<const uint8_t*>(bank) + sizeof(ModelBankHeader))[idx];
    if(e.nam_size == 0)
    {
        snprintf(out, size, "(vuoto)");
        return;
    }
    size_t n = 0;
    while(n + 1 < size && n < sizeof(e.name) && e.name[n])
    {
        out[n] = e.name[n];
        n++;
    }
    out[n] = '\0';
}

static void SwitchToPreset(int idx)
{
    model_loaded = false; // audio falls through to passthrough while we reload
    System::Delay(3);     // let an in-flight callback finish with the engine
    LOG("Switching to preset %d", idx + 1);
    model_loaded = LoadPreset((uint32_t)idx);
    LOG("Preset load: %s", model_loaded ? "OK" : "FAILED");
    current_preset = idx;
}

// ── Bypass relay ──────────────────────────────────────────────────────────
//
// Anti-pop sequence (project document, "Bypass ibrido a relè"): mute the
// output, switch the relay, wait for the contacts to settle, ramp back up.
// The G6K operates in about 3 ms and bounces briefly; 10 ms covers both.
// The 1 MΩ resistors to ground on the jacks drain any DC.

static constexpr uint32_t kRelaySettleMs  = 10;
static constexpr uint32_t kMuteTimeoutMs  = 20; // if audio is not running

struct BypassControl
{
    enum class Phase
    {
        IDLE,
        MUTING,   // waiting for out_level to reach 0
        SETTLING, // relay switched, waiting for the contacts
    };
    Phase    phase       = Phase::IDLE;
    bool     want_active = false; // last requested state
    uint32_t t0          = 0;

    void Request(bool active) { want_active = active; }
    void Toggle() { want_active = !want_active; }

    void Update(uint32_t now)
    {
        switch(phase)
        {
            case Phase::IDLE:
                if(want_active != effect_active)
                {
                    out_target = 0.0f;
                    phase      = Phase::MUTING;
                    t0         = now;
                }
                break;
            case Phase::MUTING:
                if(out_level <= 0.0f || now - t0 >= kMuteTimeoutMs)
                {
                    effect_active = want_active;
                    relay.Write(want_active);
                    phase = Phase::SETTLING;
                    t0    = now;
                }
                break;
            case Phase::SETTLING:
                if(now - t0 >= kRelaySettleMs)
                {
                    out_target = 1.0f;
                    phase      = Phase::IDLE; // a request made meanwhile runs next
                }
                break;
        }
    }
};
static BypassControl bypass;

// Work that has to happen with the output muted: a model change (while the
// engine reloads, the callback falls back to passthrough, which would be
// heard as a burst of dry signal; crossfades come in step 4) and writing the
// flash (the callback can't run at all then: flash_raw.h). Both in one dip
// when they come together.
static bool MutedWork(int model, storage::Record* save)
{
    const float restore = out_target;
    out_target          = 0.0f;
    const uint32_t t0   = System::GetNow();
    while(out_level > 0.0f && System::GetNow() - t0 < kMuteTimeoutMs)
        System::Delay(1);
    bool saved = true;
    if(save)
    {
        // Two more blocks, so both halves of the DMA buffer hold silence:
        // the DMA keeps replaying them while the flash is written.
        const uint32_t c0 = cb_count;
        while(cb_count - c0 < 3 && System::GetNow() - t0 < kMuteTimeoutMs + 5) {}
        KeepAlive();
        saved = storage::Save(*save);
        LOG("Settings saved: %s, %lu ms", saved ? "OK" : "FAILED",
            (unsigned long)storage::LastSaveMs());
    }
    if(model >= 0)
        SwitchToPreset(model);
    out_target = restore;
    return saved;
}


// ── IR convolution ────────────────────────────────────────────────────────
//
// The convolver runs kConvBlock-sample blocks, so a callback's block is fed
// through it in slices; zero added latency either way. src and dst may alias.

static void IrProcess(const float* src, float* dst, uint32_t block_size)
{
    for(uint32_t i = 0; i < block_size; i += kConvBlock)
        conv.ProcessBlock(src + i, dst + i, kConvBlock);
    const float g = g_ir_gain;
    for(uint32_t i = 0; i < block_size; i++)
        dst[i] *= g;
}

// ── Signal chain ──────────────────────────────────────────────────────────

// Run the loaded preset on mono_in (gated, INPUT-knob-scaled input) and
// return the buffer holding the result (mono_out or mono_in).  The two
// buffers are ping-ponged so no block is ever copied:
//   NAM 1:  mono_in  → mono_out
//   NAM 2:  mono_out → mono_in   (block 2 as NAM; mono_in is free by then)
//   IR:     mono_out → mono_in   (block 2 as IR; never together with NAM 2)
//   EQ:     in place, after the whole block chain
// Each NAM block is wrapped in its pre gain (input calibration) and post
// gain (calibrated hand-off or loudness normalize); the IR's gain staging is
// applied inside IrProcess. See StageChain / IrGain.
static inline void NamBlock(int slot, float* in, float* out, size_t num_frames)
{
    const float pre  = nam_pre_gain[slot];
    const float post = nam_post_gain[slot];
    if(pre != 1.0f)
        for(size_t i = 0; i < num_frames; i++)
            in[i] *= pre;
    nam_a2lite_process(&nam_inst[slot],
                       (const float* const*)&in,
                       &out,
                       (int)num_frames);
    if(post != 1.0f)
        for(size_t i = 0; i < num_frames; i++)
            out[i] *= post;
}

static inline const float* ProcessChain(size_t num_frames)
{
    NamBlock(0, mono_in, mono_out, num_frames);
    float* out = mono_out;

    // Block 2: second capture or cabinet IR, each mono_out → mono_in.
    if(nam2_loaded)
    {
        NamBlock(1, mono_out, mono_in, num_frames);
        out = mono_in;
    }
    else if(g_ir_loaded)
    {
        IrProcess(mono_out, mono_in, num_frames);
        out = mono_in;
    }

    if(t3k_pedal::kGateAfterModel)
        gate.Process(out, gate.p.measure_input ? det_in : out, num_frames);

    // Tone stack on the finished chain.
    for(size_t i = 0; i < num_frames; i++)
        out[i] = eq.Process(out[i]);
    return out;
}

// ── Audio callback ────────────────────────────────────────────────────────

// The spec's ramps: when a target moves, the value goes there in a straight
// line over kRampMs (one step per callback, interpolated across the block),
// so an encoder step never jumps and a big change doesn't crawl.
static Ramp  cal_ramp, trim_ramp, gain_ramp, volume_ramp;
static Ramp  eq_ramp[3] = {{0.0f, 0.0f, 0.0f, 0}, {0.0f, 0.0f, 0.0f, 0}, {0.0f, 0.0f, 0.0f, 0}};
static float eq_set[3] = {0.0f, 0.0f, 0.0f}; // what the EQ's coefficients hold

static void AudioCallback(AudioHandle::InterleavingInputBuffer  in,
                          AudioHandle::InterleavingOutputBuffer out,
                          size_t                                size)
{
    const uint32_t cyc0 = DWT->CYCCNT;
    cb_count++;
    size_t num_frames = size / 2;
    const float inv_n = 1.0f / (float)num_frames;
    const int   ramp_blocks
        = (int)(t3k_pedal::kRampMs * 0.001f * hw.AudioSampleRate() * inv_n + 0.5f);

    const float c0 = cal_ramp.now, c1 = cal_ramp.Next(cal_gain, ramp_blocks);
    const float t0 = trim_ramp.now, t1 = trim_ramp.Next(trim_gain, ramp_blocks);
    const float g0 = gain_ramp.now, g1 = gain_ramp.Next(gain, ramp_blocks);
    const float v0 = volume_ramp.now, v1 = volume_ramp.Next(volume, ramp_blocks);
    const float c_step = (c1 - c0) * inv_n, t_step = (t1 - t0) * inv_n;
    const float g_step = (g1 - g0) * inv_n, v_step = (v1 - v0) * inv_n;

    // EQ: ramp the band gains in dB and recompute a band's coefficients
    // only while it moves (a few trig calls per block).
    for(int b = 0; b < 3; b++)
    {
        const float db = eq_ramp[b].Next(eq_db[b], ramp_blocks);
        if(db != eq_set[b])
        {
            eq_set[b] = db;
            if(b == 0)
                eq.SetBass(db);
            else if(b == 1)
                eq.SetMid(db);
            else
                eq.SetTreble(db);
        }
    }
    gate.p = gate_params;

    // Anti-pop mute ramp, per sample.
    const float mute_step = 1.0f / (kMuteRampMs * 0.001f * hw.AudioSampleRate());
    const float mute_to   = out_target;
    float       mute      = out_level;
    float       pk_in = 0.0f, pk_out = 0.0f;

    // Input: calibration (det_in, the IN meter), then the preset input.
    float cg = c0, tg = t0;
    for(size_t i = 0; i < num_frames; i++)
    {
        cg += c_step;
        tg += t_step;
        const float x = in[i * 2] * cg;
        pk_in         = fmaxf(pk_in, fabsf(x));
        det_in[i]     = x;
        mono_in[i]    = x * tg;
    }

    const float* src;
    if(model_loaded && effect_active)
    {
        if(!t3k_pedal::kGateAfterModel)
            gate.Process(mono_in, gate.p.measure_input ? det_in : mono_in, num_frames);
        float g = g0;
        for(size_t i = 0; i < num_frames; i++)
        {
            g += g_step;
            mono_in[i] *= g;
        }
        src = ProcessChain(num_frames);
    }
    else
    {
        // Relay bypass (the jacks are wired straight through, this output
        // is not heard) or no model loaded: pass the input through.
        src = mono_in;
    }

    float v = v0;
    for(size_t i = 0; i < num_frames; i++)
    {
        v += v_step;
        mute += mute < mute_to ? mute_step : (mute > mute_to ? -mute_step : 0.0f);
        mute = fminf(1.0f, fmaxf(0.0f, mute));
        float s = src[i] * v;
        pk_out  = fmaxf(pk_out, fabsf(s));
        s *= mute;
        out[i * 2]     = s;
        out[i * 2 + 1] = s;
    }
    out_level = mute;
    if(pk_in > peak_in)
        peak_in = pk_in;
    if(pk_out > peak_out)
        peak_out = pk_out;

    const uint32_t elapsed = DWT->CYCCNT - cyc0;
    cb_cycles              = elapsed;
    if(elapsed > cb_max_cycles)
        cb_max_cycles = elapsed;
    if(elapsed > kBlockBudgetCycles)
        cb_overruns++;
}

// ── Entry point ───────────────────────────────────────────────────────────

// The engines' code (NAM, convolver, CMSIS FFT) is linked into .itcmram_text
// (ITCM, zero wait states) but stored in QSPI flash; the Makefile's derived
// linker script defines these symbols. The copy runs from .preinit_array,
// i.e. before any C++ static initializer: some of those live in ITCM too
// (daisyConvol's FFT backend has one), and would otherwise run from
// uninitialized ITCM and fault before main().
extern "C" uint32_t _sitcmram_text, _itcmram_text_start, _itcmram_text_end;

static void CopyCodeToItcm()
{
    const volatile uint32_t* src = &_sitcmram_text;
    volatile uint32_t*       dst = &_itcmram_text_start;
    while(dst < &_itcmram_text_end)
        *dst++ = *src++;
    __DSB();
    __ISB();
}
__attribute__((section(".preinit_array"), used)) static void (*const
    copy_code_to_itcm_entry)() = CopyCodeToItcm;

// ── Interface ─────────────────────────────────────────────────────────────
//
// Ui (ui.h) draws the screens of the spec into a framebuffer in SDRAM and
// keeps the presets and global settings; the loop below applies them to
// the audio. Two 150 KB buffers: the frame being drawn and a copy of what
// the panel shows, so only changed rows go over SPI.

static Ui ui;
static uint16_t DSY_SDRAM_BSS frame_px[Canvas::kWidth * Canvas::kHeight];
static uint16_t DSY_SDRAM_BSS shown_px[Canvas::kWidth * Canvas::kHeight];

// Model names for the Canali page: the bank's entry names.
static constexpr int kMaxModels = preset_io::kMaxModels;
static char          model_names[kMaxModels][33];
static uint32_t      model_keys[kMaxModels]; // preset_io::ModelKey of each entry
static int           num_models = 0;

// Model pictures for PLAY: the bank names one of the firmware's pictures per
// entry (model_icons.cpp); they are decoded to SDRAM once at boot (1.2 MB for
// 64), so drawing them costs a copy and no palette lookups.
static uint16_t DSY_SDRAM_BSS model_icons[kMaxModels][Ui::kIconSize * Ui::kIconSize];
static bool                   model_has_icon[kMaxModels];

static void InitModelIcons()
{
    for(int i = 0; i < kMaxModels; i++)
    {
        const ModelIcon* icon = FindModelIcon(BankIconNum(i));
        model_has_icon[i]     = icon != nullptr && i < num_models;
        if(model_has_icon[i])
            DecodeModelIcon(*icon, model_icons[i]);
    }
}

// Full-screen faces for PLAY (model_faces.cpp): the bank's picture number
// picks the face too. The faces the library uses are inflated into SDRAM at
// boot, one slot per face (75 KB each, 1.5 MB for all 20), and shared by the
// models that use the same one. A model without a picture, or with one this
// firmware does not know, gets the standard face.
static constexpr int        kFaceSlots = 32; // at least as many as the faces in model_faces.cpp
static uint8_t DSY_SDRAM_BSS face_px[kFaceSlots][kFaceW * kFaceH];
static const ModelFace*     face_slot[kFaceSlots];
static int                  model_face[kMaxModels]; // slot, or -1

static void InitModelFaces()
{
    int used = 0;
    for(int s = 0; s < kFaceSlots; s++)
        face_slot[s] = nullptr;
    for(int i = 0; i < kMaxModels; i++)
    {
        model_face[i]        = -1;
        if(i >= num_models)
            continue;
        const ModelFace* face = FindModelFace(BankIconNum(i));
        if(!face)
            face = FindModelFace(kStandardFace);
        if(!face)
            continue;
        int s = 0;
        while(s < used && face_slot[s] != face)
            s++;
        if(s == used)
        {
            if(used == kFaceSlots || !InflateModelFace(*face, face_px[s]))
                continue; // no face: PLAY falls back to the picture layout
            face_slot[used++] = face;
        }
        model_face[i] = s;
    }
}

static FaceView ModelFaceAt(int i)
{
    if(i < 0 || i >= num_models || model_face[i] < 0)
        return {nullptr, nullptr};
    return {face_slot[model_face[i]], face_px[model_face[i]]};
}

// Capture details for the "Capture" page: make, model and author from the
// bank's capture table, levels from each .namb's metadata.
static ModelInfo model_info[kMaxModels];

static void CopyField(char* out, size_t size, const char* in)
{
    size_t n = 0;
    for(; n + 1 < size && in[n]; n++)
        out[n] = (in[n] >= 0x20 && in[n] <= 0x7e) ? in[n] : '?';
    out[n] = '\0';
}

static void FillLevels(CaptureInfo& ci, uint32_t offset, uint32_t size)
{
    if(offset < sizeof(ModelBankHeader) || offset + size > MODEL_BANK_SIZE)
        return;
    const CaptureMeta m = ReadCaptureMeta(reinterpret_cast<const uint8_t*>(MODEL_BANK_ADDR + offset), size);
    ci.has_loudness = m.has_loudness, ci.loudness = m.loudness;
    ci.has_in = m.has_input, ci.in_dbu = m.input_dbu;
    ci.has_out = m.has_output, ci.out_dbu = m.output_dbu;
}

static void InitModelInfo()
{
    const ModelBankHeader* bank = reinterpret_cast<const ModelBankHeader*>(MODEL_BANK_ADDR);
    const PresetEntry*     entries
        = reinterpret_cast<const PresetEntry*>(MODEL_BANK_ADDR + sizeof(ModelBankHeader));
    const bool has_table = num_models > 0 && bank->meta_magic == MODEL_META_MAGIC
                           && bank->meta_size >= 2 * kMetaBlockSize && bank->meta_size <= 4096
                           && bank->meta_table >= sizeof(ModelBankHeader)
                           && bank->meta_table + bank->num_presets * bank->meta_size <= MODEL_BANK_SIZE;
    for(int i = 0; i < kMaxModels; i++)
    {
        model_info[i] = ModelInfo{};
        if(i >= num_models)
            continue;
        const PresetEntry& e = entries[i];
        CaptureInfo* ci = model_info[i].block;
        ci[0].present = e.nam_size > 0;
        if(ci[0].present)
            FillLevels(ci[0], e.nam_offset, e.nam_size);
        if(e.nam2_offset && e.nam2_size)
        {
            ci[1].present = true;
            FillLevels(ci[1], e.nam2_offset, e.nam2_size);
        }
        else if(e.ir_offset && e.ir_num_samples)
            ci[1].present = ci[1].is_ir = true;
        if(!has_table)
            continue;
        const char* rec = reinterpret_cast<const char*>(MODEL_BANK_ADDR + bank->meta_table
                                                        + (uint32_t)i * bank->meta_size);
        for(int b = 0; b < 2; b++)
        {
            const char* f = rec + b * kMetaBlockSize;
            CopyField(ci[b].make, sizeof(ci[b].make), f);
            CopyField(ci[b].model, sizeof(ci[b].model), f + 24);
            CopyField(ci[b].author, sizeof(ci[b].author), f + 48);
            if(bank->meta_size >= kMetaChainOff + 2 && (uint8_t)rec[kMetaChainOff + b] <= CHAIN_IR)
                ci[b].chain = (uint8_t)rec[kMetaChainOff + b];
        }
    }
}

static const ModelInfo* ModelInfoAt(int i)
{
    return (i >= 0 && i < num_models) ? &model_info[i] : nullptr;
}

static void InitModelNames()
{
    num_models = (int)GetBankNumPresets();
    if(num_models > kMaxModels)
        num_models = kMaxModels;
    const PresetEntry* entries = reinterpret_cast<const PresetEntry*>(
        MODEL_BANK_ADDR + sizeof(ModelBankHeader));
    for(int i = 0; i < num_models; i++)
    {
        GetPresetName(i, model_names[i], sizeof(model_names[i]));
        model_keys[i]
            = preset_io::ModelKey(entries[i].nam_model_id, entries[i].block2_model_id);
    }
    InitModelIcons();
    InitModelFaces();
    InitModelInfo();
}

static const uint16_t* ModelIconAt(int i)
{
    return (i >= 0 && i < num_models && model_has_icon[i]) ? model_icons[i] : nullptr;
}

static uint32_t ModelKeyAt(int i)
{
    return (i >= 0 && i < num_models) ? model_keys[i] : 0;
}

// Points each channel of the presets at the bank entry with its key (see
// storage::Record::model_key), so they follow their models when the
// companion app reorders the bank.
static void ResolveModels(Preset* presets, const uint32_t (*keys)[2])
{
    for(int i = 0; i < kNumPresets; i++)
        for(int c = 0; c < 2; c++)
            presets[i].model[c] = (uint8_t)preset_io::ResolveModel(
                keys[i][c], presets[i].model[c], model_keys, num_models);
}

static const char* ModelNameAt(int i)
{
    return (i >= 0 && i < num_models) ? model_names[i] : "";
}

// What the audio currently runs, to apply only changes.
struct Applied
{
    bool     gate_on  = false;
    int8_t   gate_thr = 1;
    uint8_t  gate_hys = 255, gate_att = 0, gate_src = 255;
    uint16_t gate_rel = 0;
    int   brightness = -1;
    int   pending_model = -1;
    uint32_t pending_t  = 0;
};

// A model change waits until the selection has been still for this long,
// so turning through the models on the Canali page doesn't load each one.
static constexpr uint32_t kModelSettleMs = 250;

// ── Presets and settings in flash (step 3) ───────────────────────────────
//
// Saved, per the spec's table: presets with Salva and the last preset used
// at once (together with the model change when one is due, so there is a
// single dip); the global settings "subito", which here means on leaving the
// Sistema and MIDI pages, or kGlobalsSaveDelayMs after the last change while
// still on them, so turning a knob doesn't write at every step. Bypass, the
// active channel and the EQ tiles are not saved.

static constexpr uint32_t kGlobalsSaveDelayMs = 3000;
static storage::Record    flash_rec; // what the flash holds now
static storage::Record    want_rec;  // what it should hold
static Globals            seen_glob;
static uint32_t           glob_changed_t = 0;

static void FillRecord(storage::Record& r)
{
    memset(static_cast<void*>(&r), 0, sizeof(r));
    r.glob    = ui.Glob();
    r.current = (uint8_t)ui.Current();
    for(int i = 0; i < kNumPresets; i++)
    {
        r.presets[i]      = ui.PresetAt(i);
        r.model_key[i][0] = ModelKeyAt(r.presets[i].model[0]);
        r.model_key[i][1] = ModelKeyAt(r.presets[i].model[1]);
    }
}

static bool OnSettingsPage()
{
    const Screen s = ui.CurrentScreen();
    return s == Screen::SYS1 || s == Screen::SYS2 || s == Screen::MIDI
           || s == Screen::MIDI_OUT;
}

// The record to write when a save is due, else nullptr.
static storage::Record* PendingSave(uint32_t now)
{
    FillRecord(want_rec);
    const bool presets
        = want_rec.current != flash_rec.current
          || memcmp(want_rec.presets, flash_rec.presets, sizeof(want_rec.presets)) != 0;
    const bool glob = memcmp(&want_rec.glob, &flash_rec.glob, sizeof(Globals)) != 0;
    if(memcmp(&want_rec.glob, &seen_glob, sizeof(Globals)) != 0)
    {
        seen_glob      = want_rec.glob;
        glob_changed_t = now;
    }
    const bool glob_due
        = glob && (!OnSettingsPage() || now - glob_changed_t >= kGlobalsSaveDelayMs);
    return (presets || glob_due) ? &want_rec : nullptr;
}

static void AfterSave(bool ok, uint32_t now)
{
    // Even after a failure: retrying at once would mean a dip in the sound
    // every loop. The next change tries again.
    flash_rec = want_rec;
    if(!ok)
        ui.Notify("Errore nel salvataggio", now);
}

static bool ModelSwitchPending()
{
    const int m = ui.Sound().model[ui.Channel()];
    return m != current_preset && m < num_models;
}

static void SaveIfDue(uint32_t now)
{
    if(bypass.phase != BypassControl::Phase::IDLE || ModelSwitchPending())
        return; // the model change will take the save along
    if(storage::Record* rec = PendingSave(now))
        AfterSave(MutedWork(-1, rec), now);
}

static void ApplySound(Applied& a, uint32_t now)
{
    const Preset&  p = ui.Sound();
    const Globals& g = ui.Glob();
    const int      ch = ui.Channel();

    // Bypass through the relay.
    bypass.Request(ui.Active());

    // Levels in dB from the spec's ranges; the callback ramps them.
    cal_gain  = DbToGain((float)g.in_cal);
    trim_gain = DbToGain((float)p.in_trim);
    gain      = DbToGain((float)p.gain);
    volume    = DbToGain((float)(p.volume + g.master + (ch ? p.level_b : 0)));

    // EQ (±12 dB), flat when switched off; ramped in the callback too.
    eq_db[0] = p.eq_on ? p.bass : 0.0f;
    eq_db[1] = p.eq_on ? p.mid : 0.0f;
    eq_db[2] = p.eq_on ? p.treble : 0.0f;

    // Gate.
    if(p.gate_on != a.gate_on || p.gate_thr != a.gate_thr || p.gate_hys != a.gate_hys
       || p.gate_att != a.gate_att || p.gate_rel != a.gate_rel
       || p.gate_src != a.gate_src)
    {
        a.gate_on  = p.gate_on;
        a.gate_thr = p.gate_thr;
        a.gate_hys = p.gate_hys;
        a.gate_att = p.gate_att;
        a.gate_rel = p.gate_rel;
        a.gate_src = p.gate_src;
        const float sr = hw.AudioSampleRate();
        GateParams  gp;
        gp.enabled       = p.gate_on;
        gp.thr_open      = powf(10.0f, p.gate_thr / 10.0f);
        gp.thr_close     = powf(10.0f, (p.gate_thr - p.gate_hys) / 10.0f);
        gp.att_step      = 1.0f / (p.gate_att * 0.001f * sr);
        gp.rel_step      = 1.0f / (p.gate_rel * 0.001f * sr);
        gp.measure_input = p.gate_src == 0;
        __disable_irq(); // the callback copies it whole
        gate_params = gp;
        __enable_irq();
    }

    // Screen brightness.
    if(g.brightness != a.brightness)
    {
        lcd.SetBrightness(g.brightness / 100.0f);
        a.brightness = g.brightness;
    }

    // Model of the active channel: fade out, load, fade in (kChannelFadeMs,
    // option (a) of the spec). With the same model on both channels only
    // the level moves. The wait for the selection to settle applies only on
    // the Canali page, where turning E1/E2 walks through the models.
    const int model = p.model[ch];
    if(model != a.pending_model)
    {
        a.pending_model = model;
        a.pending_t     = now;
    }
    const bool settled
        = ui.CurrentScreen() != Screen::CHANNELS || now - a.pending_t >= kModelSettleMs;
    if(model != current_preset && model < num_models && settled)
    {
        storage::Record* rec = PendingSave(now);
        const bool       ok  = MutedWork(model, rec);
        if(rec)
            AfterSave(ok, now);
    }
}

// ── Presets over USB serial (companion app) ──────────────────────────────
//
// 'P' prints the saved presets and the global settings; '#' lines between
// #BEGIN and #END replace them, applied and saved at #END like a Salva
// (see preset_io.h for the format).

// The preset lines are longer than libDaisy's log buffer (LOGGER_BUFFER, 128
// bytes, which cuts a line and ends it with "$$"), so they go straight to the
// USB port, as do the bank directory's. False if no host reads them. Two
// buffers in turn: a transfer is accepted only once the one before it is done,
// so the buffer written next is never still being sent.
static bool PrintRawLine(const char* s)
{
    static char buf[2][preset_io::kMaxLine + 64];
    static int  which = 0;
    char*       b     = buf[which];
    which ^= 1;
    const int n = snprintf(b, sizeof(buf[0]), "%s\r\n", s);
    const uint32_t t0 = System::GetNow();
    while(hw.usb_handle.TransmitInternal(reinterpret_cast<uint8_t*>(b), (size_t)n)
          != UsbHandle::Result::OK)
        if(System::GetNow() - t0 >= 50) // no host reading: give up
            return false;
    return true;
}

static void PrintPresets()
{
    char line[preset_io::kMaxLine + 32];
    PrintRawLine("T3K-PRESETS-BEGIN");
    preset_io::FormatHeader(line, sizeof(line), ui.Current(), num_models,
                            kFirmwareVersion);
    PrintRawLine(line);
    preset_io::FormatGlobals(line, sizeof(line), ui.Glob());
    PrintRawLine(line);
    for(int i = 0; i < kNumPresets; i++)
    {
        const Preset& p = ui.PresetAt(i);
        preset_io::FormatPreset(line, sizeof(line), i, p, ModelKeyAt(p.model[0]),
                                ModelKeyAt(p.model[1]));
        PrintRawLine(line);
    }
    PrintRawLine("T3K-PRESETS-END");
}

static preset_io::Staging staging;
static bool               staging_error = false;
static char               staging_err[48];

static void HandleSerialLines(uint32_t now)
{
    while(rx_tail != rx_head)
    {
        const char* line = rx_lines[rx_tail];
        preset_io::Cmd cmd;
        char           err[48] = "";
        const bool     ok
            = preset_io::ParseLine(line, staging, cmd, err, sizeof(err));
        rx_tail = (rx_tail + 1) % kRxLines;
        if(cmd == preset_io::Cmd::BEGIN)
        {
            for(int i = 0; i < kNumPresets; i++)
            {
                staging.presets[i] = ui.PresetAt(i);
                staging.key[i][0]  = ModelKeyAt(staging.presets[i].model[0]);
                staging.key[i][1]  = ModelKeyAt(staging.presets[i].model[1]);
            }
            staging.glob  = ui.Glob();
            staging_error = false;
            rx_overflow   = false;
            continue;
        }
        if(!ok && !staging_error)
        {
            staging_error = true;
            snprintf(staging_err, sizeof(staging_err), "%s", err);
        }
        if(cmd != preset_io::Cmd::END)
        {
            if(!ok && !staging.open)
                hw.PrintLine("T3K-WRITE-ERR %s", err); // outside a write
            continue;
        }
        if(rx_overflow)
            hw.PrintLine("T3K-WRITE-ERR riga troppo lunga o troppe righe");
        else if(staging_error)
            hw.PrintLine("T3K-WRITE-ERR %s", staging_err);
        else
        {
            ResolveModels(staging.presets, staging.key);
            for(int i = 0; i < kNumPresets; i++)
                for(int c = 0; c < 2; c++)
                    if(staging.presets[i].model[c] >= num_models)
                        staging.presets[i].model[c] = 0;
            ui.Restore(staging.presets, staging.glob, ui.Current());
            ui.Notify("Preset dal computer", now);
            hw.PrintLine("T3K-WRITE-OK");
        }
        staging_error = false;
        rx_overflow   = false;
    }
}

// ── MIDI (step 5) ─────────────────────────────────────────────────────────
//
// Spec's MIDI table: on the chosen channel, Program Change n loads preset
// n + 1 (if Program Change is on; beyond the last preset ignored), CC bypass
// acts like FS1, CC canale like FS2 (kCcToggle in t3k_pedal.h). MIDI OUT:
// off, a Program Change for each preset change made on the pedal (not for
// those that came from MIDI IN), or THRU of everything received.

static void HandleMidi(const midi::Message& m, uint32_t now)
{
    const Globals& g = ui.Glob();
    if(m.channel != g.midi_ch)
        return;
    if(m.kind == midi::Message::Kind::PROGRAM_CHANGE)
    {
        if(g.pc_on && m.number < kNumPresets)
            ui.Load(m.number, true, now);
        return;
    }
    const bool on = m.value >= 64;
    if(m.number == g.cc_bypass && (t3k_pedal::kCcToggle || on != ui.Active()))
        ui.ToggleBypass();
    if(m.number == g.cc_channel
       && (t3k_pedal::kCcToggle || on != (ui.Channel() == 1)))
        ui.ToggleChannel();
}

static void MidiOutOnPedalLoad(uint32_t& sent_loads)
{
    if(ui.PedalLoads() == sent_loads)
        return;
    sent_loads = ui.PedalLoads();
    const Globals& g = ui.Glob();
    if(g.midi_out == 1)
        midi::SendProgramChange(g.midi_ch, (uint8_t)ui.Current());
}

int main(void)
{
    // Before anything else: read why we reset (and count watchdog resets).
    watchdog::ReadResetCause();

    // Boost = 480 MHz (libDaisy's default is 400 MHz). Two chained A2-Lite
    // captures need it: they take ~83% of the block at 480 MHz.
    hw.Init(true);

    // Relay off first thing: the pedal stays in true bypass until the
    // firmware decides otherwise.
    relay.Init(t3k_pedal::pins::kRelay, GPIO::Mode::OUTPUT);
    relay.Write(false);

    // FPDSCR sets the default FPSCR for all new FPU contexts (including ISRs).
    uint32_t fpscr = __get_FPSCR();
    fpscr |= (1U << 24) | (1U << 25);
    __set_FPSCR(fpscr);
    volatile uint32_t* FPDSCR
        = reinterpret_cast<volatile uint32_t*>(0xE000EF3C);
    *FPDSCR |= (1U << 24) | (1U << 25);

    // Screen up with a blank frame; the backlight comes on with the first
    // real frame.
    lcd.Init();

    // Always init USB CDC so the DFU serial command works regardless of LOGGING.
    hw.StartLog(false);
    hw.usb_handle.SetReceiveCallback(OnUsbReceive, UsbHandle::FS_INTERNAL);
#ifdef LOGGING
    System::Delay(2000);
    LOG("NAM pedal %s (A2-Lite engine): booting at %lu MHz",
        kFirmwareVersion,
        (unsigned long)(System::GetSysClkFreq() / 1000000));
    LOG("Reset cause: %s, watchdog resets since power-on: %lu",
        watchdog::LastResetWasWatchdog() ? "WATCHDOG" : "normal",
        (unsigned long)watchdog::ResetCount());
#endif

    hw.SetAudioBlockSize(kMaxBlockSize);

    // Cabinet convolver: lays out (and zeroes) its arenas and FFT plans, then
    // moves the FFT twiddle / bit-reversal tables from QSPI into DTCM.
    // The DWT cycle counter (enabled further down) feeds conv.perf().
    conv_ready = conv.Init(kConvConfig,
                           {conv_fast, ConvEngine::FastFloats(kConvConfig), 0},
                           {conv_medium, ConvEngine::MediumFloats(kConvConfig), 0},
                           {})
                 && daisyconvol::FftRelocateTables(conv_fft_tables,
                                                   sizeof(conv_fft_tables));
    LOG("Convolver: %s (block %u, IR up to %lu samples)",
        conv_ready ? "ready" : "INIT FAILED",
        (unsigned)kConvBlock,
        (unsigned long)kMaxIrLen);
    eq.Init(hw.AudioSampleRate());
    gate.Init(hw.AudioSampleRate());

    // Interface state: presets, settings and the last preset used come back
    // from flash (defaults on the first boot). The models are the bank's
    // entries.
    InitModelNames();
    ui.Init(num_models, ModelNameAt, System::GetNow());
    ui.SetModelIcons(ModelIconAt);
    ui.SetModelInfo(ModelInfoAt);
    ui.SetModelFaces(ModelFaceAt);
    {
        storage::Record rec;
        const bool      found = storage::Load(rec);
        if(found)
        {
            ResolveModels(rec.presets, rec.model_key);
            ui.Restore(rec.presets, rec.glob, rec.current);
        }
        LOG("Stored settings: %s, preset P%02d", found ? "found" : "none (defaults)",
            ui.Current() + 1);
        FillRecord(flash_rec);
        seen_glob = flash_rec.glob;
    }

    // Boot model: CH 1 of the last preset used (spec: "All'accensione il
    // pedale carica l'ultimo preset usato, effetto attivo, CH 1").
    current_preset = ui.Sound().model[0] < num_models ? ui.Sound().model[0] : 0;
    LOG("Loading model from bank at 0x%08lX", (unsigned long)MODEL_BANK_ADDR);
    model_loaded = LoadPreset((uint32_t)current_preset);
    LOG("Model load: %s", model_loaded ? "OK" : "FAILED");

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

#ifdef LOGGING
    // One-shot benchmark of the loaded preset's chain against the block budget.
    if(model_loaded)
    {
        constexpr int kRuns = 100;
        uint32_t      sum = 0, max = 0;
        for(int run = 0; run < kRuns; run++)
        {
            memset(mono_in, 0, sizeof(mono_in));
            const uint32_t t0 = DWT->CYCCNT;
            ProcessChain(kMaxBlockSize);
            const uint32_t cy = DWT->CYCCNT - t0;
            sum += cy;
            if(cy > max)
                max = cy;
        }
        const uint32_t avg = sum / kRuns;
        LOG("Benchmark %s%s (%d x %u frames, budget %lu cy): avg %lu (%.1f%%)  max %lu (%.1f%%)",
            nam2_loaded ? "NAM + NAM" : "NAM",
            g_ir_loaded ? " + IR" : "",
            kRuns,
            (unsigned)kMaxBlockSize,
            (unsigned long)kBlockBudgetCycles,
            (unsigned long)avg,
            100.0f * (float)avg / kBlockBudgetCycles,
            (unsigned long)max,
            100.0f * (float)max / kBlockBudgetCycles);
    }
#endif

    hw.StartAudio(AudioCallback);
    LOG("Audio engine started");

    // Watchdog from here on: everything slow at boot is done.
    watchdog::Start();

    Controls::Init();
    midi::Init();

    ui.SetSystemInfo(kFirmwareVersion, watchdog::ResetCount());

    // Power-on: effect active (spec: "All'accensione ... effetto attivo").
    // After a watchdog reset stay in bypass, as the watchdog table says, so
    // a fault that keeps recurring can't leave the signal chopped up.
    if(watchdog::LastResetWasWatchdog())
    {
        ui.ToggleBypass();
        out_target = 1.0f; // relay stays off; just unmute the passthrough
    }

    Applied  applied;
    uint32_t sent_loads = ui.PedalLoads();
    Meters   meters;
    uint32_t last_draw   = 0;
    bool     first_frame = true;
#ifdef LOGGING
    uint32_t last_print = System::GetNow();
#endif
    static constexpr uint32_t kDrawPeriodMs = 33;    // ~30 fps
    static constexpr float    kMeterFall    = 0.85f; // per frame, ~ -40 dB/s
    Canvas                    canvas(frame_px);

    for(;;)
    {
        uint32_t now = System::GetNow();
        watchdog::KickIfAlive(cb_count);

        if(dfu_requested)
        {
            // Mute and drop the relay before handing over to the bootloader
            // (the pin floats during the reset anyway).
            out_target = 0.0f;
            System::Delay(kMuteTimeoutMs);
            relay.Write(false);
            canvas.Fill(0);
            canvas.TextIn(0, 110, Canvas::kWidth, "Aggiornamento firmware", fonts::kDisplay17,
                          Hex(0xf0b44a), Align::CENTER);
            lcd.Flush(frame_px, shown_px);
            System::ResetToBootloader(
                System::BootloaderMode::DAISY_INFINITE_TIMEOUT);
        }

        if(bank_requested)
        {
            bank_requested = false;
            PrintBankDirectory();
        }
        if(presets_requested)
        {
            presets_requested = false;
            PrintPresets();
        }
        HandleSerialLines(now);

        ControlEvent ev;
        while(Controls::Poll(ev))
            ui.HandleEvent(ev, now);
        midi::Message mm;
        while(midi::Poll(mm, ui.Glob().midi_out == 2))
            HandleMidi(mm, now);
        MidiOutOnPedalLoad(sent_loads);
        ui.Update(now);

        ApplySound(applied, now);
        now = System::GetNow(); // a model load may have taken a while
        bypass.Update(now);
        SaveIfDue(now);

        if(now - last_draw >= kDrawPeriodMs)
        {
            last_draw = now;
            const float pin = peak_in, pout = peak_out;
            peak_in = peak_out = 0.0f;
            meters.in  = fmaxf(pin, meters.in * kMeterFall);
            meters.out = fmaxf(pout, meters.out * kMeterFall);
            ui.Render(canvas, meters, now);
            lcd.Flush(frame_px, shown_px, first_frame);
            first_frame = false;
        }

#ifdef LOGGING
        if(now - last_print >= 1000)
        {
            LOG("cb=%lu  cycles=%lu (%.1f%%)  max=%lu (%.1f%%)  overruns=%lu  %s  P%02d model=%d CH%d",
                (unsigned long)cb_count,
                (unsigned long)cb_cycles,
                100.0f * (float)cb_cycles / kBlockBudgetCycles,
                (unsigned long)cb_max_cycles,
                100.0f * (float)cb_max_cycles / kBlockBudgetCycles,
                (unsigned long)cb_overruns,
                effect_active ? "ACTIVE" : "BYPASS",
                ui.Current() + 1,
                current_preset + 1,
                ui.Channel() + 1);
            if(g_ir_loaded)
            {
                // Per 16-sample engine block; x3 per audio callback.
                const daisyconvol::Perf p = conv.perf();
                LOG("  IR conv: avg %lu cy  peak %lu cy  (x3 per callback)"
                    "  nonfinite=%lu",
                    (unsigned long)p.callback.Avg(),
                    (unsigned long)p.callback.peak,
                    (unsigned long)p.nonfinite_inputs);
            }
            last_print = now;
        }
#endif
    }
}
