// End-to-end engine test: guitar-like input -> tracker -> synth; measure the synth output spectrum.
#include "../Source/Synth.h"
#include <cstdio>
using namespace fretforge;
static const double SR = 44100;
static std::vector<float> pluck (double f, double len)
{
    std::vector<float> y ((size_t) (len * SR), 0.f); double ph[24] = {};
    for (size_t n = 0; n < y.size(); ++n) { double t = n / SR, s = 0;
        for (int h = 1; h <= 20; ++h) { ph[h] += 2 * M_PI * f * h / SR; s += std::pow (h, -1.2) * std::exp (-t * (0.8 + 0.4 * h)) * std::sin (ph[h]); }
        y[n] = (float) (0.3 * s); }
    return y;
}
static void report (const char* name, std::vector<float> in, SynthParams p, double t0, double t1)
{
    PolyTracker tr; tr.prepare (SR); tr.setThresholdDb (-60); Synth sy; sy.prepare (SR); sy.setParams (p);
    std::vector<float> out (in.size());
    for (size_t n = 0; n < in.size(); ++n) { if (tr.push (in[n])) sy.setTargets (tr.tracksOut()); out[n] = sy.tick(); }
    const int N = 16384; FFT fft (N); std::vector<float> seg (N), mag (N / 2); const size_t s0 = (size_t) (t0 * SR);
    for (int i = 0; i < N; ++i) seg[i] = out[s0 + i] * (0.5f - 0.5f * std::cos (2 * kPi * i / N));
    fft.magnitudes (seg.data(), mag.data());
    printf ("%s  (window %.2fs)  strongest peaks:", name, t0);
    std::vector<std::pair<float,float>> pk; for (int k = 3; k < N / 2 - 1; ++k) if (mag[k] > mag[k-1] && mag[k] >= mag[k+1]) pk.push_back ({ mag[k], (float) (k * SR / N) });
    std::sort (pk.begin(), pk.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    for (int i = 0; i < 4 && i < (int) pk.size(); ++i) printf (" %.1fHz", pk[i].second);
    double rms = 0; for (size_t i = s0; i < s0 + N; ++i) rms += out[i] * out[i]; printf ("   rms=%.4f\n", std::sqrt (rms / N));
    (void) t1;
}
int main()
{
    SynthParams p; p.wave = 0; p.level = 1.f; p.cutoffHz = 12000.f;
    report ("sine, A3 in (expect 220)", pluck (220.0, 2.0), p, 0.4, 0);
    report ("sine, A3 played 40 cents sharp, snap off (expect ~225)", pluck (220.0 * std::pow (2.0, 0.4 / 12), 2.0), p, 0.4, 0);
    p.snap = 1.f; p.root = 9; p.scale = 1;   // A major
    report ("same, snap=1 to A major (expect 220)", pluck (220.0 * std::pow (2.0, 0.4 / 12), 2.0), p, 0.4, 0);
    p.snap = 1.f; p.root = 9; p.scale = 1;
    report ("A#3 (233) snap to A major (expect 246.9 or 220)", pluck (233.08, 2.0), p, 0.4, 0);
    p.snap = 0; p.subLevel = 1.f; p.intervalLevel = 1.f; p.intervalSemis = 7;
    report ("sine + sub + fifth (expect 110, 220, 329.6)", pluck (220.0, 2.0), p, 0.4, 0);
    p.subLevel = 0; p.intervalLevel = 0; p.wave = 2;
    report ("saw, 3 notes", pluck (146.83, 2.0), p, 0.4, 0);
}
