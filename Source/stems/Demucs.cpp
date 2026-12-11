#include "Demucs.h"

#ifdef _WIN32
 #include <windows.h>
#endif
#include "../../ThirdParty/demucs/model.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <memory>
#include <mutex>
#include <thread>

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#elif defined (__APPLE__)
 #include <pthread.h>
 #include <sys/qos.h>
#else
 #include <sys/resource.h>
#endif

// Separation threads run below the audio and UI threads so Cubase never stutters while stems are made
// (on Apple silicon this also keeps the work on the efficiency cores where possible).
static void a2mLowerThreadPriority()
{
   #if defined (_WIN32)
    SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
   #elif defined (__APPLE__)
    pthread_set_qos_class_self_np (QOS_CLASS_UTILITY, 0);
   #else
    setpriority (PRIO_PROCESS, 0, 10);
   #endif
}

namespace a2m::stems
{
namespace
{
struct Cancelled {};

FILE* openUtf8 (const std::string& path)
{
#ifdef _WIN32
    const int n = MultiByteToWideChar (CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring w ((size_t) (n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar (CP_UTF8, 0, path.c_str(), -1, &w[0], n);
    return _wfopen (w.c_str(), L"rb");
#else
    return std::fopen (path.c_str(), "rb");
#endif
}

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
                      SeparationOutput& out,
                      const std::vector<std::string>& stemNames)
{
    out = {};
    if (numSamples < kDemucsSampleRate / 2) return "The audio is too short to separate (needs at least half a second).";

    // Which architecture? demucs.cpp files start with a magic: dmc4 / dmc6 (v4), dmc3 (v3 / HDemucs).
    uint32_t magic = 0;
    if (FILE* f = openUtf8 (modelFile)) { (void) std::fread (&magic, sizeof (magic), 1, f); std::fclose (f); }
    const bool isV3 = magic == 0x646d6333;

    std::unique_ptr<demucscpp::demucs_model> model;
    std::unique_ptr<demucscpp_v3::demucs_v3_model> modelV3;
    try
    {
        bool ok;
        if (isV3) { modelV3 = std::make_unique<demucscpp_v3::demucs_v3_model>(); ok = demucscpp_v3::load_demucs_v3_model (modelFile, modelV3.get()); }
        else      { model = std::make_unique<demucscpp::demucs_model>(); ok = demucscpp::load_demucs_model (modelFile, model.get()); }
        if (! ok) return "Could not load the separation model file: " + modelFile;
    }
    catch (const std::exception& e) { return std::string ("Could not load the separation model: ") + e.what(); }

    const bool four = isV3 || model->is_4sources;
    const int nSources = four ? 4 : 6;
    auto infer = [&] (const Eigen::MatrixXf& audio, demucscpp::ProgressCallback cb)
    {
        return isV3 ? demucscpp_v3::demucs_v3_inference (*modelV3, audio, cb)
                    : demucscpp::demucs_inference (*model, audio, cb);
    };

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
            p.result = infer (audio, cb);
            std::lock_guard<std::mutex> lk (progressLock);
            p.progress = 1.0f;
            report();
        }
        catch (const Cancelled&) { p.error = "cancelled"; }
        catch (const std::exception& e) { p.error = e.what(); }
        catch (...) { p.error = "unknown error during separation"; }
    };

    if (parts == 1) { a2mLowerThreadPriority(); runPart (work[0]); }
    else
    {
        std::vector<std::thread> threads;
        for (auto& p : work) threads.emplace_back ([&runPart, &p] { a2mLowerThreadPriority(); runPart (p); });
        for (auto& t : threads) t.join();
    }

    for (auto& p : work)
        if (! p.error.empty()) return p.error;
    if (cancel.load()) return "cancelled";

    out.names.clear();
    out.left.assign ((size_t) nSources, std::vector<float> ((size_t) numSamples, 0.0f));
    out.right.assign ((size_t) nSources, std::vector<float> ((size_t) numSamples, 0.0f));
    for (int s = 0; s < nSources; ++s)
        out.names.push_back ((int) stemNames.size() == nSources ? stemNames[(size_t) s] : std::string (stemName (four, s)));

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
