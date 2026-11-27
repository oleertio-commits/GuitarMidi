#include "PluginEditor.h"

using namespace juce;

namespace
{
    const Colour kAccent { 0xffff7a3d };   // naranja
    const Colour kTeal   { 0xff3de0c0 };
    const Colour kPanel  { 0xff1e1a2e };
}

//==============================================================================
GuitarLookAndFeel::GuitarLookAndFeel()
{
    setColour (Label::textColourId, Colours::white.withAlpha (0.85f));
    setColour (Slider::textBoxTextColourId, kAccent);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::thumbColourId, kAccent);
    setColour (Slider::trackColourId, kAccent.withAlpha (0.8f));
    setColour (Slider::backgroundColourId, Colour (0xff33304d));
    setColour (ComboBox::backgroundColourId, kPanel);
    setColour (ComboBox::textColourId, Colours::white);
    setColour (ComboBox::outlineColourId, kTeal.withAlpha (0.5f));
    setColour (ComboBox::arrowColourId, kAccent);
    setColour (PopupMenu::backgroundColourId, kPanel);
    setColour (PopupMenu::textColourId, Colours::white);
    setColour (PopupMenu::highlightedBackgroundColourId, kAccent.withAlpha (0.35f));
    setColour (TextButton::textColourOffId, Colours::white);
    setColour (TextButton::textColourOnId, Colours::white);
}

void GuitarLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                          float startA, float endA, Slider&)
{
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float arcR = r - 3.0f;
    const float angle = startA + pos * (endA - startA);

    Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startA, endA, true);
    g.setColour (Colour (0xff33304d));
    g.strokePath (track, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));

    Path value;
    value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startA, angle, true);
    g.setColour (kAccent.withAlpha (0.25f));
    g.strokePath (value, PathStrokeType (9.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (kAccent);
    g.strokePath (value, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));

    const float br = r - 11.0f;
    g.setGradientFill (ColourGradient (Colour (0xff3d3860), c.x, c.y - br, Colour (0xff12101f), c.x, c.y + br, false));
    g.fillEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f);
    g.setColour (kTeal.withAlpha (0.35f));
    g.drawEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f, 1.2f);

    const Point<float> p1 (c.x + std::sin (angle) * br * 0.35f, c.y - std::cos (angle) * br * 0.35f);
    const Point<float> p2 (c.x + std::sin (angle) * br * 0.92f, c.y - std::cos (angle) * br * 0.92f);
    g.setColour (kAccent);
    g.drawLine (Line<float> (p1, p2), 3.0f);
}

void GuitarLookAndFeel::drawButtonBackground (Graphics& g, Button& btn, const Colour&, bool hl, bool down)
{
    auto b = btn.getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (down ? kAccent.withAlpha (0.45f) : (hl ? kPanel.brighter (0.25f) : kPanel));
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (kAccent.withAlpha (hl ? 0.9f : 0.5f));
    g.drawRoundedRectangle (b, 8.0f, 1.3f);
}

void GuitarLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& t, bool hl, bool)
{
    auto b = t.getLocalBounds().toFloat();
    auto box = b.removeFromLeft (b.getHeight()).reduced (5.0f);
    g.setColour (kPanel);
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (hl ? kAccent : kTeal.withAlpha (0.6f));
    g.drawRoundedRectangle (box, 5.0f, 1.4f);
    if (t.getToggleState())
    {
        g.setColour (kAccent);
        g.fillRoundedRectangle (box.reduced (5.0f), 3.0f);
    }
    g.setColour (Colours::white.withAlpha (0.9f));
    g.setFont (Font (FontOptions (14.0f)));
    g.drawText (t.getButtonText(), b.withTrimmedLeft (6.0f), Justification::centredLeft);
}

//==============================================================================
class GuitarMidiEditor::DragPad : public Component
{
public:
    explicit DragPad (GuitarMidiProcessor& p) : proc (p)
    {
        setMouseCursor (MouseCursor::DraggingHandCursor);
    }

    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (kTeal.withAlpha (0.12f));
        g.fillRoundedRectangle (b, 8.0f);
        const float dash[] = { 5.0f, 4.0f };
        Path outline; outline.addRoundedRectangle (b, 8.0f);
        Path dashed;
        PathStrokeType (1.4f).createDashedStroke (dashed, outline, dash, 2);
        g.setColour (kTeal);
        g.fillPath (dashed);
        g.setColour (Colours::white.withAlpha (0.9f));
        g.setFont (Font (FontOptions (14.0f)));
        g.drawText ("Arrastra aqui el MIDI a una pista", getLocalBounds(), Justification::centred);
    }

    void mouseDown (const MouseEvent&) override { dragging = false; }

    void mouseDrag (const MouseEvent& e) override
    {
        if (dragging || e.getDistanceFromDragStart() < 6) return;
        dragging = true;
        auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("GuitarMidi_grabacion.mid");
        if (proc.exportMidiFile (f))
            DragAndDropContainer::performExternalDragDropOfFiles (StringArray { f.getFullPathName() }, false, this);
    }

private:
    GuitarMidiProcessor& proc;
    bool dragging = false;
};

//==============================================================================
GuitarMidiEditor::GuitarMidiEditor (GuitarMidiProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);

    setupKnob (gainKnob,      "gain",      "Ganancia");
    setupKnob (thresholdKnob, "threshold", "Umbral");
    setupKnob (voicesKnob,    "voices",    "Voces");
    setupKnob (octaveKnob,    "octave",    "Octava");
    setupKnob (lowKnob,       "lowNote",   "Nota grave");
    setupKnob (highKnob,      "highNote",  "Nota aguda");

    setupCombo (modeCombo,    "mode",    "Modo");
    setupCombo (channelCombo, "channel", "Canal MIDI");

    addAndMakeVisible (thruButton);
    thruAttachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "thru", thruButton);
    addAndMakeVisible (synthButton);
    synthAttachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "synth", synthButton);

    synthLevelSlider.setSliderStyle (Slider::LinearHorizontal);
    synthLevelSlider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible (synthLevelSlider);
    synthLevelLabel.setText ("Nivel sinte", dontSendNotification);
    addAndMakeVisible (synthLevelLabel);
    synthLevelAttachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, "synthLevel", synthLevelSlider);

    addAndMakeVisible (saveButton);
    addAndMakeVisible (clearButton);
    saveButton.onClick = [this]
    {
        auto& proc = processor;
        chooser = std::make_unique<FileChooser> ("Guardar MIDI",
                    File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("GuitarMidi.mid"), "*.mid");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles
                                | FileBrowserComponent::warnAboutOverwriting,
                              [&proc] (const FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f != File()) proc.exportMidiFile (f.withFileExtension ("mid"));
                              });
    };
    clearButton.onClick = [this] { processor.clearRecording(); };

    dragPad = std::make_unique<DragPad> (processor);
    addAndMakeVisible (*dragPad);

    statusLabel.setJustificationType (Justification::centredRight);
    notesLabel.setJustificationType (Justification::centredLeft);
    notesLabel.setColour (Label::textColourId, kAccent);
    addAndMakeVisible (statusLabel);
    addAndMakeVisible (notesLabel);

    setSize (900, 580);
    startTimerHz (30);
}

GuitarMidiEditor::~GuitarMidiEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void GuitarMidiEditor::setupKnob (Knob& k, const String& paramId, const String& text)
{
    k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 20);
    k.slider.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    k.label.setText (text, dontSendNotification);
    k.label.setJustificationType (Justification::centred);
    k.label.setFont (Font (FontOptions (15.0f, Font::bold)));
    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
    k.attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, paramId, k.slider);
}

void GuitarMidiEditor::setupCombo (Combo& c, const String& paramId, const String& text)
{
    c.label.setText (text, dontSendNotification);
    c.label.setJustificationType (Justification::centredLeft);
    addAndMakeVisible (c.label);
    if (auto* param = dynamic_cast<AudioParameterChoice*> (processor.apvts.getParameter (paramId)))
        c.box.addItemList (param->choices, 1);
    addAndMakeVisible (c.box);
    c.attachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, paramId, c.box);
}

void GuitarMidiEditor::timerCallback()
{
    statusLabel.setText ("Eventos grabados: " + String (processor.getRecordedCount()), dontSendNotification);

    String names;
    for (int n = 28; n <= 108; ++n)
        if (processor.isNoteActive (n))
            names << MidiMessage::getMidiNoteName (n, true, true, 4) << "  ";
    notesLabel.setText (names.isEmpty() ? String ("-") : names, dontSendNotification);
    repaint();
}

void GuitarMidiEditor::resized()
{
    auto r = getLocalBounds().reduced (24);
    r.removeFromTop (56);

    auto knobRow = r.removeFromTop (170);
    auto right = knobRow.removeFromRight (300);
    const int kw = knobRow.getWidth() / 6;
    for (auto* k : { &gainKnob, &thresholdKnob, &voicesKnob, &octaveKnob, &lowKnob, &highKnob })
    {
        auto a = knobRow.removeFromLeft (kw);
        k->label.setBounds (a.removeFromTop (22));
        k->slider.setBounds (a);
    }

    right.removeFromLeft (16);
    auto colA = right.removeFromLeft (140);
    right.removeFromLeft (10);
    auto colB = right;

    colA.removeFromTop (10);
    modeCombo.label.setBounds (colA.removeFromTop (20));
    modeCombo.box.setBounds (colA.removeFromTop (28));
    colA.removeFromTop (12);
    channelCombo.label.setBounds (colA.removeFromTop (20));
    channelCombo.box.setBounds (colA.removeFromTop (28));

    colB.removeFromTop (10);
    thruButton.setBounds (colB.removeFromTop (30));
    synthButton.setBounds (colB.removeFromTop (30));
    colB.removeFromTop (8);
    synthLevelLabel.setBounds (colB.removeFromTop (18));
    synthLevelSlider.setBounds (colB.removeFromTop (26));

    r.removeFromTop (10);
    auto btnRow = r.removeFromTop (34);
    saveButton.setBounds (btnRow.removeFromLeft (130));
    btnRow.removeFromLeft (10);
    clearButton.setBounds (btnRow.removeFromLeft (90));
    btnRow.removeFromLeft (10);
    dragPad->setBounds (btnRow);

    r.removeFromTop (10);
    auto meterRow = r.removeFromTop (18);
    meterArea = meterRow.removeFromLeft (260);
    statusLabel.setBounds (meterRow.removeFromRight (170));
    notesLabel.setBounds (meterRow.reduced (10, 0));

    r.removeFromTop (8);
    fretArea = r;
}

void GuitarMidiEditor::paint (Graphics& g)
{
    g.setGradientFill (ColourGradient (Colour (0xff0d0b18), 0.0f, 0.0f,
                                       Colour (0xff2b1238), 0.0f, (float) getHeight(), false));
    g.fillAll();

    g.setGradientFill (ColourGradient (kAccent.withAlpha (0.12f), (float) getWidth() * 0.15f, 0.0f,
                                       Colours::transparentBlack, (float) getWidth() * 0.6f, 170.0f, true));
    g.fillRect (0, 0, getWidth(), 200);

    g.setColour (kAccent);
    g.setFont (Font (FontOptions (34.0f, Font::bold)));
    g.drawText ("GuitarMidi", 24, 12, 300, 40, Justification::centredLeft);
    g.setColour (kTeal.withAlpha (0.85f));
    g.setFont (Font (FontOptions (13.0f)));
    g.drawText ("GUITARRA A MIDI POLIFONICO", 26, 46, 300, 16, Justification::centredLeft);

    auto m = meterArea.toFloat();
    g.setColour (kPanel);
    g.fillRoundedRectangle (m, 5.0f);
    const float shown = std::sqrt (jlimit (0.0f, 1.0f, processor.getLevel()));
    g.setGradientFill (ColourGradient (kTeal, m.getX(), 0.0f, kAccent, m.getRight(), 0.0f, false));
    g.fillRoundedRectangle (m.withWidth (jmax (4.0f, m.getWidth() * shown)).reduced (1.0f), 4.0f);
    g.setColour (Colours::white.withAlpha (0.7f));
    g.setFont (Font (FontOptions (11.0f)));
    g.drawText ("ENTRADA", meterArea.reduced (8, 0), Justification::centredRight);

    drawFretboard (g, fretArea);
}

void GuitarMidiEditor::drawFretboard (Graphics& g, Rectangle<int> area)
{
    constexpr int numFrets = 22;
    const int openNote[6] = { 64, 59, 55, 50, 45, 40 };   // de la cuerda 1 (arriba) a la 6 (abajo)

    auto b = area.toFloat();
    g.setGradientFill (ColourGradient (Colour (0xff3b2517), b.getX(), b.getY(),
                                       Colour (0xff1e120b), b.getX(), b.getBottom(), false));
    g.fillRoundedRectangle (b, 8.0f);

    const float nutX = b.getX() + 50.0f;
    const float boardW = b.getRight() - 14.0f - nutX;
    const float span = 1.0f - std::pow (2.0f, -(float) numFrets / 12.0f);
    auto fretPos = [&] (int f) { return nutX + boardW * (1.0f - std::pow (2.0f, -(float) f / 12.0f)) / span; };

    const float top = b.getY() + 18.0f, bottom = b.getBottom() - 18.0f;
    const float spacing = (bottom - top) / 5.0f;
    const float midY = (top + bottom) * 0.5f;

    g.setColour (Colour (0xfff0e6cf));
    g.fillRect (nutX - 3.0f, top - 8.0f, 6.0f, (bottom - top) + 16.0f);

    g.setColour (Colour (0xffb9b9c9));
    for (int f = 1; f <= numFrets; ++f)
        g.drawLine (fretPos (f), top - 8.0f, fretPos (f), bottom + 8.0f, 2.0f);

    g.setColour (Colour (0xffd8cfae).withAlpha (0.55f));
    for (int f : { 3, 5, 7, 9, 15, 17, 19, 21 })
        g.fillEllipse ((fretPos (f - 1) + fretPos (f)) * 0.5f - 5.0f, midY - 5.0f, 10.0f, 10.0f);
    const float x12 = (fretPos (11) + fretPos (12)) * 0.5f;
    g.fillEllipse (x12 - 5.0f, midY - spacing - 5.0f, 10.0f, 10.0f);
    g.fillEllipse (x12 - 5.0f, midY + spacing - 5.0f, 10.0f, 10.0f);

    for (int s = 0; s < 6; ++s)
    {
        g.setColour (Colour (0xffd2d2e0).withAlpha (0.9f));
        g.drawLine (b.getX() + 12.0f, top + (float) s * spacing, b.getRight() - 8.0f, top + (float) s * spacing, 1.0f + (float) s * 0.45f);
    }

    for (int n = 28; n <= 108; ++n)
    {
        if (! processor.isNoteActive (n)) continue;

        int bestS = -1, bestF = 999;
        for (int s = 0; s < 6; ++s)
        {
            const int f = n - openNote[s];
            if (f >= 0 && f <= numFrets && f < bestF) { bestF = f; bestS = s; }
        }
        if (bestS < 0) continue;

        const float x = bestF == 0 ? nutX - 24.0f : (fretPos (bestF - 1) + fretPos (bestF)) * 0.5f;
        const float y = top + (float) bestS * spacing;
        g.setColour (kAccent.withAlpha (0.28f));
        g.fillEllipse (x - 17.0f, y - 17.0f, 34.0f, 34.0f);
        g.setColour (kAccent);
        g.fillEllipse (x - 10.0f, y - 10.0f, 20.0f, 20.0f);
        g.setColour (Colours::white.withAlpha (0.9f));
        g.drawEllipse (x - 10.0f, y - 10.0f, 20.0f, 20.0f, 1.4f);
    }
}
