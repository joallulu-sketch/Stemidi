// Downloads / locates the ONNX models used by Stemidi 1.3 and wraps them as runners:
//  - ONNX Runtime 1.32 (MIT, Microsoft), fetched from Microsoft's official GitHub release
//  - UVR-MDX-NET Karaoke 2 (lead / backing vocals; MIT, Anjok07 & aufr33), fetched from the UVR model repo
//  - Basic Pitch (polyphonic transcription; Apache-2.0, Spotify), built into the plug-in
#pragma once
#include <JuceHeader.h>
#include "LeadBacking.h"
#include "Transcribe.h"
#include <functional>
#include <memory>

namespace a2m::ml
{
struct Download
{
    juce::String label;
    juce::URL url;
    juce::int64 bytes = 0;
};

class Models
{
public:
    using Fetch = std::function<juce::String (const Download&, const juce::File& dest)>; // empty = ok

    static bool runtimeSupported(); // false on Intel Macs / 32-bit
    static juce::String unsupportedReason();
    static bool runtimeInstalled();
    static bool karaokeInstalled();
    static juce::int64 bytesToDownload (bool needKaraoke);

    // Worker thread. Downloads what is missing (via `fetch`) and loads the runtime. Empty string = ok.
    static juce::String prepare (bool needKaraoke, const Fetch& fetch);

    static ChunkRunner karaokeRunner();      // after prepare(): throws on failure
    static bp::WindowRunner basicPitchRunner();
};
} // namespace a2m::ml
