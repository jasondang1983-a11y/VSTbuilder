#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <memory>

class AetherChordAudioProcessorEditor : public juce::AudioProcessorEditor,
                                        private juce::Timer
{
public:
    explicit AetherChordAudioProcessorEditor(AetherChordAudioProcessor&);
    ~AetherChordAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setupKnob(juce::Slider& s, const juce::String& suffix = {});
    void styleLabel(juce::Label& l, const juce::String& text, float size = 12.0f, bool bold = false);
    void promptLoadSample(bool isKeys);

    AetherChordAudioProcessor& processor;
    bool editOpen = false;
    float lastModWheel = 0.0f;

    juce::ComboBox presetBox;
    juce::ComboBox pocketBox;
    juce::TextButton editButton { "EDIT" };

    juce::Slider swellKnob;
    juce::Label swellLabel;

    juce::Slider keysFader, padFader, stringsFader;
    juce::Label keysTitle, padTitle, stringsTitle;
    juce::ComboBox keysModeBox, padModeBox, stringsModeBox;
    juce::ToggleButton octHaloBtn { "+1 OCT HALO" };
    juce::TextButton keysLoadBtn { "Load WAV/SFZ" };
    juce::TextButton strLoadBtn { "Load WAV/SFZ" };
    juce::Label keysSampleLbl, strSampleLbl;

    juce::Slider warmthKnob, widthKnob, delayMixKnob, spaceKnob, shimmerKnob, outputKnob;
    juce::ComboBox delaySyncBox;
    juce::Label warmthLbl, widthLbl, delayLbl, spaceLbl, shimmerLbl, outputLbl;

    // Collapsible Edit Drawer
    juce::Slider keysAtkKnob, keysRelKnob, padAtkKnob, strAtkKnob, delayFbKnob, revDecayKnob;
    juce::Label keysAtkLbl, keysRelLbl, padAtkLbl, strAtkLbl, delayFbLbl, revDecayLbl;

    std::unique_ptr<juce::FileChooser> fileChooser;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAtt> swellAtt, keysLvlAtt, padLvlAtt, strLvlAtt;
    std::unique_ptr<ComboAtt> keysModeAtt, padModeAtt, strModeAtt, pocketAtt, delaySyncAtt;
    std::unique_ptr<ButtonAtt> octHaloAtt;
    std::unique_ptr<SliderAtt> warmthAtt, widthAtt, delayMixAtt, spaceAtt, shimmerAtt, outputAtt;
    std::unique_ptr<SliderAtt> keysAtkAtt, keysRelAtt, padAtkAtt, strAtkAtt, delayFbAtt, revDecayAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AetherChordAudioProcessorEditor)
};
