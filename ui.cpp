#include "ui.h"
#include "fonts.h"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace t3k_pedal {

// ── Look (colours from the mockup) ────────────────────────────────────────

namespace {

constexpr uint16_t kBg       = Hex(0x0b0d0c);
constexpr uint16_t kTile     = Hex(0x161a18);
constexpr uint16_t kText     = Hex(0xeef3ee);
constexpr uint16_t kDim      = Hex(0x7d887e);
constexpr uint16_t kLabel    = Hex(0xcfd8d0);
constexpr uint16_t kSub      = Hex(0xa9b4aa);
constexpr uint16_t kBarBg    = Hex(0x262c28);
constexpr uint16_t kMeterBg  = Hex(0x222724);
constexpr uint16_t kMark     = Hex(0x5a615b);
constexpr uint16_t kGreen    = Hex(0x2fd36b);
constexpr uint16_t kAmber    = Hex(0xf0b44a);
constexpr uint16_t kRed      = Hex(0xff4d4d);
constexpr uint16_t kBlue     = Hex(0x4aa8ff);
constexpr uint16_t kOffCode  = Hex(0x6f776f);
constexpr uint16_t kOffName  = Hex(0x8f978f);
constexpr uint16_t kFrameOff = Hex(0x3d423f);

constexpr uint16_t kPresetColors[kNumColors]
    = {Hex(0x2fd36b), Hex(0x4aa8ff), Hex(0xf0b44a), Hex(0xff6b6b),
       Hex(0xc77dff), Hex(0x3ee0d0), Hex(0xf2f2f2)};
const char* const kColorNames[kNumColors]
    = {"Verde", "Blu", "Ambra", "Rosso", "Viola", "Turchese", "Bianco"};
const char* const kMidiOutNames[3] = {"Spento", "PC al cambio preset", "THRU"};

// "·" (Latin-1 0xB7) is drawn by Canvas as a centred dot.
#define DOT "\xB7"

constexpr uint32_t kBrowseTimeoutMs = 8000;
constexpr uint32_t kToastMs         = 1300;

// Meter thresholds, fraction of full scale (spec: "Tempi e soglie").
constexpr float kMeterAmber = 0.85f;
constexpr float kMeterMark  = 0.92f;
constexpr float kMeterClip  = 0.98f;

// Name editor character set, in order: space, A-Z, a-z, 0-9, accented
// vowels (Latin-1) and symbols. Group starts for E3: A, a, 0, symbols.
const char kChars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
                      "\xE0\xE8\xE9\xEC\xF2\xF9-.'&/+#";
constexpr int kNumChars      = sizeof(kChars) - 1;
constexpr int kGroupStart[4] = {1, 27, 53, 63};
const char* const kGroupNames[4] = {"A-Z", "a-z", "0-9", "simboli"};

int Clamp(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

int CharIndex(char c)
{
    for(int i = 0; i < kNumChars; i++)
        if(kChars[i] == c)
            return i;
    return 0;
}

int GroupOf(int idx)
{
    if(idx == 0 || idx >= kGroupStart[3])
        return 3;
    if(idx >= kGroupStart[2])
        return 2;
    if(idx >= kGroupStart[1])
        return 1;
    return 0;
}

void Code(char* out, int idx)
{
    snprintf(out, 8, "P%02d", (idx + 1) % 100);
}

void Db(char* out, int size, int v)
{
    snprintf(out, size, "%+d dB", v);
    if(v == 0)
        snprintf(out, size, "0 dB");
}

} // namespace

// ── Parameters and pages ──────────────────────────────────────────────────

enum class Ui::Param : uint8_t
{
    NONE,
    BASS,
    MID,
    TREBLE,
    GATE_THR,
    GATE_ATT,
    GATE_REL,
    GATE_HYS,
    GATE_SRC,
    IN_TRIM,
    MODEL_A,
    MODEL_B,
    LEVEL_B,
    SAVE_SLOT,
    COLOR,
    SAVE_NAME,
    NAME_POS,
    NAME_CHR,
    NAME_GRP,
    MIDI_CH,
    CC_BYPASS,
    CC_CHANNEL,
    MIDI_OUT,
    MASTER,
    IN_CAL,
    BRIGHT,
    BYPASS_VIEW,
};

struct ParamInfo
{
    const char* label;
    int         lo, hi, step; // step 0: not turned like a number
};

static ParamInfo Info(uint8_t p, int num_models)
{
    switch(p)
    {
        case 1: return {"Bassi", -12, 12, 1};
        case 2: return {"Medi", -12, 12, 1};
        case 3: return {"Alti", -12, 12, 1};
        case 4: return {"Soglia", -100, -20, 2};
        case 5: return {"Attack", 1, 200, 1};
        case 6: return {"Rilascio", 5, 500, 5};
        case 7: return {"Isteresi", 0, 20, 1};
        case 8: return {"Misura", 0, 1, 1};
        case 9: return {"Ingresso", -12, 12, 1};
        case 10: return {"Modello CH 1", 0, num_models > 0 ? num_models - 1 : 0, 1};
        case 11: return {"Modello CH 2", 0, num_models > 0 ? num_models - 1 : 0, 1};
        case 12: return {"Livello CH 2", -12, 12, 1};
        case 13: return {"Posizione", 0, kNumPresets - 1, 1};
        case 14: return {"Colore", 0, kNumColors - 1, 1};
        case 15: return {"Nome", 0, 0, 0};
        case 16: return {"Posizione", 0, kNameMax - 1, 1};
        case 17: return {"Carattere", 0, 0, 0};
        case 18: return {"Gruppo", 0, 0, 0};
        case 19: return {"Canale", 1, 16, 1};
        case 20: return {"CC bypass", 0, 127, 1};
        case 21: return {"CC canale CH 1/2", 0, 127, 1};
        case 22: return {"Uscita", 0, 2, 1};
        case 23: return {"Volume master", -30, 6, 1};
        case 24: return {"Ingresso (cal.)", -12, 12, 1};
        case 25: return {"Luminosit\xE0", 10, 100, 10};
        case 26: return {"Bypass", 0, 1, 1};
    }
    return {"", 0, 0, 0};
}

struct Ui::PageDef
{
    const char* title;
    char        title_buf[24];
    char        sub[64];
    char        tag[24];
    bool        tag_on;
    Param       rows[3];
    const char* hint;
    bool        meter; // IN meter under the subtitle
};

bool Ui::PageDefFor(Screen s, PageDef& d) const
{
    const Preset& p = Sound();
    d.meter         = false;
    d.tag_on        = true;
    switch(s)
    {
        case Screen::EQ:
            d.title = "EQ";
            snprintf(d.sub, sizeof(d.sub), "Pagina 1 di 5 " DOT " %s", p.eq_on ? "attiva" : "esclusa");
            snprintf(d.tag, sizeof(d.tag), "%s", p.eq_on ? "ON" : "OFF");
            d.tag_on = p.eq_on;
            d.rows[0] = Param::BASS, d.rows[1] = Param::MID, d.rows[2] = Param::TREBLE;
            d.hint = "Premuto: E1 on/off EQ " DOT " E2 pagina successiva " DOT " E3 torna a PLAY";
            return true;
        case Screen::GATE:
        case Screen::GATE2:
        {
            const bool g2 = s == Screen::GATE2;
            d.title       = g2 ? "Gate e ingresso" : "Gate";
            snprintf(d.sub, sizeof(d.sub), "Pagina %d di 5 " DOT " %s", g2 ? 3 : 2,
                     p.gate_on ? "gate attivo" : "gate escluso");
            snprintf(d.tag, sizeof(d.tag), "%s", p.gate_on ? "ON" : "OFF");
            d.tag_on = p.gate_on;
            if(g2)
                d.rows[0] = Param::GATE_HYS, d.rows[1] = Param::GATE_SRC, d.rows[2] = Param::IN_TRIM;
            else
                d.rows[0] = Param::GATE_THR, d.rows[1] = Param::GATE_ATT, d.rows[2] = Param::GATE_REL;
            d.hint  = "Premuto: E1 on/off gate " DOT " E2 pagina successiva " DOT " E3 torna a PLAY";
            d.meter = true;
            return true;
        }
        case Screen::CHANNELS:
            d.title = "Canali CH 1 e CH 2";
            snprintf(d.sub, sizeof(d.sub), "Pagina 4 di 5 " DOT " canale attivo CH %d", channel_ + 1);
            snprintf(d.tag, sizeof(d.tag), "CH %d", channel_ + 1);
            d.rows[0] = Param::MODEL_A, d.rows[1] = Param::MODEL_B, d.rows[2] = Param::LEVEL_B;
            d.hint = "Premuto: E1 cambia canale CH 1/2 " DOT " E2 pagina successiva " DOT " E3 torna a PLAY";
            return true;
        case Screen::INFO:
            snprintf(d.title_buf, sizeof(d.title_buf), "Capture CH %d", channel_ + 1);
            d.title = d.title_buf;
            snprintf(d.sub, sizeof(d.sub), "Pagina 5 di 5 " DOT " %s", ModelName(p.model[channel_]));
            snprintf(d.tag, sizeof(d.tag), "CH %d", channel_ + 1);
            d.rows[0] = Param::NONE, d.rows[1] = Param::NONE, d.rows[2] = Param::NONE;
            d.hint = "Premuto: E1 cambia canale CH 1/2 " DOT " E2 pagina EQ " DOT " E3 torna a PLAY";
            return true;
        case Screen::SAVE:
            d.title = "Salva preset";
            snprintf(d.sub, sizeof(d.sub), "Sovrascrive la posizione scelta");
            snprintf(d.tag, sizeof(d.tag), "SALVA");
            d.rows[0] = Param::SAVE_SLOT, d.rows[1] = Param::COLOR, d.rows[2] = Param::SAVE_NAME;
            d.hint = "E1 gira: posizione " DOT " E2 gira: colore " DOT " E2 premuto: scrivi il nome " DOT
                     " E3 premuto: salva " DOT " E1 premuto: annulla";
            return true;
        case Screen::NAME:
            d.title = "Nome del preset";
            snprintf(d.sub, sizeof(d.sub), "Massimo %d caratteri " DOT " E3 premuto conferma", kNameMax);
            snprintf(d.tag, sizeof(d.tag), "NOME");
            d.rows[0] = Param::NAME_POS, d.rows[1] = Param::NAME_CHR, d.rows[2] = Param::NAME_GRP;
            d.hint = "E1 premuto: cancella " DOT " E2 premuto: spazio " DOT " E3 gira: gruppo " DOT
                     " tenuto: annulla";
            return true;
        case Screen::SYS1:
            d.title = "Sistema";
            snprintf(d.sub, sizeof(d.sub), "Pagina 1 di 2 " DOT " valori globali");
            snprintf(d.tag, sizeof(d.tag), "MASTER");
            d.rows[0] = Param::MASTER, d.rows[1] = Param::IN_CAL, d.rows[2] = Param::BRIGHT;
            d.hint  = "Taratura: suona forte e resta sotto CLIP " DOT " E2 premuto: pagina 2 " DOT
                      " E3 premuto: esci";
            d.meter = true;
            return true;
        case Screen::SYS2:
            d.title = "Sistema";
            if(wd_resets_ == 0)
                snprintf(d.sub, sizeof(d.sub), "2 di 2 " DOT " v%s " DOT " watchdog attivo " DOT " nessun reset",
                         fw_version_);
            else
                snprintf(d.sub, sizeof(d.sub), "2 di 2 " DOT " v%s " DOT " watchdog attivo " DOT " %lu reset",
                         fw_version_, (unsigned long)wd_resets_);
            snprintf(d.tag, sizeof(d.tag), "%s", glob_.bypass_full ? "GRANDE" : "CORNICE");
            d.rows[0] = Param::BYPASS_VIEW, d.rows[1] = Param::NONE, d.rows[2] = Param::NONE;
            d.hint = "E1 gira: come si mostra il bypass " DOT " E2 premuto: pagina MIDI " DOT
                     " E3 premuto: esci";
            return true;
        case Screen::MIDI:
            d.title = "MIDI";
            snprintf(d.sub, sizeof(d.sub), "Pagina 1 di 2 " DOT " Program Change %s",
                     glob_.pc_on ? "attivi" : "ignorati");
            snprintf(d.tag, sizeof(d.tag), "CH %d", glob_.midi_ch);
            d.rows[0] = Param::MIDI_CH, d.rows[1] = Param::CC_BYPASS, d.rows[2] = Param::CC_CHANNEL;
            d.hint = "Premuto: E1 Program Change s\xEC/no " DOT " E2 pagina MIDI OUT " DOT " E3 esci";
            return true;
        case Screen::MIDI_OUT:
            d.title = "MIDI OUT";
            snprintf(d.sub, sizeof(d.sub), "Pagina 2 di 2 " DOT " stesso canale del MIDI IN");
            snprintf(d.tag, sizeof(d.tag), "%s", glob_.midi_out == 0 ? "SPENTO" : glob_.midi_out == 1 ? "PC" : "THRU");
            d.tag_on  = glob_.midi_out > 0;
            d.rows[0] = Param::MIDI_OUT, d.rows[1] = Param::NONE, d.rows[2] = Param::NONE;
            d.hint = "E1 gira: Spento, PC al cambio preset, THRU " DOT " E2 premuto: Sistema " DOT
                     " E3 premuto: esci";
            return true;
        case Screen::PLAY: break;
    }
    return false;
}

int Ui::Get(Param p) const
{
    const Preset& s = Sound();
    switch(p)
    {
        case Param::BASS: return s.bass;
        case Param::MID: return s.mid;
        case Param::TREBLE: return s.treble;
        case Param::GATE_THR: return s.gate_thr;
        case Param::GATE_ATT: return s.gate_att;
        case Param::GATE_REL: return s.gate_rel;
        case Param::GATE_HYS: return s.gate_hys;
        case Param::GATE_SRC: return s.gate_src;
        case Param::IN_TRIM: return s.in_trim;
        case Param::MODEL_A: return s.model[0];
        case Param::MODEL_B: return s.model[1];
        case Param::LEVEL_B: return s.level_b;
        case Param::SAVE_SLOT: return save_slot_;
        case Param::COLOR: return s.color;
        case Param::NAME_POS: return name_cur_;
        case Param::MIDI_CH: return glob_.midi_ch;
        case Param::CC_BYPASS: return glob_.cc_bypass;
        case Param::CC_CHANNEL: return glob_.cc_channel;
        case Param::MIDI_OUT: return glob_.midi_out;
        case Param::MASTER: return glob_.master;
        case Param::IN_CAL: return glob_.in_cal;
        case Param::BRIGHT: return glob_.brightness;
        case Param::BYPASS_VIEW: return glob_.bypass_full ? 1 : 0;
        default: return 0;
    }
}

Preset& Ui::EditCopy()
{
    if(!modified_)
    {
        edit_     = presets_[cur_];
        modified_ = true;
    }
    return edit_;
}

void Ui::Set(Param p, int v)
{
    if(Get(p) == v)
        return;
    switch(p)
    {
        case Param::BASS: EditCopy().bass = v; break;
        case Param::MID: EditCopy().mid = v; break;
        case Param::TREBLE: EditCopy().treble = v; break;
        case Param::GATE_THR: EditCopy().gate_thr = v; break;
        case Param::GATE_ATT: EditCopy().gate_att = v; break;
        case Param::GATE_REL: EditCopy().gate_rel = v; break;
        case Param::GATE_HYS: EditCopy().gate_hys = v; break;
        case Param::GATE_SRC: EditCopy().gate_src = v; break;
        case Param::IN_TRIM: EditCopy().in_trim = v; break;
        case Param::MODEL_A: EditCopy().model[0] = v; break;
        case Param::MODEL_B: EditCopy().model[1] = v; break;
        case Param::LEVEL_B: EditCopy().level_b = v; break;
        case Param::SAVE_SLOT: save_slot_ = v; break;
        case Param::COLOR: EditCopy().color = v; break;
        case Param::NAME_POS: name_cur_ = v; break;
        case Param::MIDI_CH: glob_.midi_ch = v; break;
        case Param::CC_BYPASS: glob_.cc_bypass = v; break;
        case Param::CC_CHANNEL: glob_.cc_channel = v; break;
        case Param::MIDI_OUT: glob_.midi_out = v; break;
        case Param::MASTER: glob_.master = v; break;
        case Param::IN_CAL: glob_.in_cal = v; break;
        case Param::BRIGHT: glob_.brightness = v; break;
        case Param::BYPASS_VIEW: glob_.bypass_full = v != 0; break;
        default: break;
    }
}

const char* Ui::ModelName(int index) const
{
    if(num_models_ <= 0 || !model_name_)
        return "(nessun modello)";
    if(index < 0 || index >= num_models_)
        return "(modello assente)";
    return model_name_(index);
}

void Ui::Format(Param p, char* out, int size) const
{
    const int v = Get(p);
    switch(p)
    {
        case Param::BASS:
        case Param::MID:
        case Param::TREBLE:
        case Param::IN_TRIM:
        case Param::LEVEL_B:
        case Param::MASTER:
        case Param::IN_CAL: Db(out, size, v); return;
        case Param::GATE_THR:
        case Param::GATE_HYS: snprintf(out, size, "%d dB", v); return;
        case Param::GATE_ATT:
        case Param::GATE_REL: snprintf(out, size, "%d ms", v); return;
        case Param::GATE_SRC: snprintf(out, size, "%s", v ? "Blocco" : "Ingresso"); return;
        case Param::MODEL_A:
        case Param::MODEL_B: snprintf(out, size, "%s", ModelName(v)); return;
        case Param::SAVE_SLOT:
        {
            char code[8];
            Code(code, v);
            snprintf(out, size, "%s %s", code, presets_[v].name);
            return;
        }
        case Param::COLOR: snprintf(out, size, "%s", kColorNames[v % kNumColors]); return;
        case Param::SAVE_NAME: snprintf(out, size, "%s", save_name_); return;
        case Param::NAME_POS: snprintf(out, size, "%d di %d", v + 1, kNameMax); return;
        case Param::NAME_CHR:
        {
            const char c = name_buf_[name_cur_];
            if(c == ' ')
                snprintf(out, size, "spazio");
            else
                snprintf(out, size, "%c", c);
            return;
        }
        case Param::NAME_GRP:
            snprintf(out, size, "%s", kGroupNames[GroupOf(CharIndex(name_buf_[name_cur_]))]);
            return;
        case Param::MIDI_CH:
        case Param::CC_BYPASS:
        case Param::CC_CHANNEL: snprintf(out, size, "%d", v); return;
        case Param::MIDI_OUT: snprintf(out, size, "%s", kMidiOutNames[v % 3]); return;
        case Param::BRIGHT: snprintf(out, size, "%d %%", v); return;
        case Param::BYPASS_VIEW: snprintf(out, size, "%s", v ? "Tutto schermo" : "Cornice"); return;
        default: out[0] = '\0'; return;
    }
}

// ── State ─────────────────────────────────────────────────────────────────

Preset Preset::Default(int index, int num_models)
{
    Preset p;
    memset(&p, 0, sizeof(p));
    snprintf(p.name, sizeof(p.name), "Preset %d", (index + 1) % 100);
    p.color    = index % kNumColors;
    p.model[0] = p.model[1] = num_models > 0 ? index % num_models : 0;
    p.eq_on    = true;
    p.gate_on  = true;
    p.gate_thr = -60;
    p.gate_att = 10;
    p.gate_rel = 120;
    p.gate_hys = 12;
    p.gate_src = 0;
    return p;
}

void Ui::Init(int num_models, ModelNameFn model_name, uint32_t now)
{
    num_models_ = num_models;
    model_name_ = model_name;
    for(int i = 0; i < kNumPresets; i++)
        presets_[i] = Preset::Default(i, num_models);
    cur_      = 0;
    modified_ = false;
    active_   = true;
    channel_  = 0;
    screen_   = Screen::PLAY;
    browse_   = -1;
    fs_sel_   = -1;
    (void)now;
}

namespace {
template <typename T>
T Clamp(int v, int lo, int hi)
{
    return (T)(v < lo ? lo : v > hi ? hi : v);
}
bool Flag(const bool& b)
{
    uint8_t raw;
    memcpy(&raw, &b, 1); // a stored byte may be anything
    return raw != 0;
}
} // namespace

void Ui::Restore(const Preset* presets, const Globals& glob, int current)
{
    const int max_model = num_models_ > 0 ? num_models_ - 1 : 0;
    for(int i = 0; i < kNumPresets; i++)
    {
        Preset p = presets[i];
        p.name[kNameMax] = '\0';
        for(int k = 0; k < kNameMax && p.name[k]; k++)
            if((uint8_t)p.name[k] < 0x20)
                p.name[k] = ' ';
        if(p.name[0] == '\0')
            snprintf(p.name, sizeof(p.name), "Senza nome");
        p.color    = Clamp<uint8_t>(p.color, 0, kNumColors - 1);
        p.model[0] = Clamp<uint8_t>(p.model[0], 0, max_model);
        p.model[1] = Clamp<uint8_t>(p.model[1], 0, max_model);
        p.level_b  = Clamp<int8_t>(p.level_b, -12, 12);
        p.gain     = Clamp<int8_t>(p.gain, -20, 20);
        p.volume   = Clamp<int8_t>(p.volume, -30, 6);
        p.bass     = Clamp<int8_t>(p.bass, -12, 12);
        p.mid      = Clamp<int8_t>(p.mid, -12, 12);
        p.treble   = Clamp<int8_t>(p.treble, -12, 12);
        p.eq_on    = Flag(p.eq_on);
        p.gate_on  = Flag(p.gate_on);
        p.gate_thr = Clamp<int8_t>(p.gate_thr, -100, -20);
        p.gate_att = Clamp<uint8_t>(p.gate_att, 1, 200);
        p.gate_rel = Clamp<uint16_t>(p.gate_rel, 5, 500);
        p.gate_hys = Clamp<uint8_t>(p.gate_hys, 0, 20);
        p.gate_src = Clamp<uint8_t>(p.gate_src, 0, 1);
        p.in_trim  = Clamp<int8_t>(p.in_trim, -12, 12);
        presets_[i] = p;
    }
    glob_.master      = Clamp<int8_t>(glob.master, -30, 6);
    glob_.in_cal      = Clamp<int8_t>(glob.in_cal, -12, 12);
    glob_.brightness  = Clamp<uint8_t>(glob.brightness, 10, 100);
    glob_.bypass_full = Flag(glob.bypass_full);
    glob_.midi_ch     = Clamp<uint8_t>(glob.midi_ch, 1, 16);
    glob_.cc_bypass   = Clamp<uint8_t>(glob.cc_bypass, 0, 127);
    glob_.cc_channel  = Clamp<uint8_t>(glob.cc_channel, 0, 127);
    glob_.pc_on       = Flag(glob.pc_on);
    glob_.midi_out    = Clamp<uint8_t>(glob.midi_out, 0, 2);
    cur_      = Clamp<int>(current, 0, kNumPresets - 1);
    modified_ = false;
}

void Ui::SetSystemInfo(const char* fw_version, uint32_t watchdog_resets)
{
    fw_version_ = fw_version;
    wd_resets_  = watchdog_resets;
}

void Ui::Toast(const char* text, uint32_t now)
{
    snprintf(toast_, sizeof(toast_), "%s", text);
    toast_until_ = now + kToastMs;
}

void Ui::ToggleBypass()
{
    active_ = !active_;
}

void Ui::ToggleChannel()
{
    channel_ ^= 1;
}

void Ui::Load(int index, bool from_midi, uint32_t now)
{
    (void)now;
    if(index < 0 || index >= kNumPresets)
        return;
    cur_      = index;
    browse_   = -1;
    modified_ = false;
    if(!from_midi)
        pedal_loads_++;
}

void Ui::Update(uint32_t now)
{
    if(browse_ >= 0 && now - browse_t_ >= kBrowseTimeoutMs)
        browse_ = -1;
}

void Ui::HandleEvent(const ControlEvent& ev, uint32_t now)
{
    const int idx = (int)ev.control;
    if(ev.control == Control::FS1 || ev.control == Control::FS2)
    {
        const int fs = idx - (int)Control::FS1;
        if(ev.gesture == Gesture::PRESS)
            FsPress(fs, now);
        else if(ev.gesture == Gesture::HOLD)
            FsHold(fs, now);
        return;
    }
    // Any encoder gesture restarts the 8 s E3 scroll timeout.
    browse_t_ = now;
    // While a footswitch preset mode is open the encoders do nothing: the
    // screen shows that mode, not the page under it.
    if(fs_sel_ >= 0)
        return;
    switch(ev.gesture)
    {
        case Gesture::TURN: Turn(idx, ev.delta, now); break;
        case Gesture::PRESS: Press(idx, now); break;
        case Gesture::HOLD: Hold(idx, now); break;
    }
}

void Ui::Turn(int enc, int d, uint32_t now)
{
    (void)now;
    if(screen_ == Screen::PLAY)
    {
        if(eq_tiles_)
        {
            const Param p[3] = {Param::BASS, Param::MID, Param::TREBLE};
            Set(p[enc], Clamp(Get(p[enc]) + d, -12, 12));
            return;
        }
        if(enc == 0)
        {
            const int v = Clamp(Sound().gain + d, -20, 20);
            if(v != Sound().gain)
                EditCopy().gain = v;
        }
        else if(enc == 1)
        {
            const int v = Clamp(Sound().volume + d, -30, 6);
            if(v != Sound().volume)
                EditCopy().volume = v;
        }
        else
        {
            const int from = browse_ >= 0 ? browse_ : cur_;
            const int b    = ((from + d) % kNumPresets + kNumPresets) % kNumPresets;
            browse_        = b == cur_ ? -1 : b;
        }
        return;
    }
    if(screen_ == Screen::NAME && enc > 0)
    {
        const int k = CharIndex(name_buf_[name_cur_]);
        if(enc == 1)
            name_buf_[name_cur_] = kChars[((k + d) % kNumChars + kNumChars) % kNumChars];
        else
        {
            // The space counts as a symbol: E3 forward from it goes to A-Z.
            const int from = GroupOf(k);
            name_buf_[name_cur_] = kChars[kGroupStart[((from + d) % 4 + 4) % 4]];
        }
        return;
    }
    PageDef pg;
    if(!PageDefFor(screen_, pg))
        return;
    const Param p = pg.rows[enc];
    const ParamInfo in = Info((uint8_t)p, num_models_);
    if(p == Param::NONE || in.step == 0)
        return;
    Set(p, Clamp(Get(p) + d * in.step, in.lo, in.hi));
}

void Ui::Press(int enc, uint32_t now)
{
    switch(screen_)
    {
        case Screen::PLAY:
            if(enc == 0)
                screen_ = Screen::EQ;
            else if(enc == 1)
                screen_ = Screen::CHANNELS;
            else if(browse_ >= 0)
                Load(browse_, false, now);
            return;
        case Screen::NAME:
        {
            const int c = name_cur_;
            if(enc == 0)
            {
                memmove(name_buf_ + c, name_buf_ + c + 1, kNameMax - c - 1);
                name_buf_[kNameMax - 1] = ' ';
            }
            else if(enc == 1)
            {
                memmove(name_buf_ + c + 1, name_buf_ + c, kNameMax - c - 1);
                name_buf_[c] = ' ';
            }
            else
            {
                int n = kNameMax;
                while(n > 0 && name_buf_[n - 1] == ' ')
                    n--;
                int s = 0;
                while(s < n && name_buf_[s] == ' ')
                    s++;
                if(n == s)
                    snprintf(save_name_, sizeof(save_name_), "Senza nome");
                else
                {
                    memcpy(save_name_, name_buf_, n);
                    save_name_[n] = '\0';
                }
                screen_ = Screen::SAVE;
            }
            return;
        }
        case Screen::SAVE:
            if(enc == 0)
                screen_ = Screen::PLAY; // cancel
            else if(enc == 1)
            {
                memset(name_buf_, ' ', kNameMax);
                name_buf_[kNameMax] = '\0';
                memcpy(name_buf_, save_name_, strlen(save_name_));
                name_cur_ = 0;
                screen_   = Screen::NAME;
            }
            else
            {
                Preset p = Sound();
                snprintf(p.name, sizeof(p.name), "%s", save_name_);
                presets_[save_slot_] = p;
                cur_                 = save_slot_;
                modified_            = false;
                browse_              = -1;
                screen_              = Screen::PLAY;
                char msg[24];
                snprintf(msg, sizeof(msg), "Salvato in P%02d", save_slot_ + 1);
                Toast(msg, now);
            }
            return;
        case Screen::SYS1:
        case Screen::SYS2:
        case Screen::MIDI:
        case Screen::MIDI_OUT:
            if(enc == 1)
                screen_ = screen_ == Screen::SYS1   ? Screen::SYS2
                          : screen_ == Screen::SYS2 ? Screen::MIDI
                          : screen_ == Screen::MIDI ? Screen::MIDI_OUT
                                                    : Screen::SYS1;
            else if(enc == 0 && screen_ == Screen::MIDI)
            {
                glob_.pc_on = !glob_.pc_on;
                Toast(glob_.pc_on ? "Program Change attivi" : "Program Change ignorati", now);
            }
            else if(enc == 2)
                screen_ = Screen::PLAY;
            return;
        default: // EQ, GATE, GATE2, CHANNELS, INFO
            if(enc == 0)
            {
                if(screen_ == Screen::EQ)
                    EditCopy().eq_on = !Sound().eq_on;
                else if(screen_ == Screen::CHANNELS || screen_ == Screen::INFO)
                    ToggleChannel();
                else
                    EditCopy().gate_on = !Sound().gate_on;
            }
            else if(enc == 1)
                screen_ = screen_ == Screen::EQ      ? Screen::GATE
                          : screen_ == Screen::GATE  ? Screen::GATE2
                          : screen_ == Screen::GATE2    ? Screen::CHANNELS
                          : screen_ == Screen::CHANNELS ? Screen::INFO
                                                        : Screen::EQ;
            else
                screen_ = Screen::PLAY;
            return;
    }
}

void Ui::Hold(int enc, uint32_t now)
{
    (void)now;
    if(screen_ == Screen::NAME)
    {
        screen_ = Screen::SAVE; // name discarded
        return;
    }
    if(screen_ != Screen::PLAY)
    {
        screen_ = Screen::PLAY;
        return;
    }
    if(enc == 0)
    {
        save_slot_ = cur_;
        snprintf(save_name_, sizeof(save_name_), "%s", Sound().name);
        screen_ = Screen::SAVE;
    }
    else if(enc == 1)
    {
        eq_tiles_ = !eq_tiles_;
        browse_   = -1;
    }
    else
        screen_ = Screen::SYS1;
}

void Ui::FsPress(int fs, uint32_t now)
{
    (void)now;
    if(fs_sel_ >= 0)
    {
        fs_sel_ = ((fs_sel_ + (fs == 0 ? -1 : 1)) % kNumPresets + kNumPresets) % kNumPresets;
        return;
    }
    if(fs == 0)
        ToggleBypass();
    else
        ToggleChannel();
}

void Ui::FsHold(int fs, uint32_t now)
{
    if(fs_sel_ >= 0)
    {
        const int sel = fs_sel_;
        fs_sel_       = -1;
        fs_list_      = false;
        if(fs == 1)
            Load(sel, false, now); // confirm; FS1 held cancels
        return;
    }
    fs_sel_  = cur_;
    fs_list_ = fs == 0;
    browse_  = -1;
}

// ── Drawing ───────────────────────────────────────────────────────────────
//
// Positions and sizes follow the mockup, which draws the screen at 320 x 240
// CSS px: padding 12 / 14, gaps of 6 to 8 px, the same fonts and sizes.

using namespace fonts;

namespace {

constexpr int kPad    = 14; // horizontal padding (inside the 6 px frame)
constexpr int kTop    = 12; // vertical padding
constexpr int kInnerW = Canvas::kWidth - 2 * kPad;

// Rounded label with dark text, padding 3 / 7: returns its width.
int Badge(Canvas& c, int right, int y, const char* text, const Font& f, uint16_t bg)
{
    const int w = Canvas::TextWidth(text, f) + 14;
    const int h = f.height + 6;
    c.FillRoundRect(right - w, y, w, h, 5, bg);
    c.Text(right - w + 7, y + 3, text, f, kBg);
    return w;
}

// "IN" / "OUT" meter row: label (22 px), bar, CLIP (30 px). Returns the
// row height.
int MeterRow(Canvas& c, int y, int bar_h, const char* label, float level)
{
    const int h  = kSans10.height;
    const int bx = kPad + 28, bw = kInnerW - 28 - 36;
    const int by = y + (h - bar_h) / 2;
    c.Text(kPad, y, label, kSans10, kDim);
    c.FillRoundRect(bx, by, bw, bar_h, 3, kMeterBg);
    float f = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level);
    const uint16_t col = f >= kMeterClip ? kRed : f >= kMeterAmber ? kAmber : kGreen;
    const int      w   = (int)(f * bw + 0.5f);
    if(w > 0)
        c.FillRect(bx, by, w, bar_h, col);
    c.FillRect(bx + (int)(kMeterMark * bw), by, 1, bar_h, kMark);
    if(f >= kMeterClip)
        c.Text(bx + bw + 6, y, "CLIP", kSans10B, kRed);
    return h;
}

void Bar(Canvas& c, int x, int y, int w, float frac, uint16_t col)
{
    c.FillRoundRect(x, y, w, 4, 2, kBarBg);
    if(frac < 0.0f)
        frac = 0.0f;
    if(frac > 1.0f)
        frac = 1.0f;
    const int fw = (int)(frac * w + 0.5f);
    if(fw > 0)
        c.FillRoundRect(x, y, fw, 4, 2, col);
}

// Largest of the display fonts that fits a name in w (one line).
const Font& NameFont(const char* s, int w, const Font& big)
{
    if(Canvas::TextWidth(s, big) <= w)
        return big;
    if(Canvas::TextWidth(s, kDisplay24) <= w)
        return kDisplay24;
    return kDisplay17;
}

// Width of the first n bytes of s, plus an optional trailing hyphen.
int PrefixWidth(const char* s, int n, const Font& f, bool hyphen)
{
    char tmp[kNameMax + 8];
    if(n > (int)sizeof(tmp) - 2)
        n = sizeof(tmp) - 2;
    memcpy(tmp, s, n);
    if(hyphen)
        tmp[n++] = '-';
    tmp[n] = '\0';
    return Canvas::TextWidth(tmp, f);
}

// The preset name on PLAY: one line at 30 px if it fits, otherwise two lines
// at 24 px (then 17 px) split at the space that balances them best, otherwise
// split inside a word with a hyphen. Splits only in the first max_split bytes,
// so a trailing " *" stays with the name. Line 1 is s[0, end1) (plus "-" when
// hyphen), line 2 starts at s[start2]; lines == 1 leaves them unused.
struct NameLines
{
    const Font* font;
    int         lead; // baseline to baseline
    int         lines;
    int         end1, start2;
    bool        hyphen;
    int         Height() const { return lead * (lines - 1) + font->height; }
};

// Best split of s into two lines of at most w in font f: at a space if one
// works, otherwise inside a word with a hyphen. False if none fits.
bool SplitName(const char* s, int w, int max_split, const Font& f, int& best, bool& hyph)
{
    const int len    = (int)strlen(s);
    int       best_w = 0;
    best             = -1;
    hyph             = false;
    for(int k = 1; k < max_split && k < len - 1; k++)
        if(s[k] == ' ')
        {
            const int a = PrefixWidth(s, k, f, false), b = Canvas::TextWidth(s + k + 1, f);
            const int m = a > b ? a : b;
            if(a <= w && b <= w && (best < 0 || m < best_w))
                best = k, best_w = m;
        }
    if(best < 0)
        for(int k = 2; k < max_split && k < len - 1; k++)
        {
            if(s[k - 1] == ' ' || s[k] == ' ')
                continue;
            const int a = PrefixWidth(s, k, f, true), b = Canvas::TextWidth(s + k, f);
            const int m = a > b ? a : b;
            if(a <= w && b <= w && (best < 0 || m < best_w))
                best = k, best_w = m, hyph = true;
        }
    return best >= 0;
}

NameLines LayoutName(const char* s, int w, int max_split)
{
    const int len = (int)strlen(s);
    if(Canvas::TextWidth(s, kDisplay30) <= w)
        return {&kDisplay30, 36, 1, len, len, false};
    const Font* fonts[2] = {&kDisplay24, &kDisplay17};
    const int   leads[2] = {27, 20};
    for(int fi = 0; fi < 2; fi++)
    {
        int  best;
        bool hyph;
        if(SplitName(s, w, max_split, *fonts[fi], best, hyph))
            return {fonts[fi], leads[fi], 2, best, hyph ? best : best + 1, hyph};
    }
    return {&kDisplay17, 20, 1, len, len, false};
}

// The preset name on a face's name plate: one line at 24 px, else at 17 px,
// else two lines at 17 px (they take the model's row). With one_line, never
// two lines (the last font is clipped by TextIn).
NameLines LayoutPlateName(const char* s, int w, int max_split, bool one_line)
{
    const int len = (int)strlen(s);
    if(Canvas::TextWidth(s, kDisplay24) <= w)
        return {&kDisplay24, 27, 1, len, len, false};
    int  best;
    bool hyph;
    if(Canvas::TextWidth(s, kDisplay17) > w && !one_line && SplitName(s, w, max_split, kDisplay17, best, hyph))
        return {&kDisplay17, 20, 2, best, hyph ? best : best + 1, hyph};
    return {&kDisplay17, 20, 1, len, len, false};
}

// Draws the lines of a laid-out name from y.
void DrawName(Canvas& c, int x, int y, int w, const char* s, const NameLines& nl, uint16_t col, Align a)
{
    if(nl.lines == 1)
    {
        c.TextIn(x, y, w, s, *nl.font, col, a);
        return;
    }
    char line[kNameMax + 8];
    int  n = nl.end1 < (int)sizeof(line) - 2 ? nl.end1 : (int)sizeof(line) - 2;
    memcpy(line, s, n);
    if(nl.hyphen)
        line[n++] = '-';
    line[n] = '\0';
    c.TextIn(x, y, w, line, *nl.font, col, a);
    c.TextIn(x, y + nl.lead, w, s + nl.start2, *nl.font, col, a);
}

// Grey of the same luminance, for what a face draws in bypass.
uint16_t GreyOf(uint16_t c)
{
    const int r8 = (c >> 11) << 3, g8 = ((c >> 5) & 63) << 2, b8 = (c & 31) << 3;
    const int l  = (r8 * 299 + g8 * 587 + b8 * 114) / 1000;
    return Rgb(l, l, l);
}

// Label in capitals with 1 px between letters, centred on cx.
void SpacedText(Canvas& c, int cx, int y, const char* s, const Font& f, uint16_t col)
{
    int  w = 0;
    char ch[2] = {0, 0};
    for(const char* p = s; *p; p++)
        ch[0] = *p, w += Canvas::TextWidth(ch, f) + (p[1] ? 1 : 0);
    int x = cx - w / 2;
    for(const char* p = s; *p; p++)
        ch[0] = *p, x += c.Text(x, y, ch, f, col) + 1;
}

// First of the texts that fits in w (the last one is clipped by TextIn).
const char* Fitting(const char* const* texts, int n, int w, const Font& f)
{
    for(int i = 0; i < n - 1; i++)
        if(Canvas::TextWidth(texts[i], f) <= w)
            return texts[i];
    return texts[n - 1];
}

} // namespace

void Ui::Render(Canvas& c, const Meters& m, uint32_t now) const
{
    c.Fill(kBg);
    if(fs_sel_ >= 0)
    {
        if(fs_list_)
            RenderPresetList(c);
        else
            RenderPresetChange(c);
        return;
    }
    if(!active_ && glob_.bypass_full && screen_ == Screen::PLAY)
    {
        RenderBigBypass(c);
        return;
    }
    const bool face = screen_ == Screen::PLAY && CurrentFace().px != nullptr;
    if(screen_ == Screen::PLAY)
        RenderPlay(c, m);
    else
        RenderPage(c, m);

    // Frame: green while the effect is on, dark grey in bypass. A face has
    // none: its colours (or greys in bypass) show the state.
    if(!face)
        c.Frame(0, 0, Canvas::kWidth, Canvas::kHeight, 6, active_ ? kGreen : kFrameOff);

    if(toast_[0] && (int32_t)(toast_until_ - now) > 0)
    {
        const int h = kDisplay15.height + 24;
        c.FillRoundRect(30, 92, Canvas::kWidth - 60, h, 8, kAmber);
        c.TextIn(30, 92 + 12, Canvas::kWidth - 60, toast_, kDisplay15, kBg, Align::CENTER);
    }
}

FaceView Ui::CurrentFace() const
{
    if(!model_face_)
        return {nullptr, nullptr};
    return model_face_(Sound().model[channel_]);
}

// The turning part of a black "chicken head" knob: a wing with a blunt tail
// and a narrow tip, wider than the base in the bitmap: side is its edge, top the
// face. The black one stays the same in bypass.
// Same outline as with_pointed_knobs() in tools/make_faces.py.
static void PointedKnob(Canvas& c, float cx, float cy, float r, float sn, float cs, uint16_t side, uint16_t top)
{
    const auto wing = [&](float ox, float oy, float half, float tip, uint16_t col, int alpha) {
        const float shape[6][2] = {{-half, 0.92f}, {-half, -0.25f}, {-tip, -1.08f},
                                   {tip, -1.08f},  {half, -0.25f},  {half, 0.92f}};
        float xy[12];
        for(int i = 0; i < 6; i++)
        {
            const float x = shape[i][0] * r, y = shape[i][1] * r;
            xy[2 * i]     = cx + ox + x * cs - y * sn;
            xy[2 * i + 1] = cy + oy + x * sn + y * cs;
        }
        c.ConvexPoly(xy, 6, col, alpha);
    };
    wing(1.8f, 2.8f, 0.30f, 0.12f, Hex(0x000000), 6); // shadow
    wing(0.0f, 0.0f, 0.27f, 0.10f, side, 15);
    wing(0.0f, 0.0f, 0.17f, 0.05f, top, 15); // lit top edge
}

// PLAY on a model's face: the face fills the screen; the name plate holds
// code, cab marks, A|B pill (B = EQ, E2 held), channel badge, name and model,
// with the IN and OUT bars at its sides; the three knobs sit over E1, E2, E3.
void Ui::RenderFace(Canvas& c, const Meters& m, const FaceView& fv) const
{
    const ModelFace& f      = *fv.face;
    const Preset&    p      = Sound();
    const bool       pedal  = f.kind == (uint8_t)FaceKind::PEDAL;
    const bool       rack   = f.kind == (uint8_t)FaceKind::RACK;
    const uint16_t   pc     = active_ ? kPresetColors[p.color % kNumColors] : kOffCode;
    const uint16_t   nc     = active_ ? kPresetColors[p.color % kNumColors] : kOffName;
    const uint16_t   lab    = active_ ? f.label : GreyOf(f.label);
    const uint16_t   ptr    = active_ ? f.pointer : GreyOf(f.pointer);
    char             buf[64];

    if(active_)
        c.Indexed(fv.px, f.palette);
    else
        c.IndexedGrey(fv.px, f.lum);

    // Knob pointers, -135..+135 degrees.
    const int s = browse_ >= 0 ? browse_ : cur_;
    float     frac[3];
    if(eq_tiles_)
    {
        frac[0] = (p.bass + 12) / 24.0f;
        frac[1] = (p.mid + 12) / 24.0f;
        frac[2] = (p.treble + 12) / 24.0f;
    }
    else
    {
        frac[0] = (p.gain + 20) / 40.0f;
        frac[1] = (p.volume + 30) / 36.0f;
        frac[2] = s / (float)(kNumPresets - 1);
    }
    const bool  cream   = f.knob == (uint8_t)FaceKnob::POINTED_CREAM;
    const bool  pointed = cream || f.knob == (uint8_t)FaceKnob::POINTED;
    const float r       = pointed ? kPointedKnobR : kFaceKnobR;
    for(int i = 0; i < 3; i++)
    {
        const float fr = frac[i] < 0.0f ? 0.0f : (frac[i] > 1.0f ? 1.0f : frac[i]);
        const float a  = (-135.0f + 270.0f * fr) * 3.14159265f / 180.0f;
        const float sn = std::sin(a), cs = std::cos(a);
        const float cx = kFaceKnobX[i] + 0.5f, cy = (pointed ? kPointedKnobY : kFaceKnobY) + 0.5f;
        if(pointed)
            PointedKnob(c, cx, cy, r, sn, cs, cream ? (active_ ? Hex(0x8c7c56) : Hex(0x7c7c7c)) : Hex(0x0c0c0d),
                        cream ? (active_ ? Hex(0xf2e8cc) : Hex(0xe6e6e6)) : Hex(0x36363a));
        if(f.knob == (uint8_t)FaceKnob::SKIRT)
            c.Line(cx + 0.62f * r * sn, cy - 0.62f * r * cs, cx + 0.98f * r * sn, cy - 0.98f * r * cs, 2.2f,
                   active_ ? Hex(0xf0f0f0) : Hex(0xe0e0e0));
        const float r0 = f.ptr_from * r / 100.0f, r1 = f.ptr_to * r / 100.0f;
        c.Line(cx + r0 * sn, cy - r0 * cs, cx + r1 * sn, cy - r1 * cs, 2.5f, ptr);
    }

    // Pedal LED: lit while the effect is on (the face has it off).
    if(pedal && active_)
    {
        c.Disc(160.5f, 17.5f, 7.3f, Hex(0xff3c3c), 3);
        c.Disc(160.5f, 17.5f, 5.0f, Hex(0xff3c3c), 5);
        c.Disc(160.5f, 17.5f, 3.6f, Hex(0xff4c46));
        c.Disc(159.0f, 15.8f, 1.0f, Hex(0xffbeb4));
    }

    // Name plate.
    // Same boxes as plate_box() in tools/make_faces.py.
    const int px = pedal ? 24 : rack ? 28 : 24, py = pedal ? 28 : rack ? 24 : 22;
    const int pw = rack ? 264 : 272, ph = 81;
    const int col_w = 26; // IN and OUT columns inside the plate
    const int  x0 = px + 12 + col_w, y0 = py + 8 + (ph - 72) / 2, tw = pw - 24 - 2 * col_w;
    Code(buf, cur_);
    const int code_w = c.Text(x0, y0, buf, kMono12, pc);
    CabMarks(c, x0 + code_w + 8, y0 + kMono12.height / 2.0f);
    const int badge_w = Badge(c, px + pw - 10 - col_w, y0 - 1, active_ ? (channel_ ? "CH 2" : "CH 1") : "BYPASS",
                              kSans12B, active_ ? (channel_ ? kAmber : kGreen) : kOffCode);
    {
        // A|B pill (knob bank) left of the channel badge.
        const int half = 20, pill_x = px + pw - 10 - col_w - badge_w - 8 - 2 * half;
        const int pill_y = y0 + (kSans12B.height + 6 - 14) / 2 - 1;
        c.FillRoundRect(pill_x, pill_y, 2 * half, 14, 6, Hex(0x1c201e));
        c.FillRoundRect(pill_x + (eq_tiles_ ? half : 0) + 1, pill_y + 1, half - 2, 12, 5, kText);
        for(int j = 0; j < 2; j++)
        {
            const bool on = (j == 1) == eq_tiles_;
            c.TextIn(pill_x + j * half, pill_y + 7 - kSans9B.height / 2, half, j ? "B" : "A", kSans9B,
                     on ? kBg : kDim, Align::CENTER);
        }
    }

    // Amber hint while scrolling or after an edit: it takes the model's row.
    char        hint_buf[64];
    const char* hint = nullptr;
    if(browse_ >= 0)
    {
        char code[8];
        Code(code, browse_);
        char long_hint[64];
        snprintf(long_hint, sizeof(long_hint), "\x10 %s %s " DOT " premi E3", code, presets_[browse_].name);
        snprintf(hint_buf, sizeof(hint_buf), "\x10 %s %s " DOT " E3", code, presets_[browse_].name);
        if(Canvas::TextWidth(long_hint, kSans11) <= tw)
            memcpy(hint_buf, long_hint, sizeof(hint_buf));
        hint = hint_buf;
    }
    else if(modified_)
    {
        static const char* const texts[] = {"Modificato " DOT " tieni premuto E1 per salvare",
                                            "Modificato " DOT " tieni E1 per salvare",
                                            "Modificato " DOT " tieni E1"};
        hint = Fitting(texts, 3, tw, kSans11);
    }
    snprintf(buf, sizeof(buf), "%s%s", p.name, modified_ ? " *" : "");
    const NameLines nl = LayoutPlateName(buf, tw, (int)strlen(p.name), hint != nullptr);
    if(nl.lines == 2)
        DrawName(c, x0, y0 + 19, tw, buf, nl, nc, Align::LEFT); // clear of the badge row
    else
    {
        DrawName(c, x0, y0 + 17 + (kDisplay24.height - nl.font->height) / 2, tw, buf, nl, nc, Align::LEFT);
        if(hint)
            c.TextIn(x0, y0 + 48, tw, hint, kSans11, kAmber);
        else
            c.TextIn(x0, y0 + 48, tw, ModelName(p.model[channel_]), kSans11, kSub);
    }

    const float levels[2] = {m.in, active_ ? m.out : m.in};
    {
        // IN and OUT as vertical bars at the plate's sides (OUT shows the input in bypass).
        static const char* const vnames[2] = {"IN", "OUT"};
        for(int k = 0; k < 2; k++)
        {
            const int cx = k == 0 ? px + 6 + col_w / 2 : px + pw - 6 - col_w / 2;
            const int bt = py + 10, bb = py + ph - 22, bh = bb - bt, bw = 6;
            c.FillRoundRect(cx - bw / 2, bt, bw, bh, 2, kBarBg);
            float lv = levels[k] < 0.0f ? 0.0f : (levels[k] > 1.0f ? 1.0f : levels[k]);
            const uint16_t col = lv >= kMeterClip ? kRed : lv >= kMeterAmber ? kAmber : kGreen;
            const int      h   = (int)(lv * bh + 0.5f);
            if(h > 2)
                c.FillRoundRect(cx - bw / 2, bb - h, bw, h, 2, active_ ? col : kOffCode);
            c.FillRect(cx - bw / 2 - 1, bb - (int)(kMeterMark * bh), bw + 2, 1, kMark);
            c.TextIn(cx - 14, py + ph - 17, 28, vnames[k], kSans9B, Hex(0xd7dcd7), Align::CENTER);
        }
    }

    // Knob labels and values.
    static const char* const labels[2][3] = {{"GAIN", "VOL", "PRE"}, {"BASS", "MID", "TRE"}};
    for(int i = 0; i < 3; i++)
    {
        const int cx = kFaceKnobX[i];
        SpacedText(c, cx, 127, labels[eq_tiles_ ? 1 : 0][i], kSans10B, lab);
        uint16_t vc = kText;
        if(eq_tiles_)
        {
            const int v[3] = {p.bass, p.mid, p.treble};
            Db(buf, sizeof(buf), v[i]);
        }
        else if(i == 0)
            Db(buf, sizeof(buf), p.gain);
        else if(i == 1)
            Db(buf, sizeof(buf), p.volume);
        else
        {
            Code(buf, s);
            vc = browse_ >= 0 ? kAmber : pc;
        }
        // The face has a recessed window for each value, as wide as the widest
        // value ("-30 dB") + 12 (tools/make_faces.py VAL_Y): only the text is drawn.
        const int vw = Canvas::TextWidth("-30 dB", kMono12) + 12;
        c.TextIn(cx - vw / 2, 210 + (16 - kMono12.height) / 2, vw, buf, kMono12, vc, Align::CENTER);
    }
}

void Ui::RenderPlay(Canvas& c, const Meters& m) const
{
    const FaceView fv = CurrentFace();
    if(fv.face && fv.px)
    {
        RenderFace(c, m, fv);
        return;
    }
    const Preset&  p  = Sound();
    const uint16_t pc = active_ ? kPresetColors[p.color % kNumColors] : kOffCode;
    const uint16_t nc = active_ ? kPresetColors[p.color % kNumColors] : kOffName;
    char           buf[64];

    const int row_h = kSans12B.height + 6;

    // Bottom up: tiles, then the two meters.
    const int tile_h = 6 + kSans9B.height + kSans11.height + kMono16.height + 3 + 4 + 6;
    const int tile_y = Canvas::kHeight - kTop - tile_h;
    const int out_y  = tile_y - 6 - kSans10.height;
    const int in_y   = out_y - 3 - kSans10.height;

    // With a model picture (96 px, left): code, badge, name on up to two
    // lines and model beside it, no status row. Without: status row on top,
    // text centred below it.
    const uint16_t* icon     = model_icon_ ? model_icon_(p.model[channel_]) : nullptr;
    const int       area_top = icon ? kTop : kTop + row_h + 6;
    const int       area_h   = in_y - 6 - area_top;
    const int       icon_y   = area_top + (area_h - kIconSize) / 2;
    const int       tx       = icon ? kPad + kIconSize + 14 : kPad;
    const int       tw       = icon ? kInnerW - kIconSize - 14 : kInnerW;
    const Align     ta       = icon ? Align::LEFT : Align::CENTER;
    const char*     channel  = channel_ ? "CH 2" : "CH 1";
    const uint16_t  ch_col   = channel_ ? kAmber : kGreen;
    if(!icon)
    {
        Code(buf, cur_);
        int       cw = c.Text(kPad, kTop + (row_h - kMono15.height) / 2, buf, kMono15, pc);
        cw += CabMarks(c, kPad + cw + 8, kTop + row_h / 2.0f);
        const int bw = Badge(c, Canvas::kWidth - kPad, kTop, channel, kSans12B, ch_col);
        c.TextIn(kPad + cw + 8, kTop + (row_h - kSans11.height) / 2, kInnerW - cw - 16 - bw,
                 active_ ? "Effetto attivo" : "Bypass", kSans11, kDim);
    }

    // Amber hint while scrolling or after an edit, under the model; when the
    // name takes two lines there is no room, so it takes the model's place.
    char        hint_buf[64];
    const char* hint = nullptr;
    if(browse_ >= 0)
    {
        char code[8];
        Code(code, browse_);
        char long_hint[64];
        snprintf(long_hint, sizeof(long_hint), "\x10 %s %s " DOT " premi E3 per caricare", code,
                 presets_[browse_].name);
        snprintf(hint_buf, sizeof(hint_buf), "\x10 %s %s " DOT " E3", code, presets_[browse_].name);
        if(Canvas::TextWidth(long_hint, kSans11) <= tw)
            memcpy(hint_buf, long_hint, sizeof(hint_buf));
        hint = hint_buf;
    }
    else if(modified_)
    {
        static const char* const texts[] = {"Modificato " DOT " tieni premuto E1 per salvare",
                                            "Modificato " DOT " tieni E1 per salvare",
                                            "Modificato " DOT " tieni E1"};
        hint = Fitting(texts, 3, tw, kSans11);
    }

    snprintf(buf, sizeof(buf), "%s%s", p.name, modified_ ? " *" : "");
    const NameLines nl     = LayoutName(buf, tw, (int)strlen(p.name));
    const int       head_h = icon ? row_h + 3 : 0;
    int             blk_h  = head_h + nl.Height() + 3 + kSans13.height;
    bool            hint_in_model = false;
    if(hint)
    {
        if(blk_h + 4 + kSans11.height <= area_h)
            blk_h += 4 + kSans11.height;
        else
            hint_in_model = true;
    }
    int y = icon ? icon_y + (kIconSize - blk_h) / 2 : area_top + (area_h - blk_h) / 2;
    if(y < area_top)
        y = area_top;

    if(icon)
    {
        c.Image(kPad, icon_y, kIconSize, kIconSize, icon, 8, !active_);
        Code(buf, cur_);
        const int code_w = c.Text(tx, y + (row_h - kMono15.height) / 2, buf, kMono15, pc);
        CabMarks(c, tx + code_w + 8, y + row_h / 2.0f);
        Badge(c, Canvas::kWidth - kPad, y, channel, kSans12B, ch_col);
        snprintf(buf, sizeof(buf), "%s%s", p.name, modified_ ? " *" : "");
        y += head_h;
    }
    if(nl.lines == 1)
        c.TextIn(tx, y, tw, buf, *nl.font, nc, ta);
    else
    {
        char line[kNameMax + 8];
        int  n = nl.end1 < (int)sizeof(line) - 2 ? nl.end1 : (int)sizeof(line) - 2;
        memcpy(line, buf, n);
        if(nl.hyphen)
            line[n++] = '-';
        line[n] = '\0';
        c.TextIn(tx, y, tw, line, *nl.font, nc, ta);
        c.TextIn(tx, y + nl.lead, tw, buf + nl.start2, *nl.font, nc, ta);
    }
    y += nl.Height() + 3;
    if(hint_in_model)
        c.TextIn(tx, y + (kSans13.height - kSans11.height) / 2, tw, hint, kSans11, kAmber, ta);
    else
    {
        snprintf(buf, sizeof(buf), "%s%s", ModelName(p.model[channel_]),
                 active_ ? "" : " " DOT " in bypass");
        c.TextIn(tx, y, tw, buf, kSans13, kSub, ta);
        if(hint)
            c.TextIn(tx, y + kSans13.height + 4, tw, hint, kSans11, kAmber, ta);
    }

    // Meters: OUT shows the input in bypass.
    MeterRow(c, in_y, 5, "IN", m.in);
    MeterRow(c, out_y, 5, "OUT", active_ ? m.out : m.in);

    // Three tiles, one per encoder.
    const int tile_w = (kInnerW - 12) / 3;
    for(int i = 0; i < 3; i++)
    {
        const int x = kPad + i * (tile_w + 6);
        c.FillRoundRect(x, tile_y, tile_w, tile_h, 6, kTile);
        const char* label;
        char        tag[16];
        char        val[24];
        float       frac;
        if(eq_tiles_)
        {
            const int v[3] = {p.bass, p.mid, p.treble};
            static const char* const names[3] = {"Bassi", "Medi", "Alti"};
            snprintf(tag, sizeof(tag), "E%d " DOT " EQ", i + 1);
            label = names[i];
            Db(val, sizeof(val), v[i]);
            frac = (v[i] + 12) / 24.0f;
        }
        else
        {
            snprintf(tag, sizeof(tag), "E%d", i + 1);
            if(i == 0)
                label = "Gain", Db(val, sizeof(val), p.gain), frac = (p.gain + 20) / 40.0f;
            else if(i == 1)
                label = "Volume", Db(val, sizeof(val), p.volume), frac = (p.volume + 30) / 36.0f;
            else
            {
                const int s = browse_ >= 0 ? browse_ : cur_;
                label       = "Preset";
                Code(val, s);
                frac = s / (float)(kNumPresets - 1);
            }
        }
        int y = tile_y + 6;
        c.Text(x + 7, y, tag, kSans9B, kDim);
        y += kSans9B.height;
        c.Text(x + 7, y, label, kSans11, kLabel);
        y += kSans11.height;
        c.TextIn(x + 7, y, tile_w - 14, val, kMono16, kText);
        y += kMono16.height + 3;
        Bar(c, x + 7, y, tile_w - 14, frac, kGreen);
    }
}

void Ui::RenderPage(Canvas& c, const Meters& m) const
{
    PageDef pg;
    if(!PageDefFor(screen_, pg))
        return;
    const int head_h = kSans11B.height + 6;
    const int bw     = Badge(c, Canvas::kWidth - kPad, kTop, pg.tag, kSans11B, pg.tag_on ? kGreen : kOffCode);
    c.TextIn(kPad, kTop + (head_h - kDisplay17.height) / 2, kInnerW - bw - 8, pg.title, kDisplay17, kText);
    int y = kTop + head_h + 8;
    c.TextIn(kPad, y, kInnerW, pg.sub, kSans11, kDim);
    y += kSans11.height + 8;

    if(screen_ == Screen::NAME)
    {
        // The name, with the character under the cursor highlighted. 18 px:
        // the 24 cells (11 px each) fit the inner width.
        const Font& f  = kMono18;
        const int   h  = f.height + 16;
        c.FillRoundRect(kPad, y, kInnerW, h, 6, kTile);
        const int cw = f.glyphs[0].advance; // monospaced
        const int x0 = kPad + (kInnerW - kNameMax * cw) / 2;
        for(int i = 0; i < kNameMax; i++)
        {
            const char ch[2] = {name_buf_[i], 0};
            if(i == name_cur_)
                c.FillRect(x0 + i * cw, y + 8, cw, f.height, kAmber);
            c.Text(x0 + i * cw, y + 8, ch, f, i == name_cur_ ? kBg : Hex(0xe8efe9));
        }
        y += h + 8;
    }
    else if(pg.meter)
    {
        MeterRow(c, y, 8, "IN", m.in);
        y += kSans10.height + 8;
    }

    // Help line at the bottom, up to three lines.
    int hint_lines = Canvas::WrapLines(kInnerW, pg.hint, kSans10);
    if(hint_lines > 3)
        hint_lines = 3;
    const int hint_y = Canvas::kHeight - kTop - hint_lines * (kSans10.height + 1);
    c.TextWrap(kPad, hint_y, kInnerW, pg.hint, kSans10, kSub, 3, 1);

    if(screen_ == Screen::INFO)
    {
        RenderCapture(c, y, hint_y - 8);
        return;
    }

    // Tiles fill the space between.
    const int tw = (kInnerW - 12) / 3, ty = y, th = hint_y - 8 - y;
    for(int i = 0; i < 3; i++)
    {
        const int x = kPad + i * (tw + 6);
        c.FillRoundRect(x, ty, tw, th, 6, kTile);
        char tag[4];
        snprintf(tag, sizeof(tag), "E%d", i + 1);
        int ly = ty + 8;
        c.Text(x + 7, ly, tag, kSans9B, kDim);
        ly += kSans9B.height + 4;
        const Param p = pg.rows[i];
        if(p == Param::NONE)
        {
            c.Text(x + 7, ly, "-", kSans11, kLabel);
            continue;
        }
        const ParamInfo in = Info((uint8_t)p, num_models_);
        c.TextWrap(x + 7, ly, tw - 14, in.label, kSans11, kLabel, 2);
        char val[48];
        Format(p, val, sizeof(val));
        const bool has_bar = in.step != 0 && in.hi > in.lo;
        const int  bottom  = ty + th - 8 - (has_bar ? 8 : 0);
        // Value: up to three lines in the mono font, else the smaller sans.
        const int   w     = tw - 14;
        int         lines = Canvas::WrapLines(w, val, kMono15);
        const Font* vf    = &kMono15;
        if(lines > 3)
        {
            vf    = &kSans11;
            lines = Canvas::WrapLines(w, val, kSans11);
            if(lines > 3)
                lines = 3;
        }
        c.TextWrap(x + 7, bottom - lines * (vf->height + 1), w, val, *vf, kText, 3, 1);
        if(has_bar)
            Bar(c, x + 7, ty + th - 12, w, (Get(p) - in.lo) / (float)(in.hi - in.lo), kAmber);
    }
}

// Cab marks beside the preset code: a green speaker cone when a NAM block
// captured the cab too, a magenta cone with "IR" when block 2 is a cab IR;
// both red when the chain has two cabs. Grey in bypass. Returns the width
// drawn plus its gap (0 when there is nothing to show).
int Ui::CabMarks(Canvas& c, int x, float cy) const
{
    const ModelInfo* mi = model_info_ ? model_info_(Sound().model[channel_]) : nullptr;
    if(!mi)
        return 0;
    const CaptureInfo& b1  = mi->block[0];
    const CaptureInfo& b2  = mi->block[1];
    const bool         cab = (b1.present && b1.chain == CHAIN_AMP_CAB)
                     || (b2.present && !b2.is_ir && b2.chain == CHAIN_AMP_CAB);
    const bool ir  = b2.present && b2.is_ir;
    const bool two = (b1.present && b1.chain == CHAIN_AMP_CAB) && (ir || (b2.present && b2.chain == CHAIN_AMP_CAB));
    if(!cab && !ir)
        return 0;
    uint16_t green = kGreen, magenta = Hex(0xd04de0);
    if(two)
        green = magenta = kRed;
    if(!active_)
        green = Hex(0x9aa39b), magenta = Hex(0xb8b0bb);
    const uint16_t dark = Hex(0x101210);
    const float    r    = 7.0f;
    auto cone = [&](float x0, uint16_t col) {
        c.Disc(x0 + r, cy, r, col);            // frame
        c.Disc(x0 + r, cy, r - 1.3f, dark);    // surround
        c.Disc(x0 + r, cy, r - 2.1f, col, 8);  // cone
        c.Disc(x0 + r, cy, 2.2f, dark);
        c.Disc(x0 + r, cy, 1.6f, col);         // dust cap
    };
    int w = 0;
    if(cab)
    {
        cone((float)x, green);
        w = 18;
    }
    if(ir)
    {
        cone((float)(x + w), magenta);
        w += 16;
        w += c.Text(x + w, (int)(cy - kSans9B.height / 2.0f + 0.5f), "IR", kSans9B, magenta);
    }
    return w + 8;
}

// "Capture" page: one card per block of the channel's model, with what the
// bank says about it (make, model, author) and the levels in its .namb.
void Ui::RenderCapture(Canvas& c, int y, int bottom) const
{
    const ModelInfo* info = model_info_ ? model_info_(Sound().model[channel_]) : nullptr;
    const int        gap  = 6;
    const int        h    = (bottom - y - gap) / 2;
    for(int b = 0; b < 2; b++)
    {
        const int top = y + b * (h + gap);
        c.FillRoundRect(kPad, top, kInnerW, h, 6, kTile);
        const int    x  = kPad + 8, w = kInnerW - 16;
        const CaptureInfo* ci = info ? &info->block[b] : nullptr;
        char         buf[96];
        static const char* const chains[] = {"", "ampli", "ampli + cassa", "pedale", "preamp", "IR cassa"};
        const char* chain = ci && ci->present && !ci->is_ir && ci->chain < 6 ? chains[ci->chain] : "";
        snprintf(buf, sizeof(buf), "BLOCCO %d " DOT " %s%s%s", b + 1,
                 !ci || !ci->present ? "vuoto" : ci->is_ir ? "IR cassa" : "NAM", chain[0] ? " " DOT " " : "", chain);
        int ly = top + 6;
        const int hw = c.Text(x, ly, buf, kSans9B, kDim);
        // Two cabs in the chain: an amp + cab capture and a cab IR (or two amp + cab).
        const auto has_cab = [](const CaptureInfo& k) {
            return k.present && (k.chain == CHAIN_AMP_CAB || k.chain == CHAIN_IR || k.is_ir);
        };
        if(b == 1 && info && has_cab(info->block[0]) && has_cab(info->block[1])
           && (info->block[0].chain == CHAIN_AMP_CAB || info->block[1].chain == CHAIN_AMP_CAB))
            c.Text(x + hw + 8, ly, "DOPPIA CASSA", kSans9B, kRed);
        ly += kSans9B.height + 2;
        if(!ci || !ci->present)
            continue;
        const bool has_text = ci->make[0] || ci->model[0];
        if(has_text)
        {
            snprintf(buf, sizeof(buf), "%s%s%s", ci->make, ci->make[0] && ci->model[0] ? " " : "", ci->model);
            c.TextIn(x, ly, w, buf, kDisplay15, kText);
        }
        else
            c.TextIn(x, ly, w, "Marca e modello non nel banco", kSans11, kLabel);
        ly += kDisplay15.height + 1;
        char lv[64] = "";
        if(!ci->is_ir)
        {
            int n = 0;
            if(ci->has_loudness)
                n += snprintf(lv + n, sizeof(lv) - n, "%.1f dB", (double)ci->loudness);
            if(ci->has_in)
                n += snprintf(lv + n, sizeof(lv) - n, "%sin %+.1f dBu", n ? " " DOT " " : "", (double)ci->in_dbu);
            if(ci->has_out)
                n += snprintf(lv + n, sizeof(lv) - n, "%sout %+.1f dBu", n ? " " DOT " " : "", (double)ci->out_dbu);
        }
        if(ci->author[0])
            snprintf(buf, sizeof(buf), "di %s%s%s", ci->author, lv[0] ? "   " : "", lv);
        else
            snprintf(buf, sizeof(buf), "%s", lv[0] ? lv : (has_text ? "" : "Riscrivi il banco con l'app"));
        c.TextIn(x, ly, w, buf, kSans11, kSub);
    }
}

void Ui::RenderBigBypass(Canvas& c) const
{
    const int h = kDisplay44.height + 6 + kSans13.height;
    const int y = (Canvas::kHeight - h) / 2;
    c.TextIn(0, y, Canvas::kWidth, "BYPASS", kDisplay44, kText, Align::CENTER);
    char code[8], buf[48];
    Code(code, cur_);
    snprintf(buf, sizeof(buf), "%s " DOT " %s", code, Sound().name);
    c.TextIn(kPad, y + kDisplay44.height + 6, kInnerW, buf, kSans13, kOffName, Align::CENTER);
}

void Ui::RenderPresetChange(Canvas& c) const
{
    c.Frame(0, 0, Canvas::kWidth, Canvas::kHeight, 5, kAmber);
    char        code[8], buf[64];
    const char* name = presets_[fs_sel_].name;
    const Font& nf   = NameFont(name, Canvas::kWidth - 26, kDisplay24);
    const char* hint = "\x11 FS1 " DOT " FS2 \x10 " DOT " tieni FS2 per confermare " DOT
                       " tieni FS1 per annullare";
    const int hint_lines = Canvas::WrapLines(Canvas::kWidth - 26, hint, kSans10);
    const int h = kSans11B.height + 5 + kMono18.height + 5 + nf.height + 5 + kSans11.height + 11
                  + hint_lines * (kSans10.height + 1);
    int y = (Canvas::kHeight - h) / 2;
    c.TextIn(0, y, Canvas::kWidth, "CAMBIO PRESET", kSans11B, kAmber, Align::CENTER);
    y += kSans11B.height + 5;
    Code(code, fs_sel_);
    c.TextIn(0, y, Canvas::kWidth, code, kMono18, kAmber, Align::CENTER);
    y += kMono18.height + 5;
    c.TextIn(13, y, Canvas::kWidth - 26, name, nf, kText, Align::CENTER);
    y += nf.height + 5;
    if(fs_sel_ == cur_)
        snprintf(buf, sizeof(buf), "preset attuale");
    else
    {
        Code(code, cur_);
        snprintf(buf, sizeof(buf), "attuale %s " DOT " %s", code, presets_[cur_].name);
    }
    c.TextIn(13, y, Canvas::kWidth - 26, buf, kSans11, kOffName, Align::CENTER);
    y += kSans11.height + 11;
    c.TextWrap(13, y, Canvas::kWidth - 26, hint, kSans10, kSub, 2, 1, Align::CENTER);
}

void Ui::RenderPresetList(Canvas& c) const
{
    c.Frame(0, 0, Canvas::kWidth, Canvas::kHeight, 5, kBlue);
    char code[8], buf[24];
    const int x = 14, w = Canvas::kWidth - 28;
    int       y = 12;
    c.Text(x, y, "LISTA PRESET", kSans10B, kBlue);
    Code(code, cur_);
    snprintf(buf, sizeof(buf), "attuale %s", code);
    c.TextIn(x, y, w, buf, kSans10B, kOffName, Align::RIGHT);
    y += kSans10B.height + 4;
    constexpr int kRowH = 28;
    for(int o = -2; o <= 2; o++)
    {
        const int      n  = ((fs_sel_ + o) % kNumPresets + kNumPresets) % kNumPresets;
        const bool     on = o == 0;
        const uint16_t fg = on ? kBg : kLabel;
        c.FillRoundRect(x, y, w, kRowH, 5, on ? kBlue : kTile);
        c.FillRoundRect(x + 8, y + (kRowH - 8) / 2, 8, 8, 2, kPresetColors[presets_[n].color % kNumColors]);
        Code(code, n);
        const int cx = x + 23;
        c.Text(cx, y + (kRowH - kMono12.height) / 2, code, kMono12, fg);
        int mark_w = 0;
        if(n == cur_)
        {
            mark_w = Canvas::TextWidth("ATTUALE", kSans9B) + 8;
            c.Text(x + w - mark_w, y + (kRowH - kSans9B.height) / 2, "ATTUALE", kSans9B,
                   on ? kBg : kOffName);
        }
        const int nx = cx + Canvas::TextWidth(code, kMono12) + 8;
        c.TextIn(nx, y + (kRowH - kSans13.height) / 2, x + w - mark_w - 6 - nx, presets_[n].name,
                 kSans13, fg);
        y += kRowH + 3;
    }
    c.TextWrap(x, Canvas::kHeight - 12 - 2 * (kSans10.height + 1), w,
               "\x12 FS1 " DOT " FS2 \x13 " DOT " tieni FS2 per caricare " DOT " tieni FS1 per annullare",
               kSans10, kSub, 2, 1, Align::CENTER);
}

} // namespace t3k_pedal
