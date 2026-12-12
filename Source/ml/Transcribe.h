// Runs Basic Pitch over a whole 44.1 kHz mono signal (parallel windows) and returns notes. No JUCE dependency.
#pragma once
#include "BasicPitch.h"
#include <atomic>
#include <string>

namespace a2m::ml
{
// Returns an empty string on success ("cancelled" when cancelled).
std::string transcribePoly (const bp::WindowRunner& run, const float* mono44k, int n, int threads, const bp::Params& params,
                            const std::atomic<bool>& cancel, const std::function<void (float)>& progress, std::vector<bp::Note>& out);

// Keeps one note at a time (bass, lead lines): overlapping notes are resolved in favour of the louder one;
// a note an octave or two above a sounding note (a harmonic) is dropped in favour of the lower one.
std::vector<bp::Note> monophonic (std::vector<bp::Note> notes);
}
