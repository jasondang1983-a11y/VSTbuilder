#pragma once

#include "BiquadFilter.h"
#include "FdnShimmerReverb.h"
#include "HybridSampler.h"
#include "MidSideProcessor.h"
#include "PingPongDelay.h"
#include "TapeSaturator.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace aether
{
struct SynthParams
{
    float swell = 0.35f;          // 0..1
    float keysLevel = 0.85f;      // 0..1
    float padLevel = 0.50f;       // 0..1
    float stringsLevel = 0.45f;   // 0..1
    int keysMode = 0;             // 0 Felt, 1 Upright, 2 Rhodes, 3 Organ, 4 Sampler
    int padMode = 0;              // 0 Velvet Analog, 1 Airy Shimmer
    int stringsMode = 1;          // 0 Intimate Tape, 1 Wide Halo, 2 Sampler
    bool octHalo = true;
    int pocketMode = 2;           // 0 Off, 1 Ballad, 2 Pop-Rock
    float warmth = 0.35f;         // 0..1
    float width = 0.55f;          // 0..1
    float delayMix = 0.15f;       // 0..1
    int delaySync = 0;            // 0 1/16, 1 1/8, 2 dot-1/8, 3 1/4
    float delayFeedback = 0.38f;  // 0..0.85
    float reverbMix = 0.35f;      // 0..1
    float reverbDecay = 0.78f;    // 0.2..0.93
    float shimmer = 0.28f;        // 0..1
    float keysAttackMs = 12.0f;
    float keysReleaseMs = 680.0f;
    float padAttackMs = 450.0f;
    float stringsAttackMs = 1650.0f;
    float masterGainDb = 0.0f;
    double bpm = 73.0;
};

class AetherSynthEngine
{
public:
    static constexpr int kMaxVoices = 32;

    void prepare(double sr)
    {
        sampleRate = (sr > 8000.0) ? sr : 48000.0;
        for (size_t i = 0; i < kMaxVoices; ++i)
        {
            voices[i] = Voice {};
            voices[i].driftSeed = static_cast<float>(i) * 1.6180339f;
            voices[i].panSeed = -0.65f + 1.30f * (static_cast<float>(i % 7) / 6.0f);
            voices[i].keysLpf.setSampleRate(sampleRate);
            voices[i].padLpf.setSampleRate(sampleRate);
            voices[i].strLpf.setSampleRate(sampleRate);
            voices[i].keysLpf.setLowPass(lastKeysCutHz, 0.72f);
            voices[i].padLpf.setLowPass(lastPadCutHz, 0.80f);
            voices[i].strLpf.setLowPass(lastStrCutHz, 0.68f);
        }

        keysBusHpf.setSampleRate(sampleRate);
        keysBusHpf.setHighPass(65.0f, 0.70710678f);

        padBusHpf.setSampleRate(sampleRate);
        padBusHpf.setHighPass(110.0f, 0.70710678f);

        strBusHpf.setSampleRate(sampleRate);
        strBusHpf.setHighPass(240.0f, 0.70710678f);

        // Soften air above 5 kHz to leave top room for lead vocals
        masterAirSmooth.setSampleRate(sampleRate);
        masterAirSmooth.setHighShelf(5200.0f, 0.70710678f, -2.2f);

        midSide.prepare(sampleRate);
        saturator.prepare(sampleRate);
        delay.prepare(sampleRate);
        reverb.prepare(sampleRate);

        smoothedSwell = 0.35f;
        smKeysLvl = 0.80f;
        smPadLvl = 0.50f;
        smStrLvl = 0.50f;
        smMasterLin = 1.0f;
        smWarmth = 0.35f;
        smDelayMix = 0.15f;
        smReverbMix = 0.35f;

        lastKeysCutHz = 1200.0f;
        lastPadCutHz = 1000.0f;
        lastStrCutHz = 2200.0f;

        cc1ModWheel = 0.0f;
        sustainHeld = false;
        ageCounter = 0;
        resetFilters();
    }

    void resetFilters() noexcept
    {
        keysBusHpf.reset();
        padBusHpf.reset();
        strBusHpf.reset();
        masterAirSmooth.reset();
        midSide.reset();
        saturator.reset();
        delay.reset();
        reverb.reset();
    }

    void setSamplerBanks(const HybridSamplerBankManager* keysBank,
                         const HybridSamplerBankManager* stringsBank) noexcept
    {
        keysSampler = keysBank;
        stringsSampler = stringsBank;
    }

    float getModWheel() const noexcept { return cc1ModWheel; }

    void handleMidiMessage(const juce::MidiMessage& msg) noexcept
    {
        if (msg.isNoteOn())
        {
            noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
        }
        else if (msg.isNoteOff())
        {
            noteOff(msg.getNoteNumber());
        }
        else if (msg.isController())
        {
            const int cc = msg.getControllerNumber();
            const float val = static_cast<float>(msg.getControllerValue()) / 127.0f;
            if (cc == 1)
            {
                cc1ModWheel = val;
            }
            else if (cc == 64)
            {
                const bool down = msg.getControllerValue() >= 64;
                if (sustainHeld && !down)
                    releaseSustainedVoices();
                sustainHeld = down;
            }
            else if (cc == 120 || cc == 123)
            {
                allNotesOff();
            }
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            allNotesOff();
        }
    }

    void processBlock(float* outL,
                      float* outR,
                      int numSamples,
                      const SynthParams& p) noexcept
    {
        if (numSamples <= 0)
            return;

        const float sr = static_cast<float>(sampleRate);
        const float targetMasterLin = std::pow(10.0f, std::clamp(p.masterGainDb, -24.0f, 12.0f) / 20.0f);
        const float paramSmooth = 1.0f - std::exp(-1.0f / (0.010f * sr)); // ~10 ms zipper-free smoothing

        // Pre-compute envelope coefficients once per block with safe click-free minimums
        const float keysAtkCoef = msToCoef(std::max(3.0f, p.keysAttackMs), sr);
        const float keysRelCoef = msToCoef(std::max(40.0f, p.keysReleaseMs), sr);
        const float padAtkCoef  = msToCoef(std::max(8.0f, p.padAttackMs), sr);
        const float padRelCoef  = msToCoef(1100.0f, sr);
        const float strAtkMs    = (p.stringsMode == 0) ? 280.0f : p.stringsAttackMs;
        const float strRelMs    = (p.stringsMode == 0) ? 650.0f : 1900.0f;
        const float strAtkCoef  = msToCoef(std::max(8.0f, strAtkMs), sr);
        const float strRelCoef  = msToCoef(std::max(120.0f, strRelMs), sr);
        const float fastRelCoef = msToCoef(25.0f, sr); // 25 ms smooth damper crossfade on retrigger

        const SampleBank* keysBank = (keysSampler != nullptr) ? keysSampler->getActiveBank() : nullptr;
        const SampleBank* strBank  = (stringsSampler != nullptr) ? stringsSampler->getActiveBank() : nullptr;

        // Swell target blends knob + live Mod Wheel CC1
        const float swellTarget = std::clamp(p.swell + cc1ModWheel * (1.0f - p.swell * 0.5f), 0.0f, 1.0f);

        // Pocket M/S profile calibrated to the 3 reference songs
        float baseWidthDb = (p.width - 0.5f) * 6.0f;
        float monoMakerHz = 120.0f;
        float midScoopDb = 0.0f;
        float guitarDipDb = 0.0f;
        if (p.pocketMode == 1) // Ballad
        {
            baseWidthDb += 0.6f;
            monoMakerHz = 110.0f;
            midScoopDb = -1.8f;
            guitarDipDb = 0.0f;
        }
        else if (p.pocketMode == 2) // Pop-Rock
        {
            baseWidthDb += 1.6f;
            monoMakerHz = 140.0f;
            midScoopDb = -2.6f;
            guitarDipDb = -2.2f;
        }

        // Smooth block-rate filter targets from smoothed swell (avoids sudden jumps)
        const float targetKeysCutHz = 680.0f + smoothedSwell * 1650.0f;
        const float targetPadCutHz  = 520.0f + smoothedSwell * 1880.0f;
        const float targetStrCutHz  = (p.stringsMode == 0 ? 1100.0f : 1950.0f) + smoothedSwell * 1750.0f;
        lastKeysCutHz += (targetKeysCutHz - lastKeysCutHz) * 0.25f;
        lastPadCutHz  += (targetPadCutHz  - lastPadCutHz)  * 0.25f;
        lastStrCutHz  += (targetStrCutHz  - lastStrCutHz)  * 0.25f;

        for (auto& v : voices)
        {
            if (!v.active)
                continue;
            const float velBright = 0.55f + 0.75f * v.velocity;
            v.keysLpf.setLowPass(lastKeysCutHz * velBright, 0.72f);
            v.padLpf.setLowPass(lastPadCutHz, 0.80f);
            v.strLpf.setLowPass(lastStrCutHz, 0.68f);
        }

        for (int n = 0; n < numSamples; ++n)
        {
            smoothedSwell += (swellTarget     - smoothedSwell) * 0.0008f;
            smKeysLvl     += (p.keysLevel     - smKeysLvl)     * paramSmooth;
            smPadLvl      += (p.padLevel      - smPadLvl)      * paramSmooth;
            smStrLvl      += (p.stringsLevel  - smStrLvl)      * paramSmooth;
            smMasterLin   += (targetMasterLin - smMasterLin)   * paramSmooth;
            smWarmth      += (p.warmth        - smWarmth)      * paramSmooth;
            smDelayMix    += (p.delayMix      - smDelayMix)    * paramSmooth;
            smReverbMix   += (p.reverbMix     - smReverbMix)   * paramSmooth;

            const float sw = smoothedSwell;

            // Dynamic swell curves derived from Verse -> Chorus analysis
            const float padSwellGain = 0.28f + 0.72f * sw;
            const float strSwellGain = 0.14f + 0.86f * (sw * sw * 0.7f + sw * 0.3f);
            const float dynDb = sw * 3.2f;
            const float dynLin = std::pow(10.0f, dynDb / 20.0f);

            float kL = 0.0f, kR = 0.0f;
            float pL = 0.0f, pR = 0.0f;
            float sL = 0.0f, sR = 0.0f;

            for (auto& v : voices)
            {
                if (!v.active)
                    continue;

                // Advance envelopes
                if (v.gate)
                {
                    v.keysEnv += (1.0f - v.keysEnv) * keysAtkCoef;
                    v.keysDecay *= v.keysNaturalDecay;
                    v.padEnv  += (1.0f - v.padEnv)  * padAtkCoef;
                    v.strEnv  += (1.0f - v.strEnv)  * strAtkCoef;
                }
                else if (v.fastRelease)
                {
                    // Smooth 25 ms damper crossfade when retriggered or voice-stolen
                    v.keysEnv *= (1.0f - fastRelCoef);
                    v.padEnv  *= (1.0f - fastRelCoef);
                    v.strEnv  *= (1.0f - fastRelCoef);
                }
                else
                {
                    v.keysEnv *= (1.0f - keysRelCoef);
                    v.padEnv  *= (1.0f - padRelCoef);
                    v.strEnv  *= (1.0f - strRelCoef);
                }

                // Kill voice when all layers fade below -90 dB
                if (!v.gate && v.keysEnv < 0.00004f && v.padEnv < 0.00004f && v.strEnv < 0.00004f)
                {
                    v.active = false;
                    v.fastRelease = false;
                    continue;
                }

                // Slow analog drift
                v.driftPhase += 0.35f / sr;
                if (v.driftPhase >= 1.0f) v.driftPhase -= 1.0f;
                const float drift = 1.0f + 0.0011f * std::sin(dsp::kTwoPi * (v.driftPhase + v.driftSeed));
                const float freq = v.freq * drift;
                const float inc = std::min(freq / sr, 0.45f);

                // --- Layer 1: KEYS (independent continuous phase per partial = 0 wrap click!) ---
                if (smKeysLvl > 0.001f && v.keysEnv > 0.00005f)
                {
                    float vl = 0.0f, vr = 0.0f;
                    if (p.keysMode == 4 && keysBank != nullptr)
                    {
                        if (v.keysZone != nullptr)
                        {
                            SampleBank::sampleLinear(*v.keysZone, v.keysSamplePos, vl, vr);
                            v.keysSamplePos += v.keysSampleRateRatio;
                        }
                    }
                    else
                    {
                        if (p.keysMode == 0) // Dark Felt Piano
                        {
                            advancePhase(v.phaseK[0], inc * 1.0f);
                            advancePhase(v.phaseK[1], inc * 2.0015f);
                            advancePhase(v.phaseK[2], inc * 3.0040f);
                            advancePhase(v.phaseK[3], inc * 4.0080f);
                            const float hammer = std::exp(-v.ageSec * 22.0f) * (0.28f * v.velocity);
                            const float body = std::sin(v.phaseK[0] * dsp::kTwoPi) * 0.72f
                                             + std::sin(v.phaseK[1] * dsp::kTwoPi) * (0.22f * v.keysDecay)
                                             + std::sin(v.phaseK[2] * dsp::kTwoPi) * (0.08f * v.keysDecay * v.keysDecay)
                                             + std::sin(v.phaseK[3] * dsp::kTwoPi) * hammer * 0.16f;
                            vl = vr = body * (0.35f + 0.65f * v.keysDecay);
                        }
                        else if (p.keysMode == 1) // Warm Upright
                        {
                            advancePhase(v.phaseK[0], inc * 1.0f);
                            advancePhase(v.phaseK[1], inc * 2.0010f);
                            advancePhase(v.phaseK[2], inc * 3.0030f);
                            advancePhase(v.phaseK[3], inc * 4.0050f);
                            const float body = std::sin(v.phaseK[0] * dsp::kTwoPi) * 0.62f
                                             + std::sin(v.phaseK[1] * dsp::kTwoPi) * (0.30f * v.keysDecay)
                                             + std::sin(v.phaseK[2] * dsp::kTwoPi) * (0.16f * v.keysDecay)
                                             + std::sin(v.phaseK[3] * dsp::kTwoPi) * (0.08f * v.keysDecay * v.keysDecay);
                            vl = vr = body * (0.38f + 0.62f * v.keysDecay);
                        }
                        else if (p.keysMode == 2) // Soft Rhodes
                        {
                            advancePhase(v.phaseK[0], inc * 1.0f);
                            advancePhase(v.phaseK[4], inc * 7.0f);
                            const float ph0 = v.phaseK[0] * dsp::kTwoPi;
                            const float tine = std::sin(ph0 + std::sin(ph0) * (0.45f * v.velocity * v.keysDecay));
                            const float bell = std::sin(v.phaseK[4] * dsp::kTwoPi) * std::exp(-v.ageSec * 11.0f) * 0.09f * v.velocity;
                            vl = vr = (tine * 0.68f + bell) * (0.45f + 0.55f * v.keysDecay);
                        }
                        else // Atmospheric Organ / Harmonium
                        {
                            advancePhase(v.phaseK[0], inc * 1.0f);
                            advancePhase(v.phaseK[1], inc * 0.5f);
                            advancePhase(v.phaseK[2], inc * 1.498f);
                            advancePhase(v.phaseK[3], inc * 2.0f);
                            advancePhase(v.phaseK[4], inc * 3.0f);
                            const float drawbars = std::sin(v.phaseK[1] * dsp::kTwoPi) * 0.28f
                                                 + std::sin(v.phaseK[0] * dsp::kTwoPi) * 0.50f
                                                 + std::sin(v.phaseK[2] * dsp::kTwoPi) * 0.14f
                                                 + std::sin(v.phaseK[3] * dsp::kTwoPi) * 0.22f
                                                 + std::sin(v.phaseK[4] * dsp::kTwoPi) * 0.07f;
                            vl = vr = drawbars * 0.85f;
                        }
                    }

                    v.keysLpf.processStereo(vl, vr);
                    const float pan = 0.5f + (static_cast<float>(v.midiNote - 60) * 0.012f);
                    const float pC = std::clamp(pan, 0.2f, 0.8f);
                    const float amp = v.keysEnv * v.velocity * 0.26f;
                    kL += vl * amp * (1.0f - pC * 0.45f);
                    kR += vr * amp * (0.55f + pC * 0.45f);
                }

                // --- Layer 2: AMBIENT PAD ---
                if (smPadLvl > 0.001f && v.padEnv > 0.00005f)
                {
                    const float d1 = 1.0f - 0.0045f;
                    const float d2 = 1.0f + 0.0048f;
                    advancePhase(v.phaseP1, inc * d1);
                    advancePhase(v.phaseP2, inc * d2);
                    advancePhase(v.phaseP3, inc * (p.padMode == 1 ? 2.0f : 0.5f));

                    const float s1 = polyBlepSaw(v.phaseP1, inc * d1);
                    const float s2 = polyBlepSaw(v.phaseP2, inc * d2);
                    const float s3 = (p.padMode == 1)
                        ? std::sin(v.phaseP3 * dsp::kTwoPi) * 0.45f
                        : (2.0f * std::abs(2.0f * v.phaseP3 - 1.0f) - 1.0f) * 0.42f;

                    float pl = (s1 * 0.62f + s2 * 0.28f + s3 * 0.45f) * 0.42f;
                    float pr = (s2 * 0.62f + s1 * 0.28f + s3 * 0.45f) * 0.42f;
                    v.padLpf.processStereo(pl, pr);

                    const float amp = v.padEnv * (0.35f + 0.65f * v.velocity) * 0.22f;
                    pL += pl * amp;
                    pR += pr * amp;
                }

                // --- Layer 3: HALO STRINGS ---
                if (smStrLvl > 0.001f && v.strEnv > 0.00005f)
                {
                    float sl = 0.0f, srOut = 0.0f;
                    if (p.stringsMode == 2 && strBank != nullptr)
                    {
                        if (v.strZone != nullptr)
                        {
                            SampleBank::sampleLinear(*v.strZone, v.strSamplePos, sl, srOut);
                            v.strSamplePos += v.strSampleRateRatio;
                        }
                    }
                    else
                    {
                        const float octMult = p.octHalo ? 2.0f : 1.0f;
                        const float vib = 1.0f + 0.0032f * std::sin(dsp::kTwoPi * (v.driftPhase * 14.0f + v.driftSeed));
                        const float incS = std::min(inc * octMult * vib, 0.42f);
                        advancePhase(v.phaseS1, incS * 0.996f);
                        advancePhase(v.phaseS2, incS * 1.004f);

                        // Warm bowed ensemble texture using soft odd-even saw pair
                        const float b1 = polyBlepSaw(v.phaseS1, incS * 0.996f) * 0.55f
                                       + std::sin(v.phaseS1 * dsp::kTwoPi) * 0.45f;
                        const float b2 = polyBlepSaw(v.phaseS2, incS * 1.004f) * 0.55f
                                       + std::sin(v.phaseS2 * dsp::kTwoPi) * 0.45f;

                        if (p.stringsMode == 1) // Wide Halo bias (strong Side image)
                        {
                            sl = (b1 * 0.78f - b2 * 0.25f) * 0.52f;
                            srOut = (b2 * 0.78f - b1 * 0.25f) * 0.52f;
                        }
                        else // Intimate Tape Strings
                        {
                            sl = (b1 * 0.65f + b2 * 0.20f) * 0.46f;
                            srOut = (b2 * 0.65f + b1 * 0.20f) * 0.46f;
                        }
                    }

                    v.strLpf.processStereo(sl, srOut);
                    const float amp = v.strEnv * (0.4f + 0.6f * v.velocity) * 0.22f;
                    sL += sl * amp;
                    sR += srOut * amp;
                }

                v.ageSec += 1.0f / sr;
            }

            // Bus sub-cut filters
            keysBusHpf.processStereo(kL, kR);
            padBusHpf.processStereo(pL, pR);
            strBusHpf.processStereo(sL, sR);

            float mixL = kL * smKeysLvl
                       + pL * (smPadLvl * padSwellGain)
                       + sL * (smStrLvl * strSwellGain);
            float mixR = kR * smKeysLvl
                       + pR * (smPadLvl * padSwellGain)
                       + sR * (smStrLvl * strSwellGain);

            // Gentle swell dynamic arc (+3.2 dB from Verse -> Chorus)
            mixL *= dynLin;
            mixR *= dynLin;

            // Air smoothing (>5 kHz) for lead vocal clarity
            masterAirSmooth.processStereo(mixL, mixR);

            // Phase-locked LR4 Mid/Side Vocal Pocket + Swell stereo widening (+4.5 dB max)
            const float dynamicWidthDb = baseWidthDb + (sw - 0.35f) * 3.8f;
            midSide.processSample(mixL, mixR, dynamicWidthDb, monoMakerHz, midScoopDb, guitarDipDb);

            // Tape Warmth saturation
            saturator.processStereo(mixL, mixR, smWarmth);

            // BPM-synced Ping-Pong Delay
            delay.processSample(mixL, mixR, smDelayMix, p.delayFeedback, p.delaySync, p.bpm);

            // FDN Modulated Shimmer Reverb
            const float dynamicShimmer = std::clamp(p.shimmer * (0.45f + 0.85f * sw), 0.0f, 1.0f);
            reverb.processSample(mixL, mixR, smReverbMix, p.reverbDecay, dynamicShimmer);

            // Master gain + Soft-Clip Peak Guard (-1.0 dBFS)
            outL[n] = dsp::SoftClipGuard::process(mixL * smMasterLin, 0.89125094f);
            outR[n] = dsp::SoftClipGuard::process(mixR * smMasterLin, 0.89125094f);
        }
    }

private:
    struct Voice
    {
        bool active = false;
        bool gate = false;
        bool sustained = false;
        bool fastRelease = false;
        int midiNote = 60;
        float freq = 261.63f;
        float velocity = 0.8f;
        uint64_t ageOrder = 0;
        float ageSec = 0.0f;

        std::array<float, 5> phaseK {};
        float phaseP1 = 0.0f;
        float phaseP2 = 0.0f;
        float phaseP3 = 0.0f;
        float phaseS1 = 0.0f;
        float phaseS2 = 0.0f;
        float driftPhase = 0.0f;
        float driftSeed = 0.0f;
        float panSeed = 0.0f;

        float keysEnv = 0.0f;
        float keysDecay = 1.0f;
        float keysNaturalDecay = 0.99995f;
        float padEnv = 0.0f;
        float strEnv = 0.0f;

        const SampleZone* keysZone = nullptr;
        double keysSamplePos = 0.0;
        double keysSampleRateRatio = 1.0;

        const SampleZone* strZone = nullptr;
        double strSamplePos = 0.0;
        double strSampleRateRatio = 1.0;

        dsp::BiquadFilter keysLpf;
        dsp::BiquadFilter padLpf;
        dsp::BiquadFilter strLpf;
    };

    static inline void advancePhase(float& phase, float inc) noexcept
    {
        phase += std::clamp(inc, 0.0f, 0.49f);
        if (phase >= 1.0f)
            phase -= 1.0f;
    }

    static inline float msToCoef(float ms, float sr) noexcept
    {
        const float samples = std::max(1.0f, ms * 0.001f * sr);
        return 1.0f - std::exp(-4.6f / samples);
    }

    static inline float polyBlep(float t, float dt) noexcept
    {
        if (t < dt)
        {
            t /= dt;
            return t + t - t * t - 1.0f;
        }
        if (t > 1.0f - dt)
        {
            t = (t - 1.0f) / dt;
            return t * t + t + t + 1.0f;
        }
        return 0.0f;
    }

    static inline float polyBlepSaw(float phase, float dt) noexcept
    {
        return (2.0f * phase - 1.0f) - polyBlep(phase, std::max(1.0e-5f, dt));
    }

    void noteOn(int midiNote, float velocity) noexcept
    {
        // 1. Gently damp any already-active voice on the same MIDI note (25 ms crossfade, ZERO click!)
        for (auto& v : voices)
        {
            if (v.active && v.midiNote == midiNote)
            {
                v.gate = false;
                v.sustained = false;
                v.fastRelease = true;
            }
        }

        // 2. Always prefer a genuinely free (silent) voice
        Voice* target = nullptr;
        for (auto& v : voices)
        {
            if (!v.active)
            {
                target = &v;
                break;
            }
        }

        // 3. If all 32 voices are busy, steal the quietest releasing voice (or oldest active voice)
        if (target == nullptr)
        {
            float bestEnergy = 1.0e9f;
            for (auto& v : voices)
            {
                if (!v.gate)
                {
                    const float e = v.keysEnv + v.padEnv + v.strEnv;
                    if (e < bestEnergy)
                    {
                        bestEnergy = e;
                        target = &v;
                    }
                }
            }
        }
        if (target == nullptr)
        {
            target = &voices[0];
            for (auto& v : voices)
            {
                if (v.ageOrder < target->ageOrder)
                    target = &v;
            }
        }

        target->active = true;
        target->gate = true;
        target->sustained = false;
        target->fastRelease = false;
        target->midiNote = midiNote;
        target->freq = 440.0f * std::pow(2.0f, (static_cast<float>(midiNote) - 69.0f) / 12.0f);
        target->velocity = std::clamp(velocity, 0.05f, 1.0f);
        target->ageOrder = ++ageCounter;
        target->ageSec = 0.0f;

        // Clean zero-crossing start on all independent phases
        target->phaseK.fill(0.0f);
        target->phaseP1 = 0.0f;
        target->phaseP2 = 0.0f;
        target->phaseP3 = 0.0f;
        target->phaseS1 = 0.0f;
        target->phaseS2 = 0.0f;

        target->keysEnv = 0.0f;
        target->keysDecay = 1.0f;
        const float decaySec = std::clamp(4.8f - (static_cast<float>(midiNote) - 36.0f) * 0.06f, 1.6f, 5.2f);
        target->keysNaturalDecay = std::exp(-1.0f / (decaySec * static_cast<float>(sampleRate)));
        target->padEnv = 0.0f;
        target->strEnv = 0.0f;

        // Immediately initialize LPFs on the new voice so sample #0 is warmly filtered
        const float velBright = 0.55f + 0.75f * target->velocity;
        target->keysLpf.setLowPass(lastKeysCutHz * velBright, 0.72f);
        target->padLpf.setLowPass(lastPadCutHz, 0.80f);
        target->strLpf.setLowPass(lastStrCutHz, 0.68f);
        target->keysLpf.reset();
        target->padLpf.reset();
        target->strLpf.reset();

        target->keysZone = nullptr;
        target->keysSamplePos = 0.0;
        if (keysSampler != nullptr)
        {
            if (const auto* bank = keysSampler->getActiveBank())
            {
                if (const auto* z = bank->findZoneForNote(midiNote))
                {
                    target->keysZone = z;
                    const double pitchRatio = std::pow(2.0, static_cast<double>(midiNote - z->rootNote) / 12.0);
                    target->keysSampleRateRatio = pitchRatio * (z->sampleRate / sampleRate);
                }
            }
        }

        target->strZone = nullptr;
        target->strSamplePos = 0.0;
        if (stringsSampler != nullptr)
        {
            if (const auto* bank = stringsSampler->getActiveBank())
            {
                if (const auto* z = bank->findZoneForNote(midiNote))
                {
                    target->strZone = z;
                    const double pitchRatio = std::pow(2.0, static_cast<double>(midiNote - z->rootNote) / 12.0);
                    target->strSampleRateRatio = pitchRatio * (z->sampleRate / sampleRate);
                }
            }
        }
    }

    void noteOff(int midiNote) noexcept
    {
        for (auto& v : voices)
        {
            if (v.active && v.midiNote == midiNote && v.gate)
            {
                if (sustainHeld)
                    v.sustained = true;
                else
                    v.gate = false;
            }
        }
    }

    void releaseSustainedVoices() noexcept
    {
        for (auto& v : voices)
        {
            if (v.active && v.sustained)
            {
                v.sustained = false;
                v.gate = false;
            }
        }
    }

    void allNotesOff() noexcept
    {
        sustainHeld = false;
        for (auto& v : voices)
        {
            v.gate = false;
            v.sustained = false;
        }
    }

    double sampleRate = 48000.0;
    std::array<Voice, kMaxVoices> voices;
    uint64_t ageCounter = 0;
    bool sustainHeld = false;
    float smoothedSwell = 0.35f;
    float smKeysLvl = 0.80f;
    float smPadLvl = 0.50f;
    float smStrLvl = 0.50f;
    float smMasterLin = 1.0f;
    float smWarmth = 0.35f;
    float smDelayMix = 0.15f;
    float smReverbMix = 0.35f;
    float lastKeysCutHz = 1200.0f;
    float lastPadCutHz = 1000.0f;
    float lastStrCutHz = 2200.0f;
    float cc1ModWheel = 0.0f;

    const HybridSamplerBankManager* keysSampler = nullptr;
    const HybridSamplerBankManager* stringsSampler = nullptr;

    dsp::BiquadFilter keysBusHpf;
    dsp::BiquadFilter padBusHpf;
    dsp::BiquadFilter strBusHpf;
    dsp::BiquadFilter masterAirSmooth;
    dsp::MidSideProcessor midSide;
    dsp::TapeSaturator saturator;
    dsp::PingPongDelay delay;
    dsp::FdnShimmerReverb reverb;
};
} // namespace aether
