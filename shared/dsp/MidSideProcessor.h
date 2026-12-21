#pragma once

#include "BiquadFilter.h"
#include <algorithm>
#include <cmath>

namespace aether::dsp
{
class MidSideProcessor
{
public:
    void prepare(double sr) noexcept
    {
        sampleRate = (sr > 8000.0) ? sr : 44100.0;
        sideHpf.setSampleRate(sampleRate);
        midVocalDip.setSampleRate(sampleRate);
        guitarPocketDip.setSampleRate(sampleRate);
        reset();
        updateCoefficients(0.0f, 120.0f, 0.0f, 0.0f, true);
    }

    void reset() noexcept
    {
        sideHpf.reset();
        midVocalDip.reset();
        guitarPocketDip.reset();
    }

    void updateCoefficients(float widthDb,
                            float monoMakerHz,
                            float midScoopDb,
                            float popRockGuitarDipDb,
                            bool force = false) noexcept
    {
        const float clampedWidth = std::clamp(widthDb, -12.0f, 12.0f);
        const float clampedMono = std::clamp(monoMakerHz, 30.0f, 350.0f);
        const float clampedMid = std::clamp(midScoopDb, -12.0f, 6.0f);
        const float clampedGtr = std::clamp(popRockGuitarDipDb, -12.0f, 6.0f);

        if (force || std::abs(clampedWidth - lastWidthDb) > 0.01f)
        {
            lastWidthDb = clampedWidth;
            sideGain = std::pow(10.0f, clampedWidth / 20.0f);
        }
        if (force || std::abs(clampedMono - lastMonoHz) > 0.25f)
        {
            lastMonoHz = clampedMono;
            sideHpf.setHighPass(clampedMono, 0.70710678f);
        }
        if (force || std::abs(clampedMid - lastMidDb) > 0.02f)
        {
            lastMidDb = clampedMid;
            midVocalDip.setPeak(850.0f, 0.9f, clampedMid);
        }
        if (force || std::abs(clampedGtr - lastGtrDb) > 0.02f)
        {
            lastGtrDb = clampedGtr;
            guitarPocketDip.setPeak(1800.0f, 1.0f, clampedGtr);
        }
    }

    void processSample(float& L,
                       float& R,
                       float widthDb,
                       float monoMakerHz,
                       float midScoopDb,
                       float popRockGuitarDipDb) noexcept
    {
        updateCoefficients(widthDb, monoMakerHz, midScoopDb, popRockGuitarDipDb, false);

        float mid = 0.5f * (L + R);
        float side = 0.5f * (L - R);

        // Mono-maker removes low-frequency phase smear on Side
        side = sideHpf.processMono(side);
        side *= sideGain;

        // Carve subtle space on Mid for baritone-tenor lead vocal
        if (std::abs(lastMidDb) > 0.02f)
            mid = midVocalDip.processMono(mid);

        // Optional pocket for rhythmic electric guitar delay
        if (std::abs(lastGtrDb) > 0.02f)
            side = guitarPocketDip.processMono(side);

        L = mid + side;
        R = mid - side;
    }

private:
    double sampleRate = 48000.0;
    BiquadFilter sideHpf;
    BiquadFilter midVocalDip;
    BiquadFilter guitarPocketDip;

    float sideGain = 1.0f;
    float lastWidthDb = 0.0f;
    float lastMonoHz = 120.0f;
    float lastMidDb = 0.0f;
    float lastGtrDb = 0.0f;
};
} // namespace aether::dsp
