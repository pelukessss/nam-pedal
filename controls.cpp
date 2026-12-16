#include "controls.h"
#include "t3k_pedal.h"
#include "daisy_seed.h"

using namespace daisy;

namespace t3k_pedal {
namespace {

// +1 if turning clockwise counts up with the wiring in pins::kEncoders; set
// an entry to -1 if that encoder turns the wrong way on the assembled pedal.
constexpr int8_t kEncoderDirection[Controls::kNumEncs] = {1, 1, 1};

// Quadrature state that the PEC11R rests in at a detent (both contacts open,
// pins pulled up). TO CHECK on the encoder; the decoder below still counts
// right if it is the other one, it just fires half a detent early.
constexpr uint8_t kRestState = 0b11;

// Push buttons and footswitches: state changes only after 8 equal samples
// (8 ms at 1 kHz), on press and on release.
struct Debounced
{
    GPIO    pin;
    uint8_t history = 0;
    bool    down    = false;

    void Init(Pin p) { pin.Init(p, GPIO::Mode::INPUT, GPIO::Pull::PULLUP); }

    // Returns true when the debounced state changed.
    bool Sample()
    {
        history = (history << 1) | (pin.Read() ? 0 : 1); // pressed = low
        if(!down && history == 0xff)
            return down = true, true;
        if(down && history == 0x00)
            return down = false, true;
        return false;
    }
};

// Press / hold recognizer on top of a debounced button.
struct GestureTracker
{
    uint32_t held_ms    = 0;
    bool     hold_fired = false;

    // Called every scan with the debounced state; returns true and sets g
    // when a gesture completes.
    bool Update(bool down, bool changed, Gesture& g)
    {
        if(down)
        {
            if(changed)
            {
                held_ms    = 0;
                hold_fired = false;
            }
            if(!hold_fired && ++held_ms >= Controls::kHoldMs)
            {
                hold_fired = true;
                g          = Gesture::HOLD;
                return true;
            }
            return false;
        }
        if(changed && !hold_fired)
        {
            g = Gesture::PRESS;
            return true;
        }
        return false;
    }
};

struct Quadrature
{
    GPIO    a, b;
    uint8_t state   = kRestState;
    int8_t  quarter = 0; // quarter steps since the last detent

    void Init(Pin pa, Pin pb)
    {
        a.Init(pa, GPIO::Mode::INPUT, GPIO::Pull::PULLUP);
        b.Init(pb, GPIO::Mode::INPUT, GPIO::Pull::PULLUP);
        state = (a.Read() ? 2 : 0) | (b.Read() ? 1 : 0);
    }

    // Returns +1 / -1 on a completed detent, else 0. Invalid transitions
    // (both pins changed, i.e. contact bounce or a missed sample) count 0.
    int Sample()
    {
        static constexpr int8_t kTable[16]
            = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
        const uint8_t cur = (a.Read() ? 2 : 0) | (b.Read() ? 1 : 0);
        if(cur == state)
            return 0;
        quarter += kTable[(state << 2) | cur];
        state = cur;
        int step = 0;
        if(cur == kRestState)
        {
            step    = quarter >= 2 ? 1 : (quarter <= -2 ? -1 : 0);
            quarter = 0;
        }
        else if(quarter >= 4 || quarter <= -4)
        {
            step    = quarter > 0 ? 1 : -1;
            quarter = 0;
        }
        return step;
    }
};

Quadrature     enc_quad[Controls::kNumEncs];
Debounced      enc_sw[Controls::kNumEncs];
GestureTracker enc_gesture[Controls::kNumEncs];
Debounced      fsw[Controls::kNumFsw];
GestureTracker fsw_gesture[Controls::kNumFsw];

// Detent counters: written by the ISR, read by Poll(). Turns are kept as
// running totals rather than queued, so fast turning can't fill the queue.
volatile int32_t enc_total[Controls::kNumEncs];
int32_t          enc_seen[Controls::kNumEncs];

// Single-producer (ISR) / single-consumer (main loop) queue of presses and
// holds.
constexpr uint32_t    kQueueSize = 32; // power of two
ControlEvent          queue[kQueueSize];
volatile uint32_t     q_head = 0; // written by the ISR
volatile uint32_t     q_tail = 0; // written by Poll()
volatile uint32_t     q_dropped = 0;

TimerHandle scan_timer;

void Push(Control c, Gesture g)
{
    const uint32_t head = q_head;
    if(head - q_tail >= kQueueSize)
    {
        q_dropped = q_dropped + 1;
        return;
    }
    queue[head & (kQueueSize - 1)] = {c, g, 0};
    __DMB();
    q_head = head + 1;
}

void Scan(void*)
{
    for(int i = 0; i < Controls::kNumEncs; i++)
    {
        const int step = enc_quad[i].Sample();
        if(step != 0)
            enc_total[i] = enc_total[i] + step * kEncoderDirection[i];

        const bool changed = enc_sw[i].Sample();
        Gesture    g;
        if(enc_gesture[i].Update(enc_sw[i].down, changed, g))
            Push(static_cast<Control>((int)Control::E1 + i), g);
    }
    for(int i = 0; i < Controls::kNumFsw; i++)
    {
        const bool changed = fsw[i].Sample();
        Gesture    g;
        if(fsw_gesture[i].Update(fsw[i].down, changed, g))
            Push(static_cast<Control>((int)Control::FS1 + i), g);
    }
}

} // namespace

void Controls::Init()
{
    for(int i = 0; i < kNumEncs; i++)
    {
        enc_quad[i].Init(pins::kEncoders[i].a, pins::kEncoders[i].b);
        enc_sw[i].Init(pins::kEncoders[i].sw);
    }
    fsw[0].Init(pins::kFootswitch1);
    fsw[1].Init(pins::kFootswitch2);

    // TIM2 is libDaisy's system clock; TIM5 is free.
    TimerHandle::Config cfg;
    cfg.periph     = TimerHandle::Config::Peripheral::TIM_5;
    cfg.dir        = TimerHandle::Config::CounterDir::UP;
    cfg.enable_irq = true;
    scan_timer.Init(cfg);
    scan_timer.SetPeriod(scan_timer.GetFreq() / kScanHz - 1);
    scan_timer.SetCallback(Scan);
    scan_timer.Start();
}

bool Controls::Poll(ControlEvent& ev)
{
    for(int i = 0; i < kNumEncs; i++)
    {
        const int32_t total = enc_total[i];
        int32_t       diff  = total - enc_seen[i];
        if(diff != 0)
        {
            if(diff > 127)
                diff = 127;
            if(diff < -127)
                diff = -127;
            enc_seen[i] += diff;
            ev = {static_cast<Control>((int)Control::E1 + i),
                  Gesture::TURN,
                  static_cast<int8_t>(diff)};
            return true;
        }
    }
    const uint32_t tail = q_tail;
    if(tail == q_head)
        return false;
    __DMB();
    ev     = queue[tail & (kQueueSize - 1)];
    q_tail = tail + 1;
    return true;
}

bool Controls::EncoderDown(int idx)
{
    return enc_sw[idx].down;
}

bool Controls::FootswitchDown(int idx)
{
    return fsw[idx].down;
}

uint32_t Controls::Dropped()
{
    return q_dropped;
}

} // namespace t3k_pedal
