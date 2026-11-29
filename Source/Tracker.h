// Fretforge polyphonic guitar tracker -- original implementation.
// Pipeline: Hann-windowed FFT -> spectral peaks -> harmonic-salience f0 candidates
//           -> greedy multi-f0 extraction with residual suppression -> note tracks.
#pragma once
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>
#include <cstring>

namespace fretforge
{
constexpr float kPi = 3.14159265358979f;

class FFT
{
public:
    explicit FFT (int n) : N (n), re (n), im (n), cs (n / 2), sn (n / 2), rev (n)
    {
        int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[i] = r; }
        for (int i = 0; i < n / 2; ++i) { cs[i] = std::cos (2 * kPi * i / n); sn[i] = -std::sin (2 * kPi * i / n); }
    }
    // in: real input (size N). out: magnitudes (size N/2)
    void magnitudes (const float* in, float* mag)
    {
        for (int i = 0; i < N; ++i) { re[rev[i]] = in[i]; im[rev[i]] = 0; }
        for (int len = 2; len <= N; len <<= 1)
        {
            const int half = len / 2, step = N / len;
            for (int i = 0; i < N; i += len)
                for (int j = 0; j < half; ++j)
                {
                    const float wr = cs[j * step], wi = sn[j * step];
                    const int a = i + j, b = a + half;
                    const float tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
                }
        }
        for (int k = 0; k < N / 2; ++k) mag[k] = std::sqrt (re[k] * re[k] + im[k] * im[k]);
    }
private:
    int N; std::vector<float> re, im, cs, sn; std::vector<int> rev;
};

struct TrackOut
{
    bool  active = false;
    bool  onset  = false;   // true for exactly one analysis hop when a note (re)starts
    float pitch  = 0.f;     // fractional MIDI note
    float amp    = 0.f;     // smoothed amplitude (linear, ~sine peak)
    int   id     = 0;       // increments per new note
};

class PolyTracker
{
public:
    static constexpr int kN = 4096, kHop = 256, kMaxTracks = 6, kMaxPeaks = 64;

    PolyTracker() : fft (kN), ring (kN, 0.f), win (kN), frame (kN), mag (kN / 2) {}

    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        float s = 0; for (int i = 0; i < kN; ++i) { win[i] = 0.5f - 0.5f * std::cos (2 * kPi * i / kN); s += win[i]; }
        for (auto& w : win) w *= 2.f / s;               // sine of amplitude A -> peak magnitude A
        std::fill (ring.begin(), ring.end(), 0.f); wp = 0; hopCount = 0; nextId = 1;
        for (auto& t : tracks) t = Track();
        for (auto& o : out) o = TrackOut();
    }
    void setThresholdDb (float db) { absFloor = std::pow (10.f, db / 20.f); }

    // Feed one sample. Returns true when a new analysis frame was computed (every kHop samples).
    bool push (float x)
    {
        ring[wp] = x; wp = (wp + 1) & (kN - 1);
        if (++hopCount < kHop) return false;
        hopCount = 0; analyse(); return true;
    }
    const std::array<TrackOut, kMaxTracks>& tracksOut() const { return out; }

private:
    struct Peak { float f, a; };
    struct Det  { float pitch, amp; };
    struct Track { int state = 0; float pitch = 0, amp = 0, rawPrev = 0; int hits = 0, miss = 0, id = 0; float lastRaw = 0; };

    FFT fft; std::vector<float> ring, win, frame, mag;
    int wp = 0, hopCount = 0, nextId = 1; float sr = 44100.f, absFloor = 0.0015f;
    std::array<Track, kMaxTracks> tracks; std::array<TrackOut, kMaxTracks> out;

    static float toMidi (float f) { return 69.f + 12.f * std::log2 (f / 440.f); }

    // nearest peak (by frequency) to target within tol cents; returns index or -1
    static int findPeak (const std::vector<Peak>& p, float target, float tolCents)
    {
        auto it = std::lower_bound (p.begin(), p.end(), target, [] (const Peak& a, float v) { return a.f < v; });
        int best = -1; float bd = 1e9f;
        for (int d = -1; d <= 0; ++d)
        {
            int i = (int) (it - p.begin()) + d; if (i < 0 || i >= (int) p.size()) continue;
            float c = std::fabs (1200.f * std::log2 (p[i].f / target));
            if (c < tolCents && c < bd) { bd = c; best = i; }
        }
        return best;
    }

    void analyse()
    {
        for (int i = 0; i < kN; ++i) frame[i] = ring[(wp + i) & (kN - 1)] * win[i];
        fft.magnitudes (frame.data(), mag.data());

        const float binHz = sr / kN;
        const int kLo = std::max (2, (int) (60.f / binHz)), kHi = std::min (kN / 2 - 2, (int) (6500.f / binHz));
        float mx = 0; for (int k = kLo; k < kHi; ++k) mx = std::max (mx, mag[k]);
        const float thr = std::max (absFloor, mx * 0.003f);

        std::vector<Peak> peaks; peaks.reserve (kMaxPeaks * 2);
        if (mx > absFloor)
            for (int k = kLo; k < kHi; ++k)
                if (mag[k] > thr && mag[k] > mag[k - 1] && mag[k] >= mag[k + 1])
                {
                    const float a = std::log (mag[k - 1] + 1e-12f), b = std::log (mag[k] + 1e-12f), c = std::log (mag[k + 1] + 1e-12f);
                    const float den = a - 2 * b + c; const float p = den < -1e-9f ? 0.5f * (a - c) / den : 0.f;
                    peaks.push_back ({ (k + p) * binHz, std::exp (b - 0.25f * (a - c) * p) });
                }
        if ((int) peaks.size() > kMaxPeaks)
        {
            std::nth_element (peaks.begin(), peaks.begin() + kMaxPeaks, peaks.end(), [] (auto& x, auto& y) { return x.a > y.a; });
            peaks.resize (kMaxPeaks); std::sort (peaks.begin(), peaks.end(), [] (auto& x, auto& y) { return x.f < y.f; });
        }

        Det dets[kMaxTracks]; int nDet = extractNotes (peaks, dets);
        updateTracks (dets, nDet);
    }

    int extractNotes (const std::vector<Peak>& peaks, Det* dets)
    {
        if (peaks.size() < 2) { if (peaks.empty()) return 0; }
        std::vector<float> resid (peaks.size()); for (size_t i = 0; i < peaks.size(); ++i) resid[i] = peaks[i].a;

        // candidate f0s: strongest peaks divided by 1..4
        std::vector<int> order (peaks.size()); for (size_t i = 0; i < order.size(); ++i) order[i] = (int) i;
        std::sort (order.begin(), order.end(), [&] (int x, int y) { return peaks[x].a > peaks[y].a; });
        std::vector<float> cands;
        for (size_t n = 0; n < std::min<size_t> (order.size(), 24); ++n)
            for (int h = 1; h <= 4; ++h) { float f0 = peaks[order[n]].f / h; if (f0 >= 70.f && f0 <= 1400.f) cands.push_back (f0); }
        std::sort (cands.begin(), cands.end());
        std::vector<float> uc;
        for (float f : cands) if (uc.empty() || 1200.f * std::log2 (f / uc.back()) > 25.f) uc.push_back (f);

        constexpr int H = 12; constexpr float tol = 32.f;
        auto salience = [&] (float f0, int* matchIdx, int& matched, bool& hasFund)
        {
            float S = 0; matched = 0; hasFund = false;
            for (int h = 0; h < H; ++h) matchIdx[h] = -1;
            for (int h = 1; h <= H; ++h)
            {
                const float t = f0 * h; if (t > 6500.f) break;
                int i = findPeak (peaks, t, tol + 2.f * h);
                if (i >= 0 && resid[i] > 0) { matchIdx[h - 1] = i; S += std::sqrt (resid[i]) / (1.f + 0.1f * (h - 1)); ++matched; if (h == 1) hasFund = true; }
            }
            if (! hasFund) S *= 0.6f;
            return S;
        };

        int nOut = 0; float firstS = 0;
        for (int iter = 0; iter < 10 && nOut < kMaxTracks; ++iter)
        {
            float bestS = 0, bestF = 0; int bestIdx[H], bm = 0;
            for (float f0 : uc)
            {
                int idx[H], m; bool hf; const float S = salience (f0, idx, m, hf);
                if (m < (f0 > 400.f ? 2 : 3)) continue;
                if (S > bestS) { bestS = S; bestF = f0; std::memcpy (bestIdx, idx, sizeof idx); bm = m; }
            }
            if (bestS <= 0) break;
            if (firstS <= 0) firstS = bestS; else if (bestS < 0.30f * firstS) break;
            (void) bm;

            // refine f0 using matched harmonics, weight = residual amp * h
            float num = 0, den = 0, e = 0;
            for (int h = 1; h <= H; ++h) { int i = bestIdx[h - 1]; if (i < 0) continue; const float w = resid[i] * h; num += w * peaks[i].f / h; den += w; if (h <= 8) e += resid[i] * resid[i]; }
            if (den <= 0) break;
            const float f0 = num / den;
            if (f0 > 0 && std::sqrt (e) > absFloor)
            {
                const float m = toMidi (f0); bool dup = false;
                for (int j = 0; j < nOut; ++j) if (std::fabs (dets[j].pitch - m) < 0.6f) dup = true;
                if (! dup) dets[nOut++] = { m, std::sqrt (e) };
            }
            // envelope-based subtraction: a note's partial is predicted from its neighbouring harmonics;
            // a partial that sticks out above that smooth envelope is shared with another note, so the excess stays
            float amp[H]; for (int h = 0; h < H; ++h) amp[h] = bestIdx[h] >= 0 ? resid[bestIdx[h]] : 0.f;
            for (int h = 1; h <= H; ++h)
            {
                int i = bestIdx[h - 1]; if (i < 0) continue;
                const float lo = h > 1 ? amp[h - 2] : 0.f, hi = h < H ? amp[h] : 0.f;
                float env;
                if (lo > 0 && hi > 0) env = std::sqrt (lo * hi); else if (lo > 0) env = lo; else if (hi > 0) env = hi; else env = amp[h - 1];
                const float pred = std::min (amp[h - 1], env * 1.25f);
                resid[i] = std::max (amp[h - 1] - pred, 0.03f * amp[h - 1]);
            }
        }
        return nOut;
    }

    void updateTracks (const Det* dets, int nDet)
    {
        for (auto& o : out) o.onset = false;
        bool used[kMaxTracks] = {};
        // greedy nearest matching
        struct Pair { float d; int t, k; }; std::vector<Pair> pairs;
        for (int t = 0; t < kMaxTracks; ++t) if (tracks[t].state > 0)
            for (int k = 0; k < nDet; ++k) { float d = std::fabs (dets[k].pitch - tracks[t].pitch); if (d < 1.2f) pairs.push_back ({ d, t, k }); }
        std::sort (pairs.begin(), pairs.end(), [] (auto& a, auto& b) { return a.d < b.d; });
        bool tUsed[kMaxTracks] = {};
        for (auto& p : pairs)
        {
            if (tUsed[p.t] || used[p.k]) continue; tUsed[p.t] = used[p.k] = true;
            Track& tr = tracks[p.t]; const Det& d = dets[p.k];
            tr.miss = 0; ++tr.hits;
            if (tr.state == 1) { tr.pitch = 0.5f * (tr.pitch + d.pitch); tr.amp = std::max (tr.amp, d.amp);
                if (tr.hits >= 2) { tr.state = 2; tr.id = nextId++; out[p.t].onset = true; } }
            else
            {
                if (p.d > 0.8f) { tr.id = nextId++; out[p.t].onset = true; tr.pitch = d.pitch; }  // hammer-on / pull-off
                else tr.pitch += 0.6f * (d.pitch - tr.pitch);
                if (d.amp > 2.0f * tr.lastRaw && d.amp > 4.f * absFloor) { tr.id = nextId++; out[p.t].onset = true; }   // re-pluck
                tr.amp += (d.amp > tr.amp ? 0.7f : 0.25f) * (d.amp - tr.amp);
            }
            tr.lastRaw = d.amp;
        }
        for (int t = 0; t < kMaxTracks; ++t) if (tracks[t].state > 0 && ! tUsed[t])
        {
            Track& tr = tracks[t]; ++tr.miss; tr.amp *= 0.85f;
            if (tr.state == 1 || tr.miss >= 3) tr = Track();
        }
        for (int k = 0; k < nDet; ++k) if (! used[k])
        {
            int slot = -1; for (int t = 0; t < kMaxTracks; ++t) if (tracks[t].state == 0) { slot = t; break; }
            if (slot < 0) continue;
            tracks[slot] = Track(); tracks[slot].state = 1; tracks[slot].pitch = dets[k].pitch; tracks[slot].amp = dets[k].amp; tracks[slot].lastRaw = dets[k].amp; tracks[slot].hits = 1;
        }
        for (int t = 0; t < kMaxTracks; ++t)
        {
            out[t].active = tracks[t].state == 2; out[t].pitch = tracks[t].pitch; out[t].amp = tracks[t].amp; out[t].id = tracks[t].id;
        }
    }
};
} // namespace fretforge
