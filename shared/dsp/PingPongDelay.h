#pragma once

#include "BiquadFilter.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace aether::dsp
{
class PingPongDelay
{
public:
    enum SyncMode
    {
        Sixteenth = 0,
        Eighth = 1,
        DottedEighth = 2,
        Quarter = 3
    };

    void prepare(double sr)
    {
        sampleRate = (sr > 8000.0) ? sr : 44100.0;
        bufferSize = static_cast<int>(sampleRate * 2.5) + 4;
        bufL.assign(static_cast<size_t>(bufferSize), 0.0f);
        bufR.assign(static_cast<size_t>(bufferSize), 0.0f);

        fbHpf.setSampleRate(sampleRate);
        fbLpf.setSampleRate(sampleRate);
        fbHpf.setHighPass(180.0f, 0.70710678f);
        fbLpf.setLowPass(2400.0f, 0.70710678f);

        writeIdx = 0;
        currentDelaySamples = static_cast<float>(sampleRate * 0.205);
        reset();
    }

    void reset() noexcept
    {
        std::fill(bufL.begin(), bufL.end(), 0.0f);
        std::fill(bufR.begin(), bufR.end(), 0.0f);
        fbHpf.reset();
        fbLpf.reset();
        writeIdx = 0;
    }

    void processSample(float& L,
                       float& R,
                       float mix,
                       float feedback,
                       int syncMode,
                       double bpm) noexcept
    {
        if (bufferSize <= 4)
            return;

        const float clampedBpm = static_cast<float>(std::clamp(bpm, 40.0, 220.0));
        const float beatSec = 60.0f / clampedBpm;
        float mult = 0.5f; // 1/8
        switch (syncMode)
        {
            case Sixteenth:    mult = 0.25f; break;
            case Eighth:       mult = 0.5f;  break;
            case DottedEighth: mult = 0.75f; break;
            case Quarter:      mult = 1.0f;  break;
            default:           mult = 0.5f;  break;
        }

        const float maxDelay = static_cast<float>(bufferSize - 3);
        const float targetDelay = std::clamp(beatSec * mult * static_cast<float>(sampleRate), 16.0f, maxDelay);
        currentDelaySamples += (targetDelay - currentDelaySamples) * 0.0015f;

        const float dL = readLinear(bufL, currentDelaySamples);
        const float dR = readLinear(bufR, currentDelaySamples);

        float fbL = dL;
        float fbR = dR;
        fbHpf.processStereo(fbL, fbR);
        fbLpf.processStereo(fbL, fbR);

        const float fb = std::clamp(feedback, 0.0f, 0.85f);
        const float dryMono = 0.5f * (L + R);

        // Ping-pong cross feedback: input feeds Left, Left echoes to Right, Right echoes to Left
        bufL[static_cast<size_t>(writeIdx)] = flushDenormal(dryMono * 0.7071f + fbR * fb);
        bufR[static_cast<size_t>(writeIdx)] = flushDenormal(L * 0.20f + fbL * fb);

        writeIdx = (writeIdx + 1) % bufferSize;

        const float wet = std::clamp(mix, 0.0f, 1.0f);
        L = L * (1.0f - wet * 0.35f) + dL * wet;
        R = R * (1.0f - wet * 0.35f) + dR * wet;
    }

private:
    float readLinear(const std::vector<float>& buf, float delaySamples) const noexcept
    {
        float readPos = static_cast<float>(writeIdx) - delaySamples;
        while (readPos < 0.0f)
            readPos += static_cast<float>(bufferSize);

        const int i0 = static_cast<int>(readPos) % bufferSize;
        const int i1 = (i0 + 1) % bufferSize;
        const float frac = readPos - std::floor(readPos);
        return buf[static_cast<size_t>(i0)] * (1.0f - frac) + buf[static_cast<size_t>(i1)] * frac;
    }

    double sampleRate = 48000.0;
    int bufferSize = 0;
    int writeIdx = 0;
    float currentDelaySamples = 0.0f;
    std::vector<float> bufL;
    std::vector<float> bufR;
    BiquadFilter fbHpf;
    BiquadFilter fbLpf;
};
} // namespace aether::dsp
