// Thin wrapper around demucs.cpp (MIT, Sevag H) so the rest of the plugin never
// includes Eigen. Runs Demucs v4 hybrid-transformer inference on stereo 44.1 kHz audio.
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace a2m::stems
{
constexpr int kDemucsSampleRate = 44100;

struct SeparationOutput
{
    std::vector<std::string> names;              // e.g. drums, bass, other, vocals (, guitar, piano)
    std::vector<std::vector<float>> left, right; // one entry per stem, numSamples each
};

// Splits the song into `numThreads` overlapping parts processed in parallel.
// `progress` receives 0..1. Returns an empty string on success, otherwise an error;
// returns "cancelled" when `cancel` becomes true.
std::string separate (const std::string& modelFile,
                      const float* left, const float* right, int numSamples,
                      int numThreads,
                      const std::atomic<bool>& cancel,
                      const std::function<void (float)>& progress,
                      SeparationOutput& out);
} // namespace a2m::stems
