// Model pictures for the PLAY screen (model_icons.cpp, made by
// tools/make_icons.py from the app's drawings in app/src/lib/builtinIcons.ts).
// The bank names one per library entry by number; 0 = none.

#pragma once
#include <cstdint>

namespace t3k_pedal {

struct ModelIcon
{
    uint8_t         num;     // BuiltinIcon.num in the app
    const uint16_t* palette; // 256 RGB565 colours
    const uint8_t*  px;      // 96 x 96 palette indices, rows top down
};

extern const ModelIcon kModelIcons[];
extern const int       kNumModelIcons;

// The picture with this number, or nullptr.
inline const ModelIcon* FindModelIcon(int num)
{
    for(int i = 0; i < kNumModelIcons; i++)
        if(kModelIcons[i].num == num)
            return &kModelIcons[i];
    return nullptr;
}

// Decodes a picture into 96 x 96 RGB565 pixels.
inline void DecodeModelIcon(const ModelIcon& icon, uint16_t* out)
{
    for(int i = 0; i < 96 * 96; i++)
        out[i] = icon.palette[icon.px[i]];
}

} // namespace t3k_pedal
