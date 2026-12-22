#pragma once

#include <JuceHeader.h>
#include "GuitarDsp.h"
#include <atomic>

class AetherGuitarAudioProcessor : public juce::AudioProcessor
{
public:
    AetherGuitarAudioProcessor();
    ~AetherGuitarAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "AetherGuitar"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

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

    float getInPeakDb() const noexcept   { return inPeakDb.load(std::memory_order_relaxed); }
    float getOutPeakDb() const noexcept  { return outPeakDb.load(std::memory_order_relaxed); }
    float getGrDb() const noexcept       { return grDb.load(std::memory_order_relaxed); }
    float getAutoGainDb() const noexcept { return autoGainDb.load(std::memory_order_relaxed); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    aether::GuitarParams readCurrentParams() const noexcept;

    aether::AetherGuitarEngine engine;
    std::atomic<float> inPeakDb   { -60.0f };
    std::atomic<float> outPeakDb  { -60.0f };
    std::atomic<float> grDb       { 0.0f };
    std::atomic<float> autoGainDb { 0.0f };
    int currentPresetIndex = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AetherGuitarAudioProcessor)
};
