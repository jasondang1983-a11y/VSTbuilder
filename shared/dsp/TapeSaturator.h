#pragma once

#include "BiquadFilter.h"
#include <algorithm>
#include <cmath>

namespace aether::dsp
{
class SoftClipGuard
{
public:
    static inline float process(float x, float ceilingLinear = 0.89125094f) noexcept
    {
        const float ceilVal = std::max(0.1f, ceilingLinear);
        const float kneeStart = ceilVal * 0.75f;
        const float ax = std::abs(x);
        if (ax <= kneeStart)
            return x;

        const float sign = (x >= 0.0f) ? 1.0f : -1.0f;
        const float headroom = ceilVal - kneeStart;
        const float excess = (ax - kneeStart) / std::max(1.0e-6f, headroom);
        const float shaped = kneeStart + headroom * std::tanh(excess);
        return sign * std::min(shaped, ceilVal);
    }
};

class TapeSaturator
{
public:
    void prepare(double sr) noexcept
    {
        sampleRate = (sr > 8000.0) ? sr : 44100.0;
        dcBlocker.setSampleRate(sampleRate);
        dcBlocker.setHighPass(20.0f, 0.70710678f);
        smoothAirRoll.setSampleRate(sampleRate);
        smoothAirRoll.setLowShelf(7500.0f, 0.70710678f, -1.5f);
        reset();
    }

    void reset() noexcept
    {
        dcBlocker.reset();
        smoothAirRoll.reset();
    }

    float processMono(float x, float amount) noexcept
    {
        const float amt = std::clamp(amount, 0.0f, 1.0f);
        if (amt <= 0.0001f)
            return x;

        const float drive = 1.0f + amt * 2.4f;
        const float bias = amt * 0.045f; // subtle 2nd harmonic warmth
        const float norm = 1.0f / std::tanh(drive);
        const float wet = (std::tanh(drive * (x + bias)) - std::tanh(drive * bias)) * norm;
        const float out = x * (1.0f - amt * 0.55f) + wet * (amt * 0.55f);
        return dcBlocker.processMono(out);
    }

    void processStereo(float& L, float& R, float amount) noexcept
    {
        const float amt = std::clamp(amount, 0.0f, 1.0f);
        if (amt <= 0.0001f)
            return;

        const float drive = 1.0f + amt * 2.2f;
        const float bias = amt * 0.04f;
        const float biasComp = std::tanh(drive * bias);
        const float norm = 1.0f / std::tanh(drive);
        const float blend = amt * 0.65f;

        const float wetL = (std::tanh(drive * (L + bias)) - biasComp) * norm;
        const float wetR = (std::tanh(drive * (R + bias)) - biasComp) * norm;

        L = L * (1.0f - blend) + wetL * blend;
        R = R * (1.0f - blend) + wetR * blend;
        dcBlocker.processStereo(L, R);
    }

private:
    double sampleRate = 48000.0;
    BiquadFilter dcBlocker;
    BiquadFilter smoothAirRoll;
};
} // namespace aether::dsp
