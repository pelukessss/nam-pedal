// See flash_raw.h. Everything in this file ends up in ITCM: no calls out of
// it (helpers are force-inlined), no constant tables (.rodata would stay in
// QSPI), only register accesses and the caller's RAM buffer.

#include "flash_raw.h"
#include "stm32h7xx.h"

namespace t3k_pedal {
namespace flash_raw {
namespace {

#define T3K_INLINE __attribute__((always_inline)) static inline

// Flash commands (IS25LP064A, single line).
constexpr uint32_t kCmdWriteEnable  = 0x06;
constexpr uint32_t kCmdReadStatus   = 0x05;
constexpr uint32_t kCmdPageProgram  = 0x02;
constexpr uint32_t kCmdSectorErase  = 0x20; // 4 KB (the chip also takes 0xD7)
constexpr uint32_t kStatusBusy      = 0x01; // WIP

// QUADSPI_CCR fields.
constexpr uint32_t kImode1   = 1u << QUADSPI_CCR_IMODE_Pos;
constexpr uint32_t kAdmode1  = 1u << QUADSPI_CCR_ADMODE_Pos;
constexpr uint32_t kAdmode4  = 3u << QUADSPI_CCR_ADMODE_Pos;
constexpr uint32_t kAdsize24 = 2u << QUADSPI_CCR_ADSIZE_Pos;
constexpr uint32_t kAbmode4  = 3u << QUADSPI_CCR_ABMODE_Pos;
constexpr uint32_t kDmode1   = 1u << QUADSPI_CCR_DMODE_Pos;
constexpr uint32_t kDmode4   = 3u << QUADSPI_CCR_DMODE_Pos;
constexpr uint32_t kFmodeRd  = 1u << QUADSPI_CCR_FMODE_Pos; // indirect read
// (indirect write is FMODE 0)

// Timeouts in CPU cycles (480 MHz; at 400 MHz they are just 20% longer).
constexpr uint32_t kCyclesPerMs     = 480000;
constexpr uint32_t kCmdTimeout      = 5 * kCyclesPerMs;
constexpr uint32_t kEraseTimeout    = 400 * kCyclesPerMs; // datasheet max 300 ms
constexpr uint32_t kProgramTimeout  = 10 * kCyclesPerMs;  // datasheet max 0.8 ms

T3K_INLINE void Kick()
{
    IWDG1->KR = 0xAAAA; // harmless if the watchdog isn't running
}

T3K_INLINE bool WaitNotBusy()
{
    const uint32_t t0 = DWT->CYCCNT;
    while(QUADSPI->SR & QUADSPI_SR_BUSY)
        if(DWT->CYCCNT - t0 > kCmdTimeout)
            return false;
    return true;
}

T3K_INLINE bool WaitTransferDone()
{
    const uint32_t t0 = DWT->CYCCNT;
    while(!(QUADSPI->SR & QUADSPI_SR_TCF))
        if(DWT->CYCCNT - t0 > kCmdTimeout)
            return false;
    QUADSPI->FCR = QUADSPI_FCR_CTCF;
    return true;
}

// One indirect-write command: instruction, optional 24-bit address on one
// line, optional data on one line.
T3K_INLINE bool Command(uint32_t cmd, bool with_addr, uint32_t addr,
                        const uint8_t* data, uint32_t n)
{
    if(!WaitNotBusy())
        return false;
    QUADSPI->FCR = QUADSPI_FCR_CTCF | QUADSPI_FCR_CTEF;
    uint32_t ccr = kImode1 | cmd;
    if(with_addr)
        ccr |= kAdmode1 | kAdsize24;
    if(n)
    {
        ccr |= kDmode1;
        QUADSPI->DLR = n - 1;
    }
    QUADSPI->CCR = ccr; // starts the command when there is no address
    if(with_addr)
        QUADSPI->AR = addr; // starts it otherwise
    volatile uint8_t* dr = reinterpret_cast<volatile uint8_t*>(&QUADSPI->DR);
    for(uint32_t i = 0; i < n; i++)
    {
        const uint32_t t0 = DWT->CYCCNT;
        // FIFO is 32 bytes; FLEVEL counts what's waiting.
        while(((QUADSPI->SR & QUADSPI_SR_FLEVEL) >> QUADSPI_SR_FLEVEL_Pos) >= 32)
            if(DWT->CYCCNT - t0 > kCmdTimeout)
                return false;
        *dr = data[i];
    }
    return WaitTransferDone();
}

T3K_INLINE bool ReadStatus(uint8_t& status)
{
    if(!WaitNotBusy())
        return false;
    QUADSPI->FCR = QUADSPI_FCR_CTCF | QUADSPI_FCR_CTEF;
    QUADSPI->DLR = 0;
    QUADSPI->CCR = kImode1 | kDmode1 | kFmodeRd | kCmdReadStatus;
    if(!WaitTransferDone())
        return false;
    status = *reinterpret_cast<volatile uint8_t*>(&QUADSPI->DR);
    return true;
}

T3K_INLINE bool WaitReady(uint32_t timeout)
{
    const uint32_t t0 = DWT->CYCCNT;
    for(;;)
    {
        Kick();
        uint8_t status;
        if(!ReadStatus(status))
            return false;
        if(!(status & kStatusBusy))
            return true;
        if(DWT->CYCCNT - t0 > timeout)
            return false;
    }
}

// Memory-mapped reads leave the chip in its "AX" continuous-read mode
// (mode bits 0xA0), where it takes the next transfer's first clocks as an
// address instead of an instruction. One quad read with mode bits 0x00
// takes it out. If the chip wasn't in that mode it sees instruction 0x00
// (address 0 on IO0), which it ignores.
T3K_INLINE bool LeaveContinuousRead()
{
    if(!WaitNotBusy())
        return false;
    QUADSPI->FCR = QUADSPI_FCR_CTCF | QUADSPI_FCR_CTEF;
    QUADSPI->ABR = 0x00;
    QUADSPI->DLR = 0;
    QUADSPI->CCR = kAdmode4 | kAdsize24 | kAbmode4 | (6u << QUADSPI_CCR_DCYC_Pos)
                   | kDmode4 | kFmodeRd; // no instruction
    QUADSPI->AR = 0;
    if(!WaitTransferDone())
        return false;
    (void)*reinterpret_cast<volatile uint8_t*>(&QUADSPI->DR);
    return true;
}

} // namespace

bool Write(uint32_t offset, bool erase, const uint8_t* data, uint32_t size)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    __DSB();
    __ISB();

    // Cycle counter for the timeouts (main() enables it too).
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    // Leave memory-mapped mode, keeping its setup to restore afterwards.
    QUADSPI->CR |= QUADSPI_CR_ABORT;
    {
        const uint32_t t0 = DWT->CYCCNT;
        while((QUADSPI->CR & QUADSPI_CR_ABORT) && DWT->CYCCNT - t0 < kCmdTimeout) {}
    }
    WaitNotBusy();
    const uint32_t saved_ccr = QUADSPI->CCR;
    const uint32_t saved_abr = QUADSPI->ABR;

    bool ok = LeaveContinuousRead() && WaitReady(kCmdTimeout);

    if(ok && erase)
        ok = Command(kCmdWriteEnable, false, 0, nullptr, 0)
             && Command(kCmdSectorErase, true, offset, nullptr, 0)
             && WaitReady(kEraseTimeout);

    uint32_t addr = offset, done = 0;
    while(ok && done < size)
    {
        // A page program must not cross a 256-byte page boundary.
        uint32_t n = kPageSize - (addr % kPageSize);
        if(n > size - done)
            n = size - done;
        ok = Command(kCmdWriteEnable, false, 0, nullptr, 0)
             && Command(kCmdPageProgram, true, addr, data + done, n)
             && WaitReady(kProgramTimeout);
        addr += n;
        done += n;
    }

    // Back to memory-mapped mode: rewriting CCR with FMODE = 11 re-enters
    // it; the first access sends the read instruction again.
    WaitNotBusy();
    QUADSPI->FCR = QUADSPI_FCR_CTCF | QUADSPI_FCR_CTEF | QUADSPI_FCR_CSMF
                   | QUADSPI_FCR_CTOF;
    QUADSPI->ABR = saved_abr;
    QUADSPI->CCR = saved_ccr;

    // The CPU may hold the old contents in its D-cache.
    const uint32_t span = erase ? kSectorSize : size;
    if(span)
        SCB_InvalidateDCache_by_Addr(
            reinterpret_cast<void*>(kMappedBase + (erase ? offset : offset & ~31u)),
            (int32_t)(span + 64));
    __DSB();
    __ISB();
    Kick();

    __set_PRIMASK(primask);
    return ok;
}

} // namespace flash_raw
} // namespace t3k_pedal
