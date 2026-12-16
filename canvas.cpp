#include "canvas.h"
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

// Accented vowels: base glyph plus accent. grave = true for à è ì ò ù.
bool Accent(uint8_t ch, char& base, bool& grave)
{
    switch(ch)
    {
        case 0xE0: base = 'a', grave = true; return true;
        case 0xE8: base = 'e', grave = true; return true;
        case 0xE9: base = 'e', grave = false; return true;
        case 0xEC: base = 'i', grave = true; return true;
        case 0xF2: base = 'o', grave = true; return true;
        case 0xF9: base = 'u', grave = true; return true;
    }
    return false;
}

} // namespace

void Canvas::Glyph(int x, int y, uint8_t ch, const FontDef& f, uint16_t color, int scale)
{
    if(ch == 0xB7) // middle dot
    {
        const int d = scale * (f.FontHeight >= 18 ? 3 : 2);
        FillRect(x + (f.FontWidth * scale - d) / 2, y + (f.FontHeight * scale - d) / 2, d, d, color);
        return;
    }
    char base  = 0;
    bool grave = false;
    const bool accented = Accent(ch, base, grave);
    if(accented)
        ch = (uint8_t)base;
    if(ch < 32 || ch > 126)
        ch = '?';
    const uint16_t* rows = f.data + (ch - 32) * f.FontHeight;
    // First row of a lowercase body ('a'): accents go in the rows above it,
    // and an accented i drops its dot.
    int body = 0;
    if(accented)
    {
        const uint16_t* ar = f.data + ('a' - 32) * f.FontHeight;
        while(body < f.FontHeight - 1 && !ar[body])
            body++;
    }
    for(int r = 0; r < f.FontHeight; r++)
    {
        const uint16_t bits = rows[r];
        if(!bits || (accented && r < body))
            continue;
        for(int c = 0; c < f.FontWidth; c++)
            if((bits << c) & 0x8000)
            {
                const int px = x + c * scale;
                if(px + scale > clip_x1_)
                    continue;
                FillRect(px, y + r * scale, scale, scale, color);
            }
    }
    if(accented)
    {
        // A short diagonal just above the body: two steps in the small
        // fonts, three in the large ones.
        const int steps = f.FontHeight >= 18 ? 3 : 2;
        int       top   = body - steps - (body > steps ? 1 : 0);
        if(top < 0)
            top = 0;
        const int cx = x + ((f.FontWidth - 1) / 2) * scale;
        for(int i = 0; i < steps; i++)
        {
            const int dx = grave ? (i - steps / 2) : (steps / 2 - i);
            FillRect(cx + dx * scale, y + (top + i) * scale, scale, scale, color);
        }
    }
}

int Canvas::Text(int x, int y, const char* s, const FontDef& f, uint16_t color, int scale)
{
    int cx = x;
    for(const unsigned char* p = (const unsigned char*)s; *p; p++)
    {
        if(cx >= clip_x1_)
            break;
        Glyph(cx, y, *p, f, color, scale);
        cx += f.FontWidth * scale;
    }
    return cx - x;
}

int Canvas::TextWidth(const char* s, const FontDef& f, int scale)
{
    return (int)strlen(s) * f.FontWidth * scale;
}

int Canvas::TextIn(int x, int y, int w, const char* s, const FontDef& f, uint16_t color,
                   Align a, int scale)
{
    const int tw = TextWidth(s, f, scale);
    int       tx = x;
    if(tw < w)
    {
        if(a == Align::CENTER)
            tx = x + (w - tw) / 2;
        else if(a == Align::RIGHT)
            tx = x + w - tw;
    }
    clip_x1_ = x + w;
    const int drawn = Text(tx, y, s, f, color, scale);
    clip_x1_        = kWidth;
    return drawn;
}

namespace {

// Splits s into lines of at most max_chars, breaking at spaces where it
// can. Calls emit(start, len) per line; returns the line count.
template <typename Emit>
int Wrap(const char* s, int max_chars, Emit emit)
{
    int lines = 0;
    int n     = (int)strlen(s);
    int i     = 0;
    if(max_chars < 1)
        max_chars = 1;
    while(i < n)
    {
        while(i < n && s[i] == ' ')
            i++;
        if(i >= n)
            break;
        int len = n - i;
        if(len > max_chars)
        {
            len = max_chars;
            int brk = -1;
            for(int k = i + max_chars; k > i; k--)
                if(s[k] == ' ')
                {
                    brk = k;
                    break;
                }
            if(brk > i)
                len = brk - i;
        }
        if(!emit(lines, s + i, len))
            return lines + 1;
        lines++;
        i += len;
    }
    return lines;
}

} // namespace

int Canvas::WrapLines(int w, const char* s, const FontDef& f)
{
    return Wrap(s, w / f.FontWidth, [](int, const char*, int) { return true; });
}

int Canvas::TextWrap(int x, int y, int w, const char* s, const FontDef& f, uint16_t color,
                     int max_lines, int line_gap, Align a)
{
    char line[64];
    return Wrap(s, w / f.FontWidth, [&](int idx, const char* p, int len) {
        if(idx >= max_lines)
            return false;
        if(len > (int)sizeof(line) - 1)
            len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        TextIn(x, y + idx * (f.FontHeight + line_gap), w, line, f, color, a);
        return idx + 1 < max_lines;
    });
}

} // namespace t3k_pedal
