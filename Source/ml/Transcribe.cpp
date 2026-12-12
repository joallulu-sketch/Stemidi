#include "Transcribe.h"
#include "Parallel.h"
#include <cmath>
#include <mutex>
#include <stdexcept>

namespace a2m::ml
{
std::string transcribePoly (const bp::WindowRunner& run, const float* mono44k, int n, int threads, const bp::Params& params,
                            const std::atomic<bool>& cancel, const std::function<void (float)>& progress, std::vector<bp::Note>& out)
{
    out.clear();
    if (n <= 0) return {};
    const auto x = bp::downsample44k (mono44k, n);
    const int windows = bp::numWindows ((int) x.size());
    std::vector<std::vector<float>> notes ((size_t) windows), onsets ((size_t) windows);
    std::vector<char> silent ((size_t) windows, 0);
    std::atomic<int> done { 0 };
    std::mutex progLock;
    try
    {
        parallelFor (windows, threads, [&] (int w)
        {
            if (cancel.load()) throw std::runtime_error ("cancelled");
            std::vector<float> win;
            bp::fillWindow (x, w, win);
            float peak = 0.0f;
            for (float v : win) peak = std::max (peak, std::abs (v));
            if (peak < 1.0e-4f) // -80 dB: nothing to transcribe, skip the model
            {
                notes[(size_t) w].assign ((size_t) bp::kAnnFrames * bp::kPitches, 0.0f);
                onsets[(size_t) w] = notes[(size_t) w];
            }
            else run (win.data(), notes[(size_t) w], onsets[(size_t) w]);
            const int d = ++done;
            if (progress) { std::lock_guard<std::mutex> lk (progLock); progress ((float) d / (float) windows); }
        });
    }
    catch (const std::exception& e) { return e.what(); }
    out = bp::notes (bp::unwrap (notes, onsets, (int) x.size()), params);
    return {};
}

std::vector<bp::Note> monophonic (std::vector<bp::Note> in)
{
    std::sort (in.begin(), in.end(), [] (const bp::Note& a, const bp::Note& b) { return a.start < b.start; });
    // drop harmonics: a note starting while a lower note 12/19/24 semitones below sounds
    std::vector<bp::Note> fund;
    for (size_t i = 0; i < in.size(); ++i)
    {
        bool harmonic = false;
        for (size_t j = 0; j < in.size() && ! harmonic; ++j)
        {
            if (i == j) continue;
            const int d = in[i].pitch - in[j].pitch;
            const double ov = std::min (in[i].end, in[j].end) - std::max (in[i].start, in[j].start);
            if ((d == 12 || d == 19 || d == 24) && ov > 0.5 * (in[i].end - in[i].start)) harmonic = true;
        }
        if (! harmonic) fund.push_back (in[i]);
    }
    // resolve overlaps: a later note cuts the earlier one, unless it is much quieter (then it is dropped)
    std::vector<bp::Note> out;
    for (auto& nt : fund)
    {
        if (! out.empty() && nt.start < out.back().end)
        {
            auto& prev = out.back();
            if (nt.amplitude < 0.6f * prev.amplitude && nt.end <= prev.end + 0.05) continue;
            prev.end = nt.start;
            if (prev.end - prev.start < 0.04) out.pop_back();
        }
        out.push_back (nt);
    }
    return out;
}
} // namespace a2m::ml
