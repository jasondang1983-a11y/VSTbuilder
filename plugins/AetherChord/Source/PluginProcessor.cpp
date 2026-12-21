#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
struct PresetDef
{
    const char* name;
    float swell;
    float keysLevel;
    float padLevel;
    float stringsLevel;
    int keysMode;
    int padMode;
    int stringsMode;
    bool octHalo;
    int pocketMode;
    float warmth;
    float width;
    float delayMix;
    int delaySync;
    float delayFeedback;
    float reverbMix;
    float reverbDecay;
    float shimmer;
    float keysAttackMs;
    float keysReleaseMs;
    float padAttackMs;
    float stringsAttackMs;
};

constexpr PresetDef kPresets[] = {
    // 01: Ballad Piano + Intimate Tape Strings (warm dark felt)
    { "01. Other Side Felt",      0.22f, 0.92f, 0.25f, 0.35f, 0, 0, 0, false, 1, 0.32f, 0.48f, 0.08f, 1, 0.30f, 0.32f, 0.72f, 0.14f, 10.0f, 750.0f, 520.0f, 320.0f },
    // 02: Pop-Rock Wide Horizon (Felt + Wide Pad + High Halo Strings, guitar pocket)
    { "02. 10 Years Horizon",     0.48f, 0.80f, 0.58f, 0.62f, 0, 0, 1, true,  2, 0.38f, 0.72f, 0.16f, 0, 0.40f, 0.40f, 0.82f, 0.34f, 14.0f, 680.0f, 480.0f, 1650.0f },
    // 03: Swelling Shimmer Chorus
    { "03. Same Moon Swell",      0.72f, 0.72f, 0.76f, 0.78f, 1, 1, 1, true,  2, 0.44f, 0.84f, 0.22f, 1, 0.46f, 0.50f, 0.88f, 0.54f, 18.0f, 820.0f, 620.0f, 1950.0f },
    // 04: Organ + Halo (Fix You vibe)
    { "04. Midnight Organ & Halo",0.55f, 0.78f, 0.52f, 0.68f, 3, 1, 1, true,  1, 0.46f, 0.76f, 0.12f, 2, 0.36f, 0.46f, 0.86f, 0.42f, 28.0f, 920.0f, 540.0f, 1500.0f },
    // 05: Delayed Keys Pulse (1/16 sync)
    { "05. Delayed Keys Pulse",   0.42f, 0.88f, 0.44f, 0.32f, 2, 0, 1, true,  2, 0.30f, 0.68f, 0.36f, 0, 0.52f, 0.34f, 0.78f, 0.24f, 6.0f,  520.0f, 380.0f, 1400.0f },
    // 06: Pure Hybrid Sampler slot
    { "06. Pure Hybrid Sampler",  0.35f, 0.95f, 0.30f, 0.55f, 4, 0, 2, false, 1, 0.22f, 0.58f, 0.10f, 1, 0.32f, 0.30f, 0.76f, 0.22f, 8.0f,  720.0f, 450.0f, 900.0f },
};

constexpr int kNumPresets = static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]));
} // namespace

AetherChordAudioProcessor::AetherChordAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "AetherChordState", createParameterLayout())
{
    engine.setSamplerBanks(&keysSampler, &stringsSampler);
    applyPreset(1); // Default: 10 Years Horizon
}

juce::AudioProcessorValueTreeState::ParameterLayout AetherChordAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("swell", 1), "Swell", 0.0f, 1.0f, 0.48f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("keysLevel", 1), "Keys Level", 0.0f, 1.0f, 0.80f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("padLevel", 1), "Pad Level", 0.0f, 1.0f, 0.58f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("stringsLevel", 1), "Strings Level", 0.0f, 1.0f, 0.62f));

    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("keysMode", 1), "Keys Mode",
        juce::StringArray { "Dark Felt Piano", "Warm Upright", "Soft Rhodes", "Atm Organ", "Hybrid Sampler" }, 0));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("padMode", 1), "Pad Mode",
        juce::StringArray { "Velvet Analog", "Airy Shimmer" }, 0));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("stringsMode", 1), "Strings Mode",
        juce::StringArray { "Intimate Tape", "Wide Halo", "Hybrid Sampler" }, 1));

    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("octHalo", 1), "+1 Oct Halo", true));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("pocketMode", 1), "Vocal Pocket",
        juce::StringArray { "Off", "Ballad", "Pop-Rock" }, 2));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("warmth", 1), "Warmth", 0.0f, 1.0f, 0.38f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("width", 1), "Width", 0.0f, 1.0f, 0.72f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("delayMix", 1), "Delay Mix", 0.0f, 1.0f, 0.16f));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("delaySync", 1), "Delay Sync",
        juce::StringArray { "1/16", "1/8", "Dot 1/8", "1/4" }, 0));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("delayFeedback", 1), "Delay Feedback", 0.0f, 0.85f, 0.40f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("reverbMix", 1), "Space", 0.0f, 1.0f, 0.40f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("reverbDecay", 1), "Reverb Decay", 0.20f, 0.93f, 0.82f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("shimmer", 1), "Shimmer", 0.0f, 1.0f, 0.34f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("keysAttack", 1), "Keys Attack", 2.0f, 250.0f, 14.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("keysRelease", 1), "Keys Release", 80.0f, 2500.0f, 680.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("padAttack", 1), "Pad Attack", 40.0f, 2200.0f, 480.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("stringsAttack", 1), "Strings Attack", 80.0f, 3200.0f, 1650.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("masterGain", 1), "Output dB", -24.0f, 12.0f, 0.0f));

    return { p.begin(), p.end() };
}

void AetherChordAudioProcessor::prepareToPlay(double sampleRate, int)
{
    engine.prepare(sampleRate);
}

void AetherChordAudioProcessor::releaseResources()
{
    engine.resetFilters();
}

bool AetherChordAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

aether::SynthParams AetherChordAudioProcessor::readCurrentParams() const noexcept
{
    aether::SynthParams sp;
    sp.swell          = apvts.getRawParameterValue("swell")->load();
    sp.keysLevel      = apvts.getRawParameterValue("keysLevel")->load();
    sp.padLevel       = apvts.getRawParameterValue("padLevel")->load();
    sp.stringsLevel   = apvts.getRawParameterValue("stringsLevel")->load();
    sp.keysMode       = static_cast<int>(apvts.getRawParameterValue("keysMode")->load());
    sp.padMode        = static_cast<int>(apvts.getRawParameterValue("padMode")->load());
    sp.stringsMode    = static_cast<int>(apvts.getRawParameterValue("stringsMode")->load());
    sp.octHalo        = apvts.getRawParameterValue("octHalo")->load() > 0.5f;
    sp.pocketMode     = static_cast<int>(apvts.getRawParameterValue("pocketMode")->load());
    sp.warmth         = apvts.getRawParameterValue("warmth")->load();
    sp.width          = apvts.getRawParameterValue("width")->load();
    sp.delayMix       = apvts.getRawParameterValue("delayMix")->load();
    sp.delaySync      = static_cast<int>(apvts.getRawParameterValue("delaySync")->load());
    sp.delayFeedback  = apvts.getRawParameterValue("delayFeedback")->load();
    sp.reverbMix      = apvts.getRawParameterValue("reverbMix")->load();
    sp.reverbDecay    = apvts.getRawParameterValue("reverbDecay")->load();
    sp.shimmer        = apvts.getRawParameterValue("shimmer")->load();
    sp.keysAttackMs   = apvts.getRawParameterValue("keysAttack")->load();
    sp.keysReleaseMs  = apvts.getRawParameterValue("keysRelease")->load();
    sp.padAttackMs    = apvts.getRawParameterValue("padAttack")->load();
    sp.stringsAttackMs = apvts.getRawParameterValue("stringsAttack")->load();
    sp.masterGainDb   = apvts.getRawParameterValue("masterGain")->load();
    sp.bpm            = 73.0;

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpmOpt = pos->getBpm())
            {
                if (*bpmOpt >= 40.0 && *bpmOpt <= 240.0)
                    sp.bpm = *bpmOpt;
            }
        }
    }
    return sp;
}

void AetherChordAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0 || buffer.getNumChannels() < 2)
        return;

    const auto sp = readCurrentParams();
    float* outL = buffer.getWritePointer(0);
    float* outR = buffer.getWritePointer(1);

    // Sample-accurate MIDI dispatch
    int cursor = 0;
    for (const auto metadata : midiMessages)
    {
        const int eventPos = std::clamp(metadata.samplePosition, cursor, numSamples);
        if (eventPos > cursor)
        {
            engine.processBlock(outL + cursor, outR + cursor, eventPos - cursor, sp);
            cursor = eventPos;
        }
        engine.handleMidiMessage(metadata.getMessage());
    }
    if (cursor < numSamples)
        engine.processBlock(outL + cursor, outR + cursor, numSamples - cursor, sp);
}

int AetherChordAudioProcessor::getNumPrograms()
{
    return kNumPresets;
}

void AetherChordAudioProcessor::setCurrentProgram(int index)
{
    applyPreset(index);
}

const juce::String AetherChordAudioProcessor::getProgramName(int index)
{
    if (index >= 0 && index < kNumPresets)
        return kPresets[index].name;
    return {};
}

juce::StringArray AetherChordAudioProcessor::getPresetNames() const
{
    juce::StringArray names;
    for (const auto& pr : kPresets)
        names.add(pr.name);
    return names;
}

void AetherChordAudioProcessor::applyPreset(int index)
{
    const int i = std::clamp(index, 0, kNumPresets - 1);
    currentPresetIndex = i;
    const auto& pr = kPresets[i];

    auto setParam = [this](const char* id, float plainValue)
    {
        if (auto* param = apvts.getParameter(id))
            param->setValueNotifyingHost(param->convertTo0to1(plainValue));
    };

    setParam("swell",         pr.swell);
    setParam("keysLevel",     pr.keysLevel);
    setParam("padLevel",      pr.padLevel);
    setParam("stringsLevel",  pr.stringsLevel);
    setParam("keysMode",      static_cast<float>(pr.keysMode));
    setParam("padMode",       static_cast<float>(pr.padMode));
    setParam("stringsMode",   static_cast<float>(pr.stringsMode));
    setParam("octHalo",       pr.octHalo ? 1.0f : 0.0f);
    setParam("pocketMode",    static_cast<float>(pr.pocketMode));
    setParam("warmth",        pr.warmth);
    setParam("width",         pr.width);
    setParam("delayMix",      pr.delayMix);
    setParam("delaySync",     static_cast<float>(pr.delaySync));
    setParam("delayFeedback", pr.delayFeedback);
    setParam("reverbMix",     pr.reverbMix);
    setParam("reverbDecay",   pr.reverbDecay);
    setParam("shimmer",       pr.shimmer);
    setParam("keysAttack",    pr.keysAttackMs);
    setParam("keysRelease",   pr.keysReleaseMs);
    setParam("padAttack",     pr.padAttackMs);
    setParam("stringsAttack", pr.stringsAttackMs);
}

bool AetherChordAudioProcessor::loadKeysSample(const juce::File& fileOrDir, juce::String& errorOut)
{
    const bool ok = keysSampler.loadFromFileOrFolder(fileOrDir, errorOut);
    if (ok)
    {
        if (auto* p = apvts.getParameter("keysMode"))
            p->setValueNotifyingHost(p->convertTo0to1(4.0f));
    }
    return ok;
}

bool AetherChordAudioProcessor::loadStringsSample(const juce::File& fileOrDir, juce::String& errorOut)
{
    const bool ok = stringsSampler.loadFromFileOrFolder(fileOrDir, errorOut);
    if (ok)
    {
        if (auto* p = apvts.getParameter("stringsMode"))
            p->setValueNotifyingHost(p->convertTo0to1(2.0f));
    }
    return ok;
}

void AetherChordAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty("keysSamplePath", keysSampler.getActivePath(), nullptr);
    state.setProperty("stringsSamplePath", stringsSampler.getActivePath(), nullptr);
    state.setProperty("presetIndex", currentPresetIndex, nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void AetherChordAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml || !xml->hasTagName(apvts.state.getType()))
        return;

    auto vt = juce::ValueTree::fromXml(*xml);
    apvts.replaceState(vt);
    currentPresetIndex = static_cast<int>(vt.getProperty("presetIndex", 0));

    juce::String err;
    const juce::String kp = vt.getProperty("keysSamplePath").toString();
    if (kp.isNotEmpty())
        keysSampler.loadFromFileOrFolder(juce::File(kp), err);

    const juce::String sp = vt.getProperty("stringsSamplePath").toString();
    if (sp.isNotEmpty())
        stringsSampler.loadFromFileOrFolder(juce::File(sp), err);
}

juce::AudioProcessorEditor* AetherChordAudioProcessor::createEditor()
{
    return new AetherChordAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AetherChordAudioProcessor();
}
