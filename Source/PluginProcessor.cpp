#include "PluginProcessor.h"
#include "PluginEditor.h"
using namespace juce;

AudioProcessorValueTreeState::ParameterLayout FretforgeProcessor::createLayout()
{
    using P = AudioProcessorValueTreeState;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto f = [] (const char* id, const char* name, float lo, float hi, float def, float skew = 1.f)
    { return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, 0.f, skew), def); };
    auto c = [] (const char* id, const char* name, StringArray ch, int def)
    { return std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, ch, def); };

    p.push_back (f ("dry",   "Dry Guitar",   0.f, 1.f, 0.f));
    p.push_back (f ("wet",   "Synth Level",  0.f, 1.f, 0.8f));
    p.push_back (c ("wave",  "Waveform",     { "Sine", "Triangle", "Saw", "Square" }, 2));
    p.push_back (f ("sub",   "Sub Octave",   0.f, 1.f, 0.f));
    p.push_back (f ("ivlLevel", "Harmony Level", 0.f, 1.f, 0.f));
    p.push_back (f ("ivlSemis", "Harmony Interval (st)", -24.f, 24.f, 7.f));
    p.push_back (f ("cutoff", "Filter Cutoff", 100.f, 12000.f, 3500.f, 0.4f));
    p.push_back (f ("dynamics", "Dynamics > Filter", 0.f, 1.f, 0.5f));
    p.push_back (f ("glide", "Glide (ms)",   0.f, 500.f, 0.f, 0.5f));
    p.push_back (f ("release", "Release (ms)", 10.f, 1500.f, 80.f, 0.5f));
    p.push_back (f ("snap",  "Snap to Key",  0.f, 1.f, 0.f));
    p.push_back (c ("root",  "Key",          { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    p.push_back (c ("scale", "Scale",        { "Chromatic", "Major", "Minor", "Minor Pent.", "Major Pent.", "Dorian" }, 0));
    p.push_back (f ("thresh", "Input Threshold (dB)", -80.f, -30.f, -60.f));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "midiOut", 1 }, "MIDI/MPE Out", false));
    p.push_back (f ("bendRange", "MPE Bend Range (st)", 2.f, 48.f, 48.f));
    return { p.begin(), p.end() };
}

FretforgeProcessor::FretforgeProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (auto& a : uiPitch) a = 0.f; for (auto& a : uiAmp) a = 0.f; for (auto& a : uiActive) a = false;
}

bool FretforgeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == AudioChannelSet::stereo()
        && (l.getMainInputChannelSet() == AudioChannelSet::stereo() || l.getMainInputChannelSet() == AudioChannelSet::mono());
}

void FretforgeProcessor::prepareToPlay (double sr, int)
{
    tracker.prepare (sr); synth.prepare (sr); for (auto& s : slots) s = Slot(); mpeInit = false; midiWasOn = false;
}

void FretforgeProcessor::pullParams()
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    dry = v ("dry"); wet = v ("wet"); thresholdDb = v ("thresh"); midiOut = v ("midiOut") > 0.5f; midiBend = (int) v ("bendRange");
    sp.wave = (int) v ("wave"); sp.subLevel = v ("sub"); sp.intervalLevel = v ("ivlLevel"); sp.intervalSemis = v ("ivlSemis");
    sp.cutoffHz = v ("cutoff"); sp.dynamics = v ("dynamics"); sp.glideMs = v ("glide"); sp.releaseMs = v ("release");
    sp.snap = v ("snap"); sp.root = (int) v ("root"); sp.scale = (int) v ("scale"); sp.level = 1.f;
    synth.setParams (sp); tracker.setThresholdDb (thresholdDb);
}

void FretforgeProcessor::emitMidi (MidiBuffer& out, int pos)
{
    const auto& tr = tracker.tracksOut();
    if (! midiOut)
    {
        if (midiWasOn) { for (int i = 0; i < (int) slots.size(); ++i) if (slots[i].on) { out.addEvent (MidiMessage::noteOff (i + 2, slots[i].note), pos); slots[i].on = false; } midiWasOn = false; }
        return;
    }
    if (! mpeInit)
    {   // MPE lower zone: master ch1, 6 members (ch2-7); per-note bend range via RPN 0 on each member
        auto cc = [&] (int ch, int n, int val) { out.addEvent (MidiMessage::controllerEvent (ch, n, val), pos); };
        cc (1, 101, 0); cc (1, 100, 6); cc (1, 6, (int) slots.size());
        for (int i = 0; i < (int) slots.size(); ++i) { cc (i + 2, 101, 0); cc (i + 2, 100, 0); cc (i + 2, 6, midiBend); cc (i + 2, 38, 0); }
        mpeInit = true;
    }
    midiWasOn = true;
    for (int i = 0; i < (int) slots.size(); ++i)
    {
        Slot& s = slots[i]; const auto& t = tr[i]; const int ch = i + 2;
        if (s.on && (! t.active || t.id != s.id)) { out.addEvent (MidiMessage::noteOff (ch, s.note), pos); s.on = false; }
        if (! t.active) continue;
        const float pitch = synth.snapped (t.pitch);
        if (! s.on)
        {
            s.note = jlimit (0, 127, (int) std::floor (pitch + 0.5f)); s.id = t.id; s.on = true; s.lastBend = -1; s.lastPress = -1;
            const int vel = jlimit (1, 127, (int) (std::pow (jmin (1.f, t.amp * 5.f), 0.6f) * 127.f));
            const int bend = jlimit (0, 16383, 8192 + (int) std::lround ((pitch - s.note) / (float) midiBend * 8192.f));
            out.addEvent (MidiMessage::pitchWheel (ch, bend), pos); s.lastBend = bend;
            out.addEvent (MidiMessage::noteOn (ch, s.note, (uint8) vel), pos);
        }
        else
        {
            const int bend = jlimit (0, 16383, 8192 + (int) std::lround ((pitch - s.note) / (float) midiBend * 8192.f));
            if (std::abs (bend - s.lastBend) >= 4) { out.addEvent (MidiMessage::pitchWheel (ch, bend), pos); s.lastBend = bend; }
        }
        const int press = jlimit (0, 127, (int) (std::pow (jmin (1.f, t.amp * 5.f), 0.6f) * 127.f));
        if (press != s.lastPress) { out.addEvent (MidiMessage::channelPressureChange (ch, press), pos); s.lastPress = press; }
    }
}

void FretforgeProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    pullParams();
    const int n = buffer.getNumSamples(), nIn = getTotalNumInputChannels();
    MidiBuffer outMidi;
    float* L = buffer.getWritePointer (0); float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    const float* inR = nIn > 1 ? buffer.getReadPointer (1) : nullptr;

    float inPk = 0.f, outPk = 0.f;
    for (int i = 0; i < n; ++i)
    {
        const float x = inR ? 0.5f * (L[i] + inR[i]) : L[i];   // mono guitar signal (summed if stereo)
        inPk = jmax (inPk, std::abs (x));
        if (tracker.push (x))
        {
            synth.setTargets (tracker.tracksOut()); emitMidi (outMidi, i);
            const auto& tr = tracker.tracksOut();
            for (size_t k = 0; k < tr.size(); ++k) { uiPitch[k] = tr[k].pitch; uiAmp[k] = tr[k].amp; uiActive[k] = tr[k].active; }
        }
        const float y = synth.tick() * wet;
        const float l = x * dry + y;
        outPk = jmax (outPk, std::abs (l));
        L[i] = l; if (R) R[i] = l;
    }
    uiInLevel = jmax (uiInLevel.load() * 0.85f, inPk); uiOutLevel = jmax (uiOutLevel.load() * 0.85f, outPk);
    midi.swapWith (outMidi);
}

AudioProcessorEditor* FretforgeProcessor::createEditor() { return new FretforgeEditor (*this); }

void FretforgeProcessor::getStateInformation (MemoryBlock& d)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d);
}
void FretforgeProcessor::setStateInformation (const void* d, int size)
{
    if (auto xml = getXmlFromBinary (d, size)) if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FretforgeProcessor(); }
