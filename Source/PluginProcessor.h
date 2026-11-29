#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Tracker.h"
#include "Synth.h"

class FretforgeProcessor : public juce::AudioProcessor
{
public:
    FretforgeProcessor();
    ~FretforgeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Fretforge"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0.1; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // Live data for the editor (written on the audio thread, read on the UI thread)
    std::array<std::atomic<float>, fretforge::PolyTracker::kMaxTracks> uiPitch, uiAmp;
    std::array<std::atomic<bool>,  fretforge::PolyTracker::kMaxTracks> uiActive;
    std::atomic<float> uiInLevel { 0.f }, uiOutLevel { 0.f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void pullParams();
    void emitMidi (juce::MidiBuffer&, int samplePos);

    fretforge::PolyTracker tracker;
    fretforge::Synth synth;
    fretforge::SynthParams sp;
    float dry = 0.f, wet = 1.f, thresholdDb = -60.f; bool midiOut = false; int midiBend = 48;

    // MIDI/MPE mirror state (one MPE member channel per tracked string, channels 2..7)
    struct Slot { bool on = false; int note = 0, lastBend = 8192, lastPress = -1, id = -1; };
    std::array<Slot, fretforge::PolyTracker::kMaxTracks> slots;
    bool mpeInit = false, midiWasOn = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FretforgeProcessor)
};
