#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <memory>

class AetherGuitarAudioProcessorEditor : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit AetherGuitarAudioProcessorEditor(AetherGuitarAudioProcessor&);
    ~AetherGuitarAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setupKnob(juce::Slider& s, const juce::String& suffix = {});
    void styleLabel(juce::Label& l, const juce::String& text, float size = 10.5f, bool bold = true);

    AetherGuitarAudioProcessor& processor;
    float inDb = -60.0f;
    float outDb = -60.0f;
    float grDb = 0.0f;
    float agDb = 0.0f;

    juce::ComboBox presetBox;
    juce::ComboBox genreBox;
    juce::ToggleButton autoGainBtn { "AUTO GAIN" };
    juce::Slider mixKnob;
    juce::Label mixLbl;

    // 1. Body & De-Harsh
    juce::Slider hpfKnob, bodyKnob, deHarshKnob, sparkleKnob;
    juce::Label hpfLbl, bodyLbl, deHarshLbl, sparkleLbl;

    // 2. Glue & Tube
    juce::Slider glueKnob, warmthKnob;
    juce::Label glueLbl, warmthLbl;
    juce::ToggleButton peakGuardBtn { "Soft-Clip -1 dB" };

    // 3. Double & Swell
    juce::Slider swellKnob, doubleKnob, widthKnob;
    juce::Label swellLbl, doubleLbl, widthLbl;

    // 4. Space & Delay
    juce::Slider delayMixKnob, spaceKnob, shimmerKnob;
    juce::ComboBox delaySyncBox;
    juce::Label delayLbl, spaceLbl, shimmerLbl;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ComboAtt> genreAtt, delaySyncAtt;
    std::unique_ptr<ButtonAtt> autoGainAtt, peakGuardAtt;
    std::unique_ptr<SliderAtt> mixAtt, hpfAtt, bodyAtt, deHarshAtt, sparkleAtt;
    std::unique_ptr<SliderAtt> glueAtt, warmthAtt, swellAtt, doubleAtt, widthAtt;
    std::unique_ptr<SliderAtt> delayMixAtt, spaceAtt, shimmerAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AetherGuitarAudioProcessorEditor)
};
