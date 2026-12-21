#pragma once

#include "BiquadFilter.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace aether::dsp
{
class FdnShimmerReverb
{
public:
    static constexpr int kNumLines = 8;

    void prepare(double sr)
    {
        sampleRate = (sr > 8000.0) ? sr : 44100.0;

        // Mutually prime-ish lengths in milliseconds (29..73 ms)
        constexpr std::array<float, kNumLines> baseMs {
            29.7f, 34.1f, 39.3f, 44.9f, 51.7f, 57.3f, 64.9f, 73.1f
        };

        const float scale = static_cast<float>(sampleRate) * 0.001f;
        for (int i = 0; i < kNumLines; ++i)
        {
            const int len = std::max(64, static_cast<int>(baseMs[static_cast<size_t>(i)] * scale) + 32);
            lineBufs[static_cast<size_t>(i)].assign(static_cast<size_t>(len), 0.0f);
            lineLen[static_cast<size_t>(i)] = len;
            baseDelay[static_cast<size_t>(i)] = baseMs[static_cast<size_t>(i)] * scale;
            writePos[static_cast<size_t>(i)] = 0;

            dampHpf[static_cast<size_t>(i)].setSampleRate(sampleRate);
            dampLpf[static_cast<size_t>(i)].setSampleRate(sampleRate);
            dampHpf[static_cast<size_t>(i)].setHighPass(220.0f, 0.70710678f);
            dampLpf[static_cast<size_t>(i)].setLowPass(4500.0f, 0.70710678f);
        }

        // Pre-allocate granular +12st octave shimmer ring buffer (~90 ms)
        shimmerSize = std::max(1024, static_cast<int>(sampleRate * 0.090));
        shimmerBuf.assign(static_cast<size_t>(shimmerSize), 0.0f);
        shimmerWrite = 0;
        shimmerPhase = 0.0f;

        shimmerLpf.setSampleRate(sampleRate);
        shimmerHpf.setSampleRate(sampleRate);
        shimmerHpf.setHighPass(420.0f, 0.70710678f);
        shimmerLpf.setLowPass(4200.0f, 0.70710678f);

        lfoPhase = 0.0f;
        reset();
    }

    void reset() noexcept
    {
        for (int i = 0; i < kNumLines; ++i)
        {
            std::fill(lineBufs[static_cast<size_t>(i)].begin(),
                      lineBufs[static_cast<size_t>(i)].end(), 0.0f);
            writePos[static_cast<size_t>(i)] = 0;
            dampHpf[static_cast<size_t>(i)].reset();
            dampLpf[static_cast<size_t>(i)].reset();
        }
        std::fill(shimmerBuf.begin(), shimmerBuf.end(), 0.0f);
        shimmerWrite = 0;
        shimmerPhase = 0.0f;
        shimmerLpf.reset();
        shimmerHpf.reset();
    }

    void processSample(float& L,
                       float& R,
                       float mix,
                       float decay,
                       float shimmerAmount) noexcept
    {
        if (shimmerSize < 64)
            return;

        const float dryL = L;
        const float dryR = R;
        const float inMono = 0.5f * (dryL + dryR);

        // Gentle LFO modulation on 4 lines to eliminate metallic ringing
        lfoPhase += kTwoPi * 0.43f / static_cast<float>(sampleRate);
        if (lfoPhase >= kTwoPi)
            lfoPhase -= kTwoPi;

        std::array<float, kNumLines> taps {};
        for (int i = 0; i < kNumLines; ++i)
        {
            float mod = 0.0f;
            if (i >= 4)
            {
                const float phaseOffset = static_cast<float>(i - 4) * 1.5707963f;
                mod = std::sin(lfoPhase + phaseOffset) * (0.0012f * static_cast<float>(sampleRate));
            }
            const float d = std::clamp(baseDelay[static_cast<size_t>(i)] + mod,
                                       4.0f,
                                       static_cast<float>(lineLen[static_cast<size_t>(i)] - 4));
            taps[static_cast<size_t>(i)] = readLineLinear(i, d);
        }

        // Stereo wet output from balanced FDN taps
        const float wetL = 0.30f * (taps[0] + taps[2] - taps[4] + taps[6]);
        const float wetR = 0.30f * (taps[1] - taps[3] + taps[5] + taps[7]);

        // Dual-window overlapping granular +12st octave shimmer fed back into FDN
        const float shimAmt = std::clamp(shimmerAmount, 0.0f, 1.0f);
        float shimSample = 0.0f;
        if (shimAmt > 0.001f)
        {
            const float revSum = 0.25f * (taps[0] + taps[1] + taps[4] + taps[5]);
            shimmerBuf[static_cast<size_t>(shimmerWrite)] = flushDenormal(revSum + inMono * 0.22f);
            shimmerWrite = (shimmerWrite + 1) % shimmerSize;

            // +12 semitones => read pointer advances 2x faster (relative +1 sample/sample)
            const float phaseInc = 1.0f / static_cast<float>(shimmerSize);
            shimmerPhase += phaseInc;
            if (shimmerPhase >= 1.0f)
                shimmerPhase -= 1.0f;

            const float p1 = shimmerPhase;
            float p2 = shimmerPhase + 0.5f;
            if (p2 >= 1.0f)
                p2 -= 1.0f;

            // Raised cosine (Hann) crossfade window guarantees click-free overlap
            const float w1 = 0.5f - 0.5f * std::cos(kTwoPi * p1);
            const float w2 = 0.5f - 0.5f * std::cos(kTwoPi * p2);

            const float d1 = (1.0f - p1) * static_cast<float>(shimmerSize - 4) + 2.0f;
            const float d2 = (1.0f - p2) * static_cast<float>(shimmerSize - 4) + 2.0f;

            const float s1 = readShimmerLinear(d1);
            const float s2 = readShimmerLinear(d2);
            shimSample = (s1 * w1 + s2 * w2) * 0.65f;
            shimSample = shimmerHpf.processMono(shimSample);
            shimSample = shimmerLpf.processMono(shimSample);
        }

        // Fast 8x8 normalized Walsh-Hadamard mixing matrix
        auto h = taps;
        for (int step = 1; step < kNumLines; step <<= 1)
        {
            for (int i = 0; i < kNumLines; i += (step << 1))
            {
                for (int j = 0; j < step; ++j)
                {
                    const float a = h[static_cast<size_t>(i + j)];
                    const float b = h[static_cast<size_t>(i + j + step)];
                    h[static_cast<size_t>(i + j)] = a + b;
                    h[static_cast<size_t>(i + j + step)] = a - b;
                }
            }
        }
        constexpr float invSqrt8 = 0.35355339f;

        const float fb = std::clamp(decay, 0.1f, 0.94f);
        const float shimFeed = shimSample * (shimAmt * 0.32f);

        for (int i = 0; i < kNumLines; ++i)
        {
            float sig = h[static_cast<size_t>(i)] * invSqrt8 * fb;
            sig = dampHpf[static_cast<size_t>(i)].processMono(sig);
            sig = dampLpf[static_cast<size_t>(i)].processMono(sig);

            const float chIn = ((i & 1) == 0 ? dryL : dryR) * 0.32f;
            lineBufs[static_cast<size_t>(i)][static_cast<size_t>(writePos[static_cast<size_t>(i)])] =
                flushDenormal(sig + chIn + shimFeed);
            writePos[static_cast<size_t>(i)] =
                (writePos[static_cast<size_t>(i)] + 1) % lineLen[static_cast<size_t>(i)];
        }

        const float wetMix = std::clamp(mix, 0.0f, 1.0f);
        const float dryGain = 1.0f - wetMix * 0.32f;
        L = dryL * dryGain + (wetL + shimSample * shimAmt * 0.20f) * wetMix;
        R = dryR * dryGain + (wetR + shimSample * shimAmt * 0.20f) * wetMix;
    }

private:
    float readLineLinear(int idx, float delaySamples) const noexcept
    {
        const int len = lineLen[static_cast<size_t>(idx)];
        float rp = static_cast<float>(writePos[static_cast<size_t>(idx)]) - delaySamples;
        while (rp < 0.0f)
            rp += static_cast<float>(len);
        const int i0 = static_cast<int>(rp) % len;
        const int i1 = (i0 + 1) % len;
        const float f = rp - std::floor(rp);
        const auto& b = lineBufs[static_cast<size_t>(idx)];
        return b[static_cast<size_t>(i0)] * (1.0f - f) + b[static_cast<size_t>(i1)] * f;
    }

    float readShimmerLinear(float delaySamples) const noexcept
    {
        float rp = static_cast<float>(shimmerWrite) - delaySamples;
        while (rp < 0.0f)
            rp += static_cast<float>(shimmerSize);
        const int i0 = static_cast<int>(rp) % shimmerSize;
        const int i1 = (i0 + 1) % shimmerSize;
        const float f = rp - std::floor(rp);
        return shimmerBuf[static_cast<size_t>(i0)] * (1.0f - f) + shimmerBuf[static_cast<size_t>(i1)] * f;
    }

    double sampleRate = 48000.0;
    std::array<std::vector<float>, kNumLines> lineBufs;
    std::array<int, kNumLines> lineLen {};
    std::array<int, kNumLines> writePos {};
    std::array<float, kNumLines> baseDelay {};
    std::array<BiquadFilter, kNumLines> dampHpf;
    std::array<BiquadFilter, kNumLines> dampLpf;

    std::vector<float> shimmerBuf;
    int shimmerSize = 0;
    int shimmerWrite = 0;
    float shimmerPhase = 0.0f;
    BiquadFilter shimmerHpf;
    BiquadFilter shimmerLpf;

    float lfoPhase = 0.0f;
};
} // namespace aether::dsp
