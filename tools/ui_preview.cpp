// Renders the pedal's screens on a PC, to check layout and gestures without
// the hardware. Writes one PPM per scenario (320x240, 2x scaled) into the
// output folder given as the only argument. Model 1 has a picture, so the
// PLAY shots of P01 show it and the others show the text alone.
//
// The 3xx shots show the full-screen faces (model_faces.cpp): PLAY on each
// of the 20, then bank B (EQ), bypass, scrolling, an edit and long names.
//
//   gcc -c -O2 tinf/tinflate.c -o /tmp/tinflate.o
//   g++ -std=c++17 -I. -IlibDaisy/src tools/ui_preview.cpp ui.cpp canvas.cpp
//       fonts.cpp model_icons.cpp model_faces.cpp model_faces_inflate.cpp
//       /tmp/tinflate.o -o /tmp/ui_preview
//   /tmp/ui_preview /tmp/screens

#include "ui.h"
#include "model_icons.h"
#include "model_faces.h"
#include <cstdio>
#include <string>

using namespace t3k_pedal;

static uint16_t pixels[Canvas::kWidth * Canvas::kHeight];

static const char* Model(int i)
{
    static const char* const names[] = {"Clean americano", "Crunch britannico",
                                        "Plexi spinto", "High gain moderno"};
    return names[i % 4];
}

// Model pictures from the firmware's set (model_icons.cpp): model i shows
// picture i + 1.
static uint16_t icons[4][Ui::kIconSize * Ui::kIconSize];
static void MakeIcon()
{
    static const int nums[4] = {3, 1, 2, 7}; // blackface, plexi, 80s, high gain
    for(int i = 0; i < 4; i++)
        DecodeModelIcon(*FindModelIcon(nums[i]), icons[i]);
}
static bool            all_icons = false; // the two-line PLAY shots give every model the picture
static const uint16_t* Icon(int i) { return (i == 0 || all_icons) ? icons[i % 4] : nullptr; }

// Faces: model k of the face shots uses face k + 1 (the built-in pictures).
constexpr int  kFaces = 20;
static uint8_t face_px[kFaces][kFaceW * kFaceH];
static bool    faces_ok = true;
static void    MakeFaces()
{
    for(int i = 0; i < kFaces; i++)
        faces_ok = InflateModelFace(*FindModelFace(i + 1), face_px[i]) && faces_ok;
}
static FaceView FaceAt(int i)
{
    if(i < 0 || i >= kFaces)
        return {nullptr, nullptr};
    return {FindModelFace(i + 1), face_px[i]};
}
static const char* FaceModel(int i)
{
    static const char* const names[kFaces]
        = {"Plexi 1968",       "Britannico anni 80", "Blackface clean", "Tweed crunch", "Blonde clean",
           "Top boost",        "High gain moderno",  "Cabinet V30",     "Overdrive verde", "Distorsore arancio",
           "Fuzz rosso",       "Clean boost",        "Preamp rack",     "Testata arancione",
           "Britannico pannello nero", "Capture senza icona",
           "Trainwreck Express", "Dumble ODS", "Matchless DC-30", "Laney Lionheart"};
    return names[i % kFaces];
}

static void Save(const Canvas& c, const std::string& path)
{
    FILE* f = fopen(path.c_str(), "wb");
    fprintf(f, "P6\n%d %d\n255\n", Canvas::kWidth * 2, Canvas::kHeight * 2);
    for(int y = 0; y < Canvas::kHeight * 2; y++)
        for(int x = 0; x < Canvas::kWidth * 2; x++)
        {
            const uint16_t p   = c.Pixels()[(y / 2) * Canvas::kWidth + x / 2];
            const uint8_t  rgb[3] = {(uint8_t)((p >> 11) << 3), (uint8_t)(((p >> 5) & 63) << 2),
                                     (uint8_t)((p & 31) << 3)};
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
}

// Capture details for the "Capture" page: a full entry (NAM + NAM), one
// with an IR and long names (the models of P03's channels), and two from a
// bank without the capture table.
static const ModelInfo* Info(int index)
{
    static ModelInfo infos[4];
    static bool      init = false;
    if(!init)
    {
        init = true;
        auto set = [](CaptureInfo& c, const char* make, const char* model, const char* author) {
            c.present = true;
            snprintf(c.make, sizeof(c.make), "%s", make);
            snprintf(c.model, sizeof(c.model), "%s", model);
            snprintf(c.author, sizeof(c.author), "%s", author);
        };
        set(infos[2].block[0], "Hiwatt", "DR103 Custom 100", "tonehunter");
        infos[2].block[0].has_loudness = true, infos[2].block[0].loudness = -18.3f;
        infos[2].block[0].has_in = true, infos[2].block[0].in_dbu = 12.0f;
        infos[2].block[0].has_out = true, infos[2].block[0].out_dbu = 8.5f;
        set(infos[2].block[1], "", "Klon Centaur", "");
        infos[2].block[1].has_loudness = true, infos[2].block[1].loudness = -14.0f;
        set(infos[3].block[0], "Fender", "Twin Reverb 1965 bright on", "a_very_long_user_name");
        infos[3].block[0].has_loudness = true, infos[3].block[0].loudness = -21.7f;
        set(infos[3].block[1], "Celestion", "V30 4x12 SM57", "irmaker");
        infos[3].block[1].is_ir = true;
        infos[2].block[0].chain = CHAIN_AMP, infos[2].block[1].chain = CHAIN_PEDAL;
        infos[3].block[0].chain = CHAIN_AMP_CAB, infos[3].block[1].chain = CHAIN_IR; // two cabs
        infos[0].block[0].present = true; // old bank: no capture table
        infos[1].block[0].present = true;
    }
    return index >= 0 && index < 4 ? &infos[index] : nullptr;
}

int main(int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    Canvas            c(pixels);
    Ui                ui;
    uint32_t          now = 1000;
    ui.Init(4, Model, now);
    ui.SetSystemInfo("0.7", 0);
    {
        // Names at the 24-character limit, on PLAY, Save/Name and the lists.
        Preset ps[kNumPresets];
        for(int i = 0; i < kNumPresets; i++)
            ps[i] = Preset::Default(i, 4);
        snprintf(ps[0].name, sizeof(ps[0].name), "Crunch britannico 2026 A");
        snprintf(ps[1].name, sizeof(ps[1].name), "WWWWWWWWWWWWWWWWWWWWWWWW");
        snprintf(ps[2].name, sizeof(ps[2].name), "Plexi spinto del sabato.");
        ui.Restore(ps, Globals(), 0);
    }
    MakeIcon();
    ui.SetModelIcons(Icon); // only "Clean americano" (model 1) has a picture
    ui.SetModelInfo(Info);
    Meters m;
    m.in  = 0.62f;
    m.out = 0.88f;

    auto ev = [&](Control ctl, Gesture g, int d = 0) {
        ControlEvent e{ctl, g, (int8_t)d};
        ui.HandleEvent(e, now);
        now += 100;
        ui.Update(now);
    };
    auto shot = [&](const char* name) {
        ui.Render(c, m, now);
        Save(c, dir + "/" + name + ".ppm");
    };

    shot("01_play");
    ev(Control::E1, Gesture::TURN, 4);
    ev(Control::E3, Gesture::TURN, 2);
    shot("02_play_modified_browse");
    ev(Control::E3, Gesture::PRESS);
    shot("03_play_loaded_p03");
    ev(Control::E2, Gesture::HOLD);
    shot("04_play_eq_tiles");
    ev(Control::E2, Gesture::HOLD);
    ev(Control::E1, Gesture::PRESS);
    shot("05_page_eq");
    ev(Control::E2, Gesture::PRESS);
    m.in = 0.99f;
    shot("06_page_gate_clip");
    m.in = 0.62f;
    ev(Control::E2, Gesture::PRESS);
    shot("07_page_gate2");
    ev(Control::E2, Gesture::PRESS);
    ev(Control::E2, Gesture::TURN, 1);
    shot("08_page_channels");
    ev(Control::E2, Gesture::PRESS);
    shot("08b_page_capture");
    ev(Control::E1, Gesture::PRESS);
    shot("08c_page_capture_ch2");
    ev(Control::E1, Gesture::PRESS);
    ev(Control::E1, Gesture::HOLD); // back to PLAY
    ev(Control::E1, Gesture::HOLD); // Save
    ev(Control::E2, Gesture::TURN, 2);
    shot("09_save");
    ev(Control::E2, Gesture::PRESS); // Name
    ev(Control::E1, Gesture::TURN, 7);
    ev(Control::E2, Gesture::TURN, 1);
    shot("10_name");
    ev(Control::E3, Gesture::PRESS); // confirm name
    ev(Control::E3, Gesture::PRESS); // save
    shot("11_saved_toast");
    now += 2000;
    ev(Control::E3, Gesture::HOLD);
    shot("12_system1");
    ev(Control::E2, Gesture::PRESS);
    shot("13_system2");
    ev(Control::E1, Gesture::TURN, 1); // Tutto schermo
    ev(Control::E2, Gesture::PRESS);
    shot("14_midi");
    ev(Control::E2, Gesture::PRESS);
    shot("15_midi_out");
    ev(Control::E3, Gesture::PRESS);
    ev(Control::FS1, Gesture::PRESS); // bypass, full screen view
    shot("16_bypass_full");
    ev(Control::E3, Gesture::HOLD);
    ev(Control::E2, Gesture::PRESS);
    ev(Control::E1, Gesture::TURN, -1); // back to Cornice
    ev(Control::E3, Gesture::PRESS);
    shot("17_bypass_frame");
    ev(Control::FS1, Gesture::PRESS);
    ev(Control::FS2, Gesture::PRESS); // CH 2
    ev(Control::FS2, Gesture::HOLD);
    ev(Control::FS2, Gesture::PRESS);
    shot("18_preset_change");
    ev(Control::FS1, Gesture::HOLD); // cancel
    ev(Control::FS1, Gesture::HOLD); // list
    ev(Control::FS2, Gesture::PRESS);
    shot("19_preset_list");
    ev(Control::FS2, Gesture::HOLD); // load
    shot("20_after_list_load");
    printf("current P%02d, channel %d, active %d, pedal loads %u\n", ui.Current() + 1,
           ui.Channel() + 1, ui.Active(), (unsigned)ui.PedalLoads());
    // PLAY with the 96 px picture and names of every length: one line at
    // 30 px, two lines at 24 px split at a space, or with a hyphen; then the
    // same names without a picture, modified, scrolling and in bypass.
    {
        static const char* const names[] = {"Brit Crunch",          "Clean Blues Dlx",
                                             "MAMMOTH WARHEAD",      "Crunch britannico 2026 A",
                                             "Fuzzfaceoctavia",      "WWWWWWWWWWWWWWWWWWWWWWWW",
                                             "Plexi spinto del sabato.", "Spinta"};
        Preset ps[kNumPresets];
        for(int i = 0; i < kNumPresets; i++)
        {
            ps[i] = Preset::Default(i, 4);
            snprintf(ps[i].name, sizeof(ps[i].name), "%s", names[i]);
        }
        char file[48];
        for(int pass = 0; pass < 2; pass++)
        {
            all_icons = pass == 0;
            for(int i = 0; i < kNumPresets; i++)
            {
                Ui u;
                u.Init(4, Model, now);
                u.SetModelIcons(Icon);
                u.Restore(ps, Globals(), i);
                ControlEvent e{Control::E3, Gesture::TURN, 0};
                if(i == 3 || i == 6) // modified
                    e = {Control::E1, Gesture::TURN, 2}, u.HandleEvent(e, now);
                if(i == 4 || i == 6) // scrolling
                    e = {Control::E3, Gesture::TURN, 1}, u.HandleEvent(e, now);
                if(i == 7) // bypass
                    e = {Control::FS1, Gesture::PRESS, 0}, u.HandleEvent(e, now);
                u.Update(now);
                u.Render(c, m, now);
                snprintf(file, sizeof(file), "/2%d_play_%s_P%02d.ppm", pass + 1,
                         pass == 0 ? "icon" : "text", i + 1);
                Save(c, dir + file);
            }
        }
    }
    // Faces.
    MakeFaces();
    if(!faces_ok)
    {
        printf("error: a face does not inflate\n");
        return 1;
    }
    {
        static const char* const names[] = {"Brit Crunch", "Rock 80",  "Clean Blues", "Tweed Grit",
                                             "Blues",       "Jangle",   "Metal",       "Solo cassa"};
        char file[64];
        auto face_ui = [&](Ui& u, int face, int preset, const char* name) {
            Preset ps[kNumPresets];
            for(int i = 0; i < kNumPresets; i++)
            {
                ps[i]          = Preset::Default(i, kFaces);
                ps[i].color    = i % kNumColors;
                ps[i].model[0] = (uint8_t)(i == preset ? face : (face + i) % kFaces);
                snprintf(ps[i].name, sizeof(ps[i].name), "%s", names[i]);
            }
            snprintf(ps[preset].name, sizeof(ps[preset].name), "%s", name);
            ps[preset].gain   = (int8_t)(face % 2 ? 6 : -4);
            ps[preset].volume = -2;
            ps[preset].bass = 3, ps[preset].mid = -2, ps[preset].treble = 5;
            u.Init(kFaces, FaceModel, now);
            u.SetModelFaces(FaceAt);
            u.Restore(ps, Globals(), preset);
        };
        for(int k = 0; k < kFaces; k++)
        {
            Ui u;
            face_ui(u, k, k % kNumPresets, names[k % 8]);
            u.Render(c, m, now);
            snprintf(file, sizeof(file), "/3%02d_face_%02d.ppm", k + 1, k + 1);
            Save(c, dir + file);
        }
        auto ev2 = [&](Ui& u, Control ctl, Gesture g, int d = 0) {
            ControlEvent e{ctl, g, (int8_t)d};
            u.HandleEvent(e, now);
            u.Update(now);
        };
        struct Case
        {
            const char* file;
            int         face;
            const char* name;
            int         what; // 0 bank B, 1 bypass, 2 bypass bank B, 3 scrolling, 4 modified, 5 long name
        };
        static const Case cases[] = {
            {"/350_face_plexi_bankB.ppm", 0, "Brit Crunch", 0},
            {"/351_face_plexi_bypass.ppm", 0, "Brit Crunch", 1},
            {"/352_face_tweed_bypass.ppm", 3, "Tweed Grit", 1},
            {"/353_face_od_bypass_bankB.ppm", 8, "Lead Solo", 2},
            {"/354_face_blackface_scrolling.ppm", 2, "Clean Blues", 3},
            {"/355_face_rack_modified.ppm", 12, "Studio", 4},
            {"/356_face_topboost_long_name.ppm", 5, "Crunch britannico 2026 A", 5},
            {"/357_face_fuzz_long_word.ppm", 10, "WWWWWWWWWWWWWWWWWWWWWWWW", 5},
            {"/358_face_orange_bypass.ppm", 13, "Brit Orange", 1},
            {"/359_face_britblack_bypass.ppm", 14, "Brit Black", 1},
            {"/360_face_standard_bankB.ppm", 15, "Il mio ampli", 0},
            {"/361_face_standard_bypass.ppm", 15, "Il mio ampli", 1},
            {"/362_face_classa_bypass.ppm", 18, "Chime", 1},
            {"/363_face_suede_bypass.ppm", 17, "Overdrive", 1},
        };
        // Cab marks beside the code: 0 amp + cab (green), 1 IR (magenta),
        // 2 two cabs (red), 3 amp + cab in bypass (grey).
        {
            static int cab_case = 0;
            struct Cab
            {
                static const ModelInfo* At(int)
                {
                    static ModelInfo mi;
                    mi                  = ModelInfo{};
                    mi.block[0].present = true;
                    mi.block[0].chain   = cab_case == 1 ? CHAIN_AMP : CHAIN_AMP_CAB;
                    if(cab_case == 1 || cab_case == 2)
                        mi.block[1].present = mi.block[1].is_ir = true, mi.block[1].chain = CHAIN_IR;
                    return &mi;
                }
            };
            static const char* const files[] = {"/390_cab_ampcab.ppm", "/391_cab_ir.ppm",
                                                "/392_cab_two_cabs.ppm", "/393_cab_bypass.ppm"};
            for(int k = 0; k < 4; k++)
            {
                cab_case = k;
                Ui u;
                face_ui(u, k == 1 ? 6 : 0, 6, k == 1 ? "Metal" : "Brit Crunch");
                u.SetModelInfo(Cab::At);
                if(k == 3)
                    ev2(u, Control::FS1, Gesture::PRESS);
                u.Render(c, m, now);
                Save(c, dir + files[k]);
            }
        }
        for(const Case& cs : cases)
        {
            Ui u;
            face_ui(u, cs.face, 0, cs.name);
            if(cs.what == 0 || cs.what == 2)
                ev2(u, Control::E2, Gesture::HOLD);
            if(cs.what == 1 || cs.what == 2)
                ev2(u, Control::FS1, Gesture::PRESS);
            if(cs.what == 3)
                ev2(u, Control::E3, Gesture::TURN, 3);
            if(cs.what == 4)
                ev2(u, Control::E1, Gesture::TURN, 3);
            u.Render(c, m, now);
            Save(c, dir + cs.file);
        }
    }
    return 0;
}
