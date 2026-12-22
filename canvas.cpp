#include "canvas.h"
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace t3k_pedal {

void Canvas::FillRect(int x, int y, int w, int h, uint16_t color)
{
    if(x < 0)
        w += x, x = 0;
    if(y < 0)
        h += y, y = 0;
    if(x + w > kWidth)
        w = kWidth - x;
    if(y + h > kHeight)
        h = kHeight - y;
    if(w <= 0 || h <= 0)
        return;
    for(int r = y; r < y + h; r++)
    {
        uint16_t* p = px_ + r * kWidth + x;
        for(int i = 0; i < w; i++)
            p[i] = color;
    }
}

void Canvas::FillRoundRect(int x, int y, int w, int h, int r, uint16_t color)
{
    if(r * 2 > h)
        r = h / 2;
    if(r * 2 > w)
        r = w / 2;
    if(r <= 0)
        return FillRect(x, y, w, h, color);
    FillRect(x, y + r, w, h - 2 * r, color);
    for(int i = 0; i < r; i++)
    {
        // Inset of row i from the top/bottom edge: circle of radius r.
        const int dy    = r - i;
        int       inset = 0;
        while(inset < r && (r - inset) * (r - inset) + dy * dy > r * r + r)
            inset++;
        FillRect(x + inset, y + i, w - 2 * inset, 1, color);
        FillRect(x + inset, y + h - 1 - i, w - 2 * inset, 1, color);
    }
}

void Canvas::Frame(int x, int y, int w, int h, int t, uint16_t color)
{
    FillRect(x, y, w, t, color);
    FillRect(x, y + h - t, w, t, color);
    FillRect(x, y + t, t, h - 2 * t, color);
    FillRect(x + w - t, y + t, t, h - 2 * t, color);
}

namespace {

int GlyphIndex(uint8_t ch)
{
    if(ch >= 32 && ch <= 126)
        return ch - 32;
    static const uint8_t extra[] = {0xB7, 0xE0, 0xE8, 0xE9, 0xEC, 0xF2, 0xF9};
    for(unsigned i = 0; i < sizeof(extra); i++)
        if(extra[i] == ch)
            return 95 + i;
    return '?' - 32;
}

bool IsArrow(uint8_t ch)
{
    return ch >= 0x10 && ch <= 0x13;
}

int ArrowAdvance(const Font& f)
{
    return f.ascent * 3 / 4;
}

} // namespace

void Canvas::Image(int x0, int y0, int w, int h, const uint16_t* px, int r, bool dim)
{
    for(int y = 0; y < h; y++)
    {
        const int py = y0 + y;
        if(py < 0 || py >= kHeight)
            continue;
        // Corner cut-out: horizontal inset of row y inside a radius-r arc.
        int inset = 0;
        const int dy = y < r ? r - y : (y >= h - r ? y - (h - r - 1) : 0);
        if(dy > 0)
            while(inset < r && (r - inset) * (r - inset) + dy * dy > r * r)
                inset++;
        for(int x = inset; x < w - inset; x++)
        {
            const int pxx = x0 + x;
            if(pxx < 0 || pxx >= kWidth)
                continue;
            uint16_t p = px[y * w + x];
            if(dim)
            {
                // Luma at 45 %, back to grey RGB565.
                const int r8 = (p >> 11) << 3, g8 = ((p >> 5) & 63) << 2, b8 = (p & 31) << 3;
                const int l  = (r8 * 3 + g8 * 6 + b8) * 45 / 1000;
                p            = (uint16_t)(((l >> 3) << 11) | ((l >> 2) << 5) | (l >> 3));
            }
            px_[py * kWidth + pxx] = p;
        }
    }
}

void Canvas::Indexed(const uint8_t* px, const uint16_t* palette)
{
    for(int i = 0; i < kWidth * kHeight; i++)
        px_[i] = palette[px[i]];
}

void Canvas::IndexedGrey(const uint8_t* px, const uint8_t* lum)
{
    // Bayer 4x4 thresholds 0..15.
    static const uint8_t kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    uint16_t grey[16];
    for(int l = 0; l < 16; l++)
        grey[l] = Rgb(l * 17, l * 17, l * 17);
    // Luminance of each entry in 1/16 steps of a grey level (0..240).
    uint8_t v[256];
    for(int i = 0; i < 256; i++)
        v[i] = (uint8_t)(lum[i] * 240 / 255);
    for(int y = 0; y < kHeight; y++)
    {
        const uint8_t* row = kBayer[y & 3];
        for(int x = 0; x < kWidth; x++)
        {
            const int i = y * kWidth + x;
            // level = floor(L + (t + 0.5) / 16), t the threshold.
            int level = (2 * (v[px[i]] + row[x & 3]) + 1) >> 5;
            if(level > 15)
                level = 15;
            px_[i] = grey[level];
        }
    }
}

namespace {

// Coverage 0..15 of a pixel whose centre is d px inside an edge (negative:
// outside), over a 1 px ramp.
int Coverage(float d)
{
    if(d <= -0.5f)
        return 0;
    if(d >= 0.5f)
        return 15;
    return (int)((d + 0.5f) * 15.0f + 0.5f);
}

} // namespace

void Canvas::Line(float x0, float y0, float x1, float y1, float width, uint16_t color)
{
    const float hw = width * 0.5f;
    const int   bx0 = (int)((x0 < x1 ? x0 : x1) - hw - 1), bx1 = (int)((x0 > x1 ? x0 : x1) + hw + 2);
    const int   by0 = (int)((y0 < y1 ? y0 : y1) - hw - 1), by1 = (int)((y0 > y1 ? y0 : y1) + hw + 2);
    const float dx = x1 - x0, dy = y1 - y0;
    const float len2 = dx * dx + dy * dy;
    for(int y = by0; y < by1; y++)
        for(int x = bx0; x < bx1; x++)
        {
            const float px = x + 0.5f - x0, py = y + 0.5f - y0;
            float       t  = len2 > 0.0f ? (px * dx + py * dy) / len2 : 0.0f;
            t              = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
            const float ex = px - t * dx, ey = py - t * dy;
            Blend(x, y, color, Coverage(hw - std::sqrt(ex * ex + ey * ey)));
        }
}

void Canvas::Disc(float cx, float cy, float r, uint16_t color, int alpha)
{
    for(int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++)
        for(int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++)
        {
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            Blend(x, y, color, Coverage(r - std::sqrt(dx * dx + dy * dy)) * alpha / 15);
        }
}

void Canvas::ConvexPoly(const float* xy, int n, uint16_t color, int alpha)
{
    float x0 = xy[0], x1 = xy[0], y0 = xy[1], y1 = xy[1];
    for(int i = 1; i < n; i++)
    {
        x0 = std::fmin(x0, xy[2 * i]);
        x1 = std::fmax(x1, xy[2 * i]);
        y0 = std::fmin(y0, xy[2 * i + 1]);
        y1 = std::fmax(y1, xy[2 * i + 1]);
    }
    const int bx0 = (int)std::floor(x0) - 1, bx1 = (int)std::ceil(x1) + 1;
    for(int y = (int)std::floor(y0) - 1; y <= (int)std::ceil(y1) + 1; y++)
        for(int x = bx0; x <= bx1; x++)
        {
            // Distance inside the nearest edge.
            float in = 1.0f;
            for(int i = 0; i < n && in > -0.5f; i++)
            {
                const float* a  = xy + 2 * i;
                const float* b  = xy + 2 * ((i + 1) % n);
                const float  ex = b[0] - a[0], ey = b[1] - a[1];
                const float  len = std::sqrt(ex * ex + ey * ey);
                if(len > 0.0f)
                    in = std::fmin(in, (ex * (y + 0.5f - a[1]) - ey * (x + 0.5f - a[0])) / len);
            }
            Blend(x, y, color, Coverage(in) * alpha / 15);
        }
}

void Canvas::Blend(int x, int y, uint16_t c, int a)
{
    if(x < 0 || y < 0 || x >= clip_x1_ || x >= kWidth || y >= kHeight || a <= 0)
        return;
    uint16_t& d = px_[y * kWidth + x];
    if(a >= 15)
    {
        d = c;
        return;
    }
    const int dr = d >> 11, dg = (d >> 5) & 63, db = d & 31;
    const int sr = c >> 11, sg = (c >> 5) & 63, sb = c & 31;
    const int r  = dr + ((sr - dr) * a + 7) / 15;
    const int g  = dg + ((sg - dg) * a + 7) / 15;
    const int b  = db + ((sb - db) * a + 7) / 15;
    d            = (uint16_t)((r << 11) | (g << 5) | b);
}

int Canvas::DrawGlyph(int x, int y, uint8_t ch, const Font& f, uint16_t color)
{
    if(IsArrow(ch))
    {
        // Filled triangle in a square of side s, on the x-height.
        const int s  = ArrowAdvance(f) - 2;
        const int cy = y + f.ascent - s / 2 - f.ascent / 4;
        for(int i = 0; i < s; i++)
        {
            const int len = (ch == 0x10 || ch == 0x11) ? (s - 1) - abs(2 * i - (s - 1)) : 0;
            if(ch == 0x10)
                FillRect(x + 1, cy - s / 2 + i, len / 2 + 1, 1, color);
            else if(ch == 0x11)
                FillRect(x + 1 + s / 2 - len / 2, cy - s / 2 + i, len / 2 + 1, 1, color);
            else
            {
                const int w = ch == 0x12 ? i + 1 : s - i;
                FillRect(x + 1 + (s - w) / 2, cy - s / 2 + i, w, 1, color);
            }
        }
        return ArrowAdvance(f);
    }
    const Glyph&   g   = f.glyphs[GlyphIndex(ch)];
    const uint8_t* p   = f.bits + g.offset;
    const int      row = (g.w + 1) / 2;
    for(int r = 0; r < g.h; r++)
        for(int c = 0; c < g.w; c++)
        {
            const uint8_t b = p[r * row + c / 2];
            const int     a = (c & 1) ? (b & 15) : (b >> 4);
            if(a)
                Blend(x + g.x + c, y + g.y + r, color, a);
        }
    return g.advance;
}

int Canvas::Text(int x, int y, const char* s, const Font& f, uint16_t color)
{
    int cx = x;
    for(const unsigned char* p = (const unsigned char*)s; *p; p++)
    {
        if(cx >= clip_x1_)
            break;
        cx += DrawGlyph(cx, y, *p, f, color);
    }
    return cx - x;
}

int Canvas::TextWidth(const char* s, const Font& f)
{
    int w = 0;
    for(const unsigned char* p = (const unsigned char*)s; *p; p++)
        w += IsArrow(*p) ? ArrowAdvance(f) : f.glyphs[GlyphIndex(*p)].advance;
    return w;
}

int Canvas::TextIn(int x, int y, int w, const char* s, const Font& f, uint16_t color, Align a)
{
    const int tw = TextWidth(s, f);
    int       tx = x;
    if(tw < w)
    {
        if(a == Align::CENTER)
            tx = x + (w - tw) / 2;
        else if(a == Align::RIGHT)
            tx = x + w - tw;
    }
    clip_x1_        = x + w < kWidth ? x + w : kWidth;
    const int drawn = Text(tx, y, s, f, color);
    clip_x1_        = kWidth;
    return drawn;
}

namespace {

// Greedy word wrap by pixel width. Calls emit(index, text, len) per line;
// stops when emit returns false. Returns the number of lines.
template <typename Emit>
int Wrap(const char* s, int w, const Font& f, Emit emit)
{
    char      buf[96];
    int       lines = 0;
    const int n     = (int)strlen(s);
    int       i     = 0;
    while(i < n)
    {
        while(i < n && s[i] == ' ')
            i++;
        if(i >= n)
            break;
        // Extend word by word while the line fits.
        int end = i, last_fit = -1;
        while(end < n)
        {
            int next = end;
            while(next < n && s[next] == ' ')
                next++;
            while(next < n && s[next] != ' ')
                next++;
            int len = next - i;
            if(len > (int)sizeof(buf) - 1)
                break;
            memcpy(buf, s + i, len);
            buf[len] = '\0';
            if(Canvas::TextWidth(buf, f) > w)
                break;
            last_fit = next;
            end      = next;
        }
        if(last_fit < 0)
        {
            // One word wider than the line: cut it by characters.
            int len = 1;
            while(i + len < n && s[i + len] != ' ')
            {
                memcpy(buf, s + i, len + 1);
                buf[len + 1] = '\0';
                if(Canvas::TextWidth(buf, f) > w)
                    break;
                len++;
            }
            last_fit = i + len;
        }
        const bool more = emit(lines, s + i, last_fit - i);
        lines++;
        i = last_fit;
        if(!more)
            break;
    }
    return lines;
}

} // namespace

int Canvas::WrapLines(int w, const char* s, const Font& f)
{
    return Wrap(s, w, f, [](int, const char*, int) { return true; });
}

int Canvas::TextWrap(int x, int y, int w, const char* s, const Font& f, uint16_t color,
                     int max_lines, int line_gap, Align a)
{
    char line[96];
    return Wrap(s, w, f, [&](int idx, const char* p, int len) {
        if(len > (int)sizeof(line) - 1)
            len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        TextIn(x, y + idx * (f.height + line_gap), w, line, f, color, a);
        return idx + 1 < max_lines;
    });
}

} // namespace t3k_pedal
