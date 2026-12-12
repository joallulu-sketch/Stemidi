#include "ProjectDrop.h"

namespace ProjectDrop
{
namespace
{
juce::String xmlEscape (const juce::String& s)
{
    return s.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;").replace ("\"", "&quot;");
}

juce::String colourHex (juce::Colour c)
{
    return "#" + juce::String::toHexString ((int) c.getRed()).paddedLeft ('0', 2) + juce::String::toHexString ((int) c.getGreen()).paddedLeft ('0', 2)
           + juce::String::toHexString ((int) c.getBlue()).paddedLeft ('0', 2) + "ff";
}

const char* const kNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

struct Template { const char* quality; std::vector<int> intervals; };
const std::vector<Template>& templates()
{
    static const std::vector<Template> t {
        { "", { 0, 4, 7 } }, { "m", { 0, 3, 7 } }, { "7", { 0, 4, 7, 10 } }, { "maj7", { 0, 4, 7, 11 } },
        { "m7", { 0, 3, 7, 10 } }, { "sus2", { 0, 2, 7 } }, { "sus4", { 0, 5, 7 } }, { "dim", { 0, 3, 6 } }, { "aug", { 0, 4, 8 } }
    };
    return t;
}
std::vector<int> intervalsOf (const juce::String& q)
{
    for (auto& t : templates()) if (q == t.quality) return t.intervals;
    return { 0, 4, 7 };
}
} // namespace

juce::String ChordEvent::name() const
{
    juce::String n = juce::String (kNames[root % 12]) + quality;
    if (bass != root) n << "/" << kNames[bass % 12];
    return n;
}

int copyAudioToClipboard (const std::vector<AudioItem>& items)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    juce::String x;
    x << "<?xml version=\"1.0\"?>\n<vst-xml version=\"1.3\">\n    <sourceApp>Stemidi</sourceApp>\n";
    int count = 0;
    for (auto& it : items)
    {
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (it.file));
        if (rd == nullptr || rd->lengthInSamples <= 0) continue;
        ++count;
        // a different channelID per region puts every stem on its own track
        const auto guid = juce::Uuid().toDashedString().toUpperCase();
        x << "    <region id=\"" << count << "\" channelID=\"{" << guid << "}\">\n"
          << "        <name>" << xmlEscape (it.name) << "</name>\n"
          << "        <filename>" << xmlEscape (it.file.getFullPathName()) << "</filename>\n"
          << "        <start>0</start>\n"
          << "        <end>" << (juce::int64) rd->lengthInSamples << "</end>\n"
          << "        <projectTime domain=\"quarterNotes\">" << juce::String (juce::jmax (0.0, it.projectQuarterNotes), 6) << "</projectTime>\n"
          << "        <color>" << colourHex (it.colour) << "</color>\n"
          << "    </region>\n";
    }
    x << "</vst-xml>\n";
    if (count > 0) juce::SystemClipboard::copyTextToClipboard (x);
    return count;
}

std::vector<ChordEvent> detectChords (const std::vector<const std::vector<CapturedNote>*>& harmony,
                                      const std::vector<CapturedNote>* bass, int beatsPerBar)
{
    double end = 0.0;
    for (auto* v : harmony) for (auto& n : *v) end = std::max (end, n.endPpq);
    std::vector<ChordEvent> out;
    if (end <= 0.0) return out;
    const int beats = (int) std::ceil (end);
    juce::ignoreUnused (beatsPerBar);
    ChordEvent prev;
    bool havePrev = false;
    for (int b = 0; b < beats; ++b)
    {
        // pitch-class weights in this beat (duration x velocity), lower notes count a little more
        std::array<double, 12> w {};
        double total = 0.0;
        for (auto* v : harmony)
            for (auto& n : *v)
            {
                const double ov = std::min (n.endPpq, b + 1.0) - std::max (n.startPpq, (double) b);
                if (ov <= 0.0) continue;
                const double weight = ov * (0.5 + n.velocity / 254.0) * (n.note < 60 ? 1.3 : 1.0);
                w[(size_t) (n.note % 12)] += weight;
                total += weight;
            }
        if (total < 0.4) { havePrev = false; continue; }
        double best = -1.0;
        ChordEvent c;
        for (int root = 0; root < 12; ++root)
            for (auto& t : templates())
            {
                double in = 0.0;
                for (int iv : t.intervals) in += w[(size_t) ((root + iv) % 12)];
                const double score = in / total - 0.08 * (double) t.intervals.size() + (w[(size_t) root] > 0 ? 0.05 : 0.0);
                if (score > best) { best = score; c.root = root; c.quality = t.quality; }
            }
        if (best < 0.45) { havePrev = false; continue; } // no clear chord in this beat
        c.bass = c.root;
        if (bass != nullptr)
        {
            std::array<double, 12> bw {};
            for (auto& n : *bass)
            {
                const double ov = std::min (n.endPpq, b + 1.0) - std::max (n.startPpq, (double) b);
                if (ov > 0.0) bw[(size_t) (n.note % 12)] += ov;
            }
            const auto it = std::max_element (bw.begin(), bw.end());
            const int bp = (int) (it - bw.begin());
            if (*it > 0.25)
                for (int iv : intervalsOf (c.quality))
                    if ((c.root + iv) % 12 == bp) c.bass = bp; // inversions only with chord tones
        }
        c.startQn = b;
        if (havePrev && prev.root == c.root && prev.quality == c.quality && prev.bass == c.bass) continue;
        out.push_back (c);
        prev = c;
        havePrev = true;
    }
    // drop one-beat flickers between two equal chords
    for (size_t i = 1; i + 1 < out.size();)
    {
        if (out[i + 1].startQn - out[i].startQn <= 1.0 && out[i - 1].name() == out[i + 1].name()) { out.erase (out.begin() + (long) i, out.begin() + (long) i + 2); }
        else ++i;
    }
    return out;
}

int copyChordsToClipboard (const std::vector<ChordEvent>& chords)
{
    if (chords.empty()) return 0;
    juce::String x;
    x << "<?xml version=\"1.0\"?>\n<vst-xml version=\"1.3\">\n    <sourceApp>Stemidi</sourceApp>\n";
    int id = 1;
    for (auto& c : chords)
    {
        int mask = 0;
        juce::String pitches = juce::String (kNames[c.bass]) + "1;";
        for (int iv : intervalsOf (c.quality))
        {
            if (iv > 0) mask |= 1 << (iv - 1);
            pitches << kNames[(c.root + iv) % 12] << "2;";
        }
        x << "    <chord id=\"" << id++ << "\">\n"
          << "        <name>" << xmlEscape (c.name()) << "</name>\n"
          << "        <projectTime domain=\"quarterNotes\">" << juce::String (c.startQn, 4) << "</projectTime>\n"
          << "        <pitches>" << pitches << "</pitches>\n"
          << "        <keyNote>" << 60 + c.root << "</keyNote>\n"
          << "        <bassNote>" << 24 + c.bass << "</bassNote>\n"
          << "        <mask>0x" << juce::String::toHexString (mask) << "</mask>\n"
          << "    </chord>\n";
    }
    x << "</vst-xml>\n";
    juce::SystemClipboard::copyTextToClipboard (x);
    return (int) chords.size();
}

juce::File writeProjectMidi (const juce::File& dest, const std::vector<NoteTools::Track>& tracks, double bpm, int num, int den, double quantize)
{
    return NoteTools::write (NoteTools::build (tracks, bpm, num, den, quantize, 0.0), dest) ? dest : juce::File();
}

juce::String hint (bool mac)
{
    return juce::String ("click an empty spot in Cubase's Project window and press ") + (mac ? "Cmd+V" : "Ctrl+V");
}
} // namespace ProjectDrop
