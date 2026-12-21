#pragma once

#include <algorithm>
#include <cmath>

namespace aether::dsp
{
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

inline float flushDenormal(float x) noexcept
{
    return (std::abs(x) < 1.0e-20f) ? 0.0f : x;
}

class BiquadFilter
{
public:
    void setSampleRate(double sr) noexcept
    {
        sampleRate = (sr > 8000.0) ? sr : 44100.0;
    }

    void reset() noexcept
    {
        z1L = z2L = 0.0f;
        z1R = z2R = 0.0f;
    }

    void setLowPass(float freqHz, float q = 0.70710678f) noexcept
    {
        const float f = clampFreq(freqHz);
        const float qc = std::max(0.1f, q);
        const float w0 = kTwoPi * f / static_cast<float>(sampleRate);
        const float cs = std::cos(w0);
        const float sn = std::sin(w0);
        const float alpha = sn / (2.0f * qc);

        const float b0r = (1.0f - cs) * 0.5f;
        const float b1r = 1.0f - cs;
        const float b2r = (1.0f - cs) * 0.5f;
        const float a0r = 1.0f + alpha;
        const float a1r = -2.0f * cs;
        const float a2r = 1.0f - alpha;
        setNormalized(b0r, b1r, b2r, a0r, a1r, a2r);
    }

    void setHighPass(float freqHz, float q = 0.70710678f) noexcept
    {
        const float f = clampFreq(freqHz);
        const float qc = std::max(0.1f, q);
        const float w0 = kTwoPi * f / static_cast<float>(sampleRate);
        const float cs = std::cos(w0);
        const float sn = std::sin(w0);
        const float alpha = sn / (2.0f * qc);

        const float b0r = (1.0f + cs) * 0.5f;
        const float b1r = -(1.0f + cs);
        const float b2r = (1.0f + cs) * 0.5f;
        const float a0r = 1.0f + alpha;
        const float a1r = -2.0f * cs;
        const float a2r = 1.0f - alpha;
        setNormalized(b0r, b1r, b2r, a0r, a1r, a2r);
    }

    void setPeak(float freqHz, float q, float gainDb) noexcept
    {
        const float f = clampFreq(freqHz);
        const float qc = std::max(0.1f, q);
        const float A = std::pow(10.0f, gainDb / 40.0f);
        const float w0 = kTwoPi * f / static_cast<float>(sampleRate);
        const float cs = std::cos(w0);
        const float sn = std::sin(w0);
        const float alpha = sn / (2.0f * qc);

        const float b0r = 1.0f + alpha * A;
        const float b1r = -2.0f * cs;
        const float b2r = 1.0f - alpha * A;
        const float a0r = 1.0f + alpha / A;
        const float a1r = -2.0f * cs;
        const float a2r = 1.0f - alpha / A;
        setNormalized(b0r, b1r, b2r, a0r, a1r, a2r);
    }

    void setLowShelf(float freqHz, float q, float gainDb) noexcept
    {
        const float f = clampFreq(freqHz);
        const float qc = std::max(0.1f, q);
        const float A = std::pow(10.0f, gainDb / 40.0f);
        const float w0 = kTwoPi * f / static_cast<float>(sampleRate);
        const float cs = std::cos(w0);
        const float sn = std::sin(w0);
        const float alpha = sn / (2.0f * qc);
        const float twoSqrtAAlpha = 2.0f * std::sqrt(A) * alpha;

        const float b0r = A * ((A + 1.0f) - (A - 1.0f) * cs + twoSqrtAAlpha);
        const float b1r = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * cs);
        const float b2r = A * ((A + 1.0f) - (A - 1.0f) * cs - twoSqrtAAlpha);
        const float a0r = (A + 1.0f) + (A - 1.0f) * cs + twoSqrtAAlpha;
        const float a1r = -2.0f * ((A - 1.0f) + (A + 1.0f) * cs);
        const float a2r = (A + 1.0f) + (A - 1.0f) * cs - twoSqrtAAlpha;
        setNormalized(b0r, b1r, b2r, a0r, a1r, a2r);
    }

    void setHighShelf(float freqHz, float q, float gainDb) noexcept
    {
        const float f = clampFreq(freqHz);
        const float qc = std::max(0.1f, q);
        const float A = std::pow(10.0f, gainDb / 40.0f);
        const float w0 = kTwoPi * f / static_cast<float>(sampleRate);
        const float cs = std::cos(w0);
        const float sn = std::sin(w0);
        const float alpha = sn / (2.0f * qc);
        const float twoSqrtAAlpha = 2.0f * std::sqrt(A) * alpha;

        const float b0r = A * ((A + 1.0f) + (A - 1.0f) * cs + twoSqrtAAlpha);
        const float b1r = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cs);
        const float b2r = A * ((A + 1.0f) + (A - 1.0f) * cs - twoSqrtAAlpha);
        const float a0r = (A + 1.0f) - (A - 1.0f) * cs + twoSqrtAAlpha;
        const float a1r = 2.0f * ((A - 1.0f) - (A + 1.0f) * cs);
        const float a2r = (A + 1.0f) - (A - 1.0f) * cs - twoSqrtAAlpha;
        setNormalized(b0r, b1r, b2r, a0r, a1r, a2r);
    }

    float processMono(float x) noexcept
    {
        const float y = b0 * x + z1L;
        z1L = flushDenormal(b1 * x - a1 * y + z2L);
        z2L = flushDenormal(b2 * x - a2 * y);
        return y;
    }

    void processStereo(float& L, float& R) noexcept
    {
        const float yL = b0 * L + z1L;
        z1L = flushDenormal(b1 * L - a1 * yL + z2L);
        z2L = flushDenormal(b2 * L - a2 * yL);
        L = yL;

        const float yR = b0 * R + z1R;
        z1R = flushDenormal(b1 * R - a1 * yR + z2R);
        z2R = flushDenormal(b2 * R - a2 * yR);
        R = yR;
    }

private:
    float clampFreq(float freqHz) const noexcept
    {
        const float maxF = static_cast<float>(sampleRate) * 0.45f;
        return std::clamp(freqHz, 20.0f, std::max(25.0f, maxF));
    }

    void setNormalized(float b0r, float b1r, float b2r, float a0r, float a1r, float a2r) noexcept
    {
        const float inv = 1.0f / ((std::abs(a0r) > 1.0e-12f) ? a0r : 1.0f);
        b0 = b0r * inv;
        b1 = b1r * inv;
        b2 = b2r * inv;
        a1 = a1r * inv;
        a2 = a2r * inv;
    }

    double sampleRate = 48000.0;
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
    float a1 = 0.0f, a2 = 0.0f;
    float z1L = 0.0f, z2L = 0.0f;
    float z1R = 0.0f, z2R = 0.0f;
};
} // namespace aether::dsp
