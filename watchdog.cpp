#include "watchdog.h"
#include "daisy_seed.h"

using namespace daisy;

namespace t3k_pedal {
namespace watchdog {
namespace {

constexpr uint32_t kMagic = 0x57444F47; // "WDOG"

struct Persistent
{
    uint32_t magic;
    uint32_t resets;
};

// Backup SRAM: libDaisy's linker scripts place .backup_sram there, NOLOAD,
// so startup code neither zeroes nor initializes it.
volatile Persistent __attribute__((section(".backup_sram"))) persistent;

bool     was_watchdog = false;
bool     running      = false;
uint32_t last_ticks   = 0;

} // namespace

void ReadResetCause()
{
    System::InitBackupSram();

    const uint32_t rsr = RCC->RSR;
    was_watchdog       = (rsr & RCC_RSR_IWDG1RSTF) != 0;
    // Power-on / brown-out: backup SRAM content is random, start over.
    const bool power_on = (rsr & (RCC_RSR_PORRSTF | RCC_RSR_BORRSTF)) != 0;
    RCC->RSR |= RCC_RSR_RMVF;

    if(power_on || persistent.magic != kMagic)
    {
        persistent.magic  = kMagic;
        persistent.resets = 0;
    }
    if(was_watchdog)
        persistent.resets = persistent.resets + 1;
}

bool LastResetWasWatchdog()
{
    return was_watchdog;
}

uint32_t ResetCount()
{
    return persistent.resets;
}

void Start()
{
    // Halt the watchdog with the core under a debugger, or every breakpoint
    // ends in a reset.
    DBGMCU->APB4FZ1 |= DBGMCU_APB4FZ1_DBG_IWDG1;

    IWDG1->KR  = 0xCCCC; // start (enables LSI)
    IWDG1->KR  = 0x5555; // unlock PR and RLR
    IWDG1->PR  = 3;      // /32: ~1 ms per tick
    IWDG1->RLR = 300;    // ~300 ms
    while(IWDG1->SR) {}  // wait for the registers to update
    IWDG1->KR = 0xAAAA;  // first refresh
    running   = true;
}

bool Running()
{
    return running;
}

void KickIfAlive(uint32_t audio_ticks)
{
    if(!running || audio_ticks == last_ticks)
        return;
    last_ticks = audio_ticks;
    IWDG1->KR  = 0xAAAA;
}

} // namespace watchdog
} // namespace t3k_pedal
