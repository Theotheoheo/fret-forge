#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// Original Fretforge look: dark panel, six "string lanes" showing what the tracker hears, rotary controls below.
class FretforgeLook : public juce::LookAndFeel_V4
{
public:
    FretforgeLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool, int, int, int, int, juce::ComboBox&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    static juce::Colour bg()     { return juce::Colour (0xff12101a); }
    static juce::Colour panel()  { return juce::Colour (0xff1c1929); }
    static juce::Colour accent() { return juce::Colour (0xffff7a59); }
    static juce::Colour accent2(){ return juce::Colour (0xff4fd1c5); }
    static juce::Colour text()   { return juce::Colour (0xffe9e6f5); }
    static juce::Colour dim()    { return juce::Colour (0xff8b86a6); }
};

class FretforgeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FretforgeEditor (FretforgeProcessor&);
    ~FretforgeEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    struct Choice
    {
        juce::ComboBox box; juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att;
    };

    void timerCallback() override { repaint (stringArea); }
    void addKnob (Knob&, const juce::String& id, const juce::String& name, const juce::String& suffix = {});
    void addChoice (Choice&, const juce::String& id, const juce::String& name);
    static juce::String noteName (float midi);

    FretforgeProcessor& proc; FretforgeLook look;
    Knob dry, wet, sub, ivlLevel, ivlSemis, cutoff, dynamics, glide, release, snap, thresh, bend;
    Choice wave, root, scale;
    juce::ToggleButton midiOut { "MIDI / MPE out" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> midiAtt;
    juce::Rectangle<int> stringArea, soundArea, motionArea, mixArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FretforgeEditor)
};
