// Renders the pedal's screens on a PC, to check layout and gestures without
// the hardware. Writes one PPM per scenario (320x240, 2x scaled) into the
// output folder given as the only argument. Model 1 has a stand-in picture,
// so the PLAY shots of P01 show it and the others show the text alone.
//
//   g++ -std=c++17 -I. -IlibDaisy/src tools/ui_preview.cpp ui.cpp canvas.cpp
//       fonts.cpp -o /tmp/ui_preview
//   /tmp/ui_preview /tmp/screens

#include "ui.h"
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

// Stand-in for a model picture: a small amp head on a light backdrop.
static uint16_t icon[Ui::kIconSize * Ui::kIconSize];
static void MakeIcon()
{
    const int n = Ui::kIconSize;
    for(int yy = 0; yy < n; yy++)
        for(int xx = 0; xx < n; xx++)
        {
            const int x = xx * 64 / n, y = yy * 64 / n; // drawn on a 64 px grid
            uint16_t c = Rgb(215 - y, 210 - y, 200 - y);             // backdrop
            if(x >= 5 && x < 59 && y >= 16 && y < 52) c = Hex(0x1c1a19);   // tolex
            if(x >= 8 && x < 56 && y >= 19 && y < 37)                   // grille
                c = (x % 2) ? Hex(0xc4aa78) : Hex(0xaa9164);
            if(x >= 8 && x < 56 && y >= 39 && y < 49) c = Hex(0xcdb46e);   // panel
            for(int k = 0; k < 7; k++)                                   // knobs
            {
                const int dx = x - (13 + k * 6), dy = y - 44;
                if(dx * dx + dy * dy <= 4) c = Hex(0xebe1c8);
            }
            if(x >= 24 && x < 40 && y >= 11 && y < 16) c = Hex(0x282624);  // handle
            icon[yy * n + xx] = c;
        }
}
static bool            all_icons = false; // the two-line PLAY shots give every model the picture
static const uint16_t* Icon(int i) { return (i == 0 || all_icons) ? icon : nullptr; }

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
    return 0;
}
