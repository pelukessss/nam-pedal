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
// Controls (step 1, hardware bring-up; the full interface of the project
// document comes in step 2):
//   FS1 press   bypass on/off through the relay, with an anti-pop mute
//   FS2 press   channel CH 1 / CH 2 (shown only: channels come in step 4)
//   E1 turn     model gain, -20..+20 dB
//   E2 turn     output volume, -30..+6 dB
//   E3 turn     scroll the presets in the bank; E3 press loads the one shown
//   every other gesture is only shown on the test screen
// Noise gate fixed at -60 dBFS, EQ flat, until step 4.

#include "daisy_seed.h"
#include "t3k_pedal.h"
#include "eq3band.h"
#include "controls.h"
#include "st7789.h"
#include "watchdog.h"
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
//     u32 reserved[13]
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
//
// The model ids are bookkeeping for the companion app (the 'B' serial command
// below reports them so the app can rebuild its preset state from a plugged-in
// pedal); the firmware never acts on them.

static constexpr uint32_t MODEL_BANK_ADDR    = 0x90600000UL;
static constexpr uint32_t MODEL_BANK_MAGIC   = 0x504D414E; // "NAMP"
static constexpr uint32_t MODEL_BANK_VERSION = 2;

// Maximum IR length supported.  At 48 kHz: 4096 samples ≈ 85 ms.  Must match
// DAISYCONVOL_MAX_IR in the Makefile and MAX_IR_TAPS in pack_models.py and the
// app; longer IRs in the bank are truncated at load.
static constexpr uint32_t kMaxIrLen = 4096;

struct ModelBankHeader
{
    uint32_t magic;
    uint32_t version;
    uint32_t num_presets;
    uint32_t reserved[13];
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

static constexpr const char* kFirmwareVersion = "0.1-passo1";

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

// Set from the audio callback when |sample| crosses the clip threshold;
// consumed by the main loop (shown on the test screen; meters come later).
static constexpr float kClipThreshold = 0.98f;
static volatile bool   clip_detected  = false;

static NAM_DTCM Eq3Band eq;

// USB serial commands, one byte each. Flags are set by the receive callback
// and acted on in the main loop, outside the ISR context.
//   'D'  reset into the Daisy bootloader (DFU) — used by the app and
//        `make program-dfu PORT=` / `pack_models.py --port` before flashing
//   'B'  print the preset bank directory (see PrintBankDirectory) — used by
//        the app's "Sync from pedal"
static volatile bool dfu_requested  = false;
static volatile bool bank_requested = false;

static void OnUsbReceive(uint8_t* buf, uint32_t* len)
{
    for(uint32_t i = 0; i < *len; i++)
    {
        if(buf[i] == 'D')
        {
            dfu_requested = true;
            return;
        }
        if(buf[i] == 'B')
            bank_requested = true;
    }
}

// Targets written by the main loop; the audio callback glides to them (see
// Smooth) so encoder steps don't click.
static volatile float gain          = 1.0f;
static volatile float volume        = 1.0f;
// true while the relay puts the pedal in circuit. The callback runs the
// chain only then; in bypass the relay routes the input jack to the output
// jack and the DSP output is not heard.
static volatile bool  effect_active = false;
// Anti-pop: the main loop sets out_target to 0 before switching the relay
// and back to 1 once the contacts have settled; the callback ramps
// out_level to it in kMuteRampMs.
static constexpr float kMuteRampMs = 5.0f;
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
// Power-domain envelope follower with hold-time state machine, matching the
// plugin's Trigger/Gain design but without per-sample log10/pow:
//   - Threshold pre-converted to power in the control loop from the
//     NOISE_GATE_THRESHOLD knob; fully CCW sets threshold to 0 (off).
//   - Gate gain tracked in linear space; no dB conversion per sample.
//   - Operates on the raw input (before the gain knob) so the threshold is
//     gain-independent.
//   - Signal chain: input → [gate] → × gain → NAM → [NAM 2 | IR] → EQ → output.

struct NoiseGate
{
    float    level      = 0.0f; // power envelope
    float    gain       = 0.0f; // current gate gain [0, 1]
    uint32_t held       = 0;    // samples spent holding open
    bool     holding    = false;
    float    alpha      = 0.0f; // envelope coeff
    float    beta       = 0.0f; // 1 - alpha
    float    open_rate  = 0.0f; // gain increase per sample (attack)
    float    close_rate = 0.0f; // gain decrease per sample (release)
    uint32_t hold_max   = 0;    // hold duration in samples
    float    threshold  = 0.0f; // power threshold, written by control loop

    void Init(float sample_rate)
    {
        alpha      = expf(-1.0f / (0.005f * sample_rate)); // 5 ms envelope
        beta       = 1.0f - alpha;
        open_rate  = 1.0f / (0.002f * sample_rate); // 2 ms attack
        close_rate = 1.0f / (0.100f * sample_rate); // 100 ms release
        hold_max   = static_cast<uint32_t>(0.050f * sample_rate); // 50 ms hold
        threshold  = 1e-6f; // -60 dBFS default
    }

    inline float Process(float x)
    {
        level = alpha * level + beta * (x * x);
        if(holding)
        {
            if(level < threshold)
            {
                if(++held >= hold_max)
                    holding = false;
            }
            else
            {
                held = 0;
            }
        }
        else
        {
            if(level >= threshold)
            {
                gain += open_rate;
                if(gain >= 1.0f)
                {
                    gain    = 1.0f;
                    holding = true;
                    held    = 0;
                }
            }
            else
            {
                gain -= close_rate;
                if(gain < 0.0f)
                    gain = 0.0f;
            }
        }
        return x * gain;
    }
};

static NAM_DTCM NoiseGate gate;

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

// Answer the 'B' serial command: the bank directory as text, one preset per
// line, between fixed begin/end markers so a reader can find it in a stream
// that may also carry LOGGING output. Always available (StartLog is called
// unconditionally). The name is the last field so it needs no escaping.
//
//   T3K-BANK-BEGIN
//   version=2 presets=4 current=2
//   preset=1 nam=1 nam_id=476289 block2=ir block2_id=1234 name=Plexi
//   preset=2 nam=0 nam_id=0 block2=none block2_id=0 name=(empty)
//   ...
//   T3K-BANK-END
//
// A missing or unreadable bank reports `error=...` in place of the entries.
static void PrintBankDirectory()
{
    const ModelBankHeader* bank
        = reinterpret_cast<const ModelBankHeader*>(MODEL_BANK_ADDR);
    hw.PrintLine("T3K-BANK-BEGIN");
    if(bank->magic != MODEL_BANK_MAGIC)
        hw.PrintLine("error=no bank");
    else if(bank->version != MODEL_BANK_VERSION)
        hw.PrintLine("error=bank version %lu, firmware needs %lu",
                     (unsigned long)bank->version,
                     (unsigned long)MODEL_BANK_VERSION);
    else
    {
        hw.PrintLine("version=%lu presets=%lu current=%d",
                     (unsigned long)bank->version,
                     (unsigned long)bank->num_presets,
                     current_preset + 1);
        const PresetEntry* entries = reinterpret_cast<const PresetEntry*>(
            reinterpret_cast<const uint8_t*>(bank) + sizeof(ModelBankHeader));
        for(uint32_t i = 0; i < bank->num_presets && i < 16; i++) // 16: sanity cap
        {
            const PresetEntry& e = entries[i];
            char               name[sizeof(e.name) + 1];
            memcpy(name, e.name, sizeof(e.name));
            name[sizeof(e.name)] = '\0';
            const char* block2 = e.nam2_size != 0 ? "nam"
                                 : (e.ir_offset != 0 && e.ir_num_samples > 0) ? "ir"
                                                                               : "none";
            hw.PrintLine("preset=%lu nam=%d nam_id=%lu block2=%s block2_id=%lu name=%s",
                         (unsigned long)(i + 1),
                         e.nam_size != 0 ? 1 : 0,
                         (unsigned long)e.nam_model_id,
                         block2,
                         (unsigned long)e.block2_model_id,
                         name);
        }
    }
    hw.PrintLine("T3K-BANK-END");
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

// Preset change with the output muted around the load: while the engine
// reloads, the callback falls back to passthrough, which would otherwise be
// heard as a burst of dry signal. (Crossfades between presets: step 4.)
static void SwitchToPresetMuted(int idx)
{
    const float restore = out_target;
    out_target          = 0.0f;
    const uint32_t t0   = System::GetNow();
    while(out_level > 0.0f && System::GetNow() - t0 < kMuteTimeoutMs)
        System::Delay(1);
    SwitchToPreset(idx);
    out_target = restore;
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

    // Tone stack on the finished chain.
    for(size_t i = 0; i < num_frames; i++)
        out[i] = eq.Process(out[i]);
    return out;
}

// ── Audio callback ────────────────────────────────────────────────────────

// Glide a control value toward its target once per callback (~10 ms time
// constant at 1 ms blocks) and ramp linearly across the block, so a step
// on an encoder never jumps. The full 10-20 ms ramps of the spec come with
// the rest of the audio work in step 4.
static constexpr float kSmoothCoef = 0.1f;
static float           gain_now    = 1.0f;
static float           volume_now  = 1.0f;

static inline float Smooth(float& now, float target)
{
    now += (target - now) * kSmoothCoef;
    if(fabsf(target - now) < 1e-5f)
        now = target;
    return now;
}

static void AudioCallback(AudioHandle::InterleavingInputBuffer  in,
                          AudioHandle::InterleavingOutputBuffer out,
                          size_t                                size)
{
    const uint32_t cyc0 = DWT->CYCCNT;
    cb_count++;
    size_t num_frames = size / 2;
    const float inv_n = 1.0f / (float)num_frames;

    const float g0 = gain_now, g1 = Smooth(gain_now, gain);
    const float v0 = volume_now, v1 = Smooth(volume_now, volume);
    const float g_step = (g1 - g0) * inv_n;
    const float v_step = (v1 - v0) * inv_n;

    // Anti-pop mute ramp, per sample.
    const float mute_step = 1.0f / (kMuteRampMs * 0.001f * hw.AudioSampleRate());
    const float mute_to   = out_target;
    float       mute      = out_level;

    if(model_loaded && effect_active)
    {
        float g = g0;
        for(size_t i = 0; i < num_frames; i++)
        {
            float x = in[i * 2];
            if(fabsf(x) >= kClipThreshold)
                clip_detected = true;
            g += g_step;
            mono_in[i] = gate.Process(x) * g;
        }

        const float* chain_out = ProcessChain(num_frames);

        float v = v0;
        for(size_t i = 0; i < num_frames; i++)
        {
            v += v_step;
            mute += mute < mute_to ? mute_step : (mute > mute_to ? -mute_step : 0.0f);
            mute = fminf(1.0f, fmaxf(0.0f, mute));
            float s = chain_out[i] * v;
            if(fabsf(s) >= kClipThreshold)
                clip_detected = true;
            s *= mute;
            out[i * 2]     = s;
            out[i * 2 + 1] = s;
        }
    }
    else
    {
        // Relay bypass (the jacks are wired straight through, this output
        // is not heard) or no model loaded: pass the input through.
        float v = v0;
        for(size_t i = 0; i < num_frames; i++)
        {
            float x = in[i * 2];
            if(fabsf(x) >= kClipThreshold)
                clip_detected = true;
            v += v_step;
            mute += mute < mute_to ? mute_step : (mute > mute_to ? -mute_step : 0.0f);
            mute = fminf(1.0f, fmaxf(0.0f, mute));
            float s = x * v;
            if(fabsf(s) >= kClipThreshold)
                clip_detected = true;
            s *= mute;
            out[i * 2]     = s;
            out[i * 2 + 1] = s;
        }
    }
    out_level = mute;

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

// ── Hardware test screen ──────────────────────────────────────────────────
//
// Step 1 shows everything the bring-up needs on one page: preset, bypass and
// channel, gain and volume, the last gesture, live button states, watchdog
// and audio load, plus three colour swatches to check the panel's colour
// order and inversion. The PLAY screen and the pages of the spec replace it
// in step 2. Each line is redrawn only when its text changes.

namespace {

constexpr uint16_t kBlack  = Rgb(0, 0, 0);
constexpr uint16_t kWhite  = Rgb(255, 255, 255);
constexpr uint16_t kGrey   = Rgb(120, 120, 120);
constexpr uint16_t kGreen  = Rgb(40, 200, 80);
constexpr uint16_t kAmber  = Rgb(255, 176, 0);
constexpr uint16_t kRed    = Rgb(230, 40, 40);
constexpr uint16_t kBlue   = Rgb(40, 90, 230);
constexpr uint16_t kTitleBg = Rgb(20, 40, 90);

constexpr int kNumLines = 9;

struct Line
{
    int            y;
    const FontDef* font;
};
const Line kLines[kNumLines] = {
    {30, &Font_11x18},  // 0 preset
    {52, &Font_11x18},  // 1 state + channel
    {74, &Font_11x18},  // 2 gain / volume
    {98, &Font_7x10},   // 3 preset scroll
    {114, &Font_7x10},  // 4 last gesture
    {130, &Font_7x10},  // 5 buttons
    {146, &Font_7x10},  // 6 watchdog
    {162, &Font_7x10},  // 7 audio load
    {178, &Font_7x10},  // 8 messages
};

char     shown[kNumLines][64];
uint16_t shown_fg[kNumLines];

void DrawLine(int i, const char* text, uint16_t fg)
{
    if(strcmp(shown[i], text) == 0 && shown_fg[i] == fg)
        return;
    const Line& l = kLines[i];
    const int   w = lcd.DrawText(8, l.y, text, *l.font, 1, fg, kBlack);
    // Clear what the previous, longer text left behind.
    const int old_w = St7789::TextWidth(shown[i], *l.font, 1);
    if(old_w > w)
        lcd.FillRect(8 + w, l.y, old_w - w, l.font->FontHeight, kBlack);
    snprintf(shown[i], sizeof(shown[i]), "%s", text);
    shown_fg[i] = fg;
}

void DrawStaticScreen()
{
    lcd.Fill(kBlack);
    lcd.FillRect(0, 0, St7789::kWidth, 24, kTitleBg);
    lcd.DrawText(8, 3, "NAM Seed3 - prova hardware", Font_11x18, 1, kWhite, kTitleBg);
    // Colour swatches: each label must match its colour. Wrong order means
    // the BGR bit, a negative means the inversion setting (see st7789.cpp).
    const struct
    {
        const char* name;
        uint16_t    color;
    } sw[3] = {{"ROSSO", Rgb(255, 0, 0)}, {"VERDE", Rgb(0, 255, 0)}, {"BLU", Rgb(0, 0, 255)}};
    for(int i = 0; i < 3; i++)
    {
        const int x = 8 + i * 104;
        lcd.FillRect(x, 200, 96, 32, sw[i].color);
        lcd.DrawText(x + 4, 211, sw[i].name, Font_7x10, 1, kWhite, sw[i].color);
    }
    for(int i = 0; i < kNumLines; i++)
        shown[i][0] = '\0';
}

const char* ControlName(Control c)
{
    switch(c)
    {
        case Control::E1: return "E1";
        case Control::E2: return "E2";
        case Control::E3: return "E3";
        case Control::FS1: return "FS1";
        case Control::FS2: return "FS2";
    }
    return "?";
}

const char* GestureName(Gesture g)
{
    switch(g)
    {
        case Gesture::TURN: return "girato";
        case Gesture::PRESS: return "premuto";
        case Gesture::HOLD: return "tenuto";
    }
    return "?";
}

} // namespace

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

    lcd.Init();
    lcd.Fill(kBlack);
    lcd.DrawText(8, 100, "Avvio...", Font_11x18, 1, kWhite, kBlack);
    lcd.SetBacklight(true);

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
    gate.Init(hw.AudioSampleRate()); // threshold -60 dBFS until step 4

    // Boot preset: the first one for now; step 3 restores the last used.
    current_preset = 0;
    LOG("Loading preset from bank at 0x%08lX", (unsigned long)MODEL_BANK_ADDR);
    model_loaded = LoadPreset((uint32_t)current_preset);
    LOG("Preset load: %s", model_loaded ? "OK" : "FAILED");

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

    // Power-on: effect active (spec: "All'accensione ... effetto attivo").
    // After a watchdog reset stay in bypass, as the watchdog table says, so
    // a fault that keeps recurring can't leave the signal chopped up.
    if(watchdog::LastResetWasWatchdog())
        out_target = 1.0f; // relay stays off; just unmute the passthrough
    else
        bypass.Request(true);

    // UI state for the test screen.
    int      gain_db    = 0;   // -20..+20
    int      volume_db  = 0;   // -30..+6
    int      channel    = 1;   // 1 or 2, display only in step 1
    int      scroll     = -1;  // preset shown while scrolling with E3, -1 = none
    uint32_t scroll_t   = 0;
    char     last_gesture[32] = "-";
    char     message[64]      = "";
    uint32_t message_until    = 0;
    uint32_t clip_until       = 0;
    uint32_t last_draw        = 0;
#ifdef LOGGING
    uint32_t last_print = System::GetNow();
#endif
    static constexpr uint32_t kScrollTimeoutMs = 8000;
    static constexpr uint32_t kMessageMs       = 1300;
    static constexpr uint32_t kDrawPeriodMs    = 33; // ~30 fps

    DrawStaticScreen();

    for(;;)
    {
        const uint32_t now = System::GetNow();
        watchdog::KickIfAlive(cb_count);

        if(dfu_requested)
        {
            // Mute and drop the relay before handing over to the bootloader
            // (the pin floats during the reset anyway).
            out_target = 0.0f;
            System::Delay(kMuteTimeoutMs);
            relay.Write(false);
            lcd.Fill(kBlack);
            lcd.DrawText(8, 100, "Aggiornamento firmware", Font_11x18, 1, kAmber, kBlack);
            System::ResetToBootloader(
                System::BootloaderMode::DAISY_INFINITE_TIMEOUT);
        }

        if(bank_requested)
        {
            bank_requested = false;
            PrintBankDirectory();
        }

        // ── Controls ──────────────────────────────────────────────────────
        ControlEvent ev;
        while(Controls::Poll(ev))
        {
            if(ev.gesture == Gesture::TURN)
                snprintf(last_gesture, sizeof(last_gesture), "%s girato %+d",
                         ControlName(ev.control), ev.delta);
            else
                snprintf(last_gesture, sizeof(last_gesture), "%s %s",
                         ControlName(ev.control), GestureName(ev.gesture));

            const int n_presets = (int)GetBankNumPresets();
            switch(ev.control)
            {
                case Control::E1:
                    if(ev.gesture == Gesture::TURN)
                    {
                        gain_db = std::max(-20, std::min(20, gain_db + ev.delta));
                        gain    = DbToGain((float)gain_db);
                    }
                    break;
                case Control::E2:
                    if(ev.gesture == Gesture::TURN)
                    {
                        volume_db = std::max(-30, std::min(6, volume_db + ev.delta));
                        volume    = DbToGain((float)volume_db);
                    }
                    break;
                case Control::E3:
                    if(ev.gesture == Gesture::TURN && n_presets > 0)
                    {
                        int from = scroll >= 0 ? scroll : current_preset;
                        scroll   = ((from + ev.delta) % n_presets + n_presets) % n_presets;
                        scroll_t = now;
                    }
                    else if(ev.gesture == Gesture::PRESS && scroll >= 0)
                    {
                        const int target = scroll;
                        scroll           = -1;
                        SwitchToPresetMuted(target);
                        snprintf(message, sizeof(message), "Caricato P%02d%s",
                                 target + 1, model_loaded ? "" : " (errore)");
                        message_until = System::GetNow() + kMessageMs;
                    }
                    break;
                case Control::FS1:
                    if(ev.gesture == Gesture::PRESS)
                        bypass.Toggle();
                    break;
                case Control::FS2:
                    if(ev.gesture == Gesture::PRESS)
                        channel = channel == 1 ? 2 : 1;
                    break;
            }
        }
        if(scroll >= 0 && now - scroll_t >= kScrollTimeoutMs)
            scroll = -1;

        bypass.Update(now);

        if(clip_detected)
        {
            clip_detected = false;
            clip_until    = now + 300;
        }

        // ── Screen ────────────────────────────────────────────────────────
        if(now - last_draw >= kDrawPeriodMs)
        {
            last_draw = now;
            char line[64];
            char name[33];
            const bool active = bypass.want_active;

            GetPresetName(current_preset, name, sizeof(name));
            snprintf(line, sizeof(line), "P%02d %s", current_preset + 1, name);
            DrawLine(0, line, active ? kGreen : kGrey);

            snprintf(line, sizeof(line), "%-15s CH %d",
                     active ? "Effetto attivo" : "Bypass", channel);
            DrawLine(1, line, channel == 1 ? kGreen : kAmber);

            snprintf(line, sizeof(line), "Gain %+d dB  Vol %+d dB", gain_db, volume_db);
            DrawLine(2, line, kWhite);

            if(scroll >= 0)
            {
                GetPresetName(scroll, name, sizeof(name));
                snprintf(line, sizeof(line), "> P%02d %s - premi E3", scroll + 1, name);
            }
            else
                snprintf(line, sizeof(line), "E3: scorri i preset");
            DrawLine(3, line, scroll >= 0 ? kAmber : kGrey);

            snprintf(line, sizeof(line), "Ultimo gesto: %s", last_gesture);
            DrawLine(4, line, kWhite);

            snprintf(line, sizeof(line), "Tasti: E1[%c] E2[%c] E3[%c] FS1[%c] FS2[%c]",
                     Controls::EncoderDown(0) ? 'X' : ' ',
                     Controls::EncoderDown(1) ? 'X' : ' ',
                     Controls::EncoderDown(2) ? 'X' : ' ',
                     Controls::FootswitchDown(0) ? 'X' : ' ',
                     Controls::FootswitchDown(1) ? 'X' : ' ');
            DrawLine(5, line, kWhite);

            const uint32_t resets = watchdog::ResetCount();
            if(resets == 0)
                snprintf(line, sizeof(line), "Watchdog attivo - nessun reset");
            else
                snprintf(line, sizeof(line), "Watchdog attivo - %lu reset%s",
                         (unsigned long)resets,
                         watchdog::LastResetWasWatchdog() ? " (ultimo avvio)" : "");
            DrawLine(6, line, resets == 0 ? kGreen : kRed);

            snprintf(line, sizeof(line), "Audio %lu%%  max %lu%%  overrun %lu%s",
                     (unsigned long)(100ull * cb_cycles / kBlockBudgetCycles),
                     (unsigned long)(100ull * cb_max_cycles / kBlockBudgetCycles),
                     (unsigned long)cb_overruns,
                     (int32_t)(clip_until - now) > 0 ? "  CLIP" : "");
            DrawLine(7, line, (int32_t)(clip_until - now) > 0 ? kRed : kGrey);

            if((int32_t)(message_until - now) > 0)
                DrawLine(8, message, kBlue);
            else
                DrawLine(8, kFirmwareVersion, kGrey);
        }

#ifdef LOGGING
        if(now - last_print >= 1000)
        {
            LOG("cb=%lu  cycles=%lu (%.1f%%)  max=%lu (%.1f%%)  overruns=%lu  %s  preset=%d",
                (unsigned long)cb_count,
                (unsigned long)cb_cycles,
                100.0f * (float)cb_cycles / kBlockBudgetCycles,
                (unsigned long)cb_max_cycles,
                100.0f * (float)cb_max_cycles / kBlockBudgetCycles,
                (unsigned long)cb_overruns,
                effect_active ? "ACTIVE" : "BYPASS",
                current_preset + 1);
            LOG("  gain=%+d dB vol=%+d dB  ch=%d  last=%s  dropped=%lu",
                gain_db,
                volume_db,
                channel,
                last_gesture,
                (unsigned long)Controls::Dropped());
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
