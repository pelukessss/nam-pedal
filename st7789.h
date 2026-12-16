// Minimal ST7789 driver for the 320x240 LCD (Waveshare Pico-ResTouch-LCD-2.8)
// on SPI1, landscape. Screens are drawn into a Canvas; Flush sends only the
// rows that changed since the last flush.
//
// Blocking SPI at about 25 MHz: a full screen takes ~50 ms, a changed meter
// or value a few ms. That stays far below the 300 ms watchdog timeout.

#pragma once
#include <cstddef>
#include <cstdint>
#include "canvas.h"

namespace t3k_pedal {

class St7789
{
  public:
    static constexpr int kWidth  = 320;
    static constexpr int kHeight = 240;

    void Init();
    // Backlight PWM on D4 (TIM3 channel 3), 0..1.
    void SetBrightness(float level);

    void FillRect(int x, int y, int w, int h, uint16_t color);
    void Fill(uint16_t color) { FillRect(0, 0, kWidth, kHeight, color); }

    // Sends the rows of fb that differ from shown (the copy of what the
    // panel holds), and updates shown. force sends everything.
    void Flush(const uint16_t* fb, uint16_t* shown, bool force = false);

  private:
    void Command(uint8_t cmd);
    void Data(const uint8_t* data, size_t size);
    void Data8(uint8_t value) { Data(&value, 1); }
    void Window(int x0, int y0, int x1, int y1);
};

} // namespace t3k_pedal
