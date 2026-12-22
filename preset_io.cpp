#include "preset_io.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <type_traits>

namespace t3k_pedal {
namespace preset_io {
namespace {

// A numeric field of a preset or of the globals, with its range.
template <typename T>
struct Field
{
    const char* key;
    int         lo, hi;
    int (*get)(const T&);
    void (*set)(T&, int);
};

#define F(T, name, lo, hi, member)                                   \
    Field<T>                                                         \
    {                                                                \
        name, lo, hi, [](const T& x) { return (int)x.member; },      \
            [](T& x, int v) { x.member = (std::remove_reference_t<decltype(x.member)>)v; }    \
    }

const Field<Preset> kPresetFields[] = {
    F(Preset, "color", 0, kNumColors - 1, color),
    F(Preset, "m1", 0, 255, model[0]),
    F(Preset, "m2", 0, 255, model[1]),
    F(Preset, "lvl2", -12, 12, level_b),
    F(Preset, "gain", -20, 20, gain),
    F(Preset, "vol", -30, 6, volume),
    F(Preset, "bass", -12, 12, bass),
    F(Preset, "mid", -12, 12, mid),
    F(Preset, "treb", -12, 12, treble),
    F(Preset, "eq", 0, 1, eq_on),
    F(Preset, "gate", 0, 1, gate_on),
    F(Preset, "thr", -100, -20, gate_thr),
    F(Preset, "att", 1, 200, gate_att),
    F(Preset, "rel", 5, 500, gate_rel),
    F(Preset, "hys", 0, 20, gate_hys),
    F(Preset, "src", 0, 1, gate_src),
    F(Preset, "trim", -12, 12, in_trim),
};

const Field<Globals> kGlobalFields[] = {
    F(Globals, "master", -30, 6, master),
    F(Globals, "incal", -12, 12, in_cal),
    F(Globals, "bright", 10, 100, brightness),
    F(Globals, "byp", 0, 1, bypass_full),
    F(Globals, "ch", 1, 16, midi_ch),
    F(Globals, "ccb", 0, 127, cc_bypass),
    F(Globals, "ccc", 0, 127, cc_channel),
    F(Globals, "pc", 0, 1, pc_on),
    F(Globals, "out", 0, 2, midi_out),
};

#undef F

template <typename T, int N>
int FormatFields(char* out, int size, const T& x, const Field<T> (&fields)[N])
{
    int n = 0;
    for(const Field<T>& f : fields)
        if(n < size)
            n += snprintf(out + n, size - n, " %s=%d", f.key, f.get(x));
    return n < size ? n : size - 1;
}

// Sets the field named key of x; 1 done, 0 not one of these fields, -1 out
// of range.
template <typename T, int N>
int SetField(T& x, const char* key, long v, const Field<T> (&fields)[N])
{
    for(const Field<T>& f : fields)
        if(strcmp(f.key, key) == 0)
        {
            if(v < f.lo || v > f.hi)
                return -1;
            f.set(x, (int)v);
            return 1;
        }
    return 0;
}

int HexDigit(char c)
{
    if(c >= '0' && c <= '9')
        return c - '0';
    if(c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if(c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

// Name from hex; false on odd length, a bad digit, a control character or
// more than kNameMax bytes.
bool ParseName(const char* hex, char* name)
{
    const size_t len = strlen(hex);
    if(len % 2 != 0 || len / 2 > (size_t)kNameMax)
        return false;
    for(size_t i = 0; i < len / 2; i++)
    {
        const int hi = HexDigit(hex[2 * i]), lo = HexDigit(hex[2 * i + 1]);
        if(hi < 0 || lo < 0 || hi * 16 + lo < 0x20)
            return false;
        name[i] = (char)(hi * 16 + lo);
    }
    name[len / 2] = '\0';
    return true;
}

void Fail(char* err, int size, const char* what, const char* key)
{
    snprintf(err, size, "%s%s%s", what, key ? " " : "", key ? key : "");
}

} // namespace

uint32_t ModelKey(uint32_t nam_id, uint32_t block2_id)
{
    if(nam_id == 0 && block2_id == 0)
        return 0;
    const uint32_t ids[2] = {nam_id, block2_id};
    uint32_t       h      = 2166136261u;
    for(uint32_t id : ids)
        for(int b = 0; b < 4; b++)
        {
            h ^= (id >> (8 * b)) & 0xFF;
            h *= 16777619u;
        }
    return h != 0 ? h : 1;
}

int FormatHeader(char* out, int size, int current, int num_models,
                 const char* fw_version)
{
    return snprintf(out, size, "version=%d presets=%d current=%d models=%d fw=%s namemax=%d "
                    "maxmodels=%d",
                    kProtocolVersion, kNumPresets, current + 1, num_models, fw_version,
                    kNameMax, kMaxModels);
}

int FormatGlobals(char* out, int size, const Globals& g)
{
    int n = snprintf(out, size, "global");
    return n + FormatFields(out + n, size - n, g, kGlobalFields);
}

int FormatPreset(char* out, int size, int index, const Preset& p, uint32_t k1,
                 uint32_t k2)
{
    int n = snprintf(out, size, "preset n=%d k1=%lu k2=%lu", index + 1,
                     (unsigned long)k1, (unsigned long)k2);
    n += FormatFields(out + n, size - n, p, kPresetFields);
    n += snprintf(out + n, size - n, " name=");
    for(int i = 0; i < kNameMax && p.name[i] && n + 3 < size; i++)
        n += snprintf(out + n, size - n, "%02x", (uint8_t)p.name[i]);
    return n;
}

bool ParseLine(const char* line, Staging& st, Cmd& cmd, char* err, int err_size)
{
    cmd = Cmd::NONE;
    char buf[kMaxLine + 1];
    snprintf(buf, sizeof(buf), "%s", line);
    char* save = nullptr;
    char* tok  = strtok_r(buf, " \r", &save);
    if(!tok)
        return true; // blank line
    if(strcmp(tok, "#BEGIN") == 0)
    {
        cmd     = Cmd::BEGIN;
        st.open = true;
        return true;
    }
    if(strcmp(tok, "#END") == 0)
    {
        if(!st.open)
        {
            Fail(err, err_size, "#END senza #BEGIN", nullptr);
            return false;
        }
        cmd     = Cmd::END;
        st.open = false;
        return true;
    }
    const bool is_glob = strcmp(tok, "#G") == 0;
    const bool is_pre  = strcmp(tok, "#P") == 0;
    if(!is_glob && !is_pre)
    {
        Fail(err, err_size, "comando sconosciuto", tok);
        return false;
    }
    if(!st.open)
    {
        Fail(err, err_size, "manca #BEGIN prima di", tok);
        return false;
    }

    // Fields go to copies first, so a bad line changes nothing.
    Globals  g     = st.glob;
    Preset   p{};
    uint32_t k[2]  = {0, 0};
    int      index = -1;
    bool     have_k[2] = {false, false};
    while((tok = strtok_r(nullptr, " \r", &save)) != nullptr)
    {
        char* eq = strchr(tok, '=');
        if(!eq)
        {
            Fail(err, err_size, "campo senza valore", tok);
            return false;
        }
        *eq             = '\0';
        const char* key = tok;
        const char* val = eq + 1;
        if(is_pre && strcmp(key, "n") == 0)
        {
            index = atoi(val) - 1;
            if(index < 0 || index >= kNumPresets)
            {
                Fail(err, err_size, "fuori intervallo:", key);
                return false;
            }
            p = st.presets[index];
            k[0] = st.key[index][0];
            k[1] = st.key[index][1];
            continue;
        }
        if(is_pre && index < 0)
        {
            Fail(err, err_size, "n deve venire per primo", nullptr);
            return false;
        }
        if(is_pre && strcmp(key, "name") == 0)
        {
            if(!ParseName(val, p.name))
            {
                Fail(err, err_size, "nome non valido", nullptr);
                return false;
            }
            continue;
        }
        if(is_pre && (strcmp(key, "k1") == 0 || strcmp(key, "k2") == 0))
        {
            const int c = key[1] - '1';
            k[c]        = (uint32_t)strtoul(val, nullptr, 10);
            have_k[c]   = true;
            continue;
        }
        char*      end = nullptr;
        const long v   = strtol(val, &end, 10);
        if(end == val || *end != '\0')
        {
            Fail(err, err_size, "valore non numerico:", key);
            return false;
        }
        const int r = is_pre ? SetField(p, key, v, kPresetFields)
                             : SetField(g, key, v, kGlobalFields);
        if(r <= 0)
        {
            Fail(err, err_size, r < 0 ? "fuori intervallo:" : "campo sconosciuto:", key);
            return false;
        }
        // A new index without a new key: the key of the old model no longer
        // applies.
        if(is_pre && (strcmp(key, "m1") == 0 || strcmp(key, "m2") == 0))
        {
            const int c = key[1] - '1';
            if(!have_k[c])
                k[c] = 0;
        }
    }
    if(is_pre)
    {
        if(index < 0)
        {
            Fail(err, err_size, "manca n", nullptr);
            return false;
        }
        if(p.name[0] == '\0')
            snprintf(p.name, sizeof(p.name), "Senza nome");
        st.presets[index] = p;
        st.key[index][0]  = k[0];
        st.key[index][1]  = k[1];
        cmd               = Cmd::PRESET;
    }
    else
    {
        st.glob = g;
        cmd     = Cmd::GLOBALS;
    }
    return true;
}

int ResolveModel(uint32_t key, int index, const uint32_t* keys, int num_models)
{
    if(key != 0)
        for(int i = 0; i < num_models; i++)
            if(keys[i] == key)
                return i;
    return index;
}

} // namespace preset_io
} // namespace t3k_pedal
