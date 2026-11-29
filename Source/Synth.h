// Fretforge synth: one voice per tracked string, driven by tracker output.
#pragma once
#include "Tracker.h"
#include <array>

namespace fretforge
{
struct SynthParams
{
    int   wave = 2;            // 0 sine, 1 triangle, 2 saw, 3 square
    float subLevel = 0.f;      // -1 octave layer (0..1)
    float intervalSemis = 7.f; // harmony layer offset in semitones
    float intervalLevel = 0.f; // 0..1
    float cutoffHz = 4000.f;
    float dynamics = 0.5f;     // how much playing dynamics open the filter (0..1)
    float glideMs = 0.f;
    float snap = 0.f;          // 0..1 amount of quantisation to key
    int   root = 0;            // 0..11
    int   scale = 0;           // see scaleMask
    float releaseMs = 80.f;
    float level = 0.7f;
};

inline const bool* scaleMask (int scale)
{
    static const bool masks[6][12] = {
        { 1,1,1,1,1,1,1,1,1,1,1,1 },   // chromatic
        { 1,0,1,0,1,1,0,1,0,1,0,1 },   // major
        { 1,0,1,1,0,1,0,1,1,0,1,0 },   // natural minor
        { 1,0,0,1,0,1,0,1,0,0,1,0 },   // minor pentatonic
        { 1,0,1,0,1,0,0,1,0,1,0,0 },   // major pentatonic
        { 1,0,1,1,0,1,0,1,0,1,1,0 } }; // dorian
    return masks[std::clamp (scale, 0, 5)];
}

class Synth
{
public:
    void prepare (double sampleRate) { sr = (float) sampleRate; reset(); }
    void reset () { for (auto& v : voices) v = Voice(); }
    void setParams (const SynthParams& p) { prm = p; }
    const SynthParams& params() const { return prm; }

    // Quantise a fractional MIDI pitch to the chosen key/scale by prm.snap (0..1)
    float snapped (float pitch) const
    {
        if (prm.snap <= 0.001f) return pitch;
        const bool* m = scaleMask (prm.scale); const int base = (int) std::floor (pitch + 0.5f);
        float best = pitch, bd = 1e9f;
        for (int d = -6; d <= 6; ++d) { const int n = base + d; const int pc = ((n - prm.root) % 12 + 12) % 12;
            if (m[pc] && std::fabs ((float) n - pitch) < bd) { bd = std::fabs ((float) n - pitch); best = (float) n; } }
        return pitch + prm.snap * (best - pitch);
    }

    // Call after every tracker hop (~every 256 samples).
    void setTargets (const std::array<TrackOut, PolyTracker::kMaxTracks>& tr)
    {
        const float cut = std::clamp (prm.cutoffHz, 40.f, 0.45f * sr);
        for (int i = 0; i < PolyTracker::kMaxTracks; ++i)
        {
            Voice& v = voices[i]; const TrackOut& t = tr[i];
            v.active = t.active;
            if (t.active)
            {
                v.targetPitch = snapped (t.pitch);
                if (! v.sounding) { v.pitch = v.targetPitch; v.sounding = true; }
                else if (t.onset && prm.glideMs <= 0.f) v.pitch = v.targetPitch;
                // map tracked amplitude -> gain with gentle compression
                v.targetGain = std::min (1.f, std::pow (t.amp * 5.f, 0.6f));
                const float fc = cut * (1.f + prm.dynamics * 6.f * v.targetGain * v.targetGain);
                v.lpCoef = 1.f - std::exp (-2.f * kPi * std::min (fc, 0.45f * sr) / sr);
            }
            else v.targetGain = 0.f;
        }
        glideCoef = prm.glideMs <= 0.5f ? 1.f : 1.f - std::exp (-1.f / (0.001f * prm.glideMs * sr));
        atkCoef = 1.f - std::exp (-1.f / (0.003f * sr));
        relCoef = 1.f - std::exp (-1.f / (0.001f * std::max (5.f, prm.releaseMs) * sr));
    }

    float tick()
    {
        float sum = 0;
        for (auto& v : voices)
        {
            if (! v.sounding) continue;
            v.pitch += glideCoef * (v.targetPitch - v.pitch);
            v.gain  += (v.targetGain > v.gain ? atkCoef : relCoef) * (v.targetGain - v.gain);
            if (! v.active && v.gain < 1e-4f) { v = Voice(); continue; }
            const float f0 = midiToHz (v.pitch);
            float s = osc (v.ph[0], f0, prm.wave);
            if (prm.subLevel > 0.f)      s += prm.subLevel * osc (v.ph[1], f0 * 0.5f, prm.wave == 3 ? 3 : 0);
            if (prm.intervalLevel > 0.f) s += prm.intervalLevel * osc (v.ph[2], f0 * std::pow (2.f, prm.intervalSemis / 12.f), prm.wave);
            v.lp1 += v.lpCoef * (s - v.lp1); v.lp2 += v.lpCoef * (v.lp1 - v.lp2);
            sum += v.lp2 * v.gain;
        }
        return sum * prm.level * 0.5f;
    }

    // exposed so the processor can mirror what the synth is playing as MIDI
    float voicePitch (int i) const { return voices[i].targetPitch; }

private:
    struct Voice
    {
        bool active = false, sounding = false; float pitch = 60, targetPitch = 60, gain = 0, targetGain = 0, lp1 = 0, lp2 = 0, lpCoef = 0.2f; double ph[3] = { 0, 0, 0 };
    };
    std::array<Voice, PolyTracker::kMaxTracks> voices; SynthParams prm; float sr = 44100.f, glideCoef = 1, atkCoef = 0.1f, relCoef = 0.01f;

    static float midiToHz (float m) { return 440.f * std::pow (2.f, (m - 69.f) / 12.f); }
    static float polyBlep (float t, float dt) { if (t < dt) { t /= dt; return t + t - t * t - 1.f; } if (t > 1.f - dt) { t = (t - 1.f) / dt; return t * t + t + t + 1.f; } return 0.f; }
    float osc (double& ph, float f, int wave) const
    {
        const float dt = std::min (0.45f, f / sr); ph += dt; if (ph >= 1.0) ph -= 1.0; const float t = (float) ph;
        switch (wave)
        {
            case 0:  return std::sin (2.f * kPi * t);
            case 1:  return 4.f * std::fabs (t - 0.5f) - 1.f;
            case 3:  { float s = t < 0.5f ? 1.f : -1.f; s += polyBlep (t, dt); s -= polyBlep (std::fmod (t + 0.5f, 1.f), dt); return s * 0.7f; }
            default: return (2.f * t - 1.f - polyBlep (t, dt)) * 0.8f;
        }
    }
};
} // namespace fretforge
