// Shared note data, offline analysis and MIDI file writing (used by capture and stems).
#pragma once
#include <JuceHeader.h>
#include "dsp/Analyzer.h"

// A captured note on the host timeline (quarter notes from the project start).
struct CapturedNote
{
    int note = 60;
    int velocity = 100;
    double startPpq = 0.0;
    double endPpq = 0.0;
};

namespace NoteTools
{
// Runs the detector over a mono signal. `startPpq` is the project position of sample 0.
inline std::vector<CapturedNote> analyse (const float* mono, juce::int64 numSamples, double sampleRate,
                                          const a2m::Settings& settings, double bpm, double startPpq,
                                          int transpose, const std::atomic<bool>* keepGoing = nullptr,
                                          std::function<void (float)> progress = {})
{
    a2m::Analyzer an;
    an.prepare (sampleRate);
    std::vector<a2m::NoteEvent> ev;
    an.setSettings (settings, ev);
    constexpr int chunk = 8192;
    for (juce::int64 pos = 0; pos < numSamples; pos += chunk)
    {
        if (keepGoing != nullptr && ! keepGoing->load()) return {};
        const int len = (int) std::min<juce::int64> (chunk, numSamples - pos);
        an.push (mono + pos, len, ev);
        if (progress && (pos / chunk) % 64 == 0) progress ((float) pos / (float) numSamples);
    }
    an.finish (ev);
    std::stable_sort (ev.begin(), ev.end(), [] (const a2m::NoteEvent& a, const a2m::NoteEvent& b) { return a.sample < b.sample; });

    const bool drums = settings.mode == a2m::Mode::Drums;
    const double qPerSample = bpm / 60.0 / sampleRate;
    std::vector<CapturedNote> notes;
    std::array<int, 128> open;
    open.fill (-1);
    for (const auto& e : ev)
    {
        const double t = startPpq + (double) e.sample * qPerSample;
        int& o = open[(size_t) e.note];
        if (o >= 0) { notes[(size_t) o].endPpq = juce::jmax (notes[(size_t) o].startPpq + 0.03, t); o = -1; }
        if (e.on)
        {
            const int n = drums ? e.note : juce::jlimit (0, 127, e.note + transpose);
            notes.push_back ({ n, e.velocity, t, t + 0.25 });
            o = (int) notes.size() - 1;
        }
    }
    return notes;
}

struct Track
{
    juce::String name;
    int channel = 1;
    const std::vector<CapturedNote>* notes = nullptr;
};

// Builds a type-1 MIDI file (tempo track + one track per entry). Positions are written
// relative to `basePpq`; `grid` > 0 quantizes starts and lengths (quarter notes).
inline juce::MidiFile build (const std::vector<Track>& tracks, double bpm, int sigNum, int sigDen,
                             double grid, double basePpq)
{
    constexpr int tpq = 960;
    juce::MidiMessageSequence tempoTrack;
    tempoTrack.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / juce::jmax (1.0, bpm))), 0.0);
    tempoTrack.addEvent (juce::MidiMessage::timeSignatureMetaEvent (juce::jmax (1, sigNum), juce::jmax (1, sigDen)), 0.0);

    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (tpq);
    mf.addTrack (tempoTrack);
    for (const auto& tr : tracks)
    {
        juce::MidiMessageSequence seq;
        seq.addEvent (juce::MidiMessage::textMetaEvent (3, tr.name), 0.0);
        auto notes = tr.notes != nullptr ? *tr.notes : std::vector<CapturedNote>();
        std::sort (notes.begin(), notes.end(), [] (const CapturedNote& a, const CapturedNote& b) { return a.startPpq < b.startPpq; });
        for (const auto& cn : notes)
        {
            double s = cn.startPpq - basePpq, e = cn.endPpq - basePpq;
            if (grid > 0.0)
            {
                const double len = juce::jmax (grid * 0.5, std::round ((e - s) / grid) * grid);
                s = std::round (s / grid) * grid;
                e = s + len;
            }
            if (s < 0.0) { e -= s; s = 0.0; }
            if (e <= s) e = s + 1.0 / 32.0;
            const int ch = juce::jlimit (1, 16, tr.channel);
            seq.addEvent (juce::MidiMessage::noteOn (ch, cn.note, (juce::uint8) juce::jlimit (1, 127, cn.velocity)), s * tpq);
            seq.addEvent (juce::MidiMessage::noteOff (ch, cn.note), e * tpq);
        }
        seq.updateMatchedPairs();
        mf.addTrack (seq);
    }
    return mf;
}

inline bool write (const juce::MidiFile& mf, const juce::File& dest)
{
    dest.getParentDirectory().createDirectory();
    dest.deleteFile();
    juce::FileOutputStream os (dest);
    if (! os.openedOk()) return false;
    mf.writeTo (os, 1);
    os.flush();
    return os.getStatus().wasOk();
}
} // namespace NoteTools
