#pragma once

#include "BiquadFilter.h"
#include "FdnShimmerReverb.h"
#include "MidSideProcessor.h"
#include "PingPongDelay.h"
#include "TapeSaturator.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace aether
{
struct GuitarParams
{
    int genreMode = 0;       // 0: Acoustic Pop-Rock, 1: Alt-Rock Electric, 2: Atmospheric Electric
    float hpfHz = 80.0f;     // 45..180
    float bodyThick = 0.55f; // 0..1
    float deHarsh = 0.35f;   // 0..1
    float sparkle = 0.35f;   // 0..1
    float glue = 0.32f;      // 0..1
    float warmth = 0.25f;    // 0..1
    float swell = 0.25f;     // 0..1
    float doubleAmt = 0.15f; // 0..1
    float width = 0.52f;     // 0..1
    float delayMix = 0.0f;   // 0..1
    int delaySync = 0;       // 0: 1/16, 1: 1/8, 2: Dot 1/8, 3: 1/4
    float spaceMix = 0.18f;  // 0..1
    float shimmer = 0.0f;    // 0..1
    bool autoGain = true;
    bool peakGuard = true;
    float mix = 1.0f;        // 0..1
    double bpm = 73.0;
};

struct GuitarMeters
{
    float inPeakDb = -60.0f;
    float outPeakDb = -60.0f;
    float grDb = 0.0f;
    float autoGainDb = 0.0f;
};

class AetherGuitarEngine
{
public:
    void prepare(double sr)
    {
        sampleRate = (sr > 8000.0) ? sr : 48000.0;

        for (auto* f : { &hpf, &bodyPeak, &deHarshPeak, &deFizzShelf, &sparkleFilter,
                         &preTightHpf, &preMidPush, &cabThump, &cabScoop, &cabBark,
                         &cabLpf1, &cabLpf2, &dcBlock1, &dcBlock2,
                         &chimeScoop, &chimeBoost,
                         &tiltLowL, &tiltHighL, &tiltLowR, &tiltHighR })
        {
            f->setSampleRate(sampleRate);
            f->reset();
        }

        // Alt-Rock pre-tube tightening (removes muddy acoustic boom before clipping)
        preTightHpf.setHighPass(135.0f, 0.70710678f);
        preMidPush.setPeak(1200.0f, 0.90f, 2.2f);

        // Authentic 2x12 Celestion-style speaker cabinet voicing
        cabThump.setPeak(125.0f, 1.20f, 2.8f);
        cabScoop.setPeak(420.0f, 1.10f, -3.2f);
        cabBark.setPeak(2200.0f, 1.00f, 3.4f);
        cabLpf1.setLowPass(4900.0f, 0.75f);
        cabLpf2.setLowPass(4900.0f, 0.75f);

        // Clean chime voicing for Atmospheric Electric
        chimeScoop.setPeak(380.0f, 1.00f, -2.4f);
        chimeBoost.setPeak(2500.0f, 0.95f, 2.8f);

        dcBlock1.setHighPass(25.0f, 0.70710678f);
        dcBlock2.setHighPass(25.0f, 0.70710678f);

        // Subtle asymmetric L/R tone tilts emulate two distinct guitars/mics in Double-Tracker
        tiltLowL.setLowShelf(300.0f, 0.70710678f, 0.8f);
        tiltHighL.setHighShelf(2200.0f, 0.70710678f, -0.8f);
        tiltLowR.setLowShelf(300.0f, 0.70710678f, -0.8f);
        tiltHighR.setHighShelf(2200.0f, 0.70710678f, 0.8f);

        // Pre-allocate 50 ms circular buffer for stereo double-tracker
        dblBufSize = std::max(128, static_cast<int>(sampleRate * 0.050) + 8);
        dblBufR.assign(static_cast<size_t>(dblBufSize), 0.0f);
        dblWrite = 0;
        dblLfoPhase = 0.0f;

        // Pre-allocate 35 ms stereo buffer for Atmospheric Electric chorus
        choBufSize = std::max(128, static_cast<int>(sampleRate * 0.035) + 8);
        choBufL.assign(static_cast<size_t>(choBufSize), 0.0f);
        choBufR.assign(static_cast<size_t>(choBufSize), 0.0f);
        choWrite = 0;
        choLfoPhase = 0.0f;

        saturator.prepare(sampleRate);
        midSide.prepare(sampleRate);
        delay.prepare(sampleRate);
        reverb.prepare(sampleRate);

        optoEnv = 0.0f;
        preAmpEnv = 0.12f;
        inRmsSq = 1.0e-4f;
        outRmsSq = 1.0e-4f;
        autoGainLin = 1.0f;

        smSwell = 0.25f;
        smDouble = 0.15f;
        smWarmth = 0.25f;
        smDelayMix = 0.0f;
        smSpaceMix = 0.18f;
        smShimmer = 0.0f;

        lastGenre = -1;
        lastHpfHz = -1.0f;
        lastBody = -1.0f;
        lastDeHarsh = -1.0f;
        lastSparkle = -1.0f;
        lastCabHz = -1.0f;
    }

    void reset() noexcept
    {
        for (auto* f : { &hpf, &bodyPeak, &deHarshPeak, &deFizzShelf, &sparkleFilter,
                         &preTightHpf, &preMidPush, &cabThump, &cabScoop, &cabBark,
                         &cabLpf1, &cabLpf2, &dcBlock1, &dcBlock2,
                         &chimeScoop, &chimeBoost,
                         &tiltLowL, &tiltHighL, &tiltLowR, &tiltHighR })
            f->reset();
        std::fill(dblBufR.begin(), dblBufR.end(), 0.0f);
        std::fill(choBufL.begin(), choBufL.end(), 0.0f);
        std::fill(choBufR.begin(), choBufR.end(), 0.0f);
        dblWrite = 0;
        choWrite = 0;
        optoEnv = 0.0f;
        preAmpEnv = 0.12f;
        inRmsSq = 1.0e-4f;
        outRmsSq = 1.0e-4f;
        autoGainLin = 1.0f;
        saturator.reset();
        midSide.reset();
        delay.reset();
        reverb.reset();
    }

    GuitarMeters processBlock(float* chL, float* chR, int numSamples, const GuitarParams& p) noexcept
    {
        GuitarMeters meters;
        if (numSamples <= 0 || dblBufSize < 16 || choBufSize < 16)
            return meters;

        const float sr = static_cast<float>(sampleRate);
        const float paramSmooth = 1.0f - std::exp(-1.0f / (0.012f * sr));
        const float optoAtk = 1.0f - std::exp(-1.0f / (0.012f * sr));
        const float optoRel = 1.0f - std::exp(-1.0f / (0.140f * sr));
        const float preAtk  = 1.0f - std::exp(-1.0f / (0.008f * sr));
        const float preRel  = 1.0f - std::exp(-1.0f / (0.250f * sr));
        const float rmsCoef = 1.0f - std::exp(-1.0f / (0.400f * sr));
        const float agSmooth = 1.0f - std::exp(-1.0f / (0.250f * sr));

        float peakIn = 0.0f;
        for (int i = 0; i < numSamples; ++i)
            peakIn = std::max(peakIn, std::max(std::abs(chL[i]), std::abs(chR[i])));
        meters.inPeakDb = linToDb(peakIn);

        if (p.mix <= 0.0001f)
        {
            meters.outPeakDb = meters.inPeakDb;
            meters.grDb = 0.0f;
            meters.autoGainDb = 0.0f;
            return meters;
        }

        const bool genreChanged = (p.genreMode != lastGenre);
        if (genreChanged)
            lastGenre = p.genreMode;

        // Stage 1 filter updates (calibrated per genre)
        if (genreChanged || std::abs(p.hpfHz - lastHpfHz) > 0.5f)
        {
            lastHpfHz = p.hpfHz;
            hpf.setHighPass(p.hpfHz, 0.70710678f);
        }
        if (genreChanged || std::abs(p.bodyThick - lastBody) > 0.005f)
        {
            lastBody = p.bodyThick;
            const float bodyHz = (p.genreMode == 0) ? 246.0f : (p.genreMode == 1 ? 220.0f : 240.0f);
            bodyPeak.setPeak(bodyHz, 0.90f, p.bodyThick * 4.2f);
        }
        if (genreChanged || std::abs(p.deHarsh - lastDeHarsh) > 0.005f)
        {
            lastDeHarsh = p.deHarsh;
            deHarshPeak.setPeak(3300.0f, 1.20f, -p.deHarsh * 3.6f);
            deFizzShelf.setHighShelf(11500.0f, 0.70710678f, -p.deHarsh * 3.2f);
        }
        if (genreChanged || std::abs(p.sparkle - lastSparkle) > 0.005f)
        {
            lastSparkle = p.sparkle;
            if (p.genreMode == 0) // Acoustic condenser sparkle
                sparkleFilter.setHighShelf(8200.0f, 0.70710678f, p.sparkle * 3.2f);
            else // Electric presence bite
                sparkleFilter.setPeak(2100.0f, 0.95f, p.sparkle * 2.8f);
        }

        const float cabTargetHz = (p.genreMode == 1)
            ? 4900.0f
            : (5200.0f + smSwell * 1600.0f);
        if (genreChanged || std::abs(cabTargetHz - lastCabHz) > 20.0f)
        {
            lastCabHz = cabTargetHz;
            cabLpf1.setLowPass(cabTargetHz, 0.75f);
            cabLpf2.setLowPass(cabTargetHz, 0.75f);
        }

        const float baseWidthDb = (p.width - 0.5f) * 6.0f;
        const float revDecay = (p.genreMode == 2)
            ? (0.80f + smSwell * 0.10f)
            : (0.56f + smSwell * 0.16f);
        const float delayFb = (p.genreMode == 2) ? 0.50f : 0.30f;

        // Opto compressor parameters scaled by glue (0..1)
        const float compThr = 0.38f - p.glue * 0.24f;
        const float compRatio = 1.0f + p.glue * 3.2f;
        const float compMakeup = 1.0f + p.glue * 0.30f;

        float peakOut = 0.0f;
        float maxGrDb = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            smSwell    += (p.swell     - smSwell)    * paramSmooth;
            smDouble   += (p.doubleAmt - smDouble)   * paramSmooth;
            smWarmth   += (p.warmth    - smWarmth)   * paramSmooth;
            smDelayMix += (p.delayMix  - smDelayMix) * paramSmooth;
            smSpaceMix += (p.spaceMix  - smSpaceMix) * paramSmooth;
            smShimmer  += (p.shimmer   - smShimmer)  * paramSmooth;

            const float dryL = chL[i];
            const float dryR = chR[i];
            float L = dryL;
            float R = dryR;

            // --- Stage 1: Body Thickening & Artifact / Pick De-Harsh ---
            hpf.processStereo(L, R);
            if (p.bodyThick > 0.005f)
                bodyPeak.processStereo(L, R);
            if (p.deHarsh > 0.005f)
            {
                deHarshPeak.processStereo(L, R);
                deFizzShelf.processStereo(L, R);
            }
            if (p.sparkle > 0.005f)
                sparkleFilter.processStereo(L, R);

            // --- Stage 2: Opto Glue Compressor ---
            if (p.glue > 0.005f)
            {
                const float det = std::max(std::abs(L), std::abs(R));
                const float coef = (det > optoEnv) ? optoAtk : optoRel;
                optoEnv += (det - optoEnv) * coef;

                float gain = 1.0f;
                if (optoEnv > compThr)
                {
                    const float over = optoEnv / std::max(1.0e-5f, compThr);
                    gain = std::pow(over, (1.0f / compRatio) - 1.0f);
                }
                const float gr = linToDb(gain);
                maxGrDb = std::min(maxGrDb, gr);
                L *= gain * compMakeup;
                R *= gain * compMakeup;
            }

            // --- Stage 2b: Genre Amp / Cab Engine ---
            if (p.genreMode == 0) // Acoustic Pop-Rock (unchanged from v1.0)
            {
                if (smWarmth > 0.005f)
                    saturator.processStereo(L, R, smWarmth * 0.55f);
            }
            else if (p.genreMode == 1) // Alt-Rock Electric: 2-stage cascaded tube + 2x12 Celestion cab
            {
                // Auto-leveling pre-amp ensures quiet stems (-28 dBFS) & MIDI hit tube sweet spot identically
                const float absIn = 0.5f * (std::abs(L) + std::abs(R));
                preAmpEnv += (absIn - preAmpEnv) * ((absIn > preAmpEnv) ? preAtk : preRel);
                const float preNorm = std::clamp(0.18f / std::max(preAmpEnv, 0.025f), 0.5f, 5.5f);
                L *= preNorm;
                R *= preNorm;

                // Pre-tube tightening removes acoustic boom before clipping
                preTightHpf.processStereo(L, R);
                preMidPush.processStereo(L, R);

                // Stage 1: Asymmetric Triode Preamp (real crunchy even+odd harmonics)
                const float g1 = 1.6f + smWarmth * 14.0f;
                const float bias1 = 0.14f * smWarmth;
                const float bc1 = std::tanh(g1 * bias1);
                L = std::tanh(g1 * (L + bias1)) - bc1;
                R = std::tanh(g1 * (R + bias1)) - bc1;
                dcBlock1.processStereo(L, R);

                // Stage 2: Smooth Power Tube Saturation (singing sustain)
                const float g2 = 1.2f + smWarmth * 4.5f;
                const float invT2 = 1.0f / std::tanh(g2);
                L = std::tanh(g2 * L) * invT2;
                R = std::tanh(g2 * R) * invT2;
                dcBlock2.processStereo(L, R);

                // Authentic 2x12 Celestion Speaker Cabinet + 4th-order (-24 dB/oct) roll-off
                cabThump.processStereo(L, R);
                cabScoop.processStereo(L, R);
                cabBark.processStereo(L, R);
                cabLpf1.processStereo(L, R);
                cabLpf2.processStereo(L, R);

                // Scale cleanly back to natural guitar level so cranking Drive never blasts +12 dB
                const float invNorm = 0.26f / preNorm;
                L *= invNorm;
                R *= invNorm;
            }
            else // Atmospheric Electric: Vox chime edge-of-breakup + 4th-order clean cab + stereo chorus
            {
                const float absIn = 0.5f * (std::abs(L) + std::abs(R));
                preAmpEnv += (absIn - preAmpEnv) * ((absIn > preAmpEnv) ? preAtk : preRel);
                const float preNorm = std::clamp(0.18f / std::max(preAmpEnv, 0.025f), 0.5f, 5.5f);
                L *= preNorm;
                R *= preNorm;

                // Edge-of-breakup asymmetric chime triode
                const float g1 = 1.4f + smWarmth * 6.0f;
                const float bias1 = 0.09f * smWarmth;
                const float bc1 = std::tanh(g1 * bias1);
                const float invT1 = 1.0f / std::tanh(g1);
                L = (std::tanh(g1 * (L + bias1)) - bc1) * invT1;
                R = (std::tanh(g1 * (R + bias1)) - bc1) * invT1;
                dcBlock1.processStereo(L, R);

                // Vox chime EQ + 4th-order clean cabinet roll-off
                chimeScoop.processStereo(L, R);
                chimeBoost.processStereo(L, R);
                cabLpf1.processStereo(L, R);
                cabLpf2.processStereo(L, R);

                const float invNorm = 0.42f / preNorm;
                L *= invNorm;
                R *= invNorm;

                // Built-in Stereo Modulated Chorus (dual quadrature LFOs)
                choBufL[static_cast<size_t>(choWrite)] = dsp::flushDenormal(L);
                choBufR[static_cast<size_t>(choWrite)] = dsp::flushDenormal(R);

                choLfoPhase += 0.42f / sr;
                if (choLfoPhase >= 1.0f)
                    choLfoPhase -= 1.0f;

                const float dLms = 11.0f + 2.4f * std::sin(dsp::kTwoPi * choLfoPhase);
                const float dRms = 11.0f + 2.4f * std::cos(dsp::kTwoPi * choLfoPhase);
                const float cL = readBufferLinear(choBufL, choWrite, choBufSize, dLms * 0.001f * sr);
                const float cR = readBufferLinear(choBufR, choWrite, choBufSize, dRms * 0.001f * sr);
                choWrite = (choWrite + 1) % choBufSize;

                const float choWet = std::clamp(0.28f + 0.22f * smSwell, 0.0f, 0.6f);
                L = L * (1.0f - choWet * 0.45f) + cL * choWet;
                R = R * (1.0f - choWet * 0.45f) + cR * choWet;
            }

            // --- Stage 3: True Stereo Double-Tracker (phase-locked LR4) ---
            dblLfoPhase += 0.35f / sr;
            if (dblLfoPhase >= 1.0f)
                dblLfoPhase -= 1.0f;

            const float effDouble = std::clamp(smDouble * (0.50f + 0.75f * smSwell), 0.0f, 1.0f);
            const float srcMono = 0.5f * (L + R);
            dblBufR[static_cast<size_t>(dblWrite)] = dsp::flushDenormal(srcMono);

            if (effDouble > 0.005f)
            {
                const float modMs = 13.5f + 1.8f * std::sin(dsp::kTwoPi * dblLfoPhase);
                const float dSamples = std::clamp(modMs * 0.001f * sr, 8.0f, static_cast<float>(dblBufSize - 4));
                float dR = readBufferLinear(dblBufR, dblWrite, dblBufSize, dSamples);
                float dL = srcMono;

                dL = tiltHighL.processMono(tiltLowL.processMono(dL));
                dR = tiltHighR.processMono(tiltLowR.processMono(dR));

                L = L * (1.0f - effDouble * 0.55f) + dL * (effDouble * 0.65f);
                R = R * (1.0f - effDouble * 0.55f) + dR * (effDouble * 0.65f);
            }
            dblWrite = (dblWrite + 1) % dblBufSize;

            // Phase-locked LR4 Mid/Side width + subtle Side Air Space
            const float dynWidthDb = baseWidthDb + (smSwell - 0.35f) * 2.5f;
            const float sideAirDb = (p.genreMode == 0 ? 0.8f : 1.0f) * smSwell;
            midSide.processSample(L, R, dynWidthDb, 95.0f, 0.0f, 0.0f, sideAirDb);

            // --- Stage 4: Tempo-Synced Ping-Pong Delay & Space/Shimmer ---
            if (smDelayMix > 0.002f)
            {
                const float dScale = (p.genreMode == 2)
                    ? (0.75f + 0.45f * smSwell)
                    : (0.55f + 0.45f * smSwell);
                delay.processSample(L, R, std::min(1.0f, smDelayMix * dScale), delayFb, p.delaySync, p.bpm);
            }

            if (smSpaceMix > 0.002f)
            {
                const float sScale = (p.genreMode == 2)
                    ? (0.70f + 0.45f * smSwell)
                    : (0.55f + 0.45f * smSwell);
                const float effShim = (p.genreMode == 2)
                    ? std::min(1.0f, smShimmer * (0.65f + 0.55f * smSwell))
                    : (smShimmer * 0.35f);
                reverb.processSample(L, R, std::min(1.0f, smSpaceMix * sScale), revDecay, effShim);
            }

            // --- Stage 5: Auto Gain-Match & Peak Guard (-1.0 dBFS) ---
            const float inPow  = 0.5f * (dryL * dryL + dryR * dryR);
            const float outPow = 0.5f * (L * L + R * R);
            if (p.autoGain)
            {
                if (inPow > 3.16e-5f) // above -45 dBFS
                {
                    inRmsSq  += (inPow  - inRmsSq)  * rmsCoef;
                    outRmsSq += (outPow - outRmsSq) * rmsCoef;
                    const float target = std::clamp(std::sqrt(inRmsSq / (outRmsSq + 1.0e-12f)), 0.25f, 2.2f);
                    autoGainLin += (target - autoGainLin) * agSmooth;
                }
            }
            else
            {
                autoGainLin += (1.0f - autoGainLin) * agSmooth;
            }
            L *= autoGainLin;
            R *= autoGainLin;

            if (p.peakGuard)
            {
                L = dsp::SoftClipGuard::process(L, 0.89125094f);
                R = dsp::SoftClipGuard::process(R, 0.89125094f);
            }

            const float outL = dryL * (1.0f - p.mix) + L * p.mix;
            const float outR = dryR * (1.0f - p.mix) + R * p.mix;
            chL[i] = outL;
            chR[i] = outR;
            peakOut = std::max(peakOut, std::max(std::abs(outL), std::abs(outR)));
        }

        meters.outPeakDb = linToDb(peakOut);
        meters.grDb = maxGrDb;
        meters.autoGainDb = linToDb(autoGainLin);
        return meters;
    }

private:
    static inline float linToDb(float x) noexcept
    {
        return 20.0f * std::log10(std::max(1.0e-5f, x));
    }

    static float readBufferLinear(const std::vector<float>& buf, int writePos, int bufSize, float delaySamples) noexcept
    {
        const float d = std::clamp(delaySamples, 2.0f, static_cast<float>(bufSize - 4));
        float rp = static_cast<float>(writePos) - d;
        while (rp < 0.0f)
            rp += static_cast<float>(bufSize);
        const int i0 = static_cast<int>(rp) % bufSize;
        const int i1 = (i0 + 1) % bufSize;
        const float frac = rp - std::floor(rp);
        return buf[static_cast<size_t>(i0)] * (1.0f - frac)
             + buf[static_cast<size_t>(i1)] * frac;
    }

    double sampleRate = 48000.0;

    dsp::BiquadFilter hpf;
    dsp::BiquadFilter bodyPeak;
    dsp::BiquadFilter deHarshPeak;
    dsp::BiquadFilter deFizzShelf;
    dsp::BiquadFilter sparkleFilter;

    dsp::BiquadFilter preTightHpf, preMidPush;
    dsp::BiquadFilter cabThump, cabScoop, cabBark;
    dsp::BiquadFilter cabLpf1, cabLpf2;
    dsp::BiquadFilter dcBlock1, dcBlock2;
    dsp::BiquadFilter chimeScoop, chimeBoost;

    dsp::BiquadFilter tiltLowL, tiltHighL;
    dsp::BiquadFilter tiltLowR, tiltHighR;

    std::vector<float> dblBufR;
    int dblBufSize = 0;
    int dblWrite = 0;
    float dblLfoPhase = 0.0f;

    std::vector<float> choBufL, choBufR;
    int choBufSize = 0;
    int choWrite = 0;
    float choLfoPhase = 0.0f;

    dsp::TapeSaturator saturator;
    dsp::MidSideProcessor midSide;
    dsp::PingPongDelay delay;
    dsp::FdnShimmerReverb reverb;

    float optoEnv = 0.0f;
    float preAmpEnv = 0.12f;
    float inRmsSq = 1.0e-4f;
    float outRmsSq = 1.0e-4f;
    float autoGainLin = 1.0f;

    float smSwell = 0.25f;
    float smDouble = 0.15f;
    float smWarmth = 0.25f;
    float smDelayMix = 0.0f;
    float smSpaceMix = 0.18f;
    float smShimmer = 0.0f;

    int lastGenre = -1;
    float lastHpfHz = -1.0f;
    float lastBody = -1.0f;
    float lastDeHarsh = -1.0f;
    float lastSparkle = -1.0f;
    float lastCabHz = -1.0f;
};
} // namespace aether
