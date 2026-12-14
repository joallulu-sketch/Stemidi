// Spleeter 4-stem magnitude networks. Tensor contract:
// https://huggingface.co/Best-Practice/spleeter-4stems-onnx
#pragma once
#include "Demucs.h"
#include "StemDsp.h"
#include "../ml/Ort.h"
#include "../ml/Parallel.h"

namespace a2m::stems
{
struct FastFile { const char* name; int bytes; };
inline constexpr FastFile fastFiles[] { {"drums",39361003}, {"bass",39361002}, {"other",39361003}, {"vocals",39361004} };

inline std::string fastSeparate (const juce::File& dir, const float* l, const float* r, int len,
                                 int threads, const std::atomic<bool>& cancel,
                                 const std::function<void(float)>& report, SeparationOutput& out)
{
    try
    {
        constexpr int N = 4096, H = 1024, T = 512, F = 1024;
        Stft fft (N);
        for (auto& w : fft.win) w *= w; // periodic Hann, not sqrt-Hann
        std::unique_ptr<ml::Session> net[4];
        for (int s = 0; s < 4; ++s)
        {
            if (cancel) return "cancelled";
            out.names.emplace_back (fastFiles[s].name);
            net[s] = std::make_unique<ml::Session> (dir.getChildFile (juce::String (fastFiles[s].name) + ".onnx"));
        }
        out.left.resize (4, Channel ((size_t) len));
        out.right.resize (4, Channel ((size_t) len));
        const int frames = (len + N - 1) / H;
        std::vector<std::complex<float>> spectra (2*T*N);
        std::vector<float> mag (2*T*F);
        std::vector<float> masks[4];
        for (int base = 0; base < frames; base += T)
        {
            if (cancel) return "cancelled";
            const int count = std::min (T, frames - base);
            std::fill (mag.begin(), mag.end(), 0.f);
            for (int c = 0; c < 2; ++c)
                for (int t = 0; t < count; ++t)
                {
                    const int index = c*T + t;
                    auto* spec = spectra.data() + index*N;
                    fft.analyse (c ? r : l, len, (base+t-3)*H, spec);
                    for (int k = 0; k < F; ++k) mag[(size_t) index*F+k] = std::abs (spec[k]);
                }
            ml::parallelFor (4, threads, [&] (int s)
            {
                if (cancel) return;
                auto result = net[s]->run (mag.data(), {2,1,512,1024});
                if (result.empty() || result[0].data.size() != mag.size()) throw std::runtime_error ("Unexpected Fast tensor");
                masks[s] = std::move (result[0].data);
            });
            if (cancel) return "cancelled";
            for (size_t i = 0; i < mag.size(); ++i)
            {
                float sum = 0;
                for (auto& m : masks) { m[i] = m[i]*m[i] + 2.5e-11f; sum += m[i]; }
                if (! std::isfinite (sum) || sum <= 0) return "Non-finite Fast estimate. Choose Detail.";
                for (auto& m : masks) m[i] /= sum;
            }
            ml::parallelFor (4, threads, [&] (int s)
            {
                std::vector<std::complex<float>> buf (N);
                for (int c = 0; c < 2; ++c)
                    for (int t = 0; t < count; ++t)
                    {
                        if (cancel) return;
                        const auto* spec = spectra.data() + (c*T+t)*N;
                        const auto* m = masks[s].data() + (c*T+t)*F;
                        const float high = std::accumulate (m, m+F, 0.f) / F;
                        for (int k = 0; k <= N/2; ++k)
                        {
                            // Hann squared sums to 1.5; Stft::synthesise includes 1/2.
                            buf[(size_t) k] = spec[k] * ((k < F ? m[k] : high) * (4.f/3.f));
                            if (k > 0 && k < N/2) buf[(size_t) (N-k)] = std::conj (buf[(size_t) k]);
                        }
                        fft.synthesise (buf.data(), (c ? out.right : out.left)[(size_t) s].data(), len, (base+t-3)*H);
                    }
            });
            report ((float) (base+count) / frames);
        }
        return cancel ? "cancelled" : "";
    }
    catch (const std::exception& e) { return e.what(); }
}
}
