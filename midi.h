// MIDI IN and OUT (step 5): TRS/DIN MIDI on USART1, RX on D14 (through the
// H11L1), TX on D13. Received bytes are queued by the UART's DMA callback
// and handled in the main loop, which also forwards them for THRU.

#pragma once
#include <cstdint>
#include "midi_parser.h"

namespace t3k_pedal {
namespace midi {

void Init();

// Next received PC or CC. With thru set, every received byte (whatever the
// message) is also copied to MIDI OUT. Main loop only.
bool Poll(Message& m, bool thru);

// Program Change on MIDI OUT. channel 1..16, program 0..127.
void SendProgramChange(uint8_t channel, uint8_t program);

// Bytes lost because the queue was full (for the log).
uint32_t Dropped();

} // namespace midi
} // namespace t3k_pedal
