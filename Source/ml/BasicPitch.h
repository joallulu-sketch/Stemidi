// Polyphonic note transcription with Spotify's Basic Pitch model (ICASSP 2022, Apache-2.0).
// Inference windows, unwrapping and note creation are ported from spotify/basic-pitch
// (inference.py, note_creation.py). No JUCE dependency.
#pragma once
#include <algorithm>
#include <array>
#include <queue>
#include <cmath>
#include <functional>
#include <numeric>
#include <vector>

namespace a2m::ml::bp
{
constexpr int kSr = 22050, kHop = 256, kWindow = kSr * 2 - kHop; // 43844
constexpr int kOverlapFrames = 30, kOverlap = kOverlapFrames * kHop, kStep = kWindow - kOverlap;
constexpr double kPi = 3.14159265358979323846;
constexpr int kFps = kSr / kHop, kAnnFrames = kFps * 2, kPitches = 88, kMidiOffset = 21;

struct Posteriors
{
    int frames = 0;
    std::vector<float> note, onset; // frames x 88
    float at (const std::vector<float>& m, int t, int p) const { return m[(size_t) t * kPitches + (size_t) p]; }
};

struct Note
{
    double start = 0, end = 0; // seconds
    int pitch = 60;
    float amplitude = 0;       // 0..1
};

// window [kWindow] -> {note [172x88], onset [172x88]}
using WindowRunner = std::function<void (const float* window, std::vector<float>& note, std::vector<float>& onset)>;

// 44.1 kHz mono -> 22.05 kHz (half-band low-pass, 63 taps)
inline std::vector<float> downsample44k (const float* x, int n)
{
    static constexpr int taps = 63, mid = taps / 2;
    static const std::vector<float> h = []
    {
        std::vector<float> c ((size_t) taps);
        double sum = 0;
        for (int i = 0; i < taps; ++i)
        {
            const double t = i - mid;
            const double sinc = t == 0 ? 0.5 : std::sin (kPi * 0.5 * t) / (kPi * t);
            const double w = 0.42 - 0.5 * std::cos (2 * kPi * i / (taps - 1)) + 0.08 * std::cos (4 * kPi * i / (taps - 1));
            c[(size_t) i] = (float) (sinc * w);
            sum += c[(size_t) i];
        }
        for (auto& v : c) v = (float) (v / sum);
        return c;
    }();
    std::vector<float> y ((size_t) (n / 2));
    for (int j = 0; j < (int) y.size(); ++j)
    {
        double acc = 0;
        const int c = 2 * j;
        for (int k = 0; k < taps; ++k)
        {
            const int i = c + k - mid;
            if (i >= 0 && i < n) acc += (double) h[(size_t) k] * x[i];
        }
        y[(size_t) j] = (float) acc;
    }
    return y;
}

// Window planning so callers can run windows in parallel.
inline int numWindows (int n22) { return (n22 + kOverlap / 2 + kStep - 1) / kStep; }

inline void fillWindow (const std::vector<float>& x22, int w, std::vector<float>& out)
{
    out.assign ((size_t) kWindow, 0.0f);
    const int start = w * kStep - kOverlap / 2; // the signal is preceded by kOverlap/2 zeros
    for (int i = 0; i < kWindow; ++i)
    {
        const int p = start + i;
        if (p >= 0 && p < (int) x22.size()) out[(size_t) i] = x22[(size_t) p];
    }
}

// Joins per-window outputs (each 172 x 88) into one posteriorgram, dropping half the overlap each side.
inline Posteriors unwrap (const std::vector<std::vector<float>>& notes, const std::vector<std::vector<float>>& onsets, int n22)
{
    Posteriors p;
    const int keep = kAnnFrames - kOverlapFrames, cut = kOverlapFrames / 2;
    const int total = (int) ((double) n22 / kStep * keep);
    p.frames = std::min (total, (int) notes.size() * keep);
    p.note.assign ((size_t) p.frames * kPitches, 0.0f);
    p.onset = p.note;
    for (int t = 0; t < p.frames; ++t)
    {
        const int w = t / keep, f = t % keep + cut;
        for (int k = 0; k < kPitches; ++k)
        {
            p.note[(size_t) t * kPitches + (size_t) k] = notes[(size_t) w][(size_t) f * kPitches + (size_t) k];
            p.onset[(size_t) t * kPitches + (size_t) k] = onsets[(size_t) w][(size_t) f * kPitches + (size_t) k];
        }
    }
    return p;
}

inline double frameToSeconds (int f)
{
    const double win = std::floor ((double) f / kAnnFrames);
    const double offset = (double) kHop / kSr * (kAnnFrames - (double) kWindow / kHop) + 0.0018;
    return (double) f * kHop / kSr - offset * win;
}

struct Params
{
    float onsetThresh = 0.5f, frameThresh = 0.3f;
    int minLenFrames = 11, energyTol = 11;
    int lowMidi = 21, highMidi = 108;
    bool melodia = true;
};

inline std::vector<Note> notes (const Posteriors& in, const Params& prm)
{
    const int n = in.frames;
    std::vector<Note> out;
    if (n < 3) return out;
    std::vector<float> frames = in.note, onsets = in.onset;
    const int lo = std::clamp (prm.lowMidi - kMidiOffset, 0, kPitches), hi = std::clamp (prm.highMidi - kMidiOffset + 1, 0, kPitches);
    for (int t = 0; t < n; ++t)
        for (int k = 0; k < kPitches; ++k)
            if (k < lo || k >= hi) frames[(size_t) t * kPitches + (size_t) k] = onsets[(size_t) t * kPitches + (size_t) k] = 0.0f;
    auto F = [&] (int t, int k) -> float& { return frames[(size_t) t * kPitches + (size_t) k]; };
    auto O = [&] (int t, int k) -> float& { return onsets[(size_t) t * kPitches + (size_t) k]; };

    // inferred onsets from frame increases
    {
        std::vector<float> diff ((size_t) n * kPitches, 0.0f);
        float maxDiff = 0.0f, maxOn = 0.0f;
        for (int t = 0; t < n; ++t)
            for (int k = 0; k < kPitches; ++k)
            {
                float d = 1.0e9f;
                for (int m = 1; m <= 2; ++m) d = std::min (d, F (t, k) - (t - m >= 0 ? F (t - m, k) : 0.0f));
                if (d < 0.0f || t < 2) d = 0.0f;
                diff[(size_t) t * kPitches + (size_t) k] = d;
                maxDiff = std::max (maxDiff, d);
                maxOn = std::max (maxOn, O (t, k));
            }
        if (maxDiff > 0.0f)
            for (int t = 0; t < n; ++t)
                for (int k = 0; k < kPitches; ++k)
                    O (t, k) = std::max (O (t, k), maxOn * diff[(size_t) t * kPitches + (size_t) k] / maxDiff);
    }
    // onset peaks (strict local maxima in time), processed backwards in time
    struct Peak { int t, k; };
    std::vector<Peak> peaks;
    for (int t = 1; t < n - 1; ++t)
        for (int k = 0; k < kPitches; ++k)
            if (O (t, k) > O (t - 1, k) && O (t, k) > O (t + 1, k) && O (t, k) >= prm.onsetThresh) peaks.push_back ({ t, k });
    std::sort (peaks.begin(), peaks.end(), [] (const Peak& a, const Peak& b) { return a.t != b.t ? a.t > b.t : a.k > b.k; });

    std::vector<float> rem = frames;
    auto R = [&] (int t, int k) -> float& { return rem[(size_t) t * kPitches + (size_t) k]; };
    auto clearAround = [&] (int a, int b, int k)
    {
        for (int t = a; t < b; ++t)
        {
            R (t, k) = 0.0f;
            if (k < kPitches - 1) R (t, k + 1) = 0.0f;
            if (k > 0) R (t, k - 1) = 0.0f;
        }
    };
    auto meanAmp = [&] (int a, int b, int k)
    {
        double s = 0;
        for (int t = a; t < b; ++t) s += F (t, k);
        return (float) (s / std::max (1, b - a));
    };
    std::vector<std::array<int, 3>> ev;
    for (auto& pk : peaks)
    {
        if (pk.t >= n - 1) continue;
        int i = pk.t + 1, k = 0;
        while (i < n - 1 && k < prm.energyTol) { k = R (i, pk.k) < prm.frameThresh ? k + 1 : 0; ++i; }
        i -= k;
        if (i - pk.t <= prm.minLenFrames) continue;
        clearAround (pk.t, i, pk.k);
        ev.push_back ({ pk.t, i, pk.k });
    }
    if (prm.melodia)
    {
        // Values in `rem` only ever drop to zero, so a lazy max-heap gives the same order as a full
        // argmax scan (ties broken by the lower index, as numpy does) at a fraction of the cost.
        using Item = std::pair<float, long long>; // value, -index
        std::priority_queue<Item> heap;
        for (size_t j = 0; j < rem.size(); ++j)
            if (rem[j] > prm.frameThresh) heap.push ({ rem[j], -(long long) j });
        for (;;)
        {
            while (! heap.empty() && rem[(size_t) -heap.top().second] != heap.top().first) heap.pop();
            if (heap.empty()) break;
            const size_t best = (size_t) -heap.top().second;
            heap.pop();
            const int im = (int) (best / kPitches), f = (int) (best % kPitches);
            R (im, f) = 0.0f;
            int i = im + 1, k = 0;
            while (i < n - 1 && k < prm.energyTol)
            {
                k = R (i, f) < prm.frameThresh ? k + 1 : 0;
                R (i, f) = 0.0f;
                if (f < kPitches - 1) R (i, f + 1) = 0.0f;
                if (f > 0) R (i, f - 1) = 0.0f;
                ++i;
            }
            const int iEnd = i - 1 - k;
            i = im - 1; k = 0;
            while (i > 0 && k < prm.energyTol)
            {
                k = R (i, f) < prm.frameThresh ? k + 1 : 0;
                R (i, f) = 0.0f;
                if (f < kPitches - 1) R (i, f + 1) = 0.0f;
                if (f > 0) R (i, f - 1) = 0.0f;
                --i;
            }
            const int iStart = i + 1 + k;
            if (iEnd - iStart <= prm.minLenFrames) continue;
            ev.push_back ({ iStart, iEnd, f });
        }
    }
    for (auto& e : ev)
        out.push_back ({ frameToSeconds (e[0]), frameToSeconds (e[1]), e[2] + kMidiOffset, meanAmp (e[0], e[1], e[2]) });
    std::sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    return out;
}
} // namespace a2m::ml::bp
