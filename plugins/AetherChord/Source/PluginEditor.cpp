#include "PluginEditor.h"
#include <initializer_list>

namespace
{
const juce::Colour kBgTop      (0xff0b1220);
const juce::Colour kBgBottom   (0xff101a2e);
const juce::Colour kCardBg     (0xff152238);
const juce::Colour kCardBorder (0xff243856);
const juce::Colour kAccent     (0xff67b7f7);
const juce::Colour kAccentGlow (0xff9d8cff);
const juce::Colour kTextMain   (0xffeaf2ff);
const juce::Colour kTextMuted  (0xff8fa3bf);
} // namespace

AetherChordAudioProcessorEditor::AetherChordAudioProcessorEditor(AetherChordAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    auto& apvts = processor.apvts;

    // Header
    presetBox.addItemList(processor.getPresetNames(), 1);
    presetBox.setSelectedId(processor.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this]()
    {
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0)
            processor.applyPreset(idx);
    };
    addAndMakeVisible(presetBox);

    pocketBox.addItemList({ "Pocket: Off", "Pocket: Ballad", "Pocket: Pop-Rock" }, 1);
    addAndMakeVisible(pocketBox);
    pocketAtt = std::make_unique<ComboAtt>(apvts, "pocketMode", pocketBox);

    editButton.setClickingTogglesState(true);
    editButton.onClick = [this]()
    {
        editOpen = editButton.getToggleState();
        setSize(860, editOpen ? 680 : 540);
    };
    addAndMakeVisible(editButton);

    // Centerpiece SWELL knob
    setupKnob(swellKnob);
    swellKnob.setColour(juce::Slider::rotarySliderFillColourId, kAccentGlow);
    swellKnob.setColour(juce::Slider::thumbColourId, juce::Colours::white);
    styleLabel(swellLabel, "SWELL (CC1)", 13.0f, true);
    swellAtt = std::make_unique<SliderAtt>(apvts, "swell", swellKnob);

    // 3 Layer faders & selectors
    auto setupFader = [this](juce::Slider& s)
    {
        s.setSliderStyle(juce::Slider::LinearVertical);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 54, 18);
        s.setColour(juce::Slider::trackColourId, kAccent);
        s.setColour(juce::Slider::thumbColourId, juce::Colours::white);
        s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible(s);
    };

    setupFader(keysFader);
    setupFader(padFader);
    setupFader(stringsFader);

    styleLabel(keysTitle, "KEYS", 14.0f, true);
    styleLabel(padTitle, "AMBIENT PAD", 14.0f, true);
    styleLabel(stringsTitle, "HALO STRINGS", 14.0f, true);

    keysModeBox.addItemList({ "Dark Felt Piano", "Warm Upright", "Soft Rhodes", "Atm Organ", "Hybrid Sampler" }, 1);
    padModeBox.addItemList({ "Velvet Analog", "Airy Shimmer" }, 1);
    stringsModeBox.addItemList({ "Intimate Tape", "Wide Halo", "Hybrid Sampler" }, 1);
    addAndMakeVisible(keysModeBox);
    addAndMakeVisible(padModeBox);
    addAndMakeVisible(stringsModeBox);

    octHaloBtn.setColour(juce::ToggleButton::tickColourId, kAccent);
    addAndMakeVisible(octHaloBtn);

    addAndMakeVisible(keysLoadBtn);
    addAndMakeVisible(strLoadBtn);
    keysLoadBtn.onClick = [this]() { promptLoadSample(true); };
    strLoadBtn.onClick  = [this]() { promptLoadSample(false); };

    styleLabel(keysSampleLbl, "Sample: " + processor.getKeysSampleName(), 10.5f, false);
    styleLabel(strSampleLbl, "Sample: " + processor.getStringsSampleName(), 10.5f, false);
    keysSampleLbl.setColour(juce::Label::textColourId, kTextMuted);
    strSampleLbl.setColour(juce::Label::textColourId, kTextMuted);

    keysLvlAtt = std::make_unique<SliderAtt>(apvts, "keysLevel", keysFader);
    padLvlAtt  = std::make_unique<SliderAtt>(apvts, "padLevel", padFader);
    strLvlAtt  = std::make_unique<SliderAtt>(apvts, "stringsLevel", stringsFader);
    keysModeAtt = std::make_unique<ComboAtt>(apvts, "keysMode", keysModeBox);
    padModeAtt  = std::make_unique<ComboAtt>(apvts, "padMode", padModeBox);
    strModeAtt  = std::make_unique<ComboAtt>(apvts, "stringsMode", stringsModeBox);
    octHaloAtt  = std::make_unique<ButtonAtt>(apvts, "octHalo", octHaloBtn);

    // FX footer strip
    setupKnob(warmthKnob);
    setupKnob(widthKnob);
    setupKnob(delayMixKnob);
    setupKnob(spaceKnob);
    setupKnob(shimmerKnob);
    setupKnob(outputKnob, " dB");

    delaySyncBox.addItemList({ "1/16", "1/8", "Dot 1/8", "1/4" }, 1);
    addAndMakeVisible(delaySyncBox);

    styleLabel(warmthLbl, "WARMTH", 11.0f, true);
    styleLabel(widthLbl, "WIDTH", 11.0f, true);
    styleLabel(delayLbl, "PING-PONG", 11.0f, true);
    styleLabel(spaceLbl, "SPACE", 11.0f, true);
    styleLabel(shimmerLbl, "SHIMMER", 11.0f, true);
    styleLabel(outputLbl, "OUTPUT", 11.0f, true);

    warmthAtt    = std::make_unique<SliderAtt>(apvts, "warmth", warmthKnob);
    widthAtt     = std::make_unique<SliderAtt>(apvts, "width", widthKnob);
    delayMixAtt  = std::make_unique<SliderAtt>(apvts, "delayMix", delayMixKnob);
    delaySyncAtt = std::make_unique<ComboAtt>(apvts, "delaySync", delaySyncBox);
    spaceAtt     = std::make_unique<SliderAtt>(apvts, "reverbMix", spaceKnob);
    shimmerAtt   = std::make_unique<SliderAtt>(apvts, "shimmer", shimmerKnob);
    outputAtt    = std::make_unique<SliderAtt>(apvts, "masterGain", outputKnob);

    // Edit drawer
    setupKnob(keysAtkKnob, " ms");
    setupKnob(keysRelKnob, " ms");
    setupKnob(padAtkKnob, " ms");
    setupKnob(strAtkKnob, " ms");
    setupKnob(delayFbKnob);
    setupKnob(revDecayKnob);

    styleLabel(keysAtkLbl, "KEYS ATK", 10.5f, true);
    styleLabel(keysRelLbl, "KEYS REL", 10.5f, true);
    styleLabel(padAtkLbl, "PAD ATK", 10.5f, true);
    styleLabel(strAtkLbl, "STR ATK", 10.5f, true);
    styleLabel(delayFbLbl, "DELAY FB", 10.5f, true);
    styleLabel(revDecayLbl, "REV DECAY", 10.5f, true);

    keysAtkAtt  = std::make_unique<SliderAtt>(apvts, "keysAttack", keysAtkKnob);
    keysRelAtt  = std::make_unique<SliderAtt>(apvts, "keysRelease", keysRelKnob);
    padAtkAtt   = std::make_unique<SliderAtt>(apvts, "padAttack", padAtkKnob);
    strAtkAtt   = std::make_unique<SliderAtt>(apvts, "stringsAttack", strAtkKnob);
    delayFbAtt  = std::make_unique<SliderAtt>(apvts, "delayFeedback", delayFbKnob);
    revDecayAtt = std::make_unique<SliderAtt>(apvts, "reverbDecay", revDecayKnob);

    setSize(860, 540);
    startTimerHz(20);
}

void AetherChordAudioProcessorEditor::setupKnob(juce::Slider& s, const juce::String& suffix)
{
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 18);
    s.setTextValueSuffix(suffix);
    s.setColour(juce::Slider::rotarySliderFillColourId, kAccent);
    s.setColour(juce::Slider::rotarySliderOutlineColourId, kCardBorder);
    s.setColour(juce::Slider::thumbColourId, juce::Colours::white);
    s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.setColour(juce::Slider::textBoxTextColourId, kTextMain);
    addAndMakeVisible(s);
}

void AetherChordAudioProcessorEditor::styleLabel(juce::Label& l, const juce::String& text, float size, bool bold)
{
    l.setText(text, juce::dontSendNotification);
    l.setJustificationType(juce::Justification::centred);
    l.setFont(juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain)));
    l.setColour(juce::Label::textColourId, kTextMain);
    addAndMakeVisible(l);
}

void AetherChordAudioProcessorEditor::promptLoadSample(bool isKeys)
{
    fileChooser = std::make_unique<juce::FileChooser>(
        isKeys ? "Select Felt Piano / Keys WAV or SFZ" : "Select Chamber Strings WAV or SFZ",
        juce::File::getSpecialLocation(juce::File::userMusicDirectory),
        "*.sfz;*.wav;*.aiff;*.flac");

    const auto flags = juce::FileBrowserComponent::openMode
                     | juce::FileBrowserComponent::canSelectFiles;

    fileChooser->launchAsync(flags, [this, isKeys](const juce::FileChooser& fc)
    {
        const auto file = fc.getResult();
        if (!file.exists())
            return;

        juce::String err;
        bool ok = isKeys ? processor.loadKeysSample(file, err)
                         : processor.loadStringsSample(file, err);
        if (ok)
        {
            if (isKeys)
                keysSampleLbl.setText("Sample: " + processor.getKeysSampleName(), juce::dontSendNotification);
            else
                strSampleLbl.setText("Sample: " + processor.getStringsSampleName(), juce::dontSendNotification);
        }
        else
        {
            juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                                                   "Load Sample Failed", err);
        }
    });
}

void AetherChordAudioProcessorEditor::timerCallback()
{
    const float mw = processor.getModWheelLevel();
    if (std::abs(mw - lastModWheel) > 0.01f)
    {
        lastModWheel = mw;
        repaint(340, 90, 180, 180);
    }
}

void AetherChordAudioProcessorEditor::paint(juce::Graphics& g)
{
    juce::ColourGradient grad(kBgTop, 0.0f, 0.0f, kBgBottom, 0.0f, static_cast<float>(getHeight()), false);
    g.setGradientFill(grad);
    g.fillAll();

    // Header bar
    g.setColour(juce::Colour(0xff0f182a));
    g.fillRect(0, 0, getWidth(), 62);
    g.setColour(kCardBorder);
    g.drawHorizontalLine(62, 0.0f, static_cast<float>(getWidth()));

    g.setColour(kTextMain);
    g.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
    g.drawText("AETHER CHORD", 22, 10, 220, 26, juce::Justification::centredLeft);
    g.setColour(kTextMuted);
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.drawText("v1.1  |  Atmospheric Hybrid Chord Engine", 23, 35, 250, 18, juce::Justification::centredLeft);

    // 3 Layer cards
    auto drawCard = [&](juce::Rectangle<float> r)
    {
        g.setColour(kCardBg);
        g.fillRoundedRectangle(r, 10.0f);
        g.setColour(kCardBorder);
        g.drawRoundedRectangle(r, 10.0f, 1.2f);
    };

    drawCard({ 20.0f,  84.0f, 200.0f, 300.0f }); // KEYS
    drawCard({ 640.0f, 84.0f, 200.0f, 300.0f }); // STRINGS
    drawCard({ 238.0f, 250.0f, 384.0f, 134.0f }); // PAD under SWELL

    // Center Swell CC1 ring indicator
    const juce::Rectangle<float> ring(354.0f, 88.0f, 152.0f, 152.0f);
    g.setColour(kCardBorder.withAlpha(0.55f));
    g.drawEllipse(ring, 3.0f);
    if (lastModWheel > 0.01f)
    {
        juce::Path arc;
        const float start = juce::MathConstants<float>::pi * 1.25f;
        const float end = start + lastModWheel * juce::MathConstants<float>::pi * 1.5f;
        arc.addCentredArc(ring.getCentreX(), ring.getCentreY(), ring.getWidth() * 0.5f,
                          ring.getHeight() * 0.5f, 0.0f, start, end, true);
        g.setColour(kAccentGlow);
        g.strokePath(arc, juce::PathStrokeType(3.5f));
    }

    // FX footer panel
    drawCard({ 20.0f, 400.0f, 820.0f, 120.0f });

    // Edit drawer panel
    if (editOpen)
    {
        drawCard({ 20.0f, 536.0f, 820.0f, 126.0f });
        g.setColour(kTextMuted);
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.drawText("DEEP EDITOR", 36, 542, 160, 18, juce::Justification::centredLeft);
    }
}

void AetherChordAudioProcessorEditor::resized()
{
    // Header
    presetBox.setBounds(268, 16, 260, 30);
    pocketBox.setBounds(542, 16, 186, 30);
    editButton.setBounds(744, 16, 94, 30);

    // Center Swell
    swellKnob.setBounds(362, 96, 136, 136);
    swellLabel.setBounds(350, 228, 160, 18);

    // KEYS card (left)
    keysTitle.setBounds(30, 94, 180, 22);
    keysModeBox.setBounds(34, 120, 172, 26);
    keysFader.setBounds(86, 152, 68, 168);
    keysLoadBtn.setBounds(38, 326, 164, 24);
    keysSampleLbl.setBounds(28, 354, 184, 18);

    // PAD card (center bottom)
    padTitle.setBounds(252, 260, 160, 22);
    padModeBox.setBounds(254, 288, 166, 26);
    padFader.setBounds(480, 262, 80, 114);

    // STRINGS card (right)
    stringsTitle.setBounds(650, 94, 180, 22);
    stringsModeBox.setBounds(654, 120, 172, 26);
    octHaloBtn.setBounds(678, 150, 132, 22);
    stringsFader.setBounds(706, 176, 68, 144);
    strLoadBtn.setBounds(658, 326, 164, 24);
    strSampleLbl.setBounds(648, 354, 184, 18);

    // FX footer strip
    const int fxY = 424;
    const int kw = 82;
    const int kh = 84;
    warmthKnob.setBounds(46, fxY, kw, kh);       warmthLbl.setBounds(46, fxY - 18, kw, 18);
    widthKnob.setBounds(172, fxY, kw, kh);       widthLbl.setBounds(172, fxY - 18, kw, 18);
    delayMixKnob.setBounds(298, fxY, kw, kh);    delayLbl.setBounds(298, fxY - 18, kw, 18);
    delaySyncBox.setBounds(386, fxY + 26, 86, 26);
    spaceKnob.setBounds(496, fxY, kw, kh);       spaceLbl.setBounds(496, fxY - 18, kw, 18);
    shimmerKnob.setBounds(618, fxY, kw, kh);     shimmerLbl.setBounds(618, fxY - 18, kw, 18);
    outputKnob.setBounds(738, fxY, kw, kh);      outputLbl.setBounds(738, fxY - 18, kw, 18);

    // Collapsible Edit Drawer
    const int ey = 574;
    const bool vis = editOpen;
    for (auto* c : std::initializer_list<juce::Component*>{
             &keysAtkKnob, &keysRelKnob, &padAtkKnob, &strAtkKnob, &delayFbKnob, &revDecayKnob,
             &keysAtkLbl, &keysRelLbl, &padAtkLbl, &strAtkLbl, &delayFbLbl, &revDecayLbl })
        c->setVisible(vis);

    if (editOpen)
    {
        keysAtkKnob.setBounds(46, ey, 84, 78);   keysAtkLbl.setBounds(46, ey - 16, 84, 16);
        keysRelKnob.setBounds(182, ey, 84, 78);  keysRelLbl.setBounds(182, ey - 16, 84, 16);
        padAtkKnob.setBounds(318, ey, 84, 78);   padAtkLbl.setBounds(318, ey - 16, 84, 16);
        strAtkKnob.setBounds(454, ey, 84, 78);   strAtkLbl.setBounds(454, ey - 16, 84, 16);
        delayFbKnob.setBounds(590, ey, 84, 78);  delayFbLbl.setBounds(590, ey - 16, 84, 16);
        revDecayKnob.setBounds(726, ey, 84, 78); revDecayLbl.setBounds(726, ey - 16, 84, 16);
    }
}
