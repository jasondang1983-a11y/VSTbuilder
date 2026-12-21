#pragma once

#include <JuceHeader.h>
#include "BiquadFilter.h"
#include "MidSideProcessor.h"
#include "TapeSaturator.h"
#include <atomic>

class SunoStemPolishAudioProcessor : public juce::AudioProcessor
{
public:
    SunoStemPolishAudioProcessor();
    ~SunoStemPolishAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SunoStemPolish"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProfileIndex; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    juce::StringArray getProfileNames() const;
    void applyProfile(int index);

    float getInPeakDb() const noexcept  { return inPeakDb.load(std::memory_order_relaxed); }
    float getOutPeakDb() const noexcept { return outPeakDb.load(std::memory_order_relaxed); }
    float getScDuckDb() const noexcept  { return scDuckDb.load(std::memory_order_relaxed); }
    float getAutoGainDb() const noexcept { return autoGainDb.load(std::memory_order_relaxed); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    double sampleRate = 48000.0;
    aether::dsp::BiquadFilter hpfFilter;
    aether::dsp::BiquadFilter lowCleanShelf;
    aether::dsp::BiquadFilter deFizzShelf;
    aether::dsp::BiquadFilter deRingPeak;
    aether::dsp::BiquadFilter clarityPeak;
    aether::dsp::BiquadFilter dynamicMidPocket;
    aether::dsp::MidSideProcessor midSide;
    aether::dsp::TapeSaturator saturator;

    float scEnv = 0.0f;
    float inRmsSq = 1.0e-4f;
    float outRmsSq = 1.0e-4f;
    float autoGainLin = 1.0f;

    float lastHpfHz = -1.0f;
    float lastLowClean = -1.0f;
    float lastDeFizz = -1.0f;
    float lastClarity = -1.0f;
    float lastMidScoopDb = 0.0f;

    std::atomic<float> inPeakDb { -60.0f };
    std::atomic<float> outPeakDb { -60.0f };
    std::atomic<float> scDuckDb { 0.0f };
    std::atomic<float> autoGainDb { 0.0f };
    int currentProfileIndex = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SunoStemPolishAudioProcessor)
};
