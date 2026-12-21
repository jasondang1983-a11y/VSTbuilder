#include "PluginEditor.h"
#include <algorithm>

namespace
{
const juce::Colour kBgTop      (0xff10141c);
const juce::Colour kBgBottom   (0xff151c27);
const juce::Colour kCardBg     (0xff1b2433);
const juce::Colour kCardBorder (0xff2b3a50);
const juce::Colour kTeal       (0xff3fd4b8);
const juce::Colour kAmber      (0xfff2b154);
const juce::Colour kCoral      (0xfff07167);
const juce::Colour kSky        (0xff67b7f7);
const juce::Colour kTextMain   (0xffedf2fa);
const juce::Colour kTextMuted  (0xff92a3b8);
} // namespace

SunoStemPolishAudioProcessorEditor::SunoStemPolishAudioProcessorEditor(SunoStemPolishAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    auto& apvts = processor.apvts;

    profileBox.addItemList(processor.getProfileNames(), 1);
    profileBox.setSelectedId(processor.getCurrentProgram() + 1, juce::dontSendNotification);
    profileBox.onChange = [this]()
    {
        const int idx = profileBox.getSelectedId() - 1;
        if (idx >= 0)
            processor.applyProfile(idx);
    };
    addAndMakeVisible(profileBox);

    autoGainBtn.setColour(juce::ToggleButton::tickColourId, kTeal);
    addAndMakeVisible(autoGainBtn);
    autoGainAtt = std::make_unique<ButtonAtt>(apvts, "autoGain", autoGainBtn);

    setupKnob(mixKnob);
    mixKnob.setColour(juce::Slider::rotarySliderFillColourId, kTeal);
    styleLabel(mixLbl, "MIX", 10.0f, true);
    mixAtt = std::make_unique<SliderAtt>(apvts, "mix", mixKnob);

    // Module 1: Gain & Peak Guard
    setupKnob(trimKnob, " dB");
    trimKnob.setColour(juce::Slider::rotarySliderFillColourId, kAmber);
    styleLabel(trimLbl, "INPUT TRIM", 10.5f, true);
    trimAtt = std::make_unique<SliderAtt>(apvts, "inputTrim", trimKnob);

    peakGuardBtn.setColour(juce::ToggleButton::tickColourId, kTeal);
    addAndMakeVisible(peakGuardBtn);
    peakGuardAtt = std::make_unique<ButtonAtt>(apvts, "peakGuard", peakGuardBtn);

    // Module 2: AI De-Fizz & Clean
    setupKnob(deFizzKnob);
    setupKnob(lowCleanKnob);
    setupKnob(hpfKnob, " Hz");
    setupKnob(clarityKnob);
    setupKnob(reWarmKnob);
    reWarmKnob.setColour(juce::Slider::rotarySliderFillColourId, kAmber);

    styleLabel(deFizzLbl, "DE-FIZZ 12-18k", 9.8f, true);
    styleLabel(lowCleanLbl, "LOW CLEAN", 10.0f, true);
    styleLabel(hpfLbl, "HPF", 10.0f, true);
    styleLabel(clarityLbl, "CLARITY 1-4k", 10.0f, true);
    styleLabel(reWarmLbl, "RE-WARM", 10.0f, true);

    deFizzAtt   = std::make_unique<SliderAtt>(apvts, "deFizz", deFizzKnob);
    lowCleanAtt = std::make_unique<SliderAtt>(apvts, "lowClean", lowCleanKnob);
    hpfAtt      = std::make_unique<SliderAtt>(apvts, "hpfHz", hpfKnob);
    clarityAtt  = std::make_unique<SliderAtt>(apvts, "clarity", clarityKnob);
    reWarmAtt   = std::make_unique<SliderAtt>(apvts, "reWarm", reWarmKnob);

    // Module 3: Stereo Restore (Phase-Locked LR4 + Side Air Space)
    setupKnob(widthKnob, " dB");
    setupKnob(airSpaceKnob);
    airSpaceKnob.setColour(juce::Slider::rotarySliderFillColourId, kSky);
    setupKnob(monoKnob, " Hz");

    styleLabel(widthLbl, "WIDTH S/M", 10.0f, true);
    styleLabel(airSpaceLbl, "AIR SPACE", 10.0f, true);
    styleLabel(monoLbl, "MONO-MAKER", 10.0f, true);

    widthAtt    = std::make_unique<SliderAtt>(apvts, "widthRestore", widthKnob);
    airSpaceAtt = std::make_unique<SliderAtt>(apvts, "airSpace", airSpaceKnob);
    monoAtt     = std::make_unique<SliderAtt>(apvts, "monoMakerHz", monoKnob);

    // Module 4: Vocal Pocket
    setupKnob(pocketKnob);
    pocketKnob.setColour(juce::Slider::rotarySliderFillColourId, kCoral);
    styleLabel(pocketLbl, "POCKET DEPTH", 10.5f, true);
    pocketAtt = std::make_unique<SliderAtt>(apvts, "vocalPocket", pocketKnob);

    scModeBox.addItemList({ "Mode: Off", "Mode: Static Mid", "Mode: Vocal SC" }, 1);
    addAndMakeVisible(scModeBox);
    scModeAtt = std::make_unique<ComboAtt>(apvts, "sidechainMode", scModeBox);

    setSize(760, 440);
    startTimerHz(24);
}

void SunoStemPolishAudioProcessorEditor::setupKnob(juce::Slider& s, const juce::String& suffix)
{
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 62, 16);
    s.setTextValueSuffix(suffix);
    s.setColour(juce::Slider::rotarySliderFillColourId, kTeal);
    s.setColour(juce::Slider::rotarySliderOutlineColourId, kCardBorder);
    s.setColour(juce::Slider::thumbColourId, juce::Colours::white);
    s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.setColour(juce::Slider::textBoxTextColourId, kTextMain);
    addAndMakeVisible(s);
}

void SunoStemPolishAudioProcessorEditor::styleLabel(juce::Label& l, const juce::String& text, float size, bool bold)
{
    l.setText(text, juce::dontSendNotification);
    l.setJustificationType(juce::Justification::centred);
    l.setFont(juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain)));
    l.setColour(juce::Label::textColourId, kTextMain);
    addAndMakeVisible(l);
}

void SunoStemPolishAudioProcessorEditor::timerCallback()
{
    inDb = processor.getInPeakDb();
    outDb = processor.getOutPeakDb();
    duckDb = processor.getScDuckDb();
    agDb = processor.getAutoGainDb();
    repaint(648, 70, 100, 360);
    repaint(350, 370, 286, 46);
    repaint(20, 224, 174, 16);
}

void SunoStemPolishAudioProcessorEditor::paint(juce::Graphics& g)
{
    juce::ColourGradient grad(kBgTop, 0.0f, 0.0f, kBgBottom, 0.0f, static_cast<float>(getHeight()), false);
    g.setGradientFill(grad);
    g.fillAll();

    // Header
    g.setColour(juce::Colour(0xff0d1118));
    g.fillRect(0, 0, getWidth(), 62);
    g.setColour(kCardBorder);
    g.drawHorizontalLine(62, 0.0f, static_cast<float>(getWidth()));

    g.setColour(kTextMain);
    g.setFont(juce::Font(juce::FontOptions(18.5f, juce::Font::bold)));
    g.drawText("SUNO STEM POLISH", 20, 10, 220, 24, juce::Justification::centredLeft);
    g.setColour(kTextMuted);
    g.setFont(juce::Font(juce::FontOptions(10.5f)));
    g.drawText("v1.1  |  Phase-Locked Stereo & Vocal Pocket", 20, 34, 250, 18, juce::Justification::centredLeft);

    auto drawCard = [&](juce::Rectangle<float> r, const juce::String& title)
    {
        g.setColour(kCardBg);
        g.fillRoundedRectangle(r, 10.0f);
        g.setColour(kCardBorder);
        g.drawRoundedRectangle(r, 10.0f, 1.2f);
        g.setColour(kTeal.withAlpha(0.9f));
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.drawText(title, r.toNearestInt().reduced(12, 8).withHeight(18), juce::Justification::centredLeft);
    };

    drawCard({ 18.0f,  78.0f, 178.0f, 162.0f }, "GAIN & PEAK GUARD");
    drawCard({ 210.0f, 78.0f, 434.0f, 162.0f }, "AI DE-FIZZ & CLEAN");
    drawCard({ 18.0f, 256.0f, 318.0f, 164.0f }, "STEREO RESTORE (LR4)");
    drawCard({ 350.0f, 256.0f, 294.0f, 164.0f }, "VOCAL POCKET");

    // Auto gain readout inside Gain card
    g.setColour(kTextMuted);
    g.setFont(juce::Font(juce::FontOptions(9.5f)));
    const juce::String agSign = (agDb >= 0.0f) ? "+" : "";
    g.drawText("AUTO MAKEUP: " + agSign + juce::String(agDb, 1) + " dB", 28, 222, 158, 16, juce::Justification::centred);

    // Live Sidechain Ducking bar
    const juce::Rectangle<float> duckTrack(368.0f, 392.0f, 258.0f, 10.0f);
    g.setColour(juce::Colour(0xff0f1622));
    g.fillRoundedRectangle(duckTrack, 4.0f);
    const float duckNorm = std::clamp(-duckDb / 5.0f, 0.0f, 1.0f);
    if (duckNorm > 0.01f)
    {
        g.setColour(kCoral);
        g.fillRoundedRectangle(duckTrack.withWidth(duckTrack.getWidth() * duckNorm), 4.0f);
    }
    g.setColour(kTextMuted);
    g.setFont(juce::Font(juce::FontOptions(10.0f)));
    g.drawText("SC DUCK: " + juce::String(duckDb, 1) + " dB", 368, 374, 160, 16, juce::Justification::centredLeft);

    // Input / Output meters panel
    const juce::Rectangle<float> meterCard(660.0f, 78.0f, 82.0f, 342.0f);
    g.setColour(kCardBg);
    g.fillRoundedRectangle(meterCard, 10.0f);
    g.setColour(kCardBorder);
    g.drawRoundedRectangle(meterCard, 10.0f, 1.2f);

    auto drawMeter = [&](float x, float db, const juce::String& name)
    {
        const juce::Rectangle<float> bar(x, 114.0f, 22.0f, 260.0f);
        g.setColour(juce::Colour(0xff0e141f));
        g.fillRoundedRectangle(bar, 4.0f);
        const float norm = std::clamp((db + 48.0f) / 48.0f, 0.0f, 1.0f);
        const float h = bar.getHeight() * norm;
        const juce::Colour col = (db > -0.5f) ? kCoral : (db > -6.0f ? kAmber : kTeal);
        g.setColour(col);
        g.fillRoundedRectangle(juce::Rectangle<float>(bar.getX(), bar.getBottom() - h, bar.getWidth(), h), 4.0f);

        g.setColour(kTextMuted);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.drawText(name, static_cast<int>(x - 4), 92, 30, 16, juce::Justification::centred);
        g.setFont(juce::Font(juce::FontOptions(9.5f)));
        g.drawText(juce::String(db, 1), static_cast<int>(x - 8), 382, 38, 16, juce::Justification::centred);
    };

    drawMeter(674.0f, inDb, "IN");
    drawMeter(706.0f, outDb, "OUT");
}

void SunoStemPolishAudioProcessorEditor::resized()
{
    profileBox.setBounds(264, 16, 262, 30);
    autoGainBtn.setBounds(538, 18, 102, 26);
    mixKnob.setBounds(672, 4, 68, 56);
    mixLbl.setBounds(640, 24, 34, 16);

    // Module 1: Gain & Peak Guard
    trimKnob.setBounds(64, 114, 86, 80);
    trimLbl.setBounds(50, 100, 114, 16);
    peakGuardBtn.setBounds(34, 196, 148, 22);

    // Module 2: AI De-Fizz & Clean (5 knobs)
    const int k2y = 126;
    const int k2w = 78;
    const int k2h = 82;
    deFizzKnob.setBounds(222, k2y, k2w, k2h);    deFizzLbl.setBounds(216, k2y - 16, 90, 16);
    lowCleanKnob.setBounds(306, k2y, k2w, k2h);  lowCleanLbl.setBounds(302, k2y - 16, 86, 16);
    hpfKnob.setBounds(390, k2y, k2w, k2h);       hpfLbl.setBounds(386, k2y - 16, 86, 16);
    clarityKnob.setBounds(474, k2y, k2w, k2h);   clarityLbl.setBounds(468, k2y - 16, 90, 16);
    reWarmKnob.setBounds(556, k2y, k2w, k2h);    reWarmLbl.setBounds(552, k2y - 16, 86, 16);

    // Module 3: Stereo Restore (3 evenly spaced knobs: Width, Air Space, Mono-Maker)
    const int k3y = 306;
    const int k3w = 84;
    const int k3h = 86;
    widthKnob.setBounds(34, k3y, k3w, k3h);      widthLbl.setBounds(28, k3y - 18, 96, 16);
    airSpaceKnob.setBounds(135, k3y, k3w, k3h);  airSpaceLbl.setBounds(129, k3y - 18, 96, 16);
    monoKnob.setBounds(236, k3y, k3w, k3h);      monoLbl.setBounds(230, k3y - 18, 96, 16);

    // Module 4: Vocal Pocket
    pocketKnob.setBounds(368, 290, 82, 78);
    pocketLbl.setBounds(358, 276, 102, 16);
    scModeBox.setBounds(468, 314, 158, 28);
}
