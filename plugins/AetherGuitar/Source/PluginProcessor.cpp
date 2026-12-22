#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>

namespace
{
struct PresetDef
{
    const char* name;
    int genreMode;
    float hpfHz;
    float bodyThick;
    float deHarsh;
    float sparkle;
    float glue;
    float warmth;
    float swell;
    float doubleAmt;
    float width;
    float delayMix;
    int delaySync;
    float spaceMix;
    float shimmer;
};

// Strictly organized by genre (no song names).
constexpr PresetDef kPresets[] = {
    { "01. Acoustic Pop-Rock - Intimate",        0,  80.0f, 0.55f, 0.35f, 0.35f, 0.32f, 0.25f, 0.25f, 0.15f, 0.52f, 0.00f, 0, 0.18f, 0.00f },
    { "02. Acoustic Pop-Rock - Double Chorus",   0,  95.0f, 0.65f, 0.45f, 0.48f, 0.48f, 0.32f, 0.65f, 0.78f, 0.72f, 0.05f, 1, 0.24f, 0.00f },
    { "03. Alt-Rock Electric - Wide Rhythm",     1,  95.0f, 0.60f, 0.45f, 0.40f, 0.42f, 0.52f, 0.60f, 0.72f, 0.74f, 0.08f, 1, 0.18f, 0.00f },
    { "04. Alt-Rock Electric - Singing Lead",    1, 110.0f, 0.45f, 0.35f, 0.62f, 0.65f, 0.64f, 0.55f, 0.00f, 0.50f, 0.22f, 1, 0.24f, 0.05f },
    { "05. Atmospheric Electric - Shimmer Rhy",  2, 100.0f, 0.45f, 0.35f, 0.42f, 0.38f, 0.32f, 0.55f, 0.55f, 0.78f, 0.28f, 0, 0.42f, 0.38f },
    { "06. Atmospheric Electric - Shimmer Lead", 2, 115.0f, 0.40f, 0.30f, 0.58f, 0.55f, 0.40f, 0.60f, 0.00f, 0.56f, 0.34f, 2, 0.46f, 0.42f },
    { "07. Stem Restore - Acoustic Guitar",      0,  80.0f, 0.60f, 0.55f, 0.28f, 0.28f, 0.25f, 0.35f, 0.00f, 0.60f, 0.00f, 0, 0.00f, 0.00f },
    { "08. Stem Restore - Electric Guitar",      1,  85.0f, 0.62f, 0.58f, 0.25f, 0.30f, 0.30f, 0.40f, 0.00f, 0.62f, 0.00f, 0, 0.00f, 0.00f },
};

constexpr int kNumPresets = static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]));
} // namespace

AetherGuitarAudioProcessor::AetherGuitarAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "AetherGuitarState", createParameterLayout())
{
    applyPreset(1); // Default: Acoustic Pop-Rock - Double Chorus
}

juce::AudioProcessorValueTreeState::ParameterLayout AetherGuitarAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("genreMode", 1), "Genre Mode",
        juce::StringArray { "Acoustic Pop-Rock", "Alt-Rock Electric", "Atmospheric Electric" }, 0));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("hpfHz", 1), "HPF Hz", 45.0f, 180.0f, 95.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("bodyThick", 1), "Body Thick", 0.0f, 1.0f, 0.65f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("deHarsh", 1), "De-Harsh", 0.0f, 1.0f, 0.45f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("sparkle", 1), "Sparkle / Presence", 0.0f, 1.0f, 0.48f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("glue", 1), "Opto Glue", 0.0f, 1.0f, 0.48f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("warmth", 1), "Tube / Tape", 0.0f, 1.0f, 0.32f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("swell", 1), "Swell", 0.0f, 1.0f, 0.65f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("doubleAmt", 1), "Double-Tracker", 0.0f, 1.0f, 0.78f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("width", 1), "Width", 0.0f, 1.0f, 0.72f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("delayMix", 1), "Delay Mix", 0.0f, 1.0f, 0.05f));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("delaySync", 1), "Delay Sync",
        juce::StringArray { "1/16", "1/8", "Dot 1/8", "1/4" }, 1));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("spaceMix", 1), "Space", 0.0f, 1.0f, 0.24f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("shimmer", 1), "Shimmer", 0.0f, 1.0f, 0.00f));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("autoGain", 1), "Auto Gain-Match", true));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("peakGuard", 1), "Peak Guard (-1 dBFS)", true));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("mix", 1), "Mix", 0.0f, 1.0f, 1.0f));

    return { p.begin(), p.end() };
}

void AetherGuitarAudioProcessor::prepareToPlay(double sampleRate, int)
{
    engine.prepare(sampleRate);
}

void AetherGuitarAudioProcessor::releaseResources()
{
    engine.reset();
}

bool AetherGuitarAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

aether::GuitarParams AetherGuitarAudioProcessor::readCurrentParams() const noexcept
{
    aether::GuitarParams gp;
    gp.genreMode = static_cast<int>(apvts.getRawParameterValue("genreMode")->load());
    gp.hpfHz     = apvts.getRawParameterValue("hpfHz")->load();
    gp.bodyThick = apvts.getRawParameterValue("bodyThick")->load();
    gp.deHarsh   = apvts.getRawParameterValue("deHarsh")->load();
    gp.sparkle   = apvts.getRawParameterValue("sparkle")->load();
    gp.glue      = apvts.getRawParameterValue("glue")->load();
    gp.warmth    = apvts.getRawParameterValue("warmth")->load();
    gp.swell     = apvts.getRawParameterValue("swell")->load();
    gp.doubleAmt = apvts.getRawParameterValue("doubleAmt")->load();
    gp.width     = apvts.getRawParameterValue("width")->load();
    gp.delayMix  = apvts.getRawParameterValue("delayMix")->load();
    gp.delaySync = static_cast<int>(apvts.getRawParameterValue("delaySync")->load());
    gp.spaceMix  = apvts.getRawParameterValue("spaceMix")->load();
    gp.shimmer   = apvts.getRawParameterValue("shimmer")->load();
    gp.autoGain  = apvts.getRawParameterValue("autoGain")->load() > 0.5f;
    gp.peakGuard = apvts.getRawParameterValue("peakGuard")->load() > 0.5f;
    gp.mix       = apvts.getRawParameterValue("mix")->load();
    gp.bpm       = 73.0;

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpmOpt = pos->getBpm())
            {
                if (*bpmOpt >= 40.0 && *bpmOpt <= 240.0)
                    gp.bpm = *bpmOpt;
            }
        }
    }
    return gp;
}

void AetherGuitarAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() < 2 || buffer.getNumSamples() <= 0)
        return;

    const auto gp = readCurrentParams();
    const auto m = engine.processBlock(buffer.getWritePointer(0),
                                       buffer.getWritePointer(1),
                                       buffer.getNumSamples(),
                                       gp);

    inPeakDb.store(m.inPeakDb, std::memory_order_relaxed);
    outPeakDb.store(m.outPeakDb, std::memory_order_relaxed);
    grDb.store(m.grDb, std::memory_order_relaxed);
    autoGainDb.store(m.autoGainDb, std::memory_order_relaxed);
}

int AetherGuitarAudioProcessor::getNumPrograms()
{
    return kNumPresets;
}

void AetherGuitarAudioProcessor::setCurrentProgram(int index)
{
    applyPreset(index);
}

const juce::String AetherGuitarAudioProcessor::getProgramName(int index)
{
    if (index >= 0 && index < kNumPresets)
        return kPresets[index].name;
    return {};
}

juce::StringArray AetherGuitarAudioProcessor::getPresetNames() const
{
    juce::StringArray names;
    for (const auto& pr : kPresets)
        names.add(pr.name);
    return names;
}

void AetherGuitarAudioProcessor::applyPreset(int index)
{
    const int i = std::clamp(index, 0, kNumPresets - 1);
    currentPresetIndex = i;
    const auto& pr = kPresets[i];

    auto setParam = [this](const char* id, float plainValue)
    {
        if (auto* param = apvts.getParameter(id))
            param->setValueNotifyingHost(param->convertTo0to1(plainValue));
    };

    setParam("genreMode", static_cast<float>(pr.genreMode));
    setParam("hpfHz",     pr.hpfHz);
    setParam("bodyThick", pr.bodyThick);
    setParam("deHarsh",   pr.deHarsh);
    setParam("sparkle",   pr.sparkle);
    setParam("glue",      pr.glue);
    setParam("warmth",    pr.warmth);
    setParam("swell",     pr.swell);
    setParam("doubleAmt", pr.doubleAmt);
    setParam("width",     pr.width);
    setParam("delayMix",  pr.delayMix);
    setParam("delaySync", static_cast<float>(pr.delaySync));
    setParam("spaceMix",  pr.spaceMix);
    setParam("shimmer",   pr.shimmer);
    setParam("autoGain",  1.0f);
    setParam("peakGuard", 1.0f);
}

void AetherGuitarAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty("presetIndex", currentPresetIndex, nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void AetherGuitarAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml || !xml->hasTagName(apvts.state.getType()))
        return;

    auto vt = juce::ValueTree::fromXml(*xml);
    apvts.replaceState(vt);
    currentPresetIndex = static_cast<int>(vt.getProperty("presetIndex", 0));
}

juce::AudioProcessorEditor* AetherGuitarAudioProcessor::createEditor()
{
    return new AetherGuitarAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AetherGuitarAudioProcessor();
}
