#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace
{
struct ProfileDef
{
    const char* name;
    float inputTrimDb;
    bool peakGuard;
    float lowClean;
    float hpfHz;
    float deFizz;
    float clarity;
    float reWarm;
    float widthRestoreDb;
    float monoMakerHz;
    float vocalPocket;
    int sidechainMode; // 0 Off, 1 Static Mid, 2 Vocal Sidechain
};

// Calibrated directly from Null Test measurements (Sum of Stems vs song.wav)
constexpr ProfileDef kProfiles[] = {
    // 01: Full Stem Bus Null-Test fix (fixes +0.8..+1.4dB low/high bloat, restores ~1.8dB S/M width, guards clipping)
    { "01. Full Stem Bus (Null-Test Fix)", -1.0f, true,  0.55f,  28.0f, 0.55f, 0.45f, 0.18f,  1.8f, 120.0f, 0.45f, 2 },
    // 02: Guitar Stem (Pop-Rock wide ambient)
    { "02. Guitar Stem (Pop-Rock)",        -0.5f, true,  0.48f, 110.0f, 0.65f, 0.40f, 0.28f,  2.2f, 150.0f, 0.55f, 1 },
    // 03: Keyboard Stem (Warm Felt)
    { "03. Keyboard Stem (Warm Felt)",      0.0f, true,  0.35f,  70.0f, 0.70f, 0.15f, 0.25f,  0.8f, 115.0f, 0.40f, 1 },
    // 04: Strings / Synth Halo
    { "04. Strings / Synth Halo",           0.0f, true,  0.60f, 210.0f, 0.60f, 0.35f, 0.20f,  2.6f, 220.0f, 0.55f, 2 },
    // 05: Drums & Bass Glue
    { "05. Drums & Bass Glue",             -0.8f, true,  0.25f,  28.0f, 0.40f, 0.25f, 0.30f,  0.6f, 110.0f, 0.20f, 0 },
    // 06: Clean / Neutral
    { "06. Clean / Bypass",                 0.0f, false, 0.00f,  20.0f, 0.00f, 0.00f, 0.00f,  0.0f,  60.0f, 0.00f, 0 },
};

constexpr int kNumProfiles = static_cast<int>(sizeof(kProfiles) / sizeof(kProfiles[0]));

inline float linToDb(float x) noexcept
{
    return 20.0f * std::log10(std::max(1.0e-5f, x));
}
} // namespace

SunoStemPolishAudioProcessor::SunoStemPolishAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withInput("Vocal Sidechain", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "SunoStemPolishState", createParameterLayout())
{
    applyProfile(0);
}

juce::AudioProcessorValueTreeState::ParameterLayout SunoStemPolishAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("inputTrim", 1), "Input Trim dB", -6.0f, 6.0f, -1.0f));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("peakGuard", 1), "Peak Guard (-1 dBFS)", true));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("lowClean", 1), "Low/LMid Clean", 0.0f, 1.0f, 0.55f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("hpfHz", 1), "HPF Hz", 20.0f, 250.0f, 28.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("deFizz", 1), "AI De-Fizz (10-18k)", 0.0f, 1.0f, 0.55f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("clarity", 1), "Clarity (1-4k)", 0.0f, 1.0f, 0.45f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("reWarm", 1), "Analog Re-Warm", 0.0f, 1.0f, 0.18f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("widthRestore", 1), "Width Restore dB", -3.0f, 4.0f, 1.8f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("monoMakerHz", 1), "Mono-Maker Hz", 60.0f, 250.0f, 120.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("vocalPocket", 1), "Vocal Pocket", 0.0f, 1.0f, 0.45f));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("sidechainMode", 1), "Pocket Mode",
        juce::StringArray { "Off", "Static Mid", "Vocal Sidechain" }, 2));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("mix", 1), "Mix", 0.0f, 1.0f, 1.0f));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("bypass", 1), "Bypass", false));

    return { p.begin(), p.end() };
}

void SunoStemPolishAudioProcessor::prepareToPlay(double sr, int)
{
    sampleRate = (sr > 8000.0) ? sr : 48000.0;
    hpfFilter.setSampleRate(sampleRate);
    lowCleanShelf.setSampleRate(sampleRate);
    deFizzShelf.setSampleRate(sampleRate);
    deRingPeak.setSampleRate(sampleRate);
    clarityPeak.setSampleRate(sampleRate);
    dynamicMidPocket.setSampleRate(sampleRate);
    midSide.prepare(sampleRate);
    saturator.prepare(sampleRate);

    hpfFilter.reset();
    lowCleanShelf.reset();
    deFizzShelf.reset();
    deRingPeak.reset();
    clarityPeak.reset();
    dynamicMidPocket.reset();

    scEnv = 0.0f;
    fizzEnv = 0.0f;
    lastHpfHz = -1.0f;
    lastLowClean = -1.0f;
    lastDeFizz = -1.0f;
    lastClarity = -1.0f;
    lastMidScoopDb = 0.0f;
}

void SunoStemPolishAudioProcessor::releaseResources()
{
    hpfFilter.reset();
    lowCleanShelf.reset();
    deFizzShelf.reset();
    deRingPeak.reset();
    clarityPeak.reset();
    dynamicMidPocket.reset();
    midSide.reset();
    saturator.reset();
}

bool SunoStemPolishAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto& sc = layouts.inputBuses[1];
        if (!sc.isDisabled()
            && sc != juce::AudioChannelSet::mono()
            && sc != juce::AudioChannelSet::stereo())
        {
            return false;
        }
    }
    return true;
}

void SunoStemPolishAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    auto mainBus = getBusBuffer(buffer, true, 0);
    if (mainBus.getNumChannels() < 2)
        return;

    const bool hasSidechain = (getBusCount(true) > 1 && getBus(true, 1) != nullptr && getBus(true, 1)->isEnabled());
    juce::AudioBuffer<float> scBus;
    if (hasSidechain)
        scBus = getBusBuffer(buffer, true, 1);

    float* chL = mainBus.getWritePointer(0);
    float* chR = mainBus.getWritePointer(1);

    const float inputTrimDb  = apvts.getRawParameterValue("inputTrim")->load();
    const bool peakGuardOn   = apvts.getRawParameterValue("peakGuard")->load() > 0.5f;
    const float lowClean     = apvts.getRawParameterValue("lowClean")->load();
    const float hpfHz        = apvts.getRawParameterValue("hpfHz")->load();
    const float deFizz       = apvts.getRawParameterValue("deFizz")->load();
    const float clarity      = apvts.getRawParameterValue("clarity")->load();
    const float reWarm       = apvts.getRawParameterValue("reWarm")->load();
    const float widthDb      = apvts.getRawParameterValue("widthRestore")->load();
    const float monoMakerHz  = apvts.getRawParameterValue("monoMakerHz")->load();
    const float vocalPocket  = apvts.getRawParameterValue("vocalPocket")->load();
    const int scMode         = static_cast<int>(apvts.getRawParameterValue("sidechainMode")->load());
    const float mix          = apvts.getRawParameterValue("mix")->load();
    const bool bypassed      = apvts.getRawParameterValue("bypass")->load() > 0.5f;

    // Input metering
    float peakIn = 0.0f;
    for (int i = 0; i < numSamples; ++i)
        peakIn = std::max(peakIn, std::max(std::abs(chL[i]), std::abs(chR[i])));
    inPeakDb.store(linToDb(peakIn), std::memory_order_relaxed);

    if (bypassed || mix <= 0.0001f)
    {
        outPeakDb.store(linToDb(peakIn), std::memory_order_relaxed);
        scDuckDb.store(0.0f, std::memory_order_relaxed);
        return;
    }

    // Update block-rate surgical restoration EQ filters
    if (std::abs(hpfHz - lastHpfHz) > 0.5f)
    {
        lastHpfHz = hpfHz;
        hpfFilter.setHighPass(hpfHz, 0.70710678f);
    }
    if (std::abs(lowClean - lastLowClean) > 0.005f)
    {
        lastLowClean = lowClean;
        // Targets measured +0.9..+1.4 dB Sub/LMid stem bloat
        lowCleanShelf.setLowShelf(320.0f, 0.65f, -lowClean * 2.4f);
    }
    if (std::abs(deFizz - lastDeFizz) > 0.005f)
    {
        lastDeFizz = deFizz;
        // Targets measured +0.7..+1.4 dB 10-18 kHz AI separation fizz
        deFizzShelf.setHighShelf(9500.0f, 0.70710678f, -deFizz * 3.0f);
        deRingPeak.setPeak(11500.0f, 1.4f, -deFizz * 1.8f);
    }
    if (std::abs(clarity - lastClarity) > 0.005f)
    {
        lastClarity = clarity;
        clarityPeak.setPeak(2200.0f, 0.85f, clarity * 1.4f);
    }

    const float trimLin = std::pow(10.0f, inputTrimDb / 20.0f);
    const float scAtk = 1.0f - std::exp(-1.0f / static_cast<float>(sampleRate * 0.008));
    const float scRel = 1.0f - std::exp(-1.0f / static_cast<float>(sampleRate * 0.140));

    const float* scL = (hasSidechain && scBus.getNumChannels() >= 1) ? scBus.getReadPointer(0) : nullptr;
    const float* scR = (hasSidechain && scBus.getNumChannels() >= 2) ? scBus.getReadPointer(1) : scL;

    float peakOut = 0.0f;
    float maxDuckDb = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float dryL = chL[i];
        const float dryR = chR[i];

        float L = dryL * trimLin;
        float R = dryR * trimLin;

        // 1. Surgical cleanup EQ (zero added reverb/delay)
        if (lastHpfHz > 20.5f)
            hpfFilter.processStereo(L, R);
        if (lowClean > 0.005f)
            lowCleanShelf.processStereo(L, R);
        if (deFizz > 0.005f)
        {
            deFizzShelf.processStereo(L, R);
            deRingPeak.processStereo(L, R);
        }
        if (clarity > 0.005f)
            clarityPeak.processStereo(L, R);

        // 2. Subtle harmonic fill for hollowed stem mids
        if (reWarm > 0.005f)
            saturator.processStereo(L, R, reWarm * 0.45f);

        // 3. Stereo width restoration + Mono-Maker
        midSide.processSample(L, R, widthDb, monoMakerHz, 0.0f, 0.0f);

        // 4. Vocal Pocket (Static Mid OR Sidechain Dynamic Mid from real lead vocal)
        float midScoopDb = 0.0f;
        if (scMode == 1 && vocalPocket > 0.005f)
        {
            midScoopDb = -vocalPocket * 3.0f;
        }
        else if (scMode == 2 && vocalPocket > 0.005f && scL != nullptr)
        {
            const float sv = 0.5f * (std::abs(scL[i]) + std::abs(scR[i]));
            const float coef = (sv > scEnv) ? scAtk : scRel;
            scEnv += (sv - scEnv) * coef;
            // Smooth duck response once vocal crosses ~-34 dBFS (0.02)
            const float active = std::clamp((scEnv - 0.018f) * 5.2f, 0.0f, 1.0f);
            midScoopDb = -active * vocalPocket * 4.5f;
        }
        else
        {
            scEnv *= (1.0f - scRel);
        }

        if (std::abs(midScoopDb - lastMidScoopDb) > 0.08f)
        {
            lastMidScoopDb = midScoopDb;
            dynamicMidPocket.setPeak(900.0f, 0.85f, lastMidScoopDb);
        }
        if (std::abs(lastMidScoopDb) > 0.05f)
        {
            float mid = 0.5f * (L + R);
            float side = 0.5f * (L - R);
            mid = dynamicMidPocket.processMono(mid);
            L = mid + side;
            R = mid - side;
        }
        maxDuckDb = std::min(maxDuckDb, midScoopDb);

        // 5. Peak Guard (-1.0 dBFS soft knee prevents +1.9 dB sum clipping)
        if (peakGuardOn)
        {
            L = aether::dsp::SoftClipGuard::process(L, 0.89125094f);
            R = aether::dsp::SoftClipGuard::process(R, 0.89125094f);
        }

        const float outL = dryL * (1.0f - mix) + L * mix;
        const float outR = dryR * (1.0f - mix) + R * mix;
        chL[i] = outL;
        chR[i] = outR;
        peakOut = std::max(peakOut, std::max(std::abs(outL), std::abs(outR)));
    }

    outPeakDb.store(linToDb(peakOut), std::memory_order_relaxed);
    scDuckDb.store(maxDuckDb, std::memory_order_relaxed);
}

int SunoStemPolishAudioProcessor::getNumPrograms()
{
    return kNumProfiles;
}

void SunoStemPolishAudioProcessor::setCurrentProgram(int index)
{
    applyProfile(index);
}

const juce::String SunoStemPolishAudioProcessor::getProgramName(int index)
{
    if (index >= 0 && index < kNumProfiles)
        return kProfiles[index].name;
    return {};
}

juce::StringArray SunoStemPolishAudioProcessor::getProfileNames() const
{
    juce::StringArray names;
    for (const auto& pr : kProfiles)
        names.add(pr.name);
    return names;
}

void SunoStemPolishAudioProcessor::applyProfile(int index)
{
    const int i = std::clamp(index, 0, kNumProfiles - 1);
    currentProfileIndex = i;
    const auto& pr = kProfiles[i];

    auto setParam = [this](const char* id, float plainValue)
    {
        if (auto* param = apvts.getParameter(id))
            param->setValueNotifyingHost(param->convertTo0to1(plainValue));
    };

    setParam("inputTrim",     pr.inputTrimDb);
    setParam("peakGuard",     pr.peakGuard ? 1.0f : 0.0f);
    setParam("lowClean",      pr.lowClean);
    setParam("hpfHz",         pr.hpfHz);
    setParam("deFizz",        pr.deFizz);
    setParam("clarity",       pr.clarity);
    setParam("reWarm",        pr.reWarm);
    setParam("widthRestore",  pr.widthRestoreDb);
    setParam("monoMakerHz",   pr.monoMakerHz);
    setParam("vocalPocket",   pr.vocalPocket);
    setParam("sidechainMode", static_cast<float>(pr.sidechainMode));
    setParam("bypass",        0.0f);
}

void SunoStemPolishAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty("profileIndex", currentProfileIndex, nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void SunoStemPolishAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml || !xml->hasTagName(apvts.state.getType()))
        return;

    auto vt = juce::ValueTree::fromXml(*xml);
    apvts.replaceState(vt);
    currentProfileIndex = static_cast<int>(vt.getProperty("profileIndex", 0));
}

juce::AudioProcessorEditor* SunoStemPolishAudioProcessor::createEditor()
{
    return new SunoStemPolishAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SunoStemPolishAudioProcessor();
}
