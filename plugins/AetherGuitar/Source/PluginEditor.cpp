#include "PluginEditor.h"
#include <algorithm>

namespace
{
const juce::Colour kBgTop      (0xff14110f);
const juce::Colour kBgBottom   (0xff1c1816);
const juce::Colour kCardBg     (0xff231e1b);
const juce::Colour kCardBorder (0xff3c332c);
const juce::Colour kCopper     (0xffe69f50);
const juce::Colour kTeal       (0xff3fd4b8);
const juce::Colour kAmber      (0xfff5be58);
const juce::Colour kSky        (0xff67b7f7);
const juce::Colour kTextMain   (0xfff6f1ea);
const juce::Colour kTextMuted  (0xffa89b8d);
} // namespace

AetherGuitarAudioProcessorEditor::AetherGuitarAudioProcessorEditor(AetherGuitarAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    auto& apvts = processor.apvts;

    presetBox.addItemList(processor.getPresetNames(), 1);
    presetBox.setSelectedId(processor.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this]()
    {
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0)
            processor.applyPreset(idx);
    };
    addAndMakeVisible(presetBox);

    genreBox.addItemList({ "Acoustic Pop-Rock", "Alt-Rock Electric", "Atmospheric Electric" }, 1);
    addAndMakeVisible(genreBox);
    genreAtt = std::make_unique<ComboAtt>(apvts, "genreMode", genreBox);

    autoGainBtn.setColour(juce::ToggleButton::tickColourId, kTeal);
    addAndMakeVisible(autoGainBtn);
    autoGainAtt = std::make_unique<ButtonAtt>(apvts, "autoGain", autoGainBtn);

    setupKnob(mixKnob);
    mixKnob.setColour(juce::Slider::rotarySliderFillColourId, kTeal);
    styleLabel(mixLbl, "MIX", 9.8f, true);
    mixAtt = std::make_unique<SliderAtt>(apvts, "mix", mixKnob);

    // Module 1: Body & De-Harsh
    setupKnob(hpfKnob, " Hz");
    setupKnob(bodyKnob);
    setupKnob(deHarshKnob);
    setupKnob(sparkleKnob);
    bodyKnob.setColour(juce::Slider::rotarySliderFillColourId, kCopper);
    sparkleKnob.setColour(juce::Slider::rotarySliderFillColourId, kSky);

    styleLabel(hpfLbl, "HPF", 10.0f);
    styleLabel(bodyLbl, "BODY THICK", 10.0f);
    styleLabel(deHarshLbl, "DE-HARSH", 10.0f);
    styleLabel(sparkleLbl, "SPARKLE", 10.0f);

    hpfAtt     = std::make_unique<SliderAtt>(apvts, "hpfHz", hpfKnob);
    bodyAtt    = std::make_unique<SliderAtt>(apvts, "bodyThick", bodyKnob);
    deHarshAtt = std::make_unique<SliderAtt>(apvts, "deHarsh", deHarshKnob);
    sparkleAtt = std::make_unique<SliderAtt>(apvts, "sparkle", sparkleKnob);

    // Module 2: Glue & Tube
    setupKnob(glueKnob);
    setupKnob(warmthKnob);
    glueKnob.setColour(juce::Slider::rotarySliderFillColourId, kAmber);
    warmthKnob.setColour(juce::Slider::rotarySliderFillColourId, kCopper);
    styleLabel(glueLbl, "OPTO GLUE", 10.0f);
    styleLabel(warmthLbl, "TUBE / TAPE", 10.0f);

    peakGuardBtn.setColour(juce::ToggleButton::tickColourId, kTeal);
    addAndMakeVisible(peakGuardBtn);

    glueAtt      = std::make_unique<SliderAtt>(apvts, "glue", glueKnob);
    warmthAtt    = std::make_unique<SliderAtt>(apvts, "warmth", warmthKnob);
    peakGuardAtt = std::make_unique<ButtonAtt>(apvts, "peakGuard", peakGuardBtn);

    // Module 3: Double & Swell
    setupKnob(swellKnob);
    swellKnob.setColour(juce::Slider::rotarySliderFillColourId, kCopper);
    setupKnob(doubleKnob);
    doubleKnob.setColour(juce::Slider::rotarySliderFillColourId, kTeal);
    setupKnob(widthKnob);
    widthKnob.setColour(juce::Slider::rotarySliderFillColourId, kSky);

    styleLabel(swellLbl, "SWELL", 11.0f);
    styleLabel(doubleLbl, "DOUBLE", 10.0f);
    styleLabel(widthLbl, "WIDTH", 10.0f);

    swellAtt  = std::make_unique<SliderAtt>(apvts, "swell", swellKnob);
    doubleAtt = std::make_unique<SliderAtt>(apvts, "doubleAmt", doubleKnob);
    widthAtt  = std::make_unique<SliderAtt>(apvts, "width", widthKnob);

    // Module 4: Space & Delay
    setupKnob(delayMixKnob);
    setupKnob(spaceKnob);
    setupKnob(shimmerKnob);
    spaceKnob.setColour(juce::Slider::rotarySliderFillColourId, kSky);
    shimmerKnob.setColour(juce::Slider::rotarySliderFillColourId, kTeal);

    delaySyncBox.addItemList({ "1/16", "1/8", "Dot 1/8", "1/4" }, 1);
    addAndMakeVisible(delaySyncBox);

    styleLabel(delayLbl, "DELAY MIX", 10.0f);
    styleLabel(spaceLbl, "SPACE", 10.0f);
    styleLabel(shimmerLbl, "SHIMMER", 10.0f);

    delayMixAtt  = std::make_unique<SliderAtt>(apvts, "delayMix", delayMixKnob);
    delaySyncAtt = std::make_unique<ComboAtt>(apvts, "delaySync", delaySyncBox);
    spaceAtt     = std::make_unique<SliderAtt>(apvts, "spaceMix", spaceKnob);
    shimmerAtt   = std::make_unique<SliderAtt>(apvts, "shimmer", shimmerKnob);

    setSize(820, 470);
    startTimerHz(24);
}

void AetherGuitarAudioProcessorEditor::setupKnob(juce::Slider& s, const juce::String& suffix)
{
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 16);
    s.setTextValueSuffix(suffix);
    s.setColour(juce::Slider::rotarySliderFillColourId, kCopper);
    s.setColour(juce::Slider::rotarySliderOutlineColourId, kCardBorder);
    s.setColour(juce::Slider::thumbColourId, juce::Colours::white);
    s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.setColour(juce::Slider::textBoxTextColourId, kTextMain);
    addAndMakeVisible(s);
}

void AetherGuitarAudioProcessorEditor::styleLabel(juce::Label& l, const juce::String& text, float size, bool bold)
{
    l.setText(text, juce::dontSendNotification);
    l.setJustificationType(juce::Justification::centred);
    l.setFont(juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain)));
    l.setColour(juce::Label::textColourId, kTextMain);
    addAndMakeVisible(l);
}

void AetherGuitarAudioProcessorEditor::timerCallback()
{
    inDb = processor.getInPeakDb();
    outDb = processor.getOutPeakDb();
    grDb = processor.getGrDb();
    agDb = processor.getAutoGainDb();
    repaint(688, 72, 120, 384);
    repaint(400, 224, 270, 20);
}

void AetherGuitarAudioProcessorEditor::paint(juce::Graphics& g)
{
    juce::ColourGradient grad(kBgTop, 0.0f, 0.0f, kBgBottom, 0.0f, static_cast<float>(getHeight()), false);
    g.setGradientFill(grad);
    g.fillAll();

    // Header
    g.setColour(juce::Colour(0xff100d0b));
    g.fillRect(0, 0, getWidth(), 64);
    g.setColour(kCardBorder);
    g.drawHorizontalLine(64, 0.0f, static_cast<float>(getWidth()));

    g.setColour(kTextMain);
    g.setFont(juce::Font(juce::FontOptions(18.5f, juce::Font::bold)));
    g.drawText("AETHER GUITAR", 18, 10, 200, 24, juce::Justification::centredLeft);
    g.setColour(kTextMuted);
    g.setFont(juce::Font(juce::FontOptions(10.0f)));
    g.drawText("v1.0  |  Acoustic / Alt-Rock / Atmospheric", 18, 35, 240, 16, juce::Justification::centredLeft);

    auto drawCard = [&](juce::Rectangle<float> r, const juce::String& title)
    {
        g.setColour(kCardBg);
        g.fillRoundedRectangle(r, 10.0f);
        g.setColour(kCardBorder);
        g.drawRoundedRectangle(r, 10.0f, 1.2f);
        g.setColour(kCopper.withAlpha(0.95f));
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.drawText(title, r.toNearestInt().reduced(12, 8).withHeight(18), juce::Justification::centredLeft);
    };

    drawCard({ 18.0f,  80.0f, 372.0f, 174.0f }, "BODY & DE-HARSH");
    drawCard({ 404.0f, 80.0f, 276.0f, 174.0f }, "GLUE & TUBE");
    drawCard({ 18.0f, 268.0f, 326.0f, 182.0f }, "DOUBLE & SWELL (LR4)");
    drawCard({ 358.0f, 268.0f, 322.0f, 182.0f }, "SPACE & DELAY");

    // Auto makeup readout inside Glue card
    g.setColour(kTextMuted);
    g.setFont(juce::Font(juce::FontOptions(9.5f)));
    const juce::String agSign = (agDb >= 0.0f) ? "+" : "";
    g.drawText("AUTO MAKEUP: " + agSign + juce::String(agDb, 1) + " dB", 416, 226, 250, 16, juce::Justification::centred);

    // Meters panel (IN, GR, OUT)
    const juce::Rectangle<float> meterCard(696.0f, 80.0f, 106.0f, 370.0f);
    g.setColour(kCardBg);
    g.fillRoundedRectangle(meterCard, 10.0f);
    g.setColour(kCardBorder);
    g.drawRoundedRectangle(meterCard, 10.0f, 1.2f);

    auto drawLevelMeter = [&](float x, float db, const juce::String& name)
    {
        const juce::Rectangle<float> bar(x, 118.0f, 20.0f, 286.0f);
        g.setColour(juce::Colour(0xff100d0b));
        g.fillRoundedRectangle(bar, 4.0f);
        const float norm = std::clamp((db + 48.0f) / 48.0f, 0.0f, 1.0f);
        const float h = bar.getHeight() * norm;
        const juce::Colour col = (db > -0.5f) ? juce::Colour(0xfff07167) : (db > -6.0f ? kAmber : kTeal);
        g.setColour(col);
        g.fillRoundedRectangle(juce::Rectangle<float>(bar.getX(), bar.getBottom() - h, bar.getWidth(), h), 4.0f);

        g.setColour(kTextMuted);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.drawText(name, static_cast<int>(x - 6), 94, 32, 16, juce::Justification::centred);
        g.setFont(juce::Font(juce::FontOptions(9.0f)));
        g.drawText(juce::String(db, 1), static_cast<int>(x - 8), 412, 36, 16, juce::Justification::centred);
    };

    drawLevelMeter(708.0f, inDb, "IN");
    drawLevelMeter(770.0f, outDb, "OUT");

    // GR meter grows downward in amber
    const juce::Rectangle<float> grBar(739.0f, 118.0f, 20.0f, 286.0f);
    g.setColour(juce::Colour(0xff100d0b));
    g.fillRoundedRectangle(grBar, 4.0f);
    const float grNorm = std::clamp(-grDb / 12.0f, 0.0f, 1.0f);
    if (grNorm > 0.005f)
    {
        g.setColour(kAmber);
        g.fillRoundedRectangle(grBar.withHeight(grBar.getHeight() * grNorm), 4.0f);
    }
    g.setColour(kTextMuted);
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.drawText("GR", 733, 94, 32, 16, juce::Justification::centred);
    g.setFont(juce::Font(juce::FontOptions(9.0f)));
    g.drawText(juce::String(grDb, 1), 731, 412, 36, 16, juce::Justification::centred);
}

void AetherGuitarAudioProcessorEditor::resized()
{
    presetBox.setBounds(230, 17, 232, 28);
    genreBox.setBounds(470, 17, 152, 28);
    autoGainBtn.setBounds(630, 19, 98, 24);
    mixKnob.setBounds(748, 5, 62, 54);
    mixLbl.setBounds(722, 25, 30, 16);

    // Module 1: Body & De-Harsh (4 knobs)
    const int m1y = 132;
    const int m1w = 80;
    const int m1h = 88;
    hpfKnob.setBounds(28, m1y, m1w, m1h);      hpfLbl.setBounds(24, m1y - 18, 88, 16);
    bodyKnob.setBounds(118, m1y, m1w, m1h);    bodyLbl.setBounds(112, m1y - 18, 92, 16);
    deHarshKnob.setBounds(208, m1y, m1w, m1h); deHarshLbl.setBounds(202, m1y - 18, 92, 16);
    sparkleKnob.setBounds(298, m1y, m1w, m1h); sparkleLbl.setBounds(292, m1y - 18, 92, 16);

    // Module 2: Glue & Tube
    glueKnob.setBounds(438, 118, 86, 84);      glueLbl.setBounds(428, 102, 106, 16);
    warmthKnob.setBounds(556, 118, 86, 84);    warmthLbl.setBounds(546, 102, 106, 16);
    peakGuardBtn.setBounds(474, 202, 144, 22);

    // Module 3: Double & Swell
    swellKnob.setBounds(30, 314, 102, 102);    swellLbl.setBounds(30, 296, 102, 18);
    doubleKnob.setBounds(146, 326, 84, 88);    doubleLbl.setBounds(142, 308, 92, 16);
    widthKnob.setBounds(244, 326, 84, 88);     widthLbl.setBounds(240, 308, 92, 16);

    // Module 4: Space & Delay
    delayMixKnob.setBounds(374, 324, 82, 86);  delayLbl.setBounds(368, 306, 94, 16);
    delaySyncBox.setBounds(376, 412, 78, 24);
    spaceKnob.setBounds(478, 324, 82, 86);     spaceLbl.setBounds(474, 306, 90, 16);
    shimmerKnob.setBounds(580, 324, 82, 86);   shimmerLbl.setBounds(576, 306, 90, 16);
}
