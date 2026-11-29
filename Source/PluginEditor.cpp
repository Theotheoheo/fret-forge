#include "PluginEditor.h"
using namespace juce;

FretforgeLook::FretforgeLook()
{
    setColour (Slider::textBoxTextColourId, text());
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Label::textColourId, dim());
    setColour (ComboBox::textColourId, text());
    setColour (PopupMenu::backgroundColourId, panel());
    setColour (PopupMenu::textColourId, text());
    setColour (PopupMenu::highlightedBackgroundColourId, accent().withAlpha (0.35f));
    setColour (ToggleButton::textColourId, text());
}

void FretforgeLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&)
{
    const auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.f);
    const float d = jmin (r.getWidth(), r.getHeight()), rad = d * 0.5f; const auto c = r.getCentre();
    g.setColour (panel().brighter (0.12f)); g.fillEllipse (c.x - rad, c.y - rad, d, d);
    Path track; track.addCentredArc (c.x, c.y, rad - 3.f, rad - 3.f, 0.f, a0, a1, true);
    g.setColour (bg()); g.strokePath (track, PathStrokeType (4.f, PathStrokeType::curved, PathStrokeType::rounded));
    const float ang = a0 + pos * (a1 - a0);
    Path val; val.addCentredArc (c.x, c.y, rad - 3.f, rad - 3.f, 0.f, a0, ang, true);
    g.setColour (accent()); g.strokePath (val, PathStrokeType (4.f, PathStrokeType::curved, PathStrokeType::rounded));
    Path tick; tick.addRoundedRectangle (-1.5f, -(rad - 9.f), 3.f, rad * 0.42f, 1.5f);
    g.setColour (text()); g.fillPath (tick, AffineTransform::rotation (ang).translated (c.x, c.y));
}

void FretforgeLook::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox&)
{
    g.setColour (bg()); g.fillRoundedRectangle (0.f, 0.f, (float) w, (float) h, 6.f);
    g.setColour (dim().withAlpha (0.5f)); g.drawRoundedRectangle (0.5f, 0.5f, w - 1.f, h - 1.f, 6.f, 1.f);
    Path a; a.addTriangle (w - 18.f, h * 0.42f, w - 8.f, h * 0.42f, w - 13.f, h * 0.62f);
    g.setColour (accent()); g.fillPath (a);
}
Font FretforgeLook::getComboBoxFont (ComboBox&) { return Font (FontOptions (14.f)); }

void FretforgeLook::drawToggleButton (Graphics& g, ToggleButton& b, bool, bool)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.f);
    g.setColour (b.getToggleState() ? accent2().withAlpha (0.9f) : bg());
    g.fillRoundedRectangle (r, 6.f);
    g.setColour (b.getToggleState() ? bg() : text());
    g.setFont (Font (FontOptions (13.f, Font::bold))); g.drawText (b.getButtonText(), r, Justification::centred);
}

// ---------------------------------------------------------------------------------------------------------------
String FretforgeEditor::noteName (float m)
{
    static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int r = (int) std::floor (m + 0.5f); const int cents = (int) std::lround ((m - r) * 100.f);
    return String (n[((r % 12) + 12) % 12]) + String (r / 12 - 1) + (cents >= 0 ? "  +" : "  ") + String (cents) + "c";
}

void FretforgeEditor::addKnob (Knob& k, const String& id, const String& name, const String& suffix)
{
    k.slider.setLookAndFeel (&look); k.slider.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 16);
    k.slider.setTextValueSuffix (suffix); k.slider.setNumDecimalPlacesToDisplay (id == "ivlSemis" || id == "thresh" || id == "bendRange" ? 0 : 2);
    if (suffix == " ms" || suffix == " Hz") k.slider.setNumDecimalPlacesToDisplay (0);
    k.label.setText (name, dontSendNotification); k.label.setJustificationType (Justification::centred);
    k.label.setFont (Font (FontOptions (12.f))); k.label.setColour (Label::textColourId, FretforgeLook::dim());
    addAndMakeVisible (k.slider); addAndMakeVisible (k.label);
    k.att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
}
void FretforgeEditor::addChoice (Choice& c, const String& id, const String& name)
{
    c.box.setLookAndFeel (&look);
    c.label.setText (name, dontSendNotification); c.label.setJustificationType (Justification::centredLeft);
    c.label.setFont (Font (FontOptions (12.f))); c.label.setColour (Label::textColourId, FretforgeLook::dim());
    addAndMakeVisible (c.box); addAndMakeVisible (c.label);
    if (auto* p = dynamic_cast<AudioParameterChoice*> (proc.apvts.getParameter (id))) c.box.addItemList (p->choices, 1);
    c.att = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id, c.box);
}

FretforgeEditor::FretforgeEditor (FretforgeProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    addChoice (wave, "wave", "WAVEFORM");
    addKnob (sub, "sub", "SUB OCT"); addKnob (ivlLevel, "ivlLevel", "HARMONY"); addKnob (ivlSemis, "ivlSemis", "INTERVAL", " st");
    addKnob (cutoff, "cutoff", "FILTER", " Hz"); addKnob (dynamics, "dynamics", "DYNAMICS");
    addKnob (glide, "glide", "GLIDE", " ms"); addKnob (release, "release", "RELEASE", " ms"); addKnob (snap, "snap", "SNAP");
    addChoice (root, "root", "KEY"); addChoice (scale, "scale", "SCALE");
    addKnob (dry, "dry", "DRY GUITAR"); addKnob (wet, "wet", "SYNTH"); addKnob (thresh, "thresh", "THRESHOLD", " dB"); addKnob (bend, "bendRange", "MPE BEND", " st");
    midiOut.setLookAndFeel (&look); addAndMakeVisible (midiOut);
    midiAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "midiOut", midiOut);
    setSize (780, 560); startTimerHz (30);
}
FretforgeEditor::~FretforgeEditor()
{
    for (auto* k : { &dry, &wet, &sub, &ivlLevel, &ivlSemis, &cutoff, &dynamics, &glide, &release, &snap, &thresh, &bend }) k->slider.setLookAndFeel (nullptr);
    wave.box.setLookAndFeel (nullptr); root.box.setLookAndFeel (nullptr); scale.box.setLookAndFeel (nullptr); midiOut.setLookAndFeel (nullptr);
}

void FretforgeEditor::paint (Graphics& g)
{
    g.fillAll (FretforgeLook::bg());
    g.setColour (FretforgeLook::text()); g.setFont (Font (FontOptions (26.f, Font::bold)));
    g.drawText ("FRETFORGE", 24, 14, 300, 34, Justification::centredLeft);
    g.setColour (FretforgeLook::dim()); g.setFont (Font (FontOptions (12.f)));
    g.drawText ("polyphonic guitar synth", 26, 44, 300, 16, Justification::centredLeft);

    for (auto* a : { &stringArea, &soundArea, &motionArea, &mixArea }) { g.setColour (FretforgeLook::panel()); g.fillRoundedRectangle (a->toFloat(), 10.f); }
    g.setColour (FretforgeLook::dim()); g.setFont (Font (FontOptions (11.f, Font::bold)));
    g.drawText ("SOUND", soundArea.getX() + 14, soundArea.getY() + 8, 100, 14, Justification::left);
    g.drawText ("TUNING / FEEL", motionArea.getX() + 14, motionArea.getY() + 8, 100, 14, Justification::left);
    g.drawText ("MIX / INPUT / MIDI", mixArea.getX() + 14, mixArea.getY() + 8, 160, 14, Justification::left);

    // string lanes
    const int n = (int) proc.uiActive.size(); auto lane = stringArea.reduced (14, 10); const int laneH = lane.getHeight() / n;
    static const char* names[] = { "6 (low)", "5", "4", "3", "2", "1 (high)" };
    // order tracks by pitch so lanes read low -> high like strings
    std::vector<int> idx; for (int i = 0; i < n; ++i) if (proc.uiActive[(size_t) i]) idx.push_back (i);
    std::sort (idx.begin(), idx.end(), [&] (int a, int b) { return proc.uiPitch[(size_t) a].load() < proc.uiPitch[(size_t) b].load(); });
    for (int l = 0; l < n; ++l)
    {
        auto r = Rectangle<int> (lane.getX(), lane.getY() + l * laneH, lane.getWidth(), laneH).reduced (0, 3);
        g.setColour (FretforgeLook::bg()); g.fillRoundedRectangle (r.toFloat(), 6.f);
        g.setColour (FretforgeLook::dim().withAlpha (0.6f)); g.setFont (Font (FontOptions (11.f)));
        g.drawText (String ("voice ") + String (l + 1), r.getX() + 10, r.getY(), 60, r.getHeight(), Justification::centredLeft);
        if (l < (int) idx.size())
        {
            const size_t k = (size_t) idx[(size_t) l]; const float amp = jlimit (0.f, 1.f, std::pow (proc.uiAmp[k].load() * 5.f, 0.6f));
            auto bar = r.withTrimmedLeft (84).withTrimmedRight (150).reduced (0, 8);
            g.setColour (FretforgeLook::accent().withAlpha (0.25f)); g.fillRoundedRectangle (bar.toFloat(), 4.f);
            g.setColour (FretforgeLook::accent()); g.fillRoundedRectangle (bar.withWidth ((int) (bar.getWidth() * amp)).toFloat(), 4.f);
            g.setColour (FretforgeLook::text()); g.setFont (Font (FontOptions (16.f, Font::bold)));
            g.drawText (noteName (proc.uiPitch[k].load()), r.removeFromRight (140), Justification::centred);
        }
    }
    (void) names;
}

void FretforgeEditor::resized()
{
    auto area = getLocalBounds().reduced (20); area.removeFromTop (58);
    stringArea = area.removeFromTop (170); area.removeFromTop (12);
    const int gap = 12, w = (area.getWidth() - 2 * gap) / 3;
    soundArea = area.removeFromLeft (w); area.removeFromLeft (gap);
    motionArea = area.removeFromLeft (w); area.removeFromLeft (gap);
    mixArea = area;

    auto grid = [] (Rectangle<int> panel, std::initializer_list<Knob*> ks)   // 2 x 2 knob grid under a 66px header zone
    {
        auto a = panel.reduced (8, 0); a.removeFromTop (66);
        const int cw = a.getWidth() / 2, ch = a.getHeight() / 2; int i = 0;
        for (auto* k : ks)
        {
            auto c = Rectangle<int> (a.getX() + (i % 2) * cw, a.getY() + (i / 2) * ch, cw, ch);
            k->label.setBounds (c.removeFromTop (14)); k->slider.setBounds (c); ++i;
        }
    };
    auto combo = [] (Choice& c, Rectangle<int> a) { c.label.setBounds (a.removeFromTop (14)); c.box.setBounds (a.removeFromTop (26)); };

    { auto top = soundArea.reduced (14, 0).withTrimmedTop (24).withHeight (42); combo (wave, top); }
    grid (soundArea, { &sub, &ivlLevel, &ivlSemis, &cutoff });

    { auto top = motionArea.reduced (14, 0).withTrimmedTop (24).withHeight (42); const int hw = top.getWidth() / 2;
      combo (root, top.removeFromLeft (hw - 6)); top.removeFromLeft (12); combo (scale, top); }
    grid (motionArea, { &snap, &glide, &release, &dynamics });

    midiOut.setBounds (mixArea.getX() + 14, mixArea.getY() + 30, mixArea.getWidth() - 28, 30);
    grid (mixArea, { &dry, &wet, &thresh, &bend });
}
