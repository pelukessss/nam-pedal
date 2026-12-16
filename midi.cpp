#include "midi.h"
#include "daisy_seed.h"
#include "t3k_pedal.h"

namespace t3k_pedal {
namespace midi {
namespace {

daisy::MidiUartTransport transport;
Parser                   parser;

// Single producer (UART callback), single consumer (main loop).
constexpr uint32_t kQueueSize = 512; // power of two
uint8_t            queue[kQueueSize];
volatile uint32_t  head = 0, tail = 0;
volatile uint32_t  dropped = 0;

void OnRx(uint8_t* data, size_t size, void*)
{
    for(size_t i = 0; i < size; i++)
    {
        const uint32_t h = head;
        if(h - tail >= kQueueSize)
        {
            dropped = dropped + 1;
            continue;
        }
        queue[h & (kQueueSize - 1)] = data[i];
        __DMB();
        head = h + 1;
    }
}

} // namespace

void Init()
{
    daisy::MidiUartTransport::Config cfg;
    cfg.periph = daisy::UartHandler::Config::Peripheral::USART_1;
    cfg.rx     = pins::kMidiRx;
    cfg.tx     = pins::kMidiTx;
    transport.Init(cfg);
    transport.StartRx(OnRx, nullptr);
}

bool Poll(Message& m, bool thru)
{
    while(tail != head)
    {
        uint8_t b = queue[tail & (kQueueSize - 1)];
        __DMB();
        tail = tail + 1;
        if(thru)
            transport.Tx(&b, 1);
        if(parser.Feed(b, m))
            return true;
    }
    return false;
}

void SendProgramChange(uint8_t channel, uint8_t program)
{
    uint8_t msg[2] = {(uint8_t)(0xC0 | ((channel - 1) & 0x0F)), (uint8_t)(program & 0x7F)};
    transport.Tx(msg, 2);
}

uint32_t Dropped()
{
    return dropped;
}

} // namespace midi
} // namespace t3k_pedal
