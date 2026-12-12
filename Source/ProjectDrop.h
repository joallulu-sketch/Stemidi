// Putting results into the Cubase project without dragging.
//  - Audio: Steinberg's Clipboard VST-XML (supported by Cubase / Nuendo). Stemidi copies the regions with their
//    project positions; pressing Cmd+V / Ctrl+V in the Cubase Project window inserts each stem on its own track.
//  - Chords: the same format carries chord events for Cubase's chord track.
//  - MIDI: VST-XML has no MIDI parts, so Stemidi writes one multi-track MIDI file with absolute project positions
//    that Cubase imports into the open project (File > Import > MIDI File).
#pragma once
#include <JuceHeader.h>
#include "NoteTools.h"

namespace ProjectDrop
{
struct AudioItem
{
    juce::String name;
    juce::File file;
    double projectQuarterNotes = 0.0; // where sample 0 of the file goes
    juce::Colour colour;
};

// Returns the number of regions copied (0 = nothing readable). Message thread.
int copyAudioToClipboard (const std::vector<AudioItem>& items);

struct ChordEvent
{
    double startQn = 0.0;
    int root = 0;        // pitch class
    int bass = 0;        // pitch class
    juce::String quality; // "", "m", "7", "maj7", "m7", "sus2", "sus4", "dim", "aug"
    juce::String name() const;
};

// Chord symbols from the notes of the chord-playing stems (and the bass for inversions), one per beat at most.
std::vector<ChordEvent> detectChords (const std::vector<const std::vector<CapturedNote>*>& harmony,
                                      const std::vector<CapturedNote>* bass, int beatsPerBar);
int copyChordsToClipboard (const std::vector<ChordEvent>& chords);

// One MIDI file with a track per stem, at absolute project positions (bar 1 = start of the file).
juce::File writeProjectMidi (const juce::File& dest, const std::vector<NoteTools::Track>& tracks, double bpm, int num, int den, double quantize);

juce::String hint (bool mac); // how to paste into Cubase
} // namespace ProjectDrop
