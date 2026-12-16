// Erasing and programming the Seed's QSPI flash while the firmware itself
// runs from it (APP_TYPE = BOOT_QSPI).
//
// libDaisy refuses to write the QSPI chip in that case (QSPIHandle returns
// E_INVALID_MODE), because the chip can't serve instruction fetches while it
// is being written. This module gets around it the usual way: its code is
// linked into ITCM (the Makefile adds flash_raw.o to ITCM_EXTRA_OBJS), it
// touches only the QUADSPI registers, and it runs with interrupts disabled, so
// nothing fetches from QSPI until memory-mapped mode is back.
//
// The caller must:
//   - have muted the audio first: the callback can't run meanwhile, and the
//     DMA keeps replaying the last two blocks (silence once muted);
//   - pass data that lives in RAM, never in QSPI.
//
// A 4 KB erase takes about 50 ms (up to 300 ms on the IS25LP064A); the
// watchdog is refreshed from inside the wait loops.

#pragma once
#include <cstdint>

namespace t3k_pedal {
namespace flash_raw {

// Base of the memory-mapped QSPI window.
constexpr uint32_t kMappedBase = 0x90000000UL;
constexpr uint32_t kSectorSize = 4096;
constexpr uint32_t kPageSize   = 256;

// offset: from the start of the chip (address - kMappedBase).
// erase: erase the 4 KB sector at offset first (offset must be aligned).
// data/size: bytes to program at offset afterwards (size may be 0).
// Returns false on a timeout or a controller error; memory-mapped mode is
// restored either way, and the D-cache over the touched range invalidated.
bool Write(uint32_t offset, bool erase, const uint8_t* data, uint32_t size);

} // namespace flash_raw
} // namespace t3k_pedal
