// Host test of the audio callback's gate, ramps and EQ ramping (dsp.h).
//
//   g++ -std=c++17 -Wall -Wextra -I. tools/dsp_test.cpp -o /tmp/dsp_test
//   /tmp/dsp_test

#include "dsp.h"
#include "eq3band.h"
#include <cstdio>
#include <vector>

using namespace t3k_pedal;

static int failures = 0;
#define CHECK(c)                                        \
    do                                                  \
    {                                                   \
        if(!(c))                                        \
        {                                               \
            printf("FAIL line %d: %s\n", __LINE__, #c); \
            failures++;                                 \
        }                                               \
    } while(0)

constexpr float kSr    = 48000.0f;
constexpr int   kBlock = 48;

static GateParams Params(float thr_db, float hys_db, float att_ms, float rel_ms)
{
    GateParams p;
    p.enabled   = true;
    p.thr_open  = powf(10.0f, thr_db / 10.0f);
    p.thr_close = powf(10.0f, (thr_db - hys_db) / 10.0f);
    p.att_step  = 1.0f / (att_ms * 0.001f * kSr);
    p.rel_step  = 1.0f / (rel_ms * 0.001f * kSr);
    return p;
}

// Runs a sine of the given dBFS amplitude for ms, returns the final gate gain
// and the time (ms) the gain took to reach 1 or 0, or -1.
static float Run(NoiseGate& g, float amp_db, float ms, float* reach_ms = nullptr)
{
    const float a = powf(10.0f, amp_db / 20.0f);
    const int   n = (int)(ms * 0.001f * kSr);
    if(reach_ms)
        *reach_ms = -1.0f;
    const float start = g.gain; // reach = the other end
    for(int i = 0; i < n; i++)
    {
        float x = a * sinf(2.0f * 3.14159265f * 220.0f * i / kSr);
        const float gain = g.Gain(x);
        if(reach_ms && *reach_ms < 0 && gain != start && (gain == 0.0f || gain == 1.0f))
            *reach_ms = i * 1000.0f / kSr;
    }
    return g.gain;
}

int main()
{
    // Gate: -60 dB threshold, 12 dB hysteresis, 10 ms attack, 120 ms release.
    NoiseGate g;
    g.Init(kSr);
    g.p = Params(-60, 12, 10, 120);
    g.gain = 0.0f;
    g.open = false;

    float t;
    CHECK(Run(g, -80, 200) == 0.0f); // below: stays closed
    CHECK(Run(g, -30, 100, &t) == 1.0f); // loud: opens
    printf("attack 10 ms: open after %.1f ms\n", t);
    CHECK(t > 9.0f && t < 20.0f);
    // A -62 dBFS sine has about -65 dB of power (amp^2 / 2): under the
    // threshold but above threshold - hysteresis (-72 dB), so it stays open.
    CHECK(Run(g, -62, 300) == 1.0f);
    // Under threshold - hysteresis: closes in about the release time.
    CHECK(Run(g, -90, 400, &t) == 0.0f);
    printf("release 120 ms: closed after %.1f ms\n", t);
    CHECK(t > 110.0f && t < 160.0f);
    // Between the two thresholds while closed: stays closed.
    CHECK(Run(g, -62, 300) == 0.0f);

    // Off: the gain returns to 1.
    g.p.enabled = false;
    CHECK(Run(g, -90, 50) == 1.0f);

    // Ramp: reaches the target in exactly the given number of blocks.
    Ramp r;
    int  blocks = 0;
    while(r.Next(0.25f, 15) != 0.25f)
        blocks++;
    CHECK(blocks + 1 == 15);
    // A new target mid-way restarts the ramp from where it is.
    r.Next(1.0f, 15);
    const float mid = r.Next(1.0f, 15);
    CHECK(mid > 0.25f && mid < 1.0f);

    // EQ: a +12 dB treble step on a 3 kHz sine. Ramped over 15 blocks the
    // largest sample-to-sample jump stays close to the steady-state one;
    // instant, it overshoots.
    auto max_jump = [](bool ramped) {
        Eq3Band eq;
        eq.Init(kSr);
        Ramp  rr{0.0f, 0.0f, 0.0f, 0};
        float set = 0.0f, prev = 0.0f, worst = 0.0f;
        for(int b = 0; b < 200; b++)
        {
            const float target = b >= 100 ? 12.0f : 0.0f;
            const float db     = ramped ? rr.Next(target, 15) : target;
            if(db != set)
                eq.SetTreble(set = db);
            for(int i = 0; i < kBlock; i++)
            {
                const int   n = b * kBlock + i;
                const float y = eq.Process(0.1f * sinf(2.0f * 3.14159265f * 3000.0f * n / kSr));
                if(b > 10)
                    worst = fmaxf(worst, fabsf(y - prev));
                prev = y;
            }
        }
        return worst;
    };
    const float jr = max_jump(true), ji = max_jump(false);
    printf("EQ +12 dB step, largest jump: ramped %.4f, instant %.4f\n", jr, ji);
    CHECK(jr <= ji);

    printf(failures ? "FAILED: %d\n" : "OK\n", failures);
    return failures ? 1 : 0;
}
