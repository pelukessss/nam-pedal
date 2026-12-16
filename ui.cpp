#include "ui.h"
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

// Text that fits: the first font in the list whose width fits w.
const FontDef& FitFont(const char* s, int w)
{
    if(Canvas::TextWidth(s, Font_11x18) <= w)
        return Font_11x18;
    return Font_7x10;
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
            snprintf(d.sub, sizeof(d.sub), "Pagina 1 di 4 " DOT " %s", p.eq_on ? "attiva" : "esclusa");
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
            snprintf(d.sub, sizeof(d.sub), "Pagina %d di 4 " DOT " %s", g2 ? 3 : 2,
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
            snprintf(d.sub, sizeof(d.sub), "Pagina 4 di 4 " DOT " canale attivo CH %d", channel_ + 1);
            snprintf(d.tag, sizeof(d.tag), "CH %d", channel_ + 1);
            d.rows[0] = Param::MODEL_A, d.rows[1] = Param::MODEL_B, d.rows[2] = Param::LEVEL_B;
            d.hint = "Premuto: E1 cambia canale CH 1/2 " DOT " E2 pagina successiva " DOT " E3 torna a PLAY";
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
        default: // EQ, GATE, GATE2, CHANNELS
            if(enc == 0)
            {
                if(screen_ == Screen::EQ)
                    EditCopy().eq_on = !Sound().eq_on;
                else if(screen_ == Screen::CHANNELS)
                    ToggleChannel();
                else
                    EditCopy().gate_on = !Sound().gate_on;
            }
            else if(enc == 1)
                screen_ = screen_ == Screen::EQ      ? Screen::GATE
                          : screen_ == Screen::GATE  ? Screen::GATE2
                          : screen_ == Screen::GATE2 ? Screen::CHANNELS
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

namespace {

constexpr int kPad  = 14; // content inset, inside the 6 px frame
constexpr int kTop  = 12;
constexpr int kInnerW = Canvas::kWidth - 2 * kPad;

void Badge(Canvas& c, int right, int y, const char* text, uint16_t bg)
{
    const int w = Canvas::TextWidth(text, Font_7x10) + 12;
    c.FillRoundRect(right - w, y, w, 18, 4, bg);
    c.Text(right - w + 6, y + 4, text, Font_7x10, kBg);
}

void Meter(Canvas& c, int y, int h, const char* label, float level)
{
    const int bx = kPad + 24, bw = kInnerW - 24 - 34;
    c.Text(kPad, y + (h - 8) / 2, label, Font_6x8, kDim);
    c.FillRoundRect(bx, y, bw, h, 2, kMeterBg);
    float f = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level);
    const uint16_t col = f >= kMeterClip ? kRed : f >= kMeterAmber ? kAmber : kGreen;
    const int      w   = (int)(f * bw + 0.5f);
    if(w > 0)
        c.FillRect(bx, y, w, h, col);
    c.FillRect(bx + (int)(kMeterMark * bw), y, 1, h, kMark);
    if(f >= kMeterClip)
        c.Text(bx + bw + 6, y + (h - 8) / 2, "CLIP", Font_6x8, kRed);
}

// A value in a tile: large if it fits, else wrapped small, bottom-aligned
// above y_bottom.
void TileValue(Canvas& c, int x, int y_bottom, int w, const char* s)
{
    if(Canvas::TextWidth(s, Font_11x18) <= w)
    {
        c.Text(x, y_bottom - 18, s, Font_11x18, kText);
        return;
    }
    int lines = Canvas::WrapLines(w, s, Font_7x10);
    if(lines > 3)
        lines = 3;
    c.TextWrap(x, y_bottom - lines * 12 + 2, w, s, Font_7x10, kText, 3);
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
        RenderBigBypass(c);
    else if(screen_ == Screen::PLAY)
        RenderPlay(c, m);
    else
        RenderPage(c, m);

    // Frame: green while the effect is on, dark grey in bypass.
    c.Frame(0, 0, Canvas::kWidth, Canvas::kHeight, 6, active_ ? kGreen : kFrameOff);

    if(toast_[0] && (int32_t)(toast_until_ - now) > 0)
    {
        c.FillRoundRect(30, 92, Canvas::kWidth - 60, 44, 8, kAmber);
        c.TextIn(30, 92 + 13, Canvas::kWidth - 60, toast_, Font_11x18, kBg, Align::CENTER);
    }
}

void Ui::RenderPlay(Canvas& c, const Meters& m) const
{
    const Preset& p    = Sound();
    const uint16_t pc  = active_ ? kPresetColors[p.color % kNumColors] : kOffCode;
    const uint16_t nc  = active_ ? kPresetColors[p.color % kNumColors] : kOffName;
    char           buf[64];

    // Top row: code, state, channel badge.
    Code(buf, cur_);
    c.Text(kPad, kTop, buf, Font_11x18, pc);
    c.Text(kPad + 3 * 11 + 8, kTop + 5, active_ ? "Effetto attivo" : "Bypass", Font_7x10, kDim);
    Badge(c, Canvas::kWidth - kPad, kTop, channel_ ? "CH 2" : "CH 1", channel_ ? kAmber : kGreen);

    // Centre: name (with * if modified), model, scroll / modified line.
    snprintf(buf, sizeof(buf), "%s%s", p.name, modified_ ? " *" : "");
    const FontDef& nf = Canvas::TextWidth(buf, Font_16x26) <= kInnerW ? Font_16x26 : FitFont(buf, kInnerW);
    c.TextIn(kPad, 50, kInnerW, buf, nf, nc, Align::CENTER);
    snprintf(buf, sizeof(buf), "%s%s", ModelName(p.model[channel_]), active_ ? "" : " " DOT " in bypass");
    c.TextIn(kPad, 84, kInnerW, buf, Font_7x10, kSub, Align::CENTER);
    if(browse_ >= 0)
    {
        char code[8];
        Code(code, browse_);
        snprintf(buf, sizeof(buf), "> %s %s " DOT " premi E3", code, presets_[browse_].name);
        c.TextIn(kPad, 100, kInnerW, buf, Font_7x10, kAmber, Align::CENTER);
    }
    else if(modified_)
        c.TextIn(kPad, 100, kInnerW, "Modificato " DOT " tieni premuto E1 per salvare", Font_7x10,
                 kAmber, Align::CENTER);

    // Meters: OUT shows the input in bypass.
    Meter(c, 124, 5, "IN", m.in);
    Meter(c, 136, 5, "OUT", active_ ? m.out : m.in);

    // Three tiles, one per encoder.
    const int tw = (kInnerW - 12) / 3, ty = 152, th = 76;
    for(int i = 0; i < 3; i++)
    {
        const int x = kPad + i * (tw + 6);
        c.FillRoundRect(x, ty, tw, th, 6, kTile);
        const char* label;
        char        tag[12];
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
        c.Text(x + 7, ty + 7, tag, Font_6x8, kDim);
        c.Text(x + 7, ty + 19, label, Font_7x10, kLabel);
        c.Text(x + 7, ty + 36, val, Font_11x18, kText);
        Bar(c, x + 7, ty + th - 12, tw - 14, frac, kGreen);
    }
}

void Ui::RenderPage(Canvas& c, const Meters& m) const
{
    PageDef pg;
    if(!PageDefFor(screen_, pg))
        return;
    c.Text(kPad, kTop, pg.title, Font_11x18, kText);
    Badge(c, Canvas::kWidth - kPad, kTop, pg.tag, pg.tag_on ? kGreen : kOffCode);
    const FontDef& sf = Canvas::TextWidth(pg.sub, Font_7x10) <= kInnerW ? Font_7x10 : Font_6x8;
    c.TextIn(kPad, 36, kInnerW, pg.sub, sf, kDim);

    int y = 52;
    if(screen_ == Screen::NAME)
    {
        c.FillRoundRect(kPad, y, kInnerW, 28, 6, kTile);
        const int x0 = kPad + (kInnerW - kNameMax * 11) / 2;
        for(int i = 0; i < kNameMax; i++)
        {
            const char ch[2] = {name_buf_[i], 0};
            if(i == name_cur_)
                c.FillRect(x0 + i * 11, y + 4, 11, 20, kAmber);
            c.Text(x0 + i * 11, y + 5, ch, Font_11x18, i == name_cur_ ? kBg : kText);
        }
        y += 34;
    }
    else if(pg.meter)
    {
        Meter(c, y, 8, "IN", m.in);
        y += 16;
    }

    // Hint at the bottom, up to three lines.
    const int hint_lines = Canvas::WrapLines(kInnerW, pg.hint, Font_6x8) > 3 ? 3 : Canvas::WrapLines(kInnerW, pg.hint, Font_6x8);
    const int hint_y     = Canvas::kHeight - 10 - hint_lines * 10;
    c.TextWrap(kPad, hint_y, kInnerW, pg.hint, Font_6x8, kSub, 3);

    // Tiles between.
    const int tw = (kInnerW - 12) / 3, ty = y, th = hint_y - 6 - y;
    for(int i = 0; i < 3; i++)
    {
        const int x = kPad + i * (tw + 6);
        c.FillRoundRect(x, ty, tw, th, 6, kTile);
        char tag[4];
        snprintf(tag, sizeof(tag), "E%d", i + 1);
        c.Text(x + 7, ty + 7, tag, Font_6x8, kDim);
        const Param p = pg.rows[i];
        if(p == Param::NONE)
        {
            c.Text(x + 7, ty + 19, "-", Font_6x8, kLabel);
            continue;
        }
        const ParamInfo in = Info((uint8_t)p, num_models_);
        c.TextWrap(x + 7, ty + 19, tw - 14, in.label, Font_6x8, kLabel, 2);
        char val[48];
        Format(p, val, sizeof(val));
        const bool has_bar = in.step != 0 && in.hi > in.lo;
        TileValue(c, x + 7, ty + th - (has_bar ? 14 : 8), tw - 14, val);
        if(has_bar)
            Bar(c, x + 7, ty + th - 10, tw - 14, (Get(p) - in.lo) / (float)(in.hi - in.lo), kAmber);
    }
}

void Ui::RenderBigBypass(Canvas& c) const
{
    c.TextIn(0, 70, Canvas::kWidth, "BYPASS", Font_16x26, kText, Align::CENTER, 2);
    char code[8], buf[48];
    Code(code, cur_);
    snprintf(buf, sizeof(buf), "%s " DOT " %s", code, Sound().name);
    c.TextIn(kPad, 140, kInnerW, buf, Font_7x10, kOffName, Align::CENTER);
}

void Ui::RenderPresetChange(Canvas& c) const
{
    c.Frame(0, 0, Canvas::kWidth, Canvas::kHeight, 5, kAmber);
    char code[8], buf[64];
    c.TextIn(0, 42, Canvas::kWidth, "CAMBIO PRESET", Font_7x10, kAmber, Align::CENTER);
    Code(code, fs_sel_);
    c.TextIn(0, 60, Canvas::kWidth, code, Font_11x18, kAmber, Align::CENTER);
    const char*    name = presets_[fs_sel_].name;
    const FontDef& nf = Canvas::TextWidth(name, Font_16x26) <= kInnerW ? Font_16x26 : FitFont(name, kInnerW);
    c.TextIn(kPad, 88, kInnerW, name, nf, kText, Align::CENTER);
    if(fs_sel_ == cur_)
        snprintf(buf, sizeof(buf), "preset attuale");
    else
    {
        Code(code, cur_);
        snprintf(buf, sizeof(buf), "attuale %s " DOT " %s", code, presets_[cur_].name);
    }
    c.TextIn(kPad, 124, kInnerW, buf, Font_7x10, kOffName, Align::CENTER);
    c.TextWrap(kPad, 160, kInnerW,
               "< FS1 " DOT " FS2 > " DOT " tieni FS2 per confermare " DOT " tieni FS1 per annullare",
               Font_6x8, kSub, 2, 4, Align::CENTER);
}

void Ui::RenderPresetList(Canvas& c) const
{
    c.Frame(0, 0, Canvas::kWidth, Canvas::kHeight, 5, kBlue);
    char code[8], buf[24];
    c.Text(12, 12, "LISTA PRESET", Font_7x10, kBlue);
    Code(code, cur_);
    snprintf(buf, sizeof(buf), "attuale %s", code);
    c.TextIn(12, 12, Canvas::kWidth - 24, buf, Font_7x10, kOffName, Align::RIGHT);
    for(int o = -2; o <= 2; o++)
    {
        const int  n  = ((fs_sel_ + o) % kNumPresets + kNumPresets) % kNumPresets;
        const bool on = o == 0;
        const int  y  = 30 + (o + 2) * 32;
        const uint16_t fg = on ? kBg : kLabel;
        c.FillRoundRect(10, y, Canvas::kWidth - 20, 28, 5, on ? kBlue : kTile);
        c.FillRoundRect(18, y + 10, 8, 8, 2, kPresetColors[presets_[n].color % kNumColors]);
        Code(code, n);
        c.Text(32, y + 9, code, Font_7x10, fg);
        const int mark_w = n == cur_ ? 7 * 6 + 8 : 0;
        c.TextIn(60, y + 5, Canvas::kWidth - 20 - 50 - mark_w - 8, presets_[n].name, Font_11x18, fg);
        if(n == cur_)
            c.Text(Canvas::kWidth - 18 - 7 * 6, y + 10, "ATTUALE", Font_6x8, on ? kBg : kOffName);
    }
    c.TextWrap(12, 196, Canvas::kWidth - 24,
               "^ FS1 " DOT " FS2 v " DOT " tieni FS2 per caricare " DOT " tieni FS1 per annullare",
               Font_6x8, kSub, 2, 4, Align::CENTER);
}

} // namespace t3k_pedal
