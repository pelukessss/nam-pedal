// 320x240 RGB565 framebuffer with the few drawing primitives the screens
// need: rectangles (square or rounded) and anti-aliased text in the mockup's
// fonts (fonts.h, made by tools/make_fonts.py), word-wrapped if needed.
//
// The screens are redrawn whole into this buffer each frame; St7789::Flush
// then sends only the rows that differ from what the panel already shows.
// No hardware access here, so the same code builds on a PC for previews
// (tools/ui_preview.cpp).

#pragma once
#include <cstddef>
#include <cstdint>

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

// Anti-aliased bitmap font: 4-bit coverage, rows packed two pixels a byte.
// Glyphs cover bytes 32..126, then 0xB7 and the accented vowels
// 0xE0 0xE8 0xE9 0xEC 0xF2 0xF9 (Latin-1).
struct Glyph
{
    uint32_t offset; // into Font::bits
    uint8_t  w, h;
    int8_t   x, y;   // from the pen position and the top of the line
    uint8_t  advance;
};
struct Font
{
    uint8_t         height; // line height (ascent + descent)
    uint8_t         ascent;
    const Glyph*    glyphs;
    const uint8_t*  bits;
};

// Bytes drawn as small triangles, for the arrows of the mockup.
constexpr char kArrowRight = '\x10'; // ▸
constexpr char kArrowLeft  = '\x11'; // ◂
constexpr char kArrowUp    = '\x12'; // ▲
constexpr char kArrowDown  = '\x13'; // ▼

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

    // A w x h RGB565 picture (rows top down) with corners rounded to r;
    // dim draws it grey and dark, for bypass.
    void Image(int x, int y, int w, int h, const uint16_t* px, int r, bool dim);

    // A whole-screen picture of palette indices (kWidth * kHeight bytes).
    void Indexed(const uint8_t* px, const uint16_t* palette);
    // The same in 16 greys, for bypass: lum is the luminance 0..255 of each
    // palette entry; a 4x4 ordered dither keeps gradients smooth.
    void IndexedGrey(const uint8_t* px, const uint8_t* lum);

    // Anti-aliased line of the given width, round ends.
    void Line(float x0, float y0, float x1, float y1, float width, uint16_t color);
    // Anti-aliased disc; alpha 0..15 (15 = opaque).
    void Disc(float cx, float cy, float r, uint16_t color, int alpha = 15);

    // Anti-aliased convex polygon: n points as x, y pairs, clockwise on screen.
    void ConvexPoly(const float* xy, int n, uint16_t color, int alpha = 15);

    // One line of text, top of the line box at y, transparent background.
    // Returns the width drawn.
    int Text(int x, int y, const char* s, const Font& f, uint16_t color);
    // As Text, aligned in [x, x+w) and clipped to it.
    int TextIn(int x, int y, int w, const char* s, const Font& f, uint16_t color,
               Align a = Align::LEFT);
    // Word-wrapped into width w, at most max_lines lines. Returns the
    // number of lines drawn.
    int TextWrap(int x, int y, int w, const char* s, const Font& f, uint16_t color,
                 int max_lines, int line_gap = 1, Align a = Align::LEFT);
    // Lines TextWrap would need for s.
    static int WrapLines(int w, const char* s, const Font& f);

    static int TextWidth(const char* s, const Font& f);

  private:
    int  DrawGlyph(int x, int y, uint8_t ch, const Font& f, uint16_t color);
    void Blend(int x, int y, uint16_t color, int alpha16);
    uint16_t* px_;
    int       clip_x1_ = kWidth; // right clip for TextIn
};

} // namespace t3k_pedal
