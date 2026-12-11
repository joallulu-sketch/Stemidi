// Tempo, beat and downbeat detection for a whole recording (offline).
// 1. onset strength: log-magnitude spectral flux (full band + a low "kick" band)
// 2. tempo: autocorrelation of the onset envelope with a comb (2x, 3x lag) and a broad prior around 120 BPM
// 3. beats: dynamic-programming beat tracker (Ellis 2007), then a straight-line fit for a precise BPM and phase
// 4. downbeat: the beat phase (of 4) with the strongest low-frequency onsets
#pragma once
#include "FFT.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <vector>

#ifndef A2M_TEMPO_SIGMA
 #define A2M_TEMPO_SIGMA 0.7  // prior width in octaves around 120 BPM
 #define A2M_TEMPO_C2 0.25    // support from the 2x lag (bar-level repetition)
 #define A2M_TEMPO_C3 0.0
 #define A2M_TEMPO_CH 0.5     // support from the half lag (8th-note subdivision)
#endif

namespace a2m
{
struct TempoResult
{
    bool valid = false;
    double bpm = 120.0;
    double firstBeatSec = 0.0;  // first beat at or after 0
    double downbeatSec = 0.0;   // first downbeat (beat 1 of a bar) at or after 0
    double confidence = 0.0;    // 0..1
    int numBeats = 0;
};

inline TempoResult detectTempo (const float* x, int n, double sr, int beatsPerBar = 4,
                                double minBpm = 60.0, double maxBpm = 200.0)
{
    TempoResult res;
    if (x == nullptr || sr <= 0.0 || n < (int) (sr * 4.0)) return res; // need a few seconds

    const int frame = nextPow2 ((int) (sr * 0.046));
    const int hop = frame / 4;
    const double fps = sr / hop;
    const int numFrames = (n - frame) / hop;
    if (numFrames < 64) return res;

    FFT fft (frame);
    std::vector<float> win ((size_t) frame);
    for (int i = 0; i < frame; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * 3.14159265f * i / (frame - 1));
    const int bins = frame / 2;
    const int lowBin = std::max (1, (int) (30.0 * frame / sr));
    const int kickBin = std::max (lowBin + 1, (int) (160.0 * frame / sr));
    const int highBin = std::min (bins - 1, (int) (11000.0 * frame / sr));

    // 36 log-spaced bands 40 Hz - 2 kHz: tracks chord / bass changes, which mostly happen on downbeats
    constexpr int nb = 36;
    std::vector<int> bandOf ((size_t) bins, -1);
    for (int b = 1; b < bins; ++b)
    {
        const double f = b * sr / frame;
        if (f >= 40.0 && f < 2000.0) bandOf[(size_t) b] = std::min (nb - 1, (int) (nb * std::log (f / 40.0) / std::log (50.0)));
    }
    std::vector<float> bands ((size_t) numFrames * nb, 0.0f);
    std::vector<float> prev ((size_t) bins, 0.0f), cur ((size_t) bins);
    std::vector<double> env ((size_t) numFrames, 0.0), low ((size_t) numFrames, 0.0);
    std::vector<std::complex<float>> spec ((size_t) frame);
    for (int t = 0; t < numFrames; ++t)
    {
        const float* s = x + (size_t) t * hop;
        for (int i = 0; i < frame; ++i) spec[(size_t) i] = { s[i] * win[(size_t) i], 0.0f };
        fft.perform (spec.data(), false);
        double flux = 0.0, lowFlux = 0.0;
        for (int b = lowBin; b <= highBin; ++b)
        {
            const float mag = std::abs (spec[(size_t) b]);
            if (bandOf[(size_t) b] >= 0) bands[(size_t) t * nb + (size_t) bandOf[(size_t) b]] += mag * mag;
            cur[(size_t) b] = std::log1p (100.0f * mag);
            const double d = cur[(size_t) b] - prev[(size_t) b];
            if (d > 0.0) { flux += d; if (b < kickBin) lowFlux += d; }
        }
        env[(size_t) t] = flux; low[(size_t) t] = lowFlux; // frame 0 compares against silence
        std::swap (prev, cur);
    }

    // remove the slow trend (about 0.5 s) and normalise
    auto detrend = [&] (std::vector<double>& e)
    {
        const int w = std::max (3, (int) (fps * 0.5));
        std::vector<double> c ((size_t) numFrames + 1, 0.0);
        for (int t = 0; t < numFrames; ++t) c[(size_t) t + 1] = c[(size_t) t] + e[(size_t) t];
        std::vector<double> o ((size_t) numFrames);
        for (int t = 0; t < numFrames; ++t)
        {
            const int a = std::max (0, t - w), b = std::min (numFrames, t + w + 1);
            o[(size_t) t] = std::max (0.0, e[(size_t) t] - (c[(size_t) b] - c[(size_t) a]) / (b - a));
        }
        double m = 0.0, v = 0.0;
        for (double y : o) m += y;
        m /= numFrames;
        for (double y : o) v += (y - m) * (y - m);
        const double sd = std::sqrt (v / numFrames) + 1e-12;
        for (auto& y : o) y /= sd;
        e.swap (o);
    };
    detrend (env);
    detrend (low);

    // --- tempo from the autocorrelation ---
    const int minLag = std::max (2, (int) std::floor (60.0 * fps / maxBpm));
    const int maxLag = (int) std::ceil (60.0 * fps / minBpm);
    if (maxLag * 4 >= numFrames) return res;
    std::vector<double> ac ((size_t) (3 * maxLag + 3), 0.0);
    for (int L = 1; L < (int) ac.size(); ++L)
    {
        double s = 0.0;
        for (int t = L; t < numFrames; ++t) s += env[(size_t) t] * env[(size_t) (t - L)];
        ac[(size_t) L] = s / (numFrames - L);
    }
    auto acAt = [&] (double L)
    {
        const int i = (int) L;
        if (i < 1 || i + 1 >= (int) ac.size()) return 0.0;
        const double f = L - i;
        return ac[(size_t) i] * (1.0 - f) + ac[(size_t) i + 1] * f;
    };
    double bestScore = -1e30, bestLag = 0.0, sumScore = 0.0;
    int count = 0;
    for (int L = minLag; L <= maxLag; ++L)
    {
        const double bpm = 60.0 * fps / L;
        const double oct = std::log2 (bpm / 120.0);
        const double sig = A2M_TEMPO_SIGMA;
        const double prior = std::exp (-0.5 * (oct / sig) * (oct / sig));
        const double score = (acAt (L) + A2M_TEMPO_C2 * acAt (2.0 * L) + A2M_TEMPO_C3 * acAt (3.0 * L) + A2M_TEMPO_CH * acAt (0.5 * L)) * prior;
        sumScore += std::max (0.0, score); ++count;
        if (score > bestScore) { bestScore = score; bestLag = L; }
    }
    if (bestLag <= 0.0 || bestScore <= 0.0) return res;
    {   // parabolic refinement of the raw autocorrelation peak
        const int L = (int) bestLag;
        const double a = ac[(size_t) L - 1], b = ac[(size_t) L], c = ac[(size_t) L + 1];
        const double d = a - 2.0 * b + c;
        if (d < 0.0) bestLag = L + std::clamp (0.5 * (a - c) / d, -0.5, 0.5);
    }
    const double period = bestLag; // frames per beat

    // --- beat tracking (dynamic programming) ---
    std::vector<double> local ((size_t) numFrames, 0.0);
    {
        const int hw = std::max (1, (int) (period / 16.0));
        for (int t = 0; t < numFrames; ++t)
        {
            double s = 0.0;
            for (int k = -hw; k <= hw; ++k)
            {
                const int i = t + k;
                if (i >= 0 && i < numFrames) s += env[(size_t) i] * std::exp (-0.5 * (k * k) / (0.25 * hw * hw + 1e-9));
            }
            local[(size_t) t] = s;
        }
    }
    const double tightness = 100.0;
    std::vector<double> score ((size_t) numFrames);
    std::vector<int> backlink ((size_t) numFrames, -1);
    const int lo = (int) std::round (period * 0.5), hi = (int) std::round (period * 2.0);
    for (int t = 0; t < numFrames; ++t)
    {
        double best = 0.0; int arg = -1;
        for (int tau = t - hi; tau <= t - lo; ++tau)
        {
            if (tau < 0) continue;
            const double r = std::log ((t - tau) / period);
            const double v = score[(size_t) tau] - tightness * r * r;
            if (arg < 0 || v > best) { best = v; arg = tau; }
        }
        score[(size_t) t] = local[(size_t) t] + (arg >= 0 ? best : 0.0);
        backlink[(size_t) t] = arg;
    }
    int end = numFrames - 1;
    {
        double m = -1e30;
        for (int t = std::max (0, numFrames - (int) period - 1); t < numFrames; ++t)
            if (score[(size_t) t] > m) { m = score[(size_t) t]; end = t; }
    }
    std::vector<int> beats;
    for (int t = end; t >= 0; t = backlink[(size_t) t]) { beats.push_back (t); if (backlink[(size_t) t] < 0) break; }
    std::reverse (beats.begin(), beats.end());
    // drop weak beats at the very start/end (silence)
    while (beats.size() > 4 && local[(size_t) beats.front()] < 0.2) beats.erase (beats.begin());
    while (beats.size() > 4 && local[(size_t) beats.back()] < 0.2) beats.pop_back();
    if (beats.size() < 8) return res;

    // --- straight-line fit through the middle 80 % of the beats ---
    const size_t a0 = beats.size() / 10, a1 = beats.size() - beats.size() / 10;
    double sx = 0, sy = 0, sxx = 0, sxy = 0; int m = 0;
    for (size_t i = a0; i < a1; ++i) { const double xi = (double) i, yi = beats[i]; sx += xi; sy += yi; sxx += xi * xi; sxy += xi * yi; ++m; }
    const double slope = (m * sxy - sx * sy) / std::max (1e-9, m * sxx - sx * sx);
    if (slope <= 0.0) return res;
    double bpm = 60.0 * fps / slope;
    if (std::abs (bpm - std::round (bpm)) < 0.15) bpm = std::round (bpm);
    else bpm = std::round (bpm * 10.0) / 10.0;
    const double per = 60.0 * fps / bpm; // frames per beat, final

    // --- phase: best grid offset for this exact tempo ---
    auto envAt = [&] (const std::vector<double>& e, double t)
    {
        const int i = (int) t;
        if (i < 0 || i + 1 >= numFrames) return 0.0;
        const double f = t - i;
        return e[(size_t) i] * (1.0 - f) + e[(size_t) i + 1] * f;
    };
    double bestPhase = 0.0, bestPhaseScore = -1e30;
    const int steps = 64;
    for (int k = 0; k < steps; ++k)
    {
        const double ph = per * k / steps;
        double s = 0.0;
        for (double t = ph; t < numFrames; t += per) s += envAt (local, t);
        if (s > bestPhaseScore) { bestPhaseScore = s; bestPhase = ph; }
    }

    // --- downbeat ---
    // Cues per bar position j: low-band (kick/bass) onsets, harmonic change between consecutive beats,
    // and the first clear onset of the recording (songs usually start on beat 1). Each cue is normalised.
    const int bpb = std::max (1, beatsPerBar);
    std::vector<double> beatPos;
    for (double t = bestPhase; t < numFrames - 1; t += per) beatPos.push_back (t);
    const int nBeats = (int) beatPos.size();
    std::vector<double> lowCue ((size_t) bpb, 0.0), harmCue ((size_t) bpb, 0.0), startCue ((size_t) bpb, 0.0);
    std::vector<std::array<double, nb>> beatSpec ((size_t) nBeats);
    for (int i = 0; i < nBeats; ++i)
    {
        auto& acc = beatSpec[(size_t) i];
        acc.fill (0.0);
        const int f0 = (int) beatPos[(size_t) i], f1 = std::min (numFrames, (int) (beatPos[(size_t) i] + per));
        for (int f = f0; f < f1; ++f)
            for (int k = 0; k < nb; ++k) acc[(size_t) k] += bands[(size_t) f * nb + (size_t) k];
        for (auto& v : acc) v = std::log1p (v / std::max (1, f1 - f0));
    }
    for (int i = 0; i < nBeats; ++i)
    {
        const int j = i % bpb;
        double v = 0.0;
        for (int k = -2; k <= 2; ++k) v = std::max (v, envAt (low, beatPos[(size_t) i] + k));
        lowCue[(size_t) j] += v;
        if (i > 0)
        {
            double d = 0.0, na = 0.0, nb2 = 0.0, dot = 0.0;
            for (int k = 0; k < nb; ++k)
            {
                const double a = beatSpec[(size_t) i][(size_t) k], c = beatSpec[(size_t) i - 1][(size_t) k];
                dot += a * c; na += a * a; nb2 += c * c;
            }
            d = 1.0 - dot / (std::sqrt (na * nb2) + 1e-12);
            harmCue[(size_t) j] += d;
        }
    }
    {   // first clear onset
        double mx = 0.0;
        for (double v : env) mx = std::max (mx, v);
        for (int t = 0; t < numFrames; ++t)
            if (env[(size_t) t] > 0.3 * mx)
            {
                const double beatsIn = (t - bestPhase) / per;
                const int nearest = (int) std::lround (beatsIn);
                if (std::abs (beatsIn - nearest) < 0.25) startCue[(size_t) (((nearest % bpb) + bpb) % bpb)] = 1.0;
                break;
            }
    }
    auto normalise = [] (std::vector<double>& v)
    {
        double m = 0.0, sd = 0.0;
        for (double x : v) m += x;
        m /= (double) v.size();
        for (double x : v) sd += (x - m) * (x - m);
        sd = std::sqrt (sd / (double) v.size());
        for (auto& x : v) x = sd > 1e-9 * (std::abs (m) + 1e-9) ? (x - m) / sd : 0.0;
    };
    normalise (lowCue);
    normalise (harmCue);
    int dbIndex = 0;
    double bestDb = -1e30;
    for (int j = 0; j < bpb; ++j)
    {
        const double sc = lowCue[(size_t) j] + 1.5 * harmCue[(size_t) j] + 0.75 * startCue[(size_t) j];
        if (sc > bestDb) { bestDb = sc; dbIndex = j; }
    }

    // frames -> seconds (onset frames describe the hop *after* the change; centre them)
    const double frameOffset = (frame * 0.75) / sr; // measured: flux peaks ~3 hops after the attack
    auto toSec = [&] (double f) { return f / fps + frameOffset; };
    const double beatSec = 60.0 / bpm;
    double first = toSec (bestPhase);
    while (first - beatSec >= -0.02) first -= beatSec;
    if (first < 0.0) first += beatSec;
    double down = toSec (bestPhase + dbIndex * per);
    const double barSec = beatSec * bpb;
    while (down - barSec >= -0.02) down -= barSec;
    if (down < -0.02) down += barSec;
    down = std::max (0.0, down);

    res.valid = true;
    res.bpm = bpm;
    res.firstBeatSec = std::max (0.0, first);
    res.downbeatSec = down;
    res.numBeats = (int) beats.size();
    const double mean = count > 0 ? sumScore / count : 0.0;
    res.confidence = std::clamp (1.0 - mean / (bestScore + 1e-12), 0.0, 1.0);
    return res;
}
} // namespace a2m
