// BS-RoFormer SW 6-stem (bass, drums, other, vocals, guitar, piano) through ONNX Runtime.
// Model: elicwhite/bs-roformer-sw-6stem-onnx (export MIT; architecture lucidrains/BS-RoFormer, MIT;
// inference code ZFTurbo/Music-Source-Separation-Training, MIT). The graph takes the STFT of a
// fixed 4 s stereo chunk and returns the separated STFTs; STFT / iSTFT are done here and match
// torch.stft / torch.istft (n_fft 2048, hop 512, periodic Hann, center, reflect padding).
#pragma once
#include "Demucs.h"
#include "../dsp/FFT.h"
#include "../ml/Ort.h"
#include "../ml/Parallel.h"
#include <complex>
#include <cmath>
#include <mutex>

namespace a2m::stems::roformer
{
inline constexpr int kFft = 2048, kHop = 512, kChunk = 176400, kFrames = kChunk / kHop + 1, kBins = kFft / 2 + 1;
inline const char* const kNames[6] { "bass", "drums", "other", "vocals", "guitar", "piano" };
inline constexpr const char* kFileName = "bs_roformer_sw_6stem_fp16.onnx";
inline constexpr juce::int64 kFileBytes = 352778874;
inline constexpr const char* kUrl = "https://huggingface.co/elicwhite/bs-roformer-sw-6stem-onnx/resolve/a744f80957374e1735ad70fa122670b7961da8cc/bs_roformer_sw_6stem_fp16.onnx";

struct Transform
{
    a2m::FFT fft { kFft };
    std::vector<float> win = [] { std::vector<float> w (kFft); for (int i = 0; i < kFft; ++i) w[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) kFft); return w; }();

    static float reflect (const float* x, int len, int i) noexcept
    {
        if (len <= 1) return len == 1 ? x[0] : 0.0f;
        while (i < 0 || i >= len) i = i < 0 ? -i : 2 * (len - 1) - i;
        return x[i];
    }

    // x: kChunk samples -> re/im [kBins][kFrames]
    void stft (const float* x, float* re, float* im) const
    {
        std::vector<std::complex<float>> buf (kFft);
        for (int t = 0; t < kFrames; ++t)
        {
            for (int i = 0; i < kFft; ++i)
                buf[(size_t) i] = { reflect (x, kChunk, t * kHop + i - kFft / 2) * win[(size_t) i], 0.0f };
            fft.perform (buf.data(), false);
            for (int k = 0; k < kBins; ++k)
            {
                re[(size_t) k * kFrames + t] = buf[(size_t) k].real();
                im[(size_t) k * kFrames + t] = buf[(size_t) k].imag();
            }
        }
    }

    // re/im [kBins][kFrames] -> y: kChunk samples
    void istft (const float* re, const float* im, float* y) const
    {
        const int padded = kChunk + kFft;
        std::vector<float> acc ((size_t) padded + kFft, 0.0f), norm ((size_t) padded + kFft, 0.0f);
        std::vector<std::complex<float>> buf (kFft);
        for (int t = 0; t < kFrames; ++t)
        {
            for (int k = 0; k < kBins; ++k)
                buf[(size_t) k] = { re[(size_t) k * kFrames + t], im[(size_t) k * kFrames + t] };
            for (int k = 1; k < kFft / 2; ++k) buf[(size_t) (kFft - k)] = std::conj (buf[(size_t) k]);
            fft.perform (buf.data(), true);
            for (int i = 0; i < kFft; ++i)
            {
                acc[(size_t) (t * kHop + i)] += buf[(size_t) i].real() / (float) kFft * win[(size_t) i];
                norm[(size_t) (t * kHop + i)] += win[(size_t) i] * win[(size_t) i];
            }
        }
        for (int i = 0; i < kChunk; ++i)
        {
            const auto p = (size_t) (i + kFft / 2);
            y[i] = norm[p] > 1.0e-11f ? acc[p] / norm[p] : 0.0f;
        }
    }
};

// Separates stereo 44.1 kHz audio. overlap: 2 (fast) .. 4 (best). threads: chunks run in parallel.
inline std::string separate (const juce::File& modelFile, const float* left, const float* right, int len,
                             int threads, int overlap, const std::atomic<bool>& cancel,
                             const std::function<void (float)>& progress, SeparationOutput& out,
                             bool tryAccelerator = true)
{
    try
    {
        // One chunk needs about 2.3 GB of working memory, so chunks run one after another and the
        // cores are used inside each model run instead.
        // Core ML is opt-in for testing only: on a 16 GB M1 Pro this graph grew to 49 GB and was slower than the CPU.
        if (juce::SystemStats::getEnvironmentVariable ("A2M_ACCEL", "0") != "1") tryAccelerator = false;
        ml::Session session (modelFile, juce::jmax (1, threads), tryAccelerator, true);
        const int parallel = 1;
        std::fprintf (stderr, "BS-RoFormer: %s, %d threads\n", session.usesAccelerator() ? "Core ML accelerator" : "CPU", threads);
        overlap = juce::jlimit (1, 8, overlap);
        const int step = kChunk / overlap, border = kChunk - step, fade = kChunk / 10;
        const int total = len + 2 * border;
        std::vector<float> in[2] { std::vector<float> ((size_t) total, 0.0f), std::vector<float> ((size_t) total, 0.0f) };
        for (int i = 0; i < len; ++i) { in[0][(size_t) (i + border)] = left[i]; in[1][(size_t) (i + border)] = right[i]; }

        std::vector<int> starts;
        for (int s = 0; s < total; s += step) { starts.push_back (s); if (s + kChunk >= total) break; }

        std::vector<float> window ((size_t) kChunk, 1.0f);
        for (int i = 0; i < fade; ++i) { const float g = (float) i / (float) fade; window[(size_t) i] = g; window[(size_t) (kChunk - 1 - i)] = g; }

        out.names.assign (std::begin (kNames), std::end (kNames));
        std::vector<std::vector<float>> acc (12, std::vector<float> ((size_t) total, 0.0f));
        std::vector<float> counter ((size_t) total, 0.0f);
        std::mutex accLock;
        std::atomic<int> done { 0 };
        std::string error;
        Transform tf;

        ml::parallelFor ((int) starts.size(), parallel, [&] (int ci)
        {
            if (cancel || ! error.empty()) return;
            try
            {
                const int s0 = starts[(size_t) ci];
                const int n = juce::jmin (kChunk, total - s0);
                std::vector<float> chunk ((size_t) kChunk);
                const size_t plane = (size_t) kBins * kFrames;
                std::vector<float> re (2 * plane), im (2 * plane);
                for (int c = 0; c < 2; ++c)
                {
                    std::fill (chunk.begin(), chunk.end(), 0.0f);
                    std::copy_n (in[c].begin() + s0, n, chunk.begin());
                    tf.stft (chunk.data(), re.data() + c * plane, im.data() + c * plane);
                }
                auto res = session.runMany ({ re.data(), im.data() }, { 1, 2, kBins, kFrames });
                if (res.size() < 2 || res[0].data.size() != 12 * plane) throw std::runtime_error ("unexpected model output");
                std::vector<std::vector<float>> y (12, std::vector<float> ((size_t) kChunk));
                for (int k = 0; k < 12; ++k)
                    tf.istft (res[0].data.data() + k * plane, res[1].data.data() + k * plane, y[(size_t) k].data());
                // edge chunks keep full weight at the outer border
                std::vector<float> w (window);
                if (ci == 0) std::fill (w.begin(), w.begin() + fade, 1.0f);
                if (ci == (int) starts.size() - 1) std::fill (w.end() - fade, w.end(), 1.0f);
                const std::lock_guard<std::mutex> lg (accLock);
                for (int k = 0; k < 12; ++k)
                    for (int i = 0; i < n; ++i) acc[(size_t) k][(size_t) (s0 + i)] += y[(size_t) k][(size_t) i] * w[(size_t) i];
                for (int i = 0; i < n; ++i) counter[(size_t) (s0 + i)] += w[(size_t) i];
                progress ((float) ++done / (float) starts.size());
            }
            catch (const std::exception& e) { const std::lock_guard<std::mutex> lg (accLock); error = e.what(); }
        });
        if (cancel) return "cancelled";
        if (! error.empty()) return "BS-RoFormer: " + error;

        out.left.assign (6, std::vector<float> ((size_t) len));
        out.right.assign (6, std::vector<float> ((size_t) len));
        for (int s = 0; s < 6; ++s)
            for (int i = 0; i < len; ++i)
            {
                const auto p = (size_t) (i + border);
                const float c = counter[p] > 1.0e-6f ? 1.0f / counter[p] : 0.0f;
                out.left[(size_t) s][(size_t) i] = acc[(size_t) (s * 2)][p] * c;
                out.right[(size_t) s][(size_t) i] = acc[(size_t) (s * 2 + 1)][p] * c;
            }
        return {};
    }
    catch (const std::exception& e) { return std::string ("BS-RoFormer: ") + e.what(); }
}
} // namespace a2m::stems::roformer
