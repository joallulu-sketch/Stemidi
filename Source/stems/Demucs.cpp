#include "Demucs.h"

#include "../../ThirdParty/demucs/model.hpp"
#include <algorithm>
#include <exception>
#include <memory>
#include <mutex>
#include <thread>

namespace a2m::stems
{
namespace
{
struct Cancelled {};

const char* stemName (bool fourSources, int i)
{
    static const char* four[] = { "drums", "bass", "other", "vocals" };
    static const char* six[] = { "drums", "bass", "other", "vocals", "guitar", "piano" };
    return fourSources ? four[i] : six[i];
}
} // namespace

std::string separate (const std::string& modelFile,
                      const float* left, const float* right, int numSamples,
                      int numThreads,
                      const std::atomic<bool>& cancel,
                      const std::function<void (float)>& progress,
                      SeparationOutput& out)
{
    out = {};
    if (numSamples < kDemucsSampleRate / 2) return "The audio is too short to separate (needs at least half a second).";

    auto model = std::make_unique<demucscpp::demucs_model>();
    try
    {
        if (! demucscpp::load_demucs_model (modelFile, model.get()))
            return "Could not load the separation model file: " + modelFile;
    }
    catch (const std::exception& e) { return std::string ("Could not load the separation model: ") + e.what(); }

    const int nSources = model->is_4sources ? 4 : 6;

    // Split into overlapping parts so several cores can work at once. Each part
    // is at least ~20 s; parts are blended with a linear crossfade over 2*overlap.
    const int overlap = 2 * kDemucsSampleRate;
    const int minCore = 20 * kDemucsSampleRate;
    int parts = std::max (1, std::min (numThreads, numSamples / minCore));
    const int core = (numSamples + parts - 1) / parts;

    struct Part { int coreStart, coreEnd, padStart, padEnd; Eigen::Tensor3dXf result; std::string error; float progress = 0.0f; };
    std::vector<Part> work ((size_t) parts);
    for (int i = 0; i < parts; ++i)
    {
        auto& p = work[(size_t) i];
        p.coreStart = i * core;
        p.coreEnd = std::min (numSamples, (i + 1) * core);
        p.padStart = std::max (0, p.coreStart - overlap);
        p.padEnd = std::min (numSamples, p.coreEnd + overlap);
    }

    std::mutex progressLock;
    auto report = [&]
    {
        float sum = 0.0f;
        for (auto& p : work) sum += p.progress;
        if (progress) progress (sum / (float) parts);
    };

    auto runPart = [&] (Part& p)
    {
        try
        {
            const int len = p.padEnd - p.padStart;
            Eigen::MatrixXf audio (2, len);
            for (int t = 0; t < len; ++t)
            {
                audio (0, t) = left[p.padStart + t];
                audio (1, t) = right[p.padStart + t];
            }
            demucscpp::ProgressCallback cb = [&] (float f, const std::string&)
            {
                if (cancel.load()) throw Cancelled {};
                std::lock_guard<std::mutex> lk (progressLock);
                p.progress = std::clamp (f, 0.0f, 1.0f);
                report();
            };
            p.result = demucscpp::demucs_inference (*model, audio, cb);
            std::lock_guard<std::mutex> lk (progressLock);
            p.progress = 1.0f;
            report();
        }
        catch (const Cancelled&) { p.error = "cancelled"; }
        catch (const std::exception& e) { p.error = e.what(); }
        catch (...) { p.error = "unknown error during separation"; }
    };

    if (parts == 1) runPart (work[0]);
    else
    {
        std::vector<std::thread> threads;
        for (auto& p : work) threads.emplace_back ([&runPart, &p] { runPart (p); });
        for (auto& t : threads) t.join();
    }

    for (auto& p : work)
        if (! p.error.empty()) return p.error;
    if (cancel.load()) return "cancelled";

    out.names.clear();
    out.left.assign ((size_t) nSources, std::vector<float> ((size_t) numSamples, 0.0f));
    out.right.assign ((size_t) nSources, std::vector<float> ((size_t) numSamples, 0.0f));
    for (int s = 0; s < nSources; ++s) out.names.push_back (stemName (model->is_4sources, s));

    for (int i = 0; i < parts; ++i)
    {
        const auto& p = work[(size_t) i];
        const bool hasLeft = i > 0, hasRight = i < parts - 1;
        for (int t = p.padStart; t < p.padEnd; ++t)
        {
            float w = 1.0f;
            if (hasLeft && t < p.coreStart + overlap)  // fade in across [coreStart - ov, coreStart + ov]
                w = (float) (t - (p.coreStart - overlap)) / (float) (2 * overlap);
            if (hasRight && t > p.coreEnd - overlap)   // fade out across [coreEnd - ov, coreEnd + ov]
                w = std::min (w, (float) ((p.coreEnd + overlap) - t) / (float) (2 * overlap));
            if (w <= 0.0f) continue;
            const int local = t - p.padStart;
            for (int s = 0; s < nSources; ++s)
            {
                out.left[(size_t) s][(size_t) t] += w * p.result (s, 0, local);
                out.right[(size_t) s][(size_t) t] += w * p.result (s, 1, local);
            }
        }
    }
    return {};
}
} // namespace a2m::stems
