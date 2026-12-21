#pragma once

#include <JuceHeader.h>
#include "HybridSampler.h"
#include "SynthEngine.h"

class AetherChordAudioProcessor : public juce::AudioProcessor
{
public:
    AetherChordAudioProcessor();
    ~AetherChordAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "AetherChord"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPresetIndex; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    juce::StringArray getPresetNames() const;
    void applyPreset(int index);

    bool loadKeysSample(const juce::File& fileOrDir, juce::String& errorOut);
    bool loadStringsSample(const juce::File& fileOrDir, juce::String& errorOut);
    juce::String getKeysSampleName() const { return keysSampler.getActiveName(); }
    juce::String getStringsSampleName() const { return stringsSampler.getActiveName(); }
    float getModWheelLevel() const noexcept { return engine.getModWheel(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    aether::SynthParams readCurrentParams() const noexcept;

    aether::AetherSynthEngine engine;
    aether::HybridSamplerBankManager keysSampler;
    aether::HybridSamplerBankManager stringsSampler;
    int currentPresetIndex = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AetherChordAudioProcessor)
};
