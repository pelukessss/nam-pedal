// The pedal's interface: PLAY screen, edit pages, Save and Name, preset
// change and preset list on the footswitches, as specified in the project
// document ("Specifica dell'interfaccia (firmware NAM)") and its mockup.
//
// Ui holds the presets and global settings and turns control events into
// changes; it draws into a Canvas. It touches no hardware: the main loop
// reads Sound(), Glob(), Active() and Channel() and applies them to the
// audio, and calls Load/ToggleBypass/ToggleChannel for MIDI. It also builds
// on a PC for previews (tools/ui_preview.cpp).

#pragma once
#include <cstdint>
#include "canvas.h"
#include "controls.h"
#include "model_faces.h"

namespace t3k_pedal {

// Open points of the spec, kept as constants until the hardware tests.
constexpr int kNumPresets = 8;  // depends on memory and the A2-Lite format
constexpr int kNameMax    = 24; // two lines of the PLAY screen (flash record version 3)
constexpr int kNumColors  = 7;

struct Preset
{
    char    name[kNameMax + 1];
    uint8_t color;    // 0..6: Verde, Blu, Ambra, Rosso, Viola, Turchese, Bianco
    uint8_t model[2]; // CH 1, CH 2: index of a model in the bank
    int8_t  level_b;  // Livello CH 2, dB -12..12
    int8_t  gain;     // dB -20..20
    int8_t  volume;   // dB -30..6
    int8_t  bass, mid, treble; // dB -12..12
    bool    eq_on;
    bool    gate_on;
    int8_t  gate_thr;  // dB -100..-20, step 2
    uint8_t gate_att;  // ms 1..200
    uint16_t gate_rel; // ms 5..500, step 5
    uint8_t gate_hys;  // dB 0..20
    uint8_t gate_src;  // 0 Ingresso, 1 Blocco
    int8_t  in_trim;   // Ingresso del preset, dB -12..12

    // A new preset with the spec's initial values.
    static Preset Default(int index, int num_models);
};

struct Globals
{
    int8_t  master      = 0;  // dB -30..6
    int8_t  in_cal      = 0;  // dB -12..12
    uint8_t brightness  = 80; // % 10..100, step 10
    bool    bypass_full = false; // false: Cornice, true: Tutto schermo
    uint8_t midi_ch     = 1;  // 1..16
    uint8_t cc_bypass   = 80;
    uint8_t cc_channel  = 81;
    bool    pc_on       = true;
    uint8_t midi_out    = 1;  // 0 Spento, 1 PC al cambio preset, 2 THRU
};

// Peak levels for the IN and OUT meters, linear, 1.0 = full scale.
struct Meters
{
    float in  = 0.0f;
    float out = 0.0f;
};

enum class Screen : uint8_t
{
    PLAY,
    EQ,
    GATE,
    GATE2,
    CHANNELS,
    SAVE,
    NAME,
    SYS1,
    SYS2,
    MIDI,
    MIDI_OUT,
    INFO, // "Capture": what the bank says about the channel's model
};

// What one block captures (the bank's capture table, firmware 0.11).
enum CaptureChain : uint8_t
{
    CHAIN_UNKNOWN = 0,
    CHAIN_AMP     = 1, // amp (or pedal + amp), no cab
    CHAIN_AMP_CAB = 2, // amp and cab, or a full rig
    CHAIN_PEDAL   = 3,
    CHAIN_PREAMP  = 4, // preamp or studio gear
    CHAIN_IR      = 5, // cab IR
};

// What the pedal knows about one block of a bank entry (ModelInfoFn).
struct CaptureInfo
{
    bool  present = false; // the entry has this block
    bool  is_ir   = false; // block 2 as cab IR
    uint8_t chain = 0;     // CaptureChain, from the bank's capture table
    char  make[24]   = {}; // from the bank's capture table, "" = unknown
    char  model[24]  = {};
    char  author[16] = {};
    bool  has_loudness = false, has_in = false, has_out = false; // .namb metadata
    float loudness = 0.0f, in_dbu = 0.0f, out_dbu = 0.0f;
};
struct ModelInfo
{
    CaptureInfo block[2];
};

class Ui
{
  public:
    using ModelNameFn = const char* (*)(int index);
    // kIconSize x kIconSize RGB565 picture of a model, or nullptr when it
    // has none. 96 px: PLAY puts the code, badge and a two-line name beside it.
    using ModelIconFn = const uint16_t* (*)(int index);
    static constexpr int kIconSize = 96;

    // Presets start at their defaults; step 3 will load them from flash.
    void Init(int num_models, ModelNameFn model_name, uint32_t now);
    // Presets, settings and last preset read back from flash (step 3), after
    // Init. Values out of range (a damaged or older record, a smaller model
    // bank) are brought back into range.
    void Restore(const Preset* presets, const Globals& glob, int current);
    void SetSystemInfo(const char* fw_version, uint32_t watchdog_resets);
    // Pictures shown in PLAY beside the preset name (optional).
    void SetModelIcons(ModelIconFn model_icon) { model_icon_ = model_icon; }
    // Full-screen face of a model (model_faces.h), or {nullptr, nullptr}.
    // A model with a face shows it in PLAY instead of the picture layout.
    using ModelFaceFn = FaceView (*)(int index);
    void SetModelFaces(ModelFaceFn model_face) { model_face_ = model_face; }
    // Capture details of a model for the "Capture" page, or nullptr.
    using ModelInfoFn = const ModelInfo* (*)(int index);
    void SetModelInfo(ModelInfoFn model_info) { model_info_ = model_info; }

    void HandleEvent(const ControlEvent& ev, uint32_t now);
    void Update(uint32_t now); // timeouts
    void Render(Canvas& c, const Meters& m, uint32_t now) const;

    // Actions also reachable over MIDI.
    void Notify(const char* text, uint32_t now) { Toast(text, now); }
    void ToggleBypass();
    void ToggleChannel();
    void Load(int index, bool from_midi, uint32_t now);

    // The sound as it plays now: the preset with any unsaved edits.
    const Preset&  Sound() const { return modified_ ? edit_ : presets_[cur_]; }
    const Globals& Glob() const { return glob_; }
    bool           Active() const { return active_; }
    int            Channel() const { return channel_; } // 0 = CH 1, 1 = CH 2
    int            Current() const { return cur_; }
    const Preset&  PresetAt(int i) const { return presets_[i]; }
    Screen         CurrentScreen() const { return screen_; }
    // Preset changes made on the pedal (not over MIDI): MIDI OUT sends a
    // Program Change for each (step 5).
    uint32_t PedalLoads() const { return pedal_loads_; }

  private:
    enum class Param : uint8_t;
    struct PageDef;

    void Turn(int enc, int delta, uint32_t now);
    void Press(int enc, uint32_t now);
    void Hold(int enc, uint32_t now);
    void FsPress(int fs, uint32_t now);
    void FsHold(int fs, uint32_t now);
    void Toast(const char* text, uint32_t now);

    Preset& EditCopy();
    bool    PageDefFor(Screen s, PageDef& out) const;
    int     Get(Param p) const;
    void    Set(Param p, int v);
    void    Format(Param p, char* out, int size) const;
    const char* ModelName(int index) const;

    void RenderPlay(Canvas& c, const Meters& m) const;
    void RenderFace(Canvas& c, const Meters& m, const FaceView& fv) const;
    FaceView CurrentFace() const;
    void RenderPage(Canvas& c, const Meters& m) const;
    void RenderCapture(Canvas& c, int y, int bottom) const;
    int  CabMarks(Canvas& c, int x, float cy) const;
    void RenderPresetChange(Canvas& c) const;
    void RenderPresetList(Canvas& c) const;
    void RenderBigBypass(Canvas& c) const;

    Preset  presets_[kNumPresets];
    Preset  edit_;
    bool    modified_ = false;
    Globals glob_;

    int    cur_        = 0;
    int    browse_     = -1; // preset shown while scrolling with E3
    uint32_t browse_t_ = 0;  // last encoder gesture, for the 8 s timeout
    int    fs_sel_     = -1; // highlighted preset in change / list mode
    bool   fs_list_    = false;
    bool   eq_tiles_   = false;
    bool   active_     = true;
    int    channel_    = 0;
    Screen screen_     = Screen::PLAY;

    int  save_slot_ = 0; // 0-based
    char save_name_[kNameMax + 1] = "";
    char name_buf_[kNameMax + 1]  = "";
    int  name_cur_                = 0;

    char     toast_[32]   = "";
    uint32_t toast_until_ = 0;

    int         num_models_ = 0;
    ModelNameFn model_name_ = nullptr;
    ModelIconFn model_icon_ = nullptr;
    ModelFaceFn model_face_ = nullptr;
    ModelInfoFn model_info_ = nullptr;
    const char* fw_version_ = "";
    uint32_t    wd_resets_  = 0;
    uint32_t    pedal_loads_ = 0;
};

} // namespace t3k_pedal
