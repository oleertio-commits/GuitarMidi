#pragma once
#include "PluginProcessor.h"
#include <juce_audio_utils/juce_audio_utils.h>

class GuitarLookAndFeel : public juce::LookAndFeel_V4
{
public:
    GuitarLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

class GuitarMidiEditor : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit GuitarMidiEditor (GuitarMidiProcessor&);
    ~GuitarMidiEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class DragPad;
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    struct Combo
    {
        juce::ComboBox box;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    };

    void timerCallback() override;
    void drawFretboard (juce::Graphics&, juce::Rectangle<int>);
    void setupKnob (Knob&, const juce::String& paramId, const juce::String& text);
    void setupCombo (Combo&, const juce::String& paramId, const juce::String& text);

    GuitarMidiProcessor& processor;
    GuitarLookAndFeel lnf;

    Knob gainKnob, thresholdKnob, voicesKnob, octaveKnob, lowKnob, highKnob;
    Combo modeCombo, channelCombo;
    juce::ToggleButton thruButton { "Audio directo" }, synthButton { "Sinte interno" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> thruAttachment, synthAttachment;
    juce::Slider synthLevelSlider;
    juce::Label synthLevelLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> synthLevelAttachment;

    juce::TextButton saveButton { "Guardar .mid" }, clearButton { "Limpiar" };
    std::unique_ptr<DragPad> dragPad;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Label statusLabel, notesLabel;
    juce::Rectangle<int> fretArea, meterArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GuitarMidiEditor)
};
