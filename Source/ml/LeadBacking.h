// Lead / backing vocal split with UVR-MDX-NET Karaoke 2 (Ultimate Vocal Remover, Anjok07 & aufr33, MIT),
// then the backing vocals are divided into harmonies (sung together with the lead) and ad-libs
// (phrases between or around the lead lines). No JUCE dependency.
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace a2m::ml
{
// Runs one model chunk: input/output [1, 4, 2048, 256] floats.
using ChunkRunner = std::function<std::vector<float> (const std::vector<float>&)>;

struct Stereo
{
    std::vector<float> l, r;
};

// 44.1 kHz stereo vocal stem in, lead + backing out (same length). Returns an empty string on success.
std::string splitLeadBacking (const ChunkRunner& run, const float* L, const float* R, int n, int threads,
                              const std::atomic<bool>& cancel, const std::function<void (float)>& progress,
                              Stereo& lead, Stereo& backing);

// Backing vocals -> harmonies + ad-libs, using where the lead sings. Both outputs add up to `backing`.
void splitBackingByRole (const Stereo& lead, const Stereo& backing, double sr, Stereo& harmonies, Stereo& adlibs);
} // namespace a2m::ml
