#include "LeadBacking.h"
#include "Parallel.h"
#include <unsupported/Eigen/FFT>
#include <algorithm>
#include <cmath>
#include <complex>
#include <mutex>

namespace a2m::ml
{
namespace
{
constexpr int kNfft = 5120, kHop = 1024, kBins = 2048, kFrames = 256;
constexpr int kChunk = kHop * (kFrames - 1); // 261120 samples
constexpr float kCompensate = 1.065f;        // UVR's compensation for this model

struct Cancelled {};

std::vector<float> hannPeriodic (int n)
{
    std::vector<float> w ((size_t) n);
    for (int i = 0; i < n; ++i) w[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * M_PI * i / n);
    return w;
}

// chunk (2 x kChunk) -> model input [4][kBins][kFrames]
void analyse (const float* const ch[2], std::vector<float>& in, Eigen::FFT<float>& fft, const std::vector<float>& win)
{
    std::vector<float> frame ((size_t) kNfft);
    std::vector<std::complex<float>> spec;
    auto padded = [] (const float* x, int i) // reflect padding of kNfft/2 on both sides
    {
        int p = i - kNfft / 2;
        if (p < 0) p = -p;
        if (p >= kChunk) p = 2 * (kChunk - 1) - p;
        return x[p];
    };
    for (int c = 0; c < 2; ++c)
        for (int t = 0; t < kFrames; ++t)
        {
            for (int i = 0; i < kNfft; ++i) frame[(size_t) i] = padded (ch[c], t * kHop + i) * win[(size_t) i];
            fft.fwd (spec, frame);
            for (int b = 0; b < kBins; ++b)
            {
                const auto v = b < 3 ? std::complex<float> (0.0f, 0.0f) : spec[(size_t) b];
                in[((size_t) (2 * c) * kBins + (size_t) b) * kFrames + (size_t) t] = v.real();
                in[((size_t) (2 * c + 1) * kBins + (size_t) b) * kFrames + (size_t) t] = v.imag();
            }
        }
}

// model output -> 2 x kChunk samples
void synthesise (const std::vector<float>& out, std::vector<float> y[2], Eigen::FFT<float>& fft, const std::vector<float>& win)
{
    const int total = kNfft + kHop * (kFrames - 1);
    std::vector<float> acc ((size_t) total), norm ((size_t) total, 0.0f), frame;
    for (int t = 0; t < kFrames; ++t)
        for (int i = 0; i < kNfft; ++i) norm[(size_t) (t * kHop + i)] += win[(size_t) i] * win[(size_t) i];
    std::vector<std::complex<float>> spec ((size_t) (kNfft / 2 + 1));
    for (int c = 0; c < 2; ++c)
    {
        std::fill (acc.begin(), acc.end(), 0.0f);
        for (int t = 0; t < kFrames; ++t)
        {
            std::fill (spec.begin(), spec.end(), std::complex<float> (0.0f, 0.0f));
            for (int b = 0; b < kBins; ++b)
                spec[(size_t) b] = { out[((size_t) (2 * c) * kBins + (size_t) b) * kFrames + (size_t) t],
                                     out[((size_t) (2 * c + 1) * kBins + (size_t) b) * kFrames + (size_t) t] };
            fft.inv (frame, spec, kNfft);
            for (int i = 0; i < kNfft; ++i) acc[(size_t) (t * kHop + i)] += frame[(size_t) i] * win[(size_t) i];
        }
        y[c].resize ((size_t) kChunk);
        for (int i = 0; i < kChunk; ++i)
        {
            const size_t p = (size_t) (i + kNfft / 2);
            y[c][(size_t) i] = acc[p] / std::max (norm[p], 1.0e-8f);
        }
    }
}
} // namespace

std::string splitLeadBacking (const ChunkRunner& run, const float* L, const float* R, int n, int threads,
                              const std::atomic<bool>& cancel, const std::function<void (float)>& progress,
                              Stereo& lead, Stereo& backing)
{
    if (n <= 0) return "empty input";
    float peak = 1.0e-9f;
    for (int i = 0; i < n; ++i) peak = std::max ({ peak, std::abs (L[i]), std::abs (R[i]) });
    const float g = 1.0f / peak;

    const int step = kChunk / 2;
    const int padLen = step + n + kChunk + step;
    std::vector<float> x[2] = { std::vector<float> ((size_t) padLen, 0.0f), std::vector<float> ((size_t) padLen, 0.0f) };
    for (int i = 0; i < n; ++i) { x[0][(size_t) (i + step)] = L[i] * g; x[1][(size_t) (i + step)] = R[i] * g; }
    std::vector<float> acc[2] = { std::vector<float> ((size_t) padLen, 0.0f), std::vector<float> ((size_t) padLen, 0.0f) };
    std::vector<float> wsum ((size_t) padLen, 0.0f);
    std::vector<float> fade ((size_t) kChunk);
    for (int i = 0; i < kChunk; ++i) fade[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * M_PI * i / (kChunk - 1)) + 1.0e-3f;

    std::vector<int> starts;
    for (int s = 0; s < n + step; s += step) starts.push_back (s);
    const auto win = hannPeriodic (kNfft);
    std::mutex accLock;
    std::atomic<int> done { 0 };
    try
    {
        parallelFor ((int) starts.size(), threads, [&] (int k)
        {
            if (cancel.load()) throw Cancelled();
            Eigen::FFT<float> fft;
            fft.SetFlag (Eigen::FFT<float>::HalfSpectrum);
            const int s = starts[(size_t) k];
            const float* ch[2] = { x[0].data() + s, x[1].data() + s };
            std::vector<float> in ((size_t) 4 * kBins * kFrames);
            analyse (ch, in, fft, win);
            const auto out = run (in);
            if (out.size() != in.size()) throw std::runtime_error ("unexpected model output size");
            std::vector<float> y[2];
            synthesise (out, y, fft, win);
            {
                std::lock_guard<std::mutex> lk (accLock);
                for (int i = 0; i < kChunk; ++i)
                {
                    acc[0][(size_t) (s + i)] += y[0][(size_t) i] * fade[(size_t) i];
                    acc[1][(size_t) (s + i)] += y[1][(size_t) i] * fade[(size_t) i];
                    wsum[(size_t) (s + i)] += fade[(size_t) i];
                }
            }
            if (progress) progress ((float) ++done / (float) starts.size());
        });
    }
    catch (const Cancelled&) { return "cancelled"; }
    catch (const std::exception& e) { return e.what(); }

    for (auto* st : { &lead, &backing }) { st->l.assign ((size_t) n, 0.0f); st->r.assign ((size_t) n, 0.0f); }
    for (int i = 0; i < n; ++i)
    {
        const size_t p = (size_t) (i + step);
        const float w = std::max (wsum[p], 1.0e-8f);
        const float bl = acc[0][p] / w, br = acc[1][p] / w;
        backing.l[(size_t) i] = bl * peak;
        backing.r[(size_t) i] = br * peak;
        lead.l[(size_t) i] = (x[0][p] - kCompensate * bl) * peak;
        lead.r[(size_t) i] = (x[1][p] - kCompensate * br) * peak;
    }
    return {};
}

//==============================================================================
void splitBackingByRole (const Stereo& lead, const Stereo& backing, double sr, Stereo& harmonies, Stereo& adlibs)
{
    const int n = (int) backing.l.size();
    const int win = std::max (64, (int) (0.05 * sr)); // 50 ms frames
    const int frames = n / win + 1;
    auto envDb = [&] (const Stereo& s)
    {
        std::vector<float> e ((size_t) frames, -140.0f);
        for (int k = 0; k < frames; ++k)
        {
            double acc = 0.0;
            const int a = k * win, b = std::min (n, a + win);
            for (int i = a; i < b; ++i) acc += 0.5 * ((double) s.l[(size_t) i] * s.l[(size_t) i] + (double) s.r[(size_t) i] * s.r[(size_t) i]);
            e[(size_t) k] = (float) (10.0 * std::log10 (acc / std::max (1, b - a) + 1.0e-14));
        }
        return e;
    };
    auto ref = [] (std::vector<float> e) { std::sort (e.begin(), e.end()); return e.empty() ? -140.0f : e[(size_t) (0.95 * (e.size() - 1))]; };
    const auto le = envDb (lead), be = envDb (backing);
    const float lRef = ref (le), bRef = ref (be);

    // lead activity with a 300 ms hold (breaths between words still count as singing)
    std::vector<bool> leadOn ((size_t) frames, false), backOn ((size_t) frames, false);
    const int hold = 6;
    int last = -1000;
    for (int k = 0; k < frames; ++k)
    {
        if (le[(size_t) k] > lRef - 30.0f) last = k;
        leadOn[(size_t) k] = k - last <= hold;
    }
    for (int k = frames - 1, nxt = 1000000; k >= 0; --k)
    {
        if (le[(size_t) k] > lRef - 30.0f) nxt = k;
        if (nxt - k <= hold) leadOn[(size_t) k] = true;
    }
    for (int k = 0; k < frames; ++k) backOn[(size_t) k] = be[(size_t) k] > bRef - 35.0f;

    // each backing phrase is either a harmony (mostly while the lead sings) or an ad-lib
    std::vector<float> isHarm ((size_t) frames, 1.0f);
    for (int k = 0; k < frames;)
    {
        if (! backOn[(size_t) k]) { ++k; continue; }
        int e = k;
        int gap = 0;
        while (e < frames && gap <= 4) { gap = backOn[(size_t) e] ? 0 : gap + 1; ++e; }
        e -= gap;
        int with = 0;
        for (int j = k; j < e; ++j) with += leadOn[(size_t) j] ? 1 : 0;
        const float frac = (float) with / (float) std::max (1, e - k);
        for (int j = k; j < e; ++j) isHarm[(size_t) j] = frac >= 0.5f ? 1.0f : 0.0f;
        k = e;
    }
    // smooth over ~60 ms so the hand-over is a crossfade
    std::vector<float> g ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const float pos = (float) i / (float) win - 0.5f;
        const int k0 = std::clamp ((int) std::floor (pos), 0, frames - 1), k1 = std::min (frames - 1, k0 + 1);
        const float t = std::clamp (pos - (float) k0, 0.0f, 1.0f);
        g[(size_t) i] = isHarm[(size_t) k0] * (1.0f - t) + isHarm[(size_t) k1] * t;
    }
    harmonies.l.resize ((size_t) n); harmonies.r.resize ((size_t) n); adlibs.l.resize ((size_t) n); adlibs.r.resize ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        harmonies.l[(size_t) i] = backing.l[(size_t) i] * g[(size_t) i];
        harmonies.r[(size_t) i] = backing.r[(size_t) i] * g[(size_t) i];
        adlibs.l[(size_t) i] = backing.l[(size_t) i] - harmonies.l[(size_t) i];
        adlibs.r[(size_t) i] = backing.r[(size_t) i] - harmonies.r[(size_t) i];
    }
}
} // namespace a2m::ml
