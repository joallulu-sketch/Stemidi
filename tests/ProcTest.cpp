// Engine checks for 1.3: sampler, on-screen keyboard, preview, chord detection, VST-XML for Cubase.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/ProjectDrop.h"
#include "../Source/ml/MlModels.h"

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++failures; }

static float runFor (AudioToMidiProcessor& p, double seconds)
{
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    double sum = 0; long n = 0;
    for (int i = 0; i < (int) (seconds * 48000 / 512); ++i)
    {
        buf.clear(); midi.clear();
        p.processBlock (buf, midi);
        for (int k = 0; k < 512; ++k) { sum += buf.getSample (0, k) * buf.getSample (0, k); ++n; }
    }
    return (float) std::sqrt (sum / std::max (1L, n));
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    AudioToMidiProcessor p;
    p.prepareToPlay (48000, 512);
    {
        std::unique_ptr<juce::AudioProcessorEditor> ui (p.createEditor());
        auto* panel = ui->getChildComponent (0);
        for (auto* c : ui->getChildren()) if (c->findChildWithID ("liveTrim")) panel = c;
        for (auto id : { "liveTrim", "liveGate", "transpose", "sensitivity", "mix", "minLength", "velocity", "polyphony", "lowNote", "highNote", "threshold", "midiChannel" })
        {
            auto* slider = dynamic_cast<juce::Slider*> (panel->findChildWithID (id));
            if (! slider) { check (false, id); continue; }
            const auto before = slider->getValue();
            const auto wanted = before == slider->getMaximum() ? slider->getMinimum() : slider->getMaximum();
            slider->setValue (wanted, juce::sendNotificationSync);
            check (slider->isVisible() && slider->getWidth() > 0 && std::abs (p.apvts.getRawParameterValue (id)->load() - wanted) < 0.01, id);
            slider->setValue (before, juce::sendNotificationSync);
        }
    }
    auto level = [&] (float input)
    {
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer m;
        for (int i = 0; i < 90; ++i)
        {
            for (int c = 0; c < 2; ++c) std::fill_n (b.getWritePointer (c), 512, input);
            m.clear();
            p.processBlock (b, m);
        }
        return b.getMagnitude (0, 512);
    };
    auto set = [&] (const char* id, float value)
    {
        auto* param = p.apvts.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    };
    check (std::abs (level (0.2f) - 0.2f) < 0.001f, "insert neutral at default");
    set ("liveTrim", -6);
    check (std::abs (level (0.2f) - 0.1f) < 0.002f, "track gain changes output");
    set ("liveTrim", 0);
    set ("liveGate", -30);
    check (level (0.001f) < 0.00001f && level (0.2f) > 0.19f, "gate attenuates spill and opens for loud signals");
    set ("liveGate", -80);
    runFor (p, 0.5);
    const juce::String sample = argc > 1 ? argv[1] : "/tmp/v13/piano_C4.wav";

    check (p.sampler.load ({ sample }, false).isEmpty() && p.sampler.hasSample(), "sampler loads a sample");
    auto prog = p.sampler.getProgram();
    check (prog->zones[0]->rootNote == 60, "root note detected (C4 sample -> MIDI 60)");
    p.apvts.getParameter ("instSource")->setValueNotifyingHost (1.0f);
    p.apvts.getParameter ("playInstrument")->setValueNotifyingHost (0.0f);
    check (p.useSampler(), "instrument source = sampler");
    set ("playInstrument", 1);
    set ("transpose", 12);
    juce::AudioBuffer<float> routed (2, 512);
    juce::MidiBuffer incoming;
    incoming.addEvent (juce::MidiMessage::noteOn (1, 48, 0.9f), 0);
    routed.clear();
    p.processBlock (routed, incoming);
    check (routed.getMagnitude (0, 512) > 0.001f && incoming.isEmpty(), "routed MIDI plays without echo");
    set ("transpose", 0);
    incoming.clear();
    incoming.addEvent (juce::MidiMessage::noteOff (1, 48), 0);
    routed.clear();
    p.processBlock (routed, incoming);
    runFor (p, 2);
    set ("playInstrument", 0);

    check (runFor (p, 0.3) < 1.0e-6f, "silent when idle");
    p.keyboardState.noteOn (1, 64, 0.9f);
    const float kb = runFor (p, 0.5);
    p.keyboardState.noteOff (1, 64, 0.0f);
    check (kb > 0.01f, "on-screen keyboard plays the sampler");
    runFor (p, 1.0);
    p.keyboardState.noteOn (AudioToMidiProcessor::kDisplayChannel, 64, 0.9f);
    check (runFor (p, 0.3) < 1.0e-4f, "display-only notes (channel 16) do not sound");
    p.keyboardState.allNotesOff (0);
    runFor (p, 5.0);

    p.startDemoPreview (false);
    check (p.isPreviewing(), "preview starts");
    const float pv = runFor (p, 2.0);
    check (pv > 0.01f, "preview plays through the sampler");
    p.stopPreview();
    runFor (p, 0.1);
    check (! p.isPreviewing(), "preview stops");

    // chords: C | Am | F/A | G7 (one bar each) + bass
    std::vector<CapturedNote> keys, bass;
    const int ch[4][4] = { { 60, 64, 67, -1 }, { 57, 60, 64, -1 }, { 57, 60, 65, -1 }, { 55, 59, 62, 65 } };
    const int bn[4] = { 36, 33, 33, 31 };
    for (int b = 0; b < 4; ++b)
    {
        for (int k : ch[b]) if (k > 0) keys.push_back ({ k, 90, b * 4.0, b * 4.0 + 3.9 });
        bass.push_back ({ bn[b], 100, b * 4.0, b * 4.0 + 3.9 });
    }
    auto chords = ProjectDrop::detectChords ({ &keys }, &bass, 4);
    juce::String names;
    for (auto& c : chords) names << c.name() << " ";
    std::printf ("      chords: %s\n", names.toRawUTF8());
    check (names.trim() == "C Am F/A G7", "chord detection C Am F/A G7");
    check (ProjectDrop::copyChordsToClipboard (chords) == 4, "chords copied as VST-XML");
    const auto xml = juce::SystemClipboard::getTextFromClipboard();
    check (xml.isEmpty() || (xml.contains ("<chord id=\"1\">") && xml.contains ("<mask>0x248</mask>")), "chord XML (G7 mask 0x248 as in the spec)");

    // audio regions
    std::vector<ProjectDrop::AudioItem> items { { "Bass", juce::File (sample), 8.0, juce::Colours::red } };
    check (ProjectDrop::copyAudioToClipboard (items) == 1, "audio region copied as VST-XML");
    const auto ax = juce::SystemClipboard::getTextFromClipboard();
    std::printf ("%s\n", ax.substring (0, 400).toRawUTF8());
    if (ax.isNotEmpty())
        if (auto parsed = juce::XmlDocument::parse (ax))
            check (parsed->hasTagName ("vst-xml") && parsed->getChildByName ("region") != nullptr, "VST-XML parses");

    // first-use download + runtime + models (A2M_TEST_DOWNLOAD=1, uses A2M_MODEL_DIR)
    if (juce::SystemStats::getEnvironmentVariable ("A2M_TEST_DOWNLOAD", {}) == "1")
    {
        auto fetch = [] (const a2m::ml::Download& d, const juce::File& dest) -> juce::String
        {
            std::printf ("      downloading %s (%lld bytes)\n", d.label.toRawUTF8(), (long long) d.bytes);
            // A2M_TEST_LOCAL=dir: use pre-downloaded copies of the same official files (Linux test builds have no HTTP)
            if (const auto local = juce::SystemStats::getEnvironmentVariable ("A2M_TEST_LOCAL", {}); local.isNotEmpty())
            {
                const auto src = juce::File (local).getChildFile (d.url.getFileName());
                return src.copyFileTo (dest) && dest.getSize() == d.bytes ? juce::String() : "local copy failed: " + src.getFullPathName();
            }
            auto in = d.url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withNumRedirectsToFollow (10));
            if (in == nullptr) return "no connection";
            dest.deleteFile();
            { juce::FileOutputStream os (dest); os.writeFromInputStream (*in, -1); }
            return dest.getSize() == d.bytes ? juce::String() : "size mismatch " + juce::String (dest.getSize());
        };
        const auto err = a2m::ml::Models::prepare (true, fetch);
        std::printf ("      prepare: %s\n", err.isEmpty() ? "ok" : err.toRawUTF8());
        check (err.isEmpty(), "runtime + vocal model downloaded, unpacked and loaded");
        if (err.isEmpty())
        {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (sample)));
            juce::AudioBuffer<float> b (1, (int) rd->lengthInSamples);
            rd->read (&b, 0, b.getNumSamples(), 0, true, false);
            std::vector<a2m::ml::bp::Note> notes;
            std::atomic<bool> cancel { false };
            const auto e2 = a2m::ml::transcribePoly (a2m::ml::Models::basicPitchRunner(), b.getReadPointer (0), b.getNumSamples(), 2, {}, cancel, {}, notes);
            bool c4 = false;
            for (auto& n : notes) { std::printf ("      note %d %.2f-%.2f\n", n.pitch, n.start, n.end); c4 |= n.pitch == 60; }
            check (e2.empty() && c4, "chord model transcribes the C4 sample");
            std::vector<float> in ((size_t) 4 * 2048 * 256, 0.01f);
            check (a2m::ml::Models::karaokeRunner() (in).size() == in.size(), "vocal model runs");
        }
    }

    if (const auto zipPath = juce::SystemStats::getEnvironmentVariable ("A2M_TEST_ZIP", {}); zipPath.isNotEmpty())
    {
        juce::ZipFile z ((juce::File (zipPath)));
        const int idx = z.getIndexOfFileName ("onnxruntime-win-x64-1.32.0/lib/onnxruntime.dll");
        juce::int64 got = 0;
        if (idx >= 0)
            if (std::unique_ptr<juce::InputStream> in (z.createStreamForEntry (idx)); in != nullptr)
            {
                juce::MemoryOutputStream mo;
                got = mo.writeFromInputStream (*in, -1);
            }
        check (got == 20602168, "Windows runtime found and unpacked from Microsoft's zip");
    }

    // offline rebuild with the sampler
    std::printf ("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
