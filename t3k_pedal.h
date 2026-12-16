// Pin map and analog constants for the NAM pedal on the common Daisy Seed3
// platform (1590BB2, ST7789 LCD, 3 encoders, 2 footswitches, bypass relay,
// MIDI). The pin map is the "Mappa dei pin comune" of the project document;
// the TONE3000 PCB pin map this file used to hold (pots, rotary switch,
// LEDs) is gone with that board.
//
// Pins are libDaisy seed::Dn constants. Physical header pin numbers are in
// the comments: header pins 1..15 are D0..D14, 22..37 are D15..D30.

#pragma once
#include "daisy_seed.h"

namespace t3k_pedal {

// ── Analog level reference ────────────────────────────────────────────────
//
// The input "calibration value" in the TONE3000 sense: the level at the
// input jack that reaches 0 dBFS at the converter, in dBu. The A2-Lite
// captures' input calibration is computed against it.
//
// TONE3000 board: 0 dBFS = 1.0 Vrms at the jack = +2.2 dBu (unity TL072
// buffer, trimmer fully up, TAC5242 full scale 1.0 Vrms).
//
// This pedal's front-end is also a unity TL072 buffer (now on 9 V, with
// more headroom) followed by an input trimmer, so the same value holds with
// the trimmer fully up. Fine input calibration (±12 dB, Sistema) will be done
// in firmware against the IN meter; to be checked on the assembled pedal.
constexpr float kInputLevelDbu  = 2.2f;
constexpr float kOutputLevelDbu = 2.2f;

// Internal settings kept open until the hardware tests (project document,
// "Da decidere"). Not on the screen.
//   kGateAfterModel  false: input -> gate -> model (TONE3000 order);
//                    true:  input -> model -> gate -> EQ.
//   kRampMs          the spec's 10-20 ms ramps on gain, volume, master, EQ.
//   kChannelFadeMs    fade out / in around a model change (CH 1/CH 2, preset):
//                    option (a) of the spec, 5-10 ms.
constexpr bool  kGateAfterModel = false;
constexpr float kRampMs         = 15.0f;
constexpr float kChannelFadeMs  = 5.0f;
//   kCcToggle        true: every CC bypass / CC canale message flips the
//                    state (today's behaviour in the spec); false: value
//                    64-127 = on (effect active, CH 2), 0-63 = off.
constexpr bool  kCcToggle       = true;

namespace pins {
using daisy::Pin;
namespace seed = daisy::seed;

// Footswitches: momentary, to GND, internal pull-up.
constexpr Pin kFootswitch1 = seed::D0; // header 1   bypass
constexpr Pin kFootswitch2 = seed::D1; // header 2   channel / presets
// D2 (header 3): footswitch 3, not fitted.

// Bypass relay driver (BC547B base through 100 kΩ pull-down + series R).
// High = relay energized = effect in circuit. On reset the pin floats, the
// pull-down turns the transistor off and the relay drops to true bypass.
constexpr Pin kRelay = seed::D3; // header 4

// ST7789 LCD on SPI1 (Waveshare Pico-ResTouch-LCD-2.8, touch unused).
constexpr Pin kLcdBacklight = seed::D4;  // header 5
constexpr Pin kLcdReset     = seed::D5;  // header 6
constexpr Pin kLcdDc        = seed::D6;  // header 7
constexpr Pin kLcdCs        = seed::D7;  // header 8
constexpr Pin kLcdSck       = seed::D8;  // header 9   SPI1 SCK
constexpr Pin kLcdMosi      = seed::D10; // header 11  SPI1 MOSI
// D9 (header 10, SPI1 MISO) unused: only touch and SD on the module need it.

// MIDI on UART1 (used from step 5).
constexpr Pin kMidiTx = seed::D13; // header 14
constexpr Pin kMidiRx = seed::D14; // header 15

// Encoders E1, E2, E3 (left to right): A, B, push. Common to GND, internal
// pull-ups.
struct EncoderPins
{
    Pin a, b, sw;
};
constexpr EncoderPins kEncoders[3] = {
    {seed::D16, seed::D17, seed::D18}, // E1: header 23, 24, 25
    {seed::D19, seed::D20, seed::D21}, // E2: header 26, 27, 28
    {seed::D22, seed::D23, seed::D24}, // E3: header 29, 30, 31
};
} // namespace pins

} // namespace t3k_pedal
