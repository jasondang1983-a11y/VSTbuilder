#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <memory>

class SunoStemPolishAudioProcessorEditor : public juce::AudioProcessorEditor,
                                           private juce::Timer
{
public:
    explicit SunoStemPolishAudioProcessorEditor(SunoStemPolishAudioProcessor&);
    ~SunoStemPolishAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setupKnob(juce::Slider& s, const juce::String& suffix = {});
    void styleLabel(juce::Label& l, const juce::String& text, float size = 11.0f, bool bold = true);

    SunoStemPolishAudioProcessor& processor;
    float inDb = -60.0f;
    float outDb = -60.0f;
    float duckDb = 0.0f;
    float agDb = 0.0f;

    juce::ComboBox profileBox;
    juce::ToggleButton autoGainBtn { "AUTO GAIN" };
    juce::Slider mixKnob;
    juce::Label mixLbl;

    // 1. Gain & Peak Guard
    juce::Slider trimKnob;
    juce::Label trimLbl;
    juce::ToggleButton peakGuardBtn { "Soft-Clip -1 dB" };

    // 2. AI De-Fizz & Clean
    juce::Slider deFizzKnob, lowCleanKnob, hpfKnob, clarityKnob, reWarmKnob;
    juce::Label deFizzLbl, lowCleanLbl, hpfLbl, clarityLbl, reWarmLbl;

    // 3. Stereo Restore (Phase-Locked LR4 + Side Air Space)
    juce::Slider widthKnob, airSpaceKnob, monoKnob;
    juce::Label widthLbl, airSpaceLbl, monoLbl;

    // 4. Vocal Pocket
    juce::Slider pocketKnob;
    juce::Label pocketLbl;
    juce::ComboBox scModeBox;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ButtonAtt> autoGainAtt, peakGuardAtt;
    std::unique_ptr<SliderAtt> mixAtt, trimAtt, deFizzAtt, lowCleanAtt, hpfAtt, clarityAtt, reWarmAtt;
    std::unique_ptr<SliderAtt> widthAtt, airSpaceAtt, monoAtt, pocketAtt;
    std::unique_ptr<ComboAtt> scModeAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SunoStemPolishAudioProcessorEditor)
};
