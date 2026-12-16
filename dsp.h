// Small DSP pieces of the audio callback (step 4), in a header so that
// tools/dsp_test.cpp can check them on a PC.

#pragma once
#include <cmath>
#include <cstddef>

namespace t3k_pedal {

struct GateParams
{
    float thr_open  = 1e-6f; // power
    float thr_close = 6e-8f; // power
    float att_step  = 0.0f;  // gain per sample
    float rel_step  = 0.0f;
    bool  enabled   = true;
    bool  measure_input = true; // Misura: Ingresso
};

struct NoiseGate
{
    float      level = 0.0f; // power envelope
    float      gain  = 1.0f;
    bool       open  = true;
    float      alpha = 0.0f, beta = 0.0f;
    GateParams p;

    void Init(float sample_rate)
    {
        alpha = expf(-1.0f / (0.005f * sample_rate)); // 5 ms envelope
        beta  = 1.0f - alpha;
    }

    inline float Gain(float detect)
    {
        level = alpha * level + beta * (detect * detect);
        if(!p.enabled)
            open = true;
        else if(open)
            open = level >= p.thr_close;
        else
            open = level >= p.thr_open;
        gain = open ? fminf(1.0f, gain + p.att_step) : fmaxf(0.0f, gain - p.rel_step);
        return gain;
    }

    // x in place; detect may alias x.
    inline void Process(float* x, const float* detect, size_t n)
    {
        for(size_t i = 0; i < n; i++)
        {
            const float g = Gain(detect[i]);
            x[i] *= g;
        }
    }
};

struct Ramp
{
    float now    = 1.0f;
    float target = 1.0f;
    float step   = 0.0f;
    int   left   = 0;

    // Value at the end of this block.
    inline float Next(float t, int blocks)
    {
        if(t != target)
        {
            target = t;
            left   = blocks;
            step   = (t - now) / (float)blocks;
        }
        if(left > 0 && --left > 0)
            now += step;
        else
            now = target;
        return now;
    }
};

} // namespace t3k_pedal
