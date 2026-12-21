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
    static constexpr int kMaxVoices = 24;

    void prepare(double sr)
    {
        sampleRate = (sr > 8000.0) ? sr : 48000.0;
        for (size_t i = 0; i < kMaxVoices; ++i)
        {
            voices[i] = Voice {};
            // Deterministic subtle analog pitch drift per voice
            voices[i].driftSeed = static_cast<float>(i) * 1.6180339f;
            voices[i].panSeed = -0.65f + 1.30f * (static_cast<float>(i % 7) / 6.0f);
            voices[i].keysLpf.setSampleRate(sampleRate);
            voices[i].padLpf.setSampleRate(sampleRate);
            voices[i].strLpf.setSampleRate(sampleRate);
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
        const float masterLin = std::pow(10.0f, std::clamp(p.masterGainDb, -24.0f, 12.0f) / 20.0f);

        // Pre-compute envelope coefficients once per block
        const float keysAtkCoef = msToCoef(std::max(1.5f, p.keysAttackMs), sr);
        const float keysRelCoef = msToCoef(std::max(30.0f, p.keysReleaseMs), sr);
        const float padAtkCoef  = msToCoef(std::max(40.0f, p.padAttackMs), sr);
        const float padRelCoef  = msToCoef(1100.0f, sr);
        const float strAtkMs    = (p.stringsMode == 0) ? 280.0f : p.stringsAttackMs;
        const float strRelMs    = (p.stringsMode == 0) ? 650.0f : 1900.0f;
        const float strAtkCoef  = msToCoef(std::max(30.0f, strAtkMs), sr);
        const float strRelCoef  = msToCoef(std::max(120.0f, strRelMs), sr);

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

        // Update block-rate filter targets from smoothed swell
        const float blockSwell = smoothedSwell;
        const float keysCutHz = 680.0f + blockSwell * 1650.0f;
        const float padCutHz  = 520.0f + blockSwell * 1880.0f;
        const float strCutHz  = (p.stringsMode == 0 ? 1100.0f : 1950.0f) + blockSwell * 1750.0f;

        for (auto& v : voices)
        {
            if (!v.active)
                continue;
            const float velBright = 0.55f + 0.75f * v.velocity;
            v.keysLpf.setLowPass(keysCutHz * velBright, 0.72f);
            v.padLpf.setLowPass(padCutHz, 0.80f);
            v.strLpf.setLowPass(strCutHz, 0.68f);
        }

        for (int n = 0; n < numSamples; ++n)
        {
            smoothedSwell += (swellTarget - smoothedSwell) * 0.0008f;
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
                    continue;
                }

                // Slow analog drift
                v.driftPhase += 0.35f / sr;
                if (v.driftPhase >= 1.0f) v.driftPhase -= 1.0f;
                const float drift = 1.0f + 0.0011f * std::sin(dsp::kTwoPi * (v.driftPhase + v.driftSeed));
                const float freq = v.freq * drift;
                const float inc = freq / sr;

                // --- Layer 1: KEYS ---
                if (p.keysLevel > 0.001f && v.keysEnv > 0.00005f)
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
                        v.phaseK += inc;
                        if (v.phaseK >= 1.0f) v.phaseK -= 1.0f;
                        const float ph = v.phaseK * dsp::kTwoPi;

                        if (p.keysMode == 0) // Dark Felt Piano
                        {
                            const float hammer = std::exp(-v.ageSec * 22.0f) * (0.28f * v.velocity);
                            const float body = std::sin(ph) * 0.72f
                                             + std::sin(ph * 2.0015f) * (0.22f * v.keysDecay)
                                             + std::sin(ph * 3.0040f) * (0.08f * v.keysDecay * v.keysDecay)
                                             + std::sin(ph * 4.0080f) * hammer * 0.16f;
                            vl = vr = body * (0.35f + 0.65f * v.keysDecay);
                        }
                        else if (p.keysMode == 1) // Warm Upright
                        {
                            const float body = std::sin(ph) * 0.62f
                                             + std::sin(ph * 2.001f) * 0.30f * v.keysDecay
                                             + std::sin(ph * 3.003f) * 0.16f * v.keysDecay
                                             + std::sin(ph * 4.005f) * 0.08f * v.keysDecay * v.keysDecay;
                            vl = vr = body * (0.38f + 0.62f * v.keysDecay);
                        }
                        else if (p.keysMode == 2) // Soft Rhodes
                        {
                            const float tine = std::sin(ph + std::sin(ph * 1.0f) * (0.45f * v.velocity * v.keysDecay));
                            const float bell = std::sin(ph * 7.0f) * std::exp(-v.ageSec * 11.0f) * 0.09f * v.velocity;
                            vl = vr = (tine * 0.68f + bell) * (0.45f + 0.55f * v.keysDecay);
                        }
                        else // Atmospheric Organ / Harmonium
                        {
                            const float drawbars = std::sin(ph * 0.5f) * 0.28f
                                                 + std::sin(ph) * 0.50f
                                                 + std::sin(ph * 1.498f) * 0.14f
                                                 + std::sin(ph * 2.0f) * 0.22f
                                                 + std::sin(ph * 3.0f) * 0.07f;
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
                if (p.padLevel > 0.001f && v.padEnv > 0.00005f)
                {
                    const float d1 = 1.0f - 0.0045f;
                    const float d2 = 1.0f + 0.0048f;
                    v.phaseP1 += inc * d1; if (v.phaseP1 >= 1.0f) v.phaseP1 -= 1.0f;
                    v.phaseP2 += inc * d2; if (v.phaseP2 >= 1.0f) v.phaseP2 -= 1.0f;
                    v.phaseP3 += inc * (p.padMode == 1 ? 2.0f : 0.5f);
                    if (v.phaseP3 >= 1.0f) v.phaseP3 -= 1.0f;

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
                if (p.stringsLevel > 0.001f && v.strEnv > 0.00005f)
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
                        const float incS = inc * octMult * vib;
                        v.phaseS1 += incS * 0.996f; if (v.phaseS1 >= 1.0f) v.phaseS1 -= 1.0f;
                        v.phaseS2 += incS * 1.004f; if (v.phaseS2 >= 1.0f) v.phaseS2 -= 1.0f;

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

            float mixL = kL * p.keysLevel
                       + pL * (p.padLevel * padSwellGain)
                       + sL * (p.stringsLevel * strSwellGain);
            float mixR = kR * p.keysLevel
                       + pR * (p.padLevel * padSwellGain)
                       + sR * (p.stringsLevel * strSwellGain);

            // Gentle swell dynamic arc (+3.2 dB from Verse -> Chorus)
            mixL *= dynLin;
            mixR *= dynLin;

            // Air smoothing (>5 kHz) for lead vocal clarity
            masterAirSmooth.processStereo(mixL, mixR);

            // Mid/Side Vocal Pocket + Swell stereo widening (+4.5 dB max)
            const float dynamicWidthDb = baseWidthDb + (sw - 0.35f) * 3.8f;
            midSide.processSample(mixL, mixR, dynamicWidthDb, monoMakerHz, midScoopDb, guitarDipDb);

            // Tape Warmth saturation
            saturator.processStereo(mixL, mixR, p.warmth);

            // BPM-synced Ping-Pong Delay
            delay.processSample(mixL, mixR, p.delayMix, p.delayFeedback, p.delaySync, p.bpm);

            // FDN Modulated Shimmer Reverb
            const float dynamicShimmer = std::clamp(p.shimmer * (0.45f + 0.85f * sw), 0.0f, 1.0f);
            reverb.processSample(mixL, mixR, p.reverbMix, p.reverbDecay, dynamicShimmer);

            // Master gain + Soft-Clip Peak Guard (-1.0 dBFS)
            outL[n] = dsp::SoftClipGuard::process(mixL * masterLin, 0.89125094f);
            outR[n] = dsp::SoftClipGuard::process(mixR * masterLin, 0.89125094f);
        }
    }

private:
    struct Voice
    {
        bool active = false;
        bool gate = false;
        bool sustained = false;
        int midiNote = 60;
        float freq = 261.63f;
        float velocity = 0.8f;
        uint64_t ageOrder = 0;
        float ageSec = 0.0f;

        float phaseK = 0.0f;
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
        // Reuse existing voice for same note or pick free/oldest voice
        Voice* target = nullptr;
        for (auto& v : voices)
        {
            if (v.active && v.midiNote == midiNote)
            {
                target = &v;
                break;
            }
        }
        if (target == nullptr)
        {
            for (auto& v : voices)
            {
                if (!v.active)
                {
                    target = &v;
                    break;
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
        target->midiNote = midiNote;
        target->freq = 440.0f * std::pow(2.0f, (static_cast<float>(midiNote) - 69.0f) / 12.0f);
        target->velocity = std::clamp(velocity, 0.05f, 1.0f);
        target->ageOrder = ++ageCounter;
        target->ageSec = 0.0f;
        target->keysEnv = 0.0f;
        target->keysDecay = 1.0f;
        // Natural piano string decay faster in higher registers
        const float decaySec = std::clamp(4.8f - (static_cast<float>(midiNote) - 36.0f) * 0.06f, 1.6f, 5.2f);
        target->keysNaturalDecay = std::exp(-1.0f / (decaySec * static_cast<float>(sampleRate)));
        target->padEnv = 0.0f;
        target->strEnv = 0.0f;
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
