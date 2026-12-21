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
        midLp1.setSampleRate(sampleRate);
        midLp2.setSampleRate(sampleRate);
        midHp1.setSampleRate(sampleRate);
        midHp2.setSampleRate(sampleRate);
        sideHp1.setSampleRate(sampleRate);
        sideHp2.setSampleRate(sampleRate);
        sideAirShelf.setSampleRate(sampleRate);
        midVocalDip.setSampleRate(sampleRate);
        guitarPocketDip.setSampleRate(sampleRate);
        reset();
        updateCoefficients(0.0f, 85.0f, 0.0f, 0.0f, 0.0f, true);
    }

    void reset() noexcept
    {
        midLp1.reset();
        midLp2.reset();
        midHp1.reset();
        midHp2.reset();
        sideHp1.reset();
        sideHp2.reset();
        sideAirShelf.reset();
        midVocalDip.reset();
        guitarPocketDip.reset();
    }

    void updateCoefficients(float widthDb,
                            float monoMakerHz,
                            float midScoopDb,
                            float popRockGuitarDipDb,
                            float sideAirDb = 0.0f,
                            bool force = false) noexcept
    {
        const float clampedWidth = std::clamp(widthDb, -12.0f, 12.0f);
        const float clampedMono  = std::clamp(monoMakerHz, 30.0f, 350.0f);
        const float clampedMid   = std::clamp(midScoopDb, -12.0f, 6.0f);
        const float clampedGtr   = std::clamp(popRockGuitarDipDb, -12.0f, 6.0f);
        const float clampedAir   = std::clamp(sideAirDb, -6.0f, 6.0f);

        if (force || std::abs(clampedWidth - lastWidthDb) > 0.01f)
        {
            lastWidthDb = clampedWidth;
            sideGain = std::pow(10.0f, clampedWidth / 20.0f);
        }
        if (force || std::abs(clampedMono - lastMonoHz) > 0.25f)
        {
            lastMonoHz = clampedMono;
            constexpr float kButterQ = 0.70710678f;
            midLp1.setLowPass(clampedMono, kButterQ);
            midLp2.setLowPass(clampedMono, kButterQ);
            midHp1.setHighPass(clampedMono, kButterQ);
            midHp2.setHighPass(clampedMono, kButterQ);
            sideHp1.setHighPass(clampedMono, kButterQ);
            sideHp2.setHighPass(clampedMono, kButterQ);
        }
        if (force || std::abs(clampedAir - lastSideAirDb) > 0.02f)
        {
            lastSideAirDb = clampedAir;
            sideAirShelf.setHighShelf(4500.0f, 0.70710678f, clampedAir);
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
                       float popRockGuitarDipDb,
                       float sideAirDb = 0.0f) noexcept
    {
        updateCoefficients(widthDb, monoMakerHz, midScoopDb, popRockGuitarDipDb, sideAirDb, false);

        float mid  = 0.5f * (L + R);
        float side = 0.5f * (L - R);

        // Phase-matched 4th-order Linkwitz-Riley (LR4) Mono-Maker crossover.
        // midLow + midHigh yields exact 0.00 dB flat magnitude while keeping identical
        // phase response to sideHigh across every frequency (zero Mid/Side phase smear).
        const float midLow  = midLp2.processMono(midLp1.processMono(mid));
        const float midHigh = midHp2.processMono(midHp1.processMono(mid));
        mid = midLow + midHigh;

        side = sideHp2.processMono(sideHp1.processMono(side)) * sideGain;

        // Silky high-shelf air applied strictly to Side channel for open stereo bloom
        if (std::abs(lastSideAirDb) > 0.02f)
            side = sideAirShelf.processMono(side);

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
    BiquadFilter midLp1, midLp2;
    BiquadFilter midHp1, midHp2;
    BiquadFilter sideHp1, sideHp2;
    BiquadFilter sideAirShelf;
    BiquadFilter midVocalDip;
    BiquadFilter guitarPocketDip;

    float sideGain = 1.0f;
    float lastWidthDb = 0.0f;
    float lastMonoHz = 85.0f;
    float lastSideAirDb = 0.0f;
    float lastMidDb = 0.0f;
    float lastGtrDb = 0.0f;
};
} // namespace aether::dsp
