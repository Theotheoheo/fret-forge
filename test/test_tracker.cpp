#include "../Source/Tracker.h"
#include <cstdio>
#include <random>
using namespace fretforge;
static const double SR = 44100;

// additive plucked string: slightly inharmonic, per-harmonic decay, pluck noise burst
static double ROLL = 1.1;
struct Pluck { double f, t0, dur, amp; double bendTo = 0, bendT0 = 0, bendT1 = 0; };
static void render (std::vector<float>& y, const Pluck& p)
{
    std::mt19937 rng (7); std::uniform_real_distribution<float> u (-1, 1);
    double ph[24] = {}; 
    for (size_t n = 0; n < y.size(); ++n)
    {
        double t = n / SR - p.t0; if (t < 0 || t > p.dur) continue;
        double semis = 0; if (p.bendTo != 0) { double x = (t - p.bendT0) / (p.bendT1 - p.bendT0); x = std::clamp (x, 0.0, 1.0); semis = p.bendTo * x; }
        double f = p.f * std::pow (2.0, semis / 12);
        double s = 0;
        for (int h = 1; h <= 20; ++h)
        {
            double fh = f * h * std::sqrt (1 + 0.0001 * h * h); if (fh > 10000) break;
            ph[h] += 2 * M_PI * fh / SR;
            s += (1.0 / std::pow (h, ROLL)) * std::exp (-t * (1.5 + 0.5 * h)) * std::sin (ph[h]);
        }
        double noise = t < 0.01 ? u (rng) * 0.3 * (1 - t / 0.01) : 0;
        y[n] += (float) (p.amp * (s + noise));
    }
}
static double midi (double f) { return 69 + 12 * std::log2 (f / 440); }

static void run (const char* name, std::vector<Pluck> notes, double len, std::vector<double> checkTimes)
{
    std::vector<float> y ((size_t) (len * SR), 0.f); for (auto& p : notes) render (y, p);
    PolyTracker tr; tr.prepare (SR); tr.setThresholdDb (-60);
    printf ("\n== %s ==\n expected:", name); for (auto& p : notes) printf (" %.2f", midi (p.f)); printf ("\n");
    size_t ci = 0; int frames = 0; double firstOnset[6] = { -1, -1, -1, -1, -1, -1 };
    for (size_t n = 0; n < y.size(); ++n)
        if (tr.push (y[n]))
        {
            ++frames; double t = (n + 1) / SR; auto& o = tr.tracksOut();
            for (int i = 0; i < 6; ++i) if (o[i].onset && firstOnset[i] < 0) firstOnset[i] = t;
            if (ci < checkTimes.size() && t >= checkTimes[ci])
            {
                printf (" t=%.2f:", t); for (int i = 0; i < 6; ++i) if (o[i].active) printf (" %.2f(%.3f)", o[i].pitch, o[i].amp); printf ("\n"); ++ci;
            }
        }
    printf (" onset times:"); for (double v : firstOnset) if (v >= 0) printf (" %.3f", v); printf ("\n");
}
int main()
{
    for (double r : { 0.4, 0.8, 1.8 }) { ROLL = r; printf ("\n##### rolloff %.1f", r);
      run ("single E2", { { 82.41, 0.2, 1.5, 0.3 } }, 1.5, { 0.5, 1.0 });
      run ("single D4", { { 293.66, 0.2, 1.5, 0.3 } }, 1.5, { 0.5, 1.0 });
      run ("open E major", { { 82.41, 0.2, 2, 0.15 }, { 123.47, 0.2, 2, 0.15 }, { 164.81, 0.2, 2, 0.15 }, { 207.65, 0.2, 2, 0.15 }, { 246.94, 0.2, 2, 0.15 }, { 329.63, 0.2, 2, 0.15 } }, 1.5, { 0.5, 1.0 });
      run ("octave A2+A3", { { 110.0, 0.2, 2, 0.2 }, { 220.0, 0.2, 2, 0.2 } }, 1.5, { 0.5, 1.0 }); }
    ROLL = 1.1;
    run ("single E2 (82.4Hz)", { { 82.41, 0.2, 2.0, 0.3 } }, 2.0, { 0.4, 0.8, 1.5 });
    run ("single A3 (220Hz)", { { 220.0, 0.2, 2.0, 0.3 } }, 2.0, { 0.4, 1.0 });
    run ("single E5 (659Hz)", { { 659.26, 0.2, 2.0, 0.3 } }, 2.0, { 0.4, 1.0 });
    run ("open E major (E2 B2 E3 G#3 B3 E4)", { { 82.41, 0.2, 2, 0.15 }, { 123.47, 0.2, 2, 0.15 }, { 164.81, 0.2, 2, 0.15 }, { 207.65, 0.2, 2, 0.15 }, { 246.94, 0.2, 2, 0.15 }, { 329.63, 0.2, 2, 0.15 } }, 2.0, { 0.5, 1.0, 1.6 });
    run ("power chord E2+B2+E3", { { 82.41, 0.2, 2, 0.2 }, { 123.47, 0.2, 2, 0.2 }, { 164.81, 0.2, 2, 0.2 } }, 2.0, { 0.5, 1.2 });
    run ("octave A2+A3", { { 110.0, 0.2, 2, 0.2 }, { 220.0, 0.2, 2, 0.2 } }, 2.0, { 0.5, 1.2 });
    run ("two notes in sequence: A2 then C3 at 1.0s", { { 110.0, 0.2, 2, 0.25 }, { 130.81, 1.0, 1.0, 0.25 } }, 2.0, { 0.6, 1.4 });
    run ("G4 with 2-semitone bend", { { 392.0, 0.2, 2, 0.3, 2.0, 0.6, 1.0 } }, 2.0, { 0.5, 0.8, 1.2 });
    run ("quiet noise only", {}, 0.5, { 0.4 });
}
