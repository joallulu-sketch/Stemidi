// Stemidi Sampler: drop one or more audio samples, play them from the keyboard, from detected notes or from
// stem MIDI. Each sample becomes a zone at its detected (or chosen) root note; notes use the nearest zone.
#pragma once
#include <JuceHeader.h>
#include "NoteTools.h"

class StemidiSampler
{
public:
    struct Zone
    {
        juce::AudioBuffer<float> data; // stereo
        double sampleRate = 44100.0;
        int rootNote = 60;
        juce::String name;
        juce::File file;
    };
    struct Program
    {
        std::vector<std::shared_ptr<Zone>> zones; // sorted by root note
        const Zone* zoneFor (int note) const
        {
            const Zone* best = nullptr;
            int bestD = 1000;
            for (auto& z : zones)
                if (const int d = std::abs (z->rootNote - note); d < bestD) { bestD = d; best = z.get(); }
            return best;
        }
    };

    std::atomic<float> attackMs { 2.0f }, releaseMs { 250.0f }, gainDb { 0.0f }, tuneCents { 0.0f };
    std::atomic<bool> oneShot { false };

    // Message thread. Loads audio files (up to 60 s each) as zones. Returns an empty string on success.
    juce::String load (const juce::StringArray& paths, bool add)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        auto prog = std::make_shared<Program>();
        if (add)
            if (auto cur = getProgram()) prog->zones = cur->zones;
        juce::String err;
        for (auto& p : paths)
        {
            const juce::File f (p);
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
            if (rd == nullptr) { err = "Not an audio file: " + f.getFileName(); continue; }
            const int len = (int) juce::jmin<juce::int64> (rd->lengthInSamples, (juce::int64) (rd->sampleRate * 60.0));
            if (len <= 16) { err = f.getFileName() + " is empty."; continue; }
            auto z = std::make_shared<Zone>();
            z->data.setSize (2, len);
            rd->read (&z->data, 0, len, 0, true, true);
            if (rd->numChannels == 1) z->data.copyFrom (1, 0, z->data, 0, 0, len);
            z->sampleRate = rd->sampleRate;
            z->name = f.getFileNameWithoutExtension();
            z->file = f;
            z->rootNote = detectRoot (*z);
            for (auto it = prog->zones.begin(); it != prog->zones.end();)
                it = (*it)->rootNote == z->rootNote ? prog->zones.erase (it) : it + 1; // replace a zone with the same root
            prog->zones.push_back (std::move (z));
        }
        std::sort (prog->zones.begin(), prog->zones.end(), [] (auto& a, auto& b) { return a->rootNote < b->rootNote; });
        if (prog->zones.empty()) return err.isEmpty() ? juce::String ("No sample loaded.") : err;
        publish (std::move (prog));
        return err;
    }

    void clear() { publish (std::make_shared<Program>()); }

    void setRootNote (size_t zoneIndex, int note) // message thread
    {
        auto cur = getProgram();
        if (cur == nullptr || zoneIndex >= cur->zones.size()) return;
        auto prog = std::make_shared<Program> (*cur);
        auto z = std::make_shared<Zone> (*cur->zones[zoneIndex]);
        z->rootNote = juce::jlimit (0, 127, note);
        prog->zones[zoneIndex] = z;
        std::sort (prog->zones.begin(), prog->zones.end(), [] (auto& a, auto& b) { return a->rootNote < b->rootNote; });
        publish (std::move (prog));
    }

    std::shared_ptr<const Program> getProgram() const { return std::atomic_load (&program); }
    bool hasSample() const { auto p = getProgram(); return p != nullptr && ! p->zones.empty(); }
    juce::String describe() const
    {
        auto p = getProgram();
        if (p == nullptr || p->zones.empty()) return "No sample loaded";
        if (p->zones.size() == 1) return p->zones[0]->name + "  (root " + juce::MidiMessage::getMidiNoteName (p->zones[0]->rootNote, true, true, 3) + ")";
        return juce::String ((int) p->zones.size()) + " samples, " + juce::MidiMessage::getMidiNoteName (p->zones.front()->rootNote, true, true, 3)
               + " to " + juce::MidiMessage::getMidiNoteName (p->zones.back()->rootNote, true, true, 3);
    }

    // A copy that shares the samples (for offline rendering on another thread)
    std::unique_ptr<StemidiSampler> clone() const
    {
        auto c = std::make_unique<StemidiSampler>();
        c->program = getProgram() != nullptr ? std::const_pointer_cast<Program> (getProgram()) : nullptr;
        c->attackMs = attackMs.load(); c->releaseMs = releaseMs.load(); c->gainDb = gainDb.load();
        c->tuneCents = tuneCents.load(); c->oneShot = oneShot.load();
        return c;
    }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& v : voices) v.active = false;
    }

    // Audio thread: renders `midi` and adds the result to `out` (scaled by `gain`).
    void render (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, float gain)
    {
        auto prog = getProgram(); // keeps the samples alive for this block
        const int n = out.getNumSamples();
        int pos = 0;
        for (const auto meta : midi)
        {
            const int at = juce::jlimit (0, n, meta.samplePosition);
            renderVoices (out, pos, at - pos, gain);
            pos = at;
            handle (meta.getMessage(), prog.get());
        }
        renderVoices (out, pos, n - pos, gain);
        heldProgram = prog; // a program replaced on the message thread is released there, not here (see publish)
    }

    bool isSounding() const noexcept
    {
        for (auto& v : voices) if (v.active) return true;
        return false;
    }

    // State
    std::unique_ptr<juce::XmlElement> saveState() const
    {
        auto x = std::make_unique<juce::XmlElement> ("SAMPLER");
        x->setAttribute ("attack", attackMs.load()); x->setAttribute ("release", releaseMs.load());
        x->setAttribute ("gain", gainDb.load()); x->setAttribute ("tune", tuneCents.load()); x->setAttribute ("oneShot", oneShot.load());
        if (auto p = getProgram())
            for (auto& z : p->zones)
            {
                auto* e = x->createNewChildElement ("ZONE");
                e->setAttribute ("file", z->file.getFullPathName());
                e->setAttribute ("root", z->rootNote);
            }
        return x;
    }
    void restoreState (const juce::XmlElement& x)
    {
        attackMs = (float) x.getDoubleAttribute ("attack", 2.0); releaseMs = (float) x.getDoubleAttribute ("release", 250.0);
        gainDb = (float) x.getDoubleAttribute ("gain", 0.0); tuneCents = (float) x.getDoubleAttribute ("tune", 0.0);
        oneShot = x.getBoolAttribute ("oneShot");
        juce::StringArray files;
        juce::Array<int> roots;
        for (auto* e : x.getChildWithTagNameIterator ("ZONE"))
            if (juce::File (e->getStringAttribute ("file")).existsAsFile()) { files.add (e->getStringAttribute ("file")); roots.add (e->getIntAttribute ("root", 60)); }
        if (files.isEmpty()) return;
        load (files, false);
        // restore chosen roots (load() sorts by detected root, so match by file)
        if (auto p = getProgram())
        {
            auto prog = std::make_shared<Program> (*p);
            for (auto& z : prog->zones)
                if (const int i = files.indexOf (z->file.getFullPathName()); i >= 0) { auto c = std::make_shared<Zone> (*z); c->rootNote = roots[i]; z = c; }
            std::sort (prog->zones.begin(), prog->zones.end(), [] (auto& a, auto& b) { return a->rootNote < b->rootNote; });
            publish (std::move (prog));
        }
    }

    static int detectRoot (const Zone& z)
    {
        // most common detected pitch in the first 3 seconds (C3 = 60 when nothing is found, e.g. drums)
        const int len = (int) juce::jmin<juce::int64> (z.data.getNumSamples(), (juce::int64) (z.sampleRate * 3.0));
        std::vector<float> mono ((size_t) len);
        for (int i = 0; i < len; ++i) mono[(size_t) i] = 0.5f * (z.data.getSample (0, i) + z.data.getSample (1, i));
        a2m::Settings s;
        s.mode = a2m::Mode::Mono;
        s.thresholdDb = -50.0f;
        s.lowNote = 24; s.highNote = 108;
        const auto notes = NoteTools::analyse (mono.data(), len, z.sampleRate, s, 120.0, 0.0, 0);
        std::array<double, 128> weight {};
        for (auto& nt : notes) weight[(size_t) juce::jlimit (0, 127, nt.note)] += nt.endPpq - nt.startPpq;
        const auto it = std::max_element (weight.begin(), weight.end());
        return *it > 0.0 ? (int) (it - weight.begin()) : 60;
    }

private:
    struct Voice
    {
        bool active = false, releasing = false;
        int note = 0;
        const Zone* zone = nullptr;
        double pos = 0.0, step = 1.0;
        float vel = 1.0f;
        juce::ADSR env;
    };

    void publish (std::shared_ptr<Program> p)
    {
        // The audio thread may still hold the previous program for one block; keep it alive here so its
        // memory is freed on the message thread at the next change.
        auto old = std::atomic_exchange (&program, std::move (p));
        graveyard.push_back (std::move (old));
        if (graveyard.size() > 3) graveyard.erase (graveyard.begin());
    }

    void handle (const juce::MidiMessage& m, const Program* prog)
    {
        if (m.isNoteOn())
        {
            if (prog == nullptr) return;
            const Zone* z = prog->zoneFor (m.getNoteNumber());
            if (z == nullptr) return;
            Voice* v = nullptr;
            for (auto& c : voices) if (! c.active) { v = &c; break; }
            if (v == nullptr) // steal the oldest releasing voice, otherwise the first
            {
                v = &voices[0];
                for (auto& c : voices) if (c.releasing) { v = &c; break; }
            }
            v->active = true; v->releasing = false;
            v->note = m.getNoteNumber();
            v->zone = z;
            v->pos = 0.0;
            v->step = std::pow (2.0, (v->note - z->rootNote + tuneCents.load() / 100.0) / 12.0) * z->sampleRate / sr;
            v->vel = juce::Decibels::decibelsToGain (gainDb.load()) * (0.25f + 0.75f * m.getFloatVelocity());
            v->env.setSampleRate (sr);
            v->env.setParameters ({ attackMs.load() * 0.001f, 0.0f, 1.0f, juce::jmax (0.005f, releaseMs.load() * 0.001f) });
            v->env.reset();
            v->env.noteOn();
        }
        else if (m.isNoteOff())
        {
            if (oneShot.load()) return;
            for (auto& v : voices)
                if (v.active && ! v.releasing && v.note == m.getNoteNumber()) { v.releasing = true; v.env.noteOff(); }
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            for (auto& v : voices) if (v.active) { v.releasing = true; v.env.noteOff(); }
    }

    void renderVoices (juce::AudioBuffer<float>& out, int start, int num, float gain)
    {
        if (num <= 0) return;
        const int outCh = out.getNumChannels();
        for (auto& v : voices)
        {
            if (! v.active || v.zone == nullptr) continue;
            const auto& d = v.zone->data;
            const int len = d.getNumSamples();
            const float* l = d.getReadPointer (0);
            const float* r = d.getReadPointer (1);
            for (int i = 0; i < num; ++i)
            {
                const int k = (int) v.pos;
                if (k >= len - 1 || ! v.env.isActive()) { v.active = false; break; }
                const float f = (float) (v.pos - k);
                const float e = v.env.getNextSample() * v.vel * gain;
                const float sl = l[k] + f * (l[k + 1] - l[k]), sr2 = r[k] + f * (r[k + 1] - r[k]);
                out.getWritePointer (0)[start + i] += sl * e;
                if (outCh > 1) out.getWritePointer (1)[start + i] += sr2 * e;
                v.pos += v.step;
            }
        }
    }

    std::shared_ptr<Program> program;
    std::shared_ptr<const Program> heldProgram;          // audio thread
    std::vector<std::shared_ptr<Program>> graveyard;     // message thread
    std::array<Voice, 24> voices;
    double sr = 44100.0;
};
