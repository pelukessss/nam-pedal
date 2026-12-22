// Full-screen faces for the PLAY screen (model_faces.cpp, made by
// tools/make_faces.py). One per built-in picture of the app, with the same
// number as model_icons.h: the bank's icon byte picks both.
//
// A face is the fixed 320x240 background of PLAY (tolex or enclosure, grille
// cloth, panel, name plate, meter groove, knob bodies), 256 colours, stored as
// raw deflate of one palette index per pixel. The firmware inflates the faces
// its library uses into SDRAM at boot (InflateModelFace) and Ui draws the
// parts that change on top. In bypass the same indices are drawn in 16 greys
// from the luminance table, so the grey faces take no flash.

#pragma once
#include <cstdint>

namespace t3k_pedal {

// Layout of every face, shared with tools/make_faces.py.
constexpr int kFaceW = 320;
constexpr int kFaceH = 240;
constexpr int kFaceKnobX[3] = {53, 160, 267}; // knob centres, over E1, E2, E3
constexpr int kFaceKnobY    = 172;
constexpr int kFaceKnobR    = 25;
constexpr int kPointedKnobY = 176; // FaceKnob::POINTED is larger, as on the real amps
constexpr int kPointedKnobR = 33;

// The amp that recalls no other one: for models without a picture too.
constexpr int kStandardFace = 16;

enum class FaceKind : uint8_t
{
    AMP   = 0, // amp or cab: grille on top, panel below
    PEDAL = 1, // enclosure on the whole screen, LED on top
    RACK  = 2, // 19" panel with handles
};

enum class FaceKnob : uint8_t
{
    ROUND         = 0, // the bitmap has the whole knob, only the pointer line turns
    SKIRT         = 1, // also a white line on the knob skirt (plexi)
    POINTED       = 2, // black "chicken head": the bitmap has the base, the wing turns
    POINTED_CREAM = 3, // the same in cream
};

struct ModelFace
{
    uint8_t  num;      // BuiltinIcon.num in the app, as in model_icons.h
    uint8_t  kind;     // FaceKind
    uint16_t label;    // RGB565 of the knob labels on this panel
    uint16_t pointer;  // RGB565 of the knob pointers
    uint8_t  ptr_from; // pointer from/to, % of the knob radius
    uint8_t  ptr_to;
    uint8_t  knob;     // FaceKnob
    const uint16_t* palette; // 256 RGB565 colours
    const uint8_t*  lum;     // luminance 0..255 of each palette entry
    const uint8_t*  data;    // raw deflate of kFaceW * kFaceH indices
    uint32_t        size;
};

extern const ModelFace kModelFaces[];
extern const int       kNumModelFaces;

// The face with this number, or nullptr.
inline const ModelFace* FindModelFace(int num)
{
    for(int i = 0; i < kNumModelFaces; i++)
        if(kModelFaces[i].num == num)
            return &kModelFaces[i];
    return nullptr;
}

// Inflates a face into kFaceW * kFaceH palette indices. False if the data
// is damaged (out is then left incomplete).
bool InflateModelFace(const ModelFace& face, uint8_t* out);

// A face ready to draw: its inflated indices and its description.
struct FaceView
{
    const ModelFace* face;
    const uint8_t*   px;
};

} // namespace t3k_pedal
