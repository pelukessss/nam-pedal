// 320x240 RGB565 framebuffer with the few drawing primitives the screens
// need: rectangles (square or rounded), bitmap text (libDaisy fonts, scaled,
// with the Italian accented vowels), word-wrapped text.
//
// The screens are redrawn whole into this buffer each frame; St7789::Flush
// then sends only the rows that differ from what the panel already shows.
// No hardware access here, so the same code builds on a PC for previews
// (tools/ui_preview.cpp).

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
constexpr uint16_t Hex(uint32_t rgb)
{
    return Rgb((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff);
}

enum class Align
{
    LEFT,
    CENTER,
    RIGHT,
};

class Canvas
{
  public:
    static constexpr int kWidth  = 320;
    static constexpr int kHeight = 240;

    // pixels must hold kWidth * kHeight entries.
    explicit Canvas(uint16_t* pixels) : px_(pixels) {}

    uint16_t*       Pixels() { return px_; }
    const uint16_t* Pixels() const { return px_; }

    void Fill(uint16_t color) { FillRect(0, 0, kWidth, kHeight, color); }
    void FillRect(int x, int y, int w, int h, uint16_t color);
    void FillRoundRect(int x, int y, int w, int h, int r, uint16_t color);
    // Outline of the given thickness, drawn inside the rectangle.
    void Frame(int x, int y, int w, int h, int t, uint16_t color);

    // Single line of text, transparent background. Bytes 32..126 are ASCII;
    // 0xE0 à, 0xE8 è, 0xE9 é, 0xEC ì, 0xF2 ò, 0xF9 ù (Latin-1) are drawn as
    // the vowel with an accent. Returns the width drawn.
    int Text(int x, int y, const char* s, const FontDef& f, uint16_t color, int scale = 1);
    // As Text, aligned in [x, x+w); clipped to w.
    int TextIn(int x, int y, int w, const char* s, const FontDef& f, uint16_t color,
               Align a = Align::LEFT, int scale = 1);
    // Word-wrapped into width w, at most max_lines lines (the last one is
    // cut). Returns the number of lines used.
    int TextWrap(int x, int y, int w, const char* s, const FontDef& f, uint16_t color,
                 int max_lines, int line_gap = 2, Align a = Align::LEFT);
    // Lines TextWrap would need for s.
    static int WrapLines(int w, const char* s, const FontDef& f);

    static int TextWidth(const char* s, const FontDef& f, int scale = 1);

  private:
    void Glyph(int x, int y, uint8_t ch, const FontDef& f, uint16_t color, int scale);
    uint16_t* px_;
    int       clip_x1_ = kWidth; // right clip for TextIn
};

} // namespace t3k_pedal
