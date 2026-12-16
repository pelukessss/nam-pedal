// Encoders and footswitches: scanning, debouncing and gestures.
//
// Every control is sampled at 1 kHz from a TIM5 interrupt, so a slow main
// loop (an LCD redraw, a preset load) never loses an encoder step or a
// press. The interrupt turns raw pins into events in a small queue that the
// main loop drains with Controls::Poll().
//
// Gestures (interface spec, "Gesti"):
//   turn    encoders only: one step per detent (PEC11R, 24 detents)
//   press   released before kHoldMs
//   hold    kHoldMs reached: fires at once, without waiting for release; the
//           release that follows is not a press
// Footswitches have press and hold with the same threshold.

#pragma once
#include <cstdint>

namespace t3k_pedal {

enum class Control : uint8_t
{
    E1,
    E2,
    E3,
    FS1,
    FS2,
};

enum class Gesture : uint8_t
{
    TURN,  // delta = signed number of detents
    PRESS, // short press, on release
    HOLD,  // held for kHoldMs, fired at the threshold
};

struct ControlEvent
{
    Control control;
    Gesture gesture;
    int8_t  delta; // TURN only
};

class Controls
{
  public:
    static constexpr uint32_t kHoldMs    = 800;
    static constexpr uint32_t kScanHz    = 1000;
    static constexpr int      kNumEncs   = 3;
    static constexpr int      kNumFsw    = 2;

    // Configures the pins and starts the 1 kHz scan on TIM5.
    static void Init();

    // Next queued event; false when the queue is empty. Main loop only.
    static bool Poll(ControlEvent& ev);

    // Debounced state, for the test screen.
    static bool EncoderDown(int idx);
    static bool FootswitchDown(int idx);
    // Events dropped because the queue was full (should stay 0).
    static uint32_t Dropped();
};

} // namespace t3k_pedal
