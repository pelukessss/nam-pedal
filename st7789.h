// Minimal ST7789 driver for the 320x240 LCD (Waveshare Pico-ResTouch-LCD-2.8)
// on SPI1, landscape. No framebuffer: rectangles and text are streamed
// straight to the panel's RAM, so only what changes needs redrawing.
//
// Blocking SPI at about 25 MHz: a full-screen fill takes ~50 ms, a line of
// text a few ms. That stays far below the 300 ms watchdog timeout.

#pragma once
#include <cstddef>
#include <cstdint>
#include "util/oled_fonts.h"

namespace t3k_pedal {

// RGB565
constexpr uint16_t Rgb(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
}

class St7789
{
  public:
    static constexpr int kWidth  = 320;
    static constexpr int kHeight = 240;

    void Init();
    void SetBacklight(bool on);

    void FillRect(int x, int y, int w, int h, uint16_t color);
    void Fill(uint16_t color) { FillRect(0, 0, kWidth, kHeight, color); }

    // Draws text with libDaisy's bitmap fonts (Font_7x10, Font_11x18,
    // Font_16x26, ...) scaled by an integer factor. The background is
    // painted too, so text can be overwritten in place. Returns the width.
    int DrawText(int            x,
                 int            y,
                 const char*    text,
                 const FontDef& font,
                 int            scale,
                 uint16_t       fg,
                 uint16_t       bg);

    static int TextWidth(const char* text, const FontDef& font, int scale);

  private:
    void Command(uint8_t cmd);
    void Data(const uint8_t* data, size_t size);
    void Data8(uint8_t value) { Data(&value, 1); }
    void Window(int x0, int y0, int x1, int y1);
};

} // namespace t3k_pedal
