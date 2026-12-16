// Independent watchdog (IWDG1), as in the project document's "Watchdog del
// firmware" table:
//   - LSI ~32 kHz, prescaler /32, reload 300: ~300 ms (LSI is imprecise, the
//     real time varies by a few tens of ms)
//   - refreshed only from the main loop, and only if the audio callback has
//     advanced its counter since the last refresh: a stuck loop OR stuck
//     audio both end in a reset, the relay drops and the pedal is in true
//     bypass while it reboots
//   - frozen while a debugger halts the core
//
// Watchdog resets are counted in the Seed's backup SRAM, which keeps its
// contents across a reset but not across a power cycle: the count shown in
// Sistema 2 is "since power-on". (Keeping it across power cycles would mean
// writing it to flash, which can come with the step-3 settings.)

#pragma once
#include <cstdint>

namespace t3k_pedal {
namespace watchdog {

// Call once, early in main(), before anything can clear RCC->RSR. Reads and
// clears the reset flags and updates the reset count.
void ReadResetCause();

// True when the last reset was the watchdog's.
bool LastResetWasWatchdog();

// Watchdog resets since power-on.
uint32_t ResetCount();

// Starts IWDG1. It cannot be stopped again until the next reset.
void Start();
bool Running();

// Refreshes IWDG1 if audio_ticks moved since the last call. Main loop only.
void KickIfAlive(uint32_t audio_ticks);

} // namespace watchdog
} // namespace t3k_pedal
