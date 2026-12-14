// Offline post-processing for separated stems (no JUCE):
//  - bleed clean-up: sharpened Wiener re-masking against the original mix, an activity gate,
//    a hit-synchronous gate for drum pieces and a harmonic mask for the bass
//  - drum piece transcription: hits, tom pitch groups, cymbal types
//  - drum rebuild: re-trigger the cleanest real hits of each piece (keeps the kit's own sound,
//    the original timing and dynamics, removes all spill)
#pragma once
#include "../dsp/Analyzer.h"
#include "../dsp/FFT.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <map>
#include <numeric>
#include <vector>

namespace a2m::stems
{
using Channel = std::vector<float>;

struct StereoStem
{
    Channel l, r;
    int size() const { return (int) l.size(); }
};

inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }

//==============================================================================
// Streaming STFT helper: sqrt-Hann analysis + synthesis, 75 % overlap (perfect reconstruction).
struct Stft
{
    explicit Stft (int n = 4096) : N (n), H (n / 4), fft (n), win ((size_t) n)
    {
        for (int i = 0; i < N; ++i) win[(size_t) i] = std::sqrt (0.5f - 0.5f * std::cos (2.0f * 3.14159265f * i / N));
    }
    const int N, H;
    FFT fft;
    std::vector<float> win;
    static constexpr float olaGain = 1.0f / 2.0f; // sum of hann over hops of N/4 is 2

    void analyse (const float* x, int len, int start, std::complex<float>* out) const
    {
        for (int i = 0; i < N; ++i)
        {
            const int p = start + i;
            out[i] = { (p >= 0 && p < len) ? x[p] * win[(size_t) i] : 0.0f, 0.0f };
        }
        fft.perform (out, false);
    }
    void synthesise (std::complex<float>* spec, float* y, int len, int start) const
    {
        fft.perform (spec, true);
        const float s = olaGain / (float) N;
        for (int i = 0; i < N; ++i)
        {
            const int p = start + i;
            if (p >= 0 && p < len) y[p] += spec[i].real() * win[(size_t) i] * s;
        }
    }
};

//==============================================================================
// Spill removal between stems. For every time-frequency bin each stem's share of the total is
// computed; where a stem only holds a small share (it is leakage from a louder instrument) it is
// turned down smoothly, while bins it shares substantially are left untouched. Unlike a sharpened
// Wiener re-mask this never hands one instrument's harmonics to another, so nothing is smeared.
// strength 0..1. Gains are smoothed over time to avoid "musical noise".
inline void suppressBleed (std::vector<StereoStem>& stems, int len, float strength,
                           const std::atomic<bool>& cancel, const std::function<void (float)>& progress)
{
    if (stems.size() < 2 || strength <= 0.0f) return;
    Stft st (4096);
    const int N = st.N, H = st.H, S = (int) stems.size(), B = N / 2 + 1;
    const float lo = 0.01f + 0.12f * strength * strength, hi = 0.08f + 0.39f * strength; // share where gain is 0 .. 1
    const float floorGain = dbToGain (-12.0f - 24.0f * strength);
    std::vector<std::vector<float>> outL ((size_t) S, std::vector<float> ((size_t) len, 0.0f)), outR = outL;
    std::vector<std::vector<std::complex<float>>> sSpec ((size_t) S * 2, std::vector<std::complex<float>> ((size_t) N));
    std::vector<float> pw ((size_t) S), prevG ((size_t) S * (size_t) B, 1.0f);
    const int frames = (len + N) / H + 1;
    for (int f = 0; f < frames; ++f)
    {
        if (cancel.load()) return;
        const int start = f * H - N + H;
        for (int s = 0; s < S; ++s)
        {
            st.analyse (stems[(size_t) s].l.data(), len, start, sSpec[(size_t) s * 2].data());
            st.analyse (stems[(size_t) s].r.data(), len, start, sSpec[(size_t) s * 2 + 1].data());
        }
        for (int b = 0; b < B; ++b)
        {
            float sum = 1.0e-20f;
            for (int s = 0; s < S; ++s)
            {
                pw[(size_t) s] = std::norm (sSpec[(size_t) s * 2][(size_t) b]) + std::norm (sSpec[(size_t) s * 2 + 1][(size_t) b]);
                sum += pw[(size_t) s];
            }
            for (int s = 0; s < S; ++s)
            {
                const float share = pw[(size_t) s] / sum;
                float g = std::clamp ((share - lo) / (hi - lo), 0.0f, 1.0f);
                g = floorGain + (1.0f - floorGain) * g * g * (3.0f - 2.0f * g);
                auto& pg = prevG[(size_t) s * (size_t) B + (size_t) b];
                g = std::max (g, (0.65f - 0.35f * strength) * pg + (0.35f + 0.35f * strength) * g); // fast to open, slower to close
                pg = g;
                for (int c = 0; c < 2; ++c)
                {
                    auto& v = sSpec[(size_t) s * 2 + (size_t) c];
                    v[(size_t) b] *= g;
                    if (b > 0 && b < N / 2) v[(size_t) (N - b)] = std::conj (v[(size_t) b]);
                }
            }
        }
        for (int s = 0; s < S; ++s)
        {
            st.synthesise (sSpec[(size_t) s * 2].data(), outL[(size_t) s].data(), len, start);
            st.synthesise (sSpec[(size_t) s * 2 + 1].data(), outR[(size_t) s].data(), len, start);
        }
        if (progress && f % 64 == 0) progress ((float) f / (float) frames);
    }
    for (int s = 0; s < S; ++s) { stems[(size_t) s].l.swap (outL[(size_t) s]); stems[(size_t) s].r.swap (outR[(size_t) s]); }
}

//==============================================================================
// Smoothly turns a stem down where it is far below its own playing level or only a faint share
// of the mix: removes low-level spill in passages where the instrument does not play.
inline void activityGate (StereoStem& s, const float* mixL, const float* mixR, double sr, float strength)
{
    const int len = s.size();
    const int win = std::max (64, (int) (sr * 0.02));
    const int nW = len / win + 1;
    std::vector<float> lev ((size_t) nW, -120.0f), share ((size_t) nW, -120.0f);
    for (int k = 0; k < nW; ++k)
    {
        double e = 0.0, m = 0.0;
        for (int i = k * win; i < std::min (len, (k + 1) * win); ++i)
        {
            e += 0.5 * ((double) s.l[(size_t) i] * s.l[(size_t) i] + (double) s.r[(size_t) i] * s.r[(size_t) i]);
            m += 0.5 * ((double) mixL[i] * mixL[i] + (double) mixR[i] * mixR[i]);
        }
        lev[(size_t) k] = (float) (10.0 * std::log10 (e / win + 1e-14));
        share[(size_t) k] = (float) (10.0 * std::log10 ((e + 1e-14) / (m + 1e-12)));
    }
    std::vector<float> sorted = lev;
    std::sort (sorted.begin(), sorted.end());
    const float loud = sorted[(size_t) (0.95 * (nW - 1))];
    const float range = 50.0f - 22.0f * strength;   // dB below the stem's loud level
    const float minShare = -34.0f + 14.0f * strength;
    const float floorDb = -18.0f - 42.0f * strength;
    // target gain per window, with 150 ms hold
    std::vector<float> g ((size_t) nW, 1.0f);
    const int hold = std::max (1, (int) (0.15 * sr / win));
    int open = -1000000;
    for (int k = 0; k < nW; ++k)
    {
        const bool active = lev[(size_t) k] > loud - range && share[(size_t) k] > minShare;
        if (active) open = k;
        g[(size_t) k] = (k - open <= hold) ? 1.0f : dbToGain (floorDb);
    }
    // per-sample smoothing: 5 ms attack (looks ahead one window), 120 ms release
    const float att = std::exp (-1.0f / (float) (0.005 * sr)), rel = std::exp (-1.0f / (float) (0.12 * sr));
    float cur = g[0];
    for (int i = 0; i < len; ++i)
    {
        const int k = std::min (nW - 1, (i + win) / win); // look one window ahead so attacks are not cut
        const float target = std::max (g[(size_t) std::min (nW - 1, i / win)], g[(size_t) k]);
        cur = target > cur ? target + (cur - target) * att : target + (cur - target) * rel;
        s.l[(size_t) i] *= cur;
        s.r[(size_t) i] *= cur;
    }
}

//==============================================================================
// Drum piece gate: open just before each detected hit, stay open for the piece's ring time.
inline void hitGate (StereoStem& s, const std::vector<int>& onsets, double sr, double ringSec, float strength)
{
    if (onsets.empty()) return;
    const int len = s.size();
    const float floorG = dbToGain (-20.0f - 50.0f * strength);
    std::vector<float> target ((size_t) len, floorG);
    const int pre = (int) (0.004 * sr), ring = (int) (ringSec * sr);
    for (int on : onsets)
        for (int i = std::max (0, on - pre); i < std::min (len, on + ring); ++i) target[(size_t) i] = 1.0f;
    const float att = std::exp (-1.0f / (float) (0.001 * sr)), rel = std::exp (-1.0f / (float) (0.06 * sr));
    float cur = floorG;
    for (int i = 0; i < len; ++i)
    {
        const float t = target[(size_t) i];
        cur = t > cur ? t + (cur - t) * att : t + (cur - t) * rel;
        s.l[(size_t) i] *= cur;
        s.r[(size_t) i] *= cur;
    }
}

//==============================================================================
struct NoteSpan { double startSec, endSec; int note; };

// Keeps the harmonics of the detected notes (and everything below 20 Hz above the fundamental
// band edge) and turns the rest down: for monophonic parts such as bass.
// Chords work too (every sounding note's harmonics are kept). `keepAttackSec` leaves the first moments of each
// note untouched so picking, hammer and breath attacks survive.
inline void harmonicMask (StereoStem& s, const std::vector<NoteSpan>& notes, double sr, float strength,
                          const std::atomic<bool>& cancel, double keepAttackSec = 0.0, bool silenceGaps = false,
                          double widthCents = 60.0)
{
    if (notes.empty()) return;
    Stft st (4096);
    const int N = st.N, H = st.H, len = s.size();
    const float floorG = dbToGain (-8.0f - 22.0f * strength);
    StereoStem out { Channel ((size_t) len, 0.0f), Channel ((size_t) len, 0.0f) };
    std::vector<std::complex<float>> spec ((size_t) N);
    std::vector<float> mask ((size_t) N / 2 + 1);
    const int frames = (len + N) / H + 1;
    size_t ni = 0;
    for (int f = 0; f < frames; ++f)
    {
        if (cancel.load()) return;
        const int start = f * H - N + H;
        const double centre = (start + N * 0.5) / sr;
        while (ni < notes.size() && notes[ni].endSec < centre - 0.1) ++ni;
        std::fill (mask.begin(), mask.end(), floorG);
        bool any = false, attack = false;
        for (size_t j = ni; j < notes.size() && notes[j].startSec < centre + 0.06; ++j)
        {
            if (notes[j].endSec + 0.08 < centre) continue;
            any = true;
            if (keepAttackSec > 0.0 && centre >= notes[j].startSec - 0.01 && centre <= notes[j].startSec + keepAttackSec) attack = true;
            const double f0 = 440.0 * std::pow (2.0, (notes[j].note - 69) / 12.0);
            for (int h = 1; h * f0 < sr * 0.5; ++h)
            {
                const double fh = h * f0;
                const double bw = std::max ((silenceGaps ? 1.5 : 2.5) * sr / N, fh * (std::pow (2.0, widthCents / 1200.0) - 1.0)); // +-cents or bins
                const int b0 = std::max (0, (int) std::floor ((fh - bw) * N / sr)), b1 = std::min (N / 2, (int) std::ceil ((fh + bw) * N / sr));
                for (int b = b0; b <= b1; ++b) mask[(size_t) b] = 1.0f;
            }
        }
        if (attack || (! any && ! silenceGaps)) std::fill (mask.begin(), mask.end(), 1.0f); // outside notes the activity gate decides
        for (int c = 0; c < 2; ++c)
        {
            const auto& x = c == 0 ? s.l : s.r;
            st.analyse (x.data(), len, start, spec.data());
            for (int b = 0; b <= N / 2; ++b)
            {
                spec[(size_t) b] *= mask[(size_t) b];
                if (b > 0 && b < N / 2) spec[(size_t) (N - b)] = std::conj (spec[(size_t) b]);
            }
            st.synthesise (spec.data(), (c == 0 ? out.l : out.r).data(), len, start);
        }
    }
    s.l.swap (out.l);
    s.r.swap (out.r);
}

//==============================================================================
// Drum piece transcription
struct DrumHit { int sample; int note; int velocity; float peak; };

// Onsets of one isolated drum piece using the detector's drum mode (onset times only).
inline std::vector<DrumHit> detectHits (const StereoStem& s, double sr, Settings base, int note, double minGapSec)
{
    const int len = s.size();
    std::vector<float> mono ((size_t) len);
    for (int i = 0; i < len; ++i) mono[(size_t) i] = 0.5f * (s.l[(size_t) i] + s.r[(size_t) i]);
    (void) base;
    // Isolated drum pieces: an energy-rise onset detector is more reliable than the full-kit detector
    // (which expects several drums competing in one signal). 5.8 ms hops, 11.6 ms windows.
    const int hop = 256, win = 512;
    const int frames = len / hop;
    std::vector<float> db ((size_t) std::max (frames, 1), -140.0f);
    for (int k = 0; k < frames; ++k)
    {
        double e = 0.0;
        const int a = k * hop, b = std::min (len, a + win);
        for (int i = a; i < b; ++i) e += (double) mono[(size_t) i] * mono[(size_t) i];
        db[(size_t) k] = (float) (10.0 * std::log10 (e / std::max (1, b - a) + 1.0e-14));
    }
    std::vector<float> sorted (db);
    std::sort (sorted.begin(), sorted.end());
    const float ref = sorted.empty() ? -140.0f : sorted[(size_t) (0.99 * (sorted.size() - 1))];
    const float floorDb = std::max (ref - 40.0f, -60.0f); // ignore leftover noise in near-empty pieces
    const int look = 7; // ~40 ms
    std::vector<int> on;
    int skipUntil = -1;
    for (int k = 0; k < frames; ++k)
    {
        if (k <= skipUntil || db[(size_t) k] < floorDb) continue;
        float mn = k > 0 ? db[(size_t) k] : -140.0f;
        for (int j = std::max (0, k - look); j < k; ++j) mn = std::min (mn, db[(size_t) j]);
        if (db[(size_t) k] - mn < 9.0f) continue;
        // The separation model leaves a faint pre-echo before transients, so the first rising frame can be
        // 30-50 ms early. Use the steepest rise within the next ~70 ms and stop at the attack peak.
        int best = k, peakF = k;
        float bestSlope = -1.0e9f;
        for (int j = k; j < std::min (frames, k + 12); ++j)
        {
            const float slope = db[(size_t) j] - (j > 0 ? db[(size_t) j - 1] : -140.0f);
            if (slope > bestSlope) { bestSlope = slope; best = j; }
            if (db[(size_t) j] > db[(size_t) peakF]) peakF = j;
            if (j > best + 2 && db[(size_t) j] < db[(size_t) peakF] - 3.0f) break;
        }
        skipUntil = std::max (peakF, best) + 1;
        // exact start: first sample reaching 30% of the attack peak around the steepest frame
        const int a = std::max (0, best * hop - hop), b = std::min (len, best * hop + win + (int) (0.01 * sr));
        float pk = 0.0f;
        for (int i = a; i < b; ++i) pk = std::max (pk, std::abs (mono[(size_t) i]));
        int t = best * hop;
        for (int i = a; i < b; ++i) if (std::abs (mono[(size_t) i]) >= 0.3f * pk) { t = i; break; }
        on.push_back (t);
    }
    std::vector<DrumHit> hits;
    const int gap = (int) (minGapSec * sr);
    for (int t : on)
    {
        if (! hits.empty() && t - hits.back().sample < gap) continue;
        float pk = 0.0f;
        for (int i = std::max (0, t - (int) (0.003 * sr)); i < std::min (len, t + (int) (0.04 * sr)); ++i)
            pk = std::max ({ pk, std::abs (s.l[(size_t) i]), std::abs (s.r[(size_t) i]) });
        // ringing / flam of the previous hit: close behind it and clearly quieter
        if (! hits.empty() && t - hits.back().sample < (int) (0.09 * sr) && pk < 0.75f * hits.back().peak) continue;
        hits.push_back ({ t, note, 100, pk });
    }
    // drop spill: hits far below the piece's typical level
    if (! hits.empty())
    {
        std::vector<float> pk;
        for (auto& h : hits) pk.push_back (h.peak);
        std::sort (pk.begin(), pk.end());
        const float ref = pk[(size_t) (0.9 * (pk.size() - 1))];
        const float minPk = ref * dbToGain (-26.0f);
        hits.erase (std::remove_if (hits.begin(), hits.end(), [&] (const DrumHit& h) { return h.peak < minPk; }), hits.end());
        for (auto& h : hits)
        {
            const float rel = std::clamp (20.0f * std::log10 (h.peak / (ref + 1e-9f) + 1e-9f), -26.0f, 3.0f);
            h.velocity = std::clamp ((int) std::lround (112.0f + rel * 3.8f), 1, 127);
        }
    }
    return hits;
}

// Toms: group hits by pitch into up to three drums (high 50, mid 47, floor 43).
inline void classifyToms (std::vector<DrumHit>& hits, const StereoStem& s, double sr)
{
    if (hits.empty()) return;
    std::vector<double> f0s;
    const int w = (int) (0.08 * sr), lagMin = (int) (sr / 400.0), lagMax = (int) (sr / 45.0);
    for (auto& h : hits)
    {
        const int a = h.sample + (int) (0.01 * sr);
        double best = 0.0; int bestLag = 0;
        for (int lag = lagMin; lag <= lagMax; ++lag)
        {
            double c = 0.0, e0 = 0.0, e1 = 0.0;
            for (int i = 0; i < w; i += 2)
            {
                const int p = a + i;
                if (p + lag >= s.size()) break;
                const double x0 = s.l[(size_t) p] + s.r[(size_t) p], x1 = s.l[(size_t) (p + lag)] + s.r[(size_t) (p + lag)];
                c += x0 * x1; e0 += x0 * x0; e1 += x1 * x1;
            }
            const double r = c / (std::sqrt (e0 * e1) + 1e-12);
            if (r > best) { best = r; bestLag = lag; }
        }
        f0s.push_back (bestLag > 0 ? sr / bestLag : 100.0);
    }
    // 1-D k-means in log frequency, k chosen by spread
    std::vector<double> lf;
    for (double f : f0s) lf.push_back (std::log2 (f));
    const double mn = *std::min_element (lf.begin(), lf.end()), mx = *std::max_element (lf.begin(), lf.end());
    const int k = (mx - mn) < 0.25 ? 1 : ((mx - mn) < 0.6 ? 2 : 3);
    std::vector<double> c ((size_t) k);
    for (int i = 0; i < k; ++i) c[(size_t) i] = mn + (mx - mn) * (k == 1 ? 0.5 : (double) i / (k - 1));
    std::vector<int> lab (lf.size(), 0);
    for (int it = 0; it < 20; ++it)
    {
        for (size_t i = 0; i < lf.size(); ++i)
        {
            int b = 0;
            for (int j = 1; j < k; ++j) if (std::abs (lf[i] - c[(size_t) j]) < std::abs (lf[i] - c[(size_t) b])) b = j;
            lab[i] = b;
        }
        for (int j = 0; j < k; ++j)
        {
            double sum = 0.0; int n = 0;
            for (size_t i = 0; i < lf.size(); ++i) if (lab[i] == j) { sum += lf[i]; ++n; }
            if (n > 0) c[(size_t) j] = sum / n;
        }
    }
    std::vector<int> order ((size_t) k);
    std::iota (order.begin(), order.end(), 0);
    std::sort (order.begin(), order.end(), [&] (int a, int b) { return c[(size_t) a] > c[(size_t) b]; }); // high first
    static const int notes3[] = { 50, 47, 43 }, notes2[] = { 50, 43 }, notes1[] = { 47 };
    const int* map = k == 3 ? notes3 : (k == 2 ? notes2 : notes1);
    for (size_t i = 0; i < hits.size(); ++i)
    {
        const int rank = (int) (std::find (order.begin(), order.end(), lab[i]) - order.begin());
        hits[i].note = map[rank];
    }
}

// Cymbals: closed hi-hat (42), open hi-hat (46), ride (51) or crash (49) from the ring time and density.
inline void classifyCymbals (std::vector<DrumHit>& hits, const StereoStem& s, double sr)
{
    const int len = s.size();
    const int blk = (int) (0.005 * sr);
    for (size_t h = 0; h < hits.size(); ++h)
    {
        const int a = hits[h].sample;
        const int next = h + 1 < hits.size() ? hits[h + 1].sample : len;
        // Ring time to -30 dB, measured only up to the next hit. If the next hit comes first, extrapolate
        // from how far the level has fallen by then (dB decays roughly linearly).
        float pk = 1e-9f, lastLv = 0.0f;
        int decayEnd = -1;
        const int stop = std::min ({ len, a + (int) (3.0 * sr), next });
        for (int p = a; p + blk <= stop; p += blk)
        {
            double e = 0.0;
            for (int i = p; i < p + blk; ++i) e += (double) s.l[(size_t) i] * s.l[(size_t) i] + (double) s.r[(size_t) i] * s.r[(size_t) i];
            const float lv = (float) std::sqrt (e / blk);
            pk = std::max (pk, lv);
            lastLv = lv;
            if (p > a + 4 * blk && lv < pk * dbToGain (-30.0f)) { decayEnd = p; break; }
        }
        double ring;
        if (decayEnd >= 0) ring = (decayEnd - a) / sr;
        else
        {
            const double fell = std::max (1.0, 20.0 * std::log10 (pk / std::max (lastLv, 1e-9f)));
            ring = (stop - a) / sr * 30.0 / fell;
        }
        const double gapNext = (next - a) / sr;
        int note;
        if (ring < 0.18 && gapNext > 0.0) note = 42;
        else if (ring < 0.6) note = 46;
        else
        {
            // density around the hit: rides are played in steady patterns
            int nearby = 0;
            for (auto& o : hits) if (std::abs (o.sample - a) < (int) (1.2 * sr)) ++nearby;
            note = nearby >= 4 ? 51 : 49;
        }
        hits[h].note = note;
    }
}

//==============================================================================
// Drum rebuild: picks the cleanest, fullest hits of each note as samples and re-triggers them.
inline StereoStem rebuildFromHits (const StereoStem& src, const std::vector<DrumHit>& hits, double sr,
                                   const std::vector<const StereoStem*>& others, double maxLenSec)
{
    const int len = src.size();
    StereoStem out { Channel ((size_t) len, 0.0f), Channel ((size_t) len, 0.0f) };
    if (hits.empty()) return out;
    const int pre = (int) (0.002 * sr), maxLen = (int) (maxLenSec * sr), fade = (int) (0.01 * sr);

    struct Sample { int start, length; float peak, score; };
    std::map<int, std::vector<Sample>> pool;
    for (size_t h = 0; h < hits.size(); ++h)
    {
        const int a = std::max (0, hits[h].sample - pre);
        const int next = h + 1 < hits.size() ? hits[h + 1].sample : len;
        const int avail = std::min ({ maxLen, len - a, next - a });
        if (avail < (int) (0.05 * sr)) continue;
        // cleanliness: own energy vs the other pieces' energy during the hit, and the pre-roll level
        double own = 0.0, oth = 0.0, preE = 1e-12;
        const int win = std::min (avail, (int) (0.15 * sr));
        for (int i = a; i < a + win; ++i)
        {
            own += (double) src.l[(size_t) i] * src.l[(size_t) i] + (double) src.r[(size_t) i] * src.r[(size_t) i];
            for (auto* o : others) oth += (double) o->l[(size_t) i] * o->l[(size_t) i] + (double) o->r[(size_t) i] * o->r[(size_t) i];
        }
        for (int i = std::max (0, a - (int) (0.03 * sr)); i < a; ++i)
            preE += (double) src.l[(size_t) i] * src.l[(size_t) i] + (double) src.r[(size_t) i] * src.r[(size_t) i];
        const float completeness = (float) std::min (1.0, (double) avail / maxLen);
        const float score = (float) (10.0 * std::log10 (own / (oth + 1e-9)) + 10.0 * std::log10 (own / preE) * 0.3) + 12.0f * completeness;
        pool[hits[h].note].push_back ({ a, avail, hits[h].peak, score });
    }
    for (auto& [note, v] : pool)
    {
        std::sort (v.begin(), v.end(), [] (const Sample& x, const Sample& y) { return x.score > y.score; });
        if (v.size() > 4) v.resize (4); // round robin of the four best takes
    }
    std::map<int, int> rr;
    for (const auto& h : hits)
    {
        auto it = pool.find (h.note);
        if (it == pool.end() || it->second.empty()) continue;
        const auto& sm = it->second[(size_t) (rr[h.note]++ % (int) it->second.size())];
        const float gain = std::min (4.0f, h.peak / (sm.peak + 1e-9f));
        const int dst = std::max (0, h.sample - pre);
        // hi-hats: a new hat chokes the previous one (handled naturally by short samples); others ring out
        for (int i = 0; i < sm.length && dst + i < len; ++i)
        {
            float g = gain;
            if (i > sm.length - fade) g *= (float) (sm.length - i) / (float) fade;
            out.l[(size_t) (dst + i)] += g * src.l[(size_t) (sm.start + i)];
            out.r[(size_t) (dst + i)] += g * src.r[(size_t) (sm.start + i)];
        }
    }
    return out;
}
} // namespace a2m::stems
