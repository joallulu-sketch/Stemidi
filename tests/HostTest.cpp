// End-to-end test: host AudioToMidi.vst3 like Cubase would, load the test synth inside it via
// saved state, feed a melody, then check MIDI output timing and the rendered instrument pitch.
#include <JuceHeader.h>
#include <cstdio>

static double goertzel (const float* x, int n, double f, double sr)
{
    const double w = 2 * juce::MathConstants<double>::pi * f / sr, c = 2 * std::cos (w);
    double s1 = 0, s2 = 0;
    for (int i = 0; i < n; ++i) { const double s0 = x[i] + c * s1 - s2; s2 = s1; s1 = s0; }
    return std::sqrt (std::max (0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) / n;
}

static double pitchOf (const float* x, int n, double sr)
{
    // zero-crossing frequency estimate (sine input)
    int zc = 0; int first = -1, last = -1;
    for (int i = 1; i < n; ++i)
        if (x[i - 1] <= 0 && x[i] > 0) { if (first < 0) first = i; last = i; ++zc; }
    if (zc < 3) return 0;
    return (zc - 1) * sr / (last - first);
}

// Unwrap the host-side VST3 state (VST3PluginState > IComponent) to the plugin's own XML.
static std::unique_ptr<juce::XmlElement> pluginXml (const juce::MemoryBlock& hostState)
{
    auto outer = juce::AudioProcessor::getXmlFromBinary (hostState.getData(), (int) hostState.getSize());
    if (outer == nullptr) return nullptr;
    if (auto* comp = outer->getChildByName ("IComponent"))
    {
        juce::MemoryBlock inner;
        inner.fromBase64Encoding (comp->getAllSubText());
        return juce::AudioProcessor::getXmlFromBinary (inner.getData(), (int) inner.getSize());
    }
    return outer;
}

int main (int argc, char** argv)
{
    if (argc < 3) { std::printf ("usage: HostTest <AudioToMidi.vst3> <TestSynth.vst3>\n"); return 2; }
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI init;
    juce::AudioPluginFormatManager fm;
    fm.addDefaultFormats();
    juce::VST3PluginFormat vst3;

    auto scan = [&] (const char* path) {
        juce::OwnedArray<juce::PluginDescription> found;
        vst3.findAllTypesForFile (found, path);
        if (found.isEmpty()) { std::printf ("FAIL: no plugin in %s\n", path); std::exit (1); }
        return *found[0]; };
    const auto a2mDesc = scan (argv[1]);
    const auto synthDesc = scan (argv[2]);
    std::printf ("found: %s (%s), instrument=%d\n", a2mDesc.name.toRawUTF8(), a2mDesc.pluginFormatName.toRawUTF8(), (int) a2mDesc.isInstrument);

    const double sr = 48000; const int bs = 256;
    juce::String err;
    auto plug = fm.createPluginInstance (a2mDesc, sr, bs, err);
    if (! plug) { std::printf ("FAIL: %s\n", err.toRawUTF8()); return 1; }
    plug->enableAllBuses();
    plug->prepareToPlay (sr, bs);
    std::printf ("latency reported to host: %d samples (%.1f ms)\n", plug->getLatencySamples(), 1000.0 * plug->getLatencySamples() / sr);
    std::printf ("parameters: %d\n", plug->getParameters().size());

    // Inject the instrument through the plugin state (same path Cubase uses when reopening a project).
    juce::XmlElement root ("AudioToMidiState");
    auto* inst = root.createNewChildElement ("Instrument");
    inst->addChildElement (synthDesc.createXml().release());
    inst->setAttribute ("state", "");
    juce::MemoryBlock inner, mb;
    juce::AudioProcessor::copyXmlToBinary (root, inner);
    juce::XmlElement hostState ("VST3PluginState");
    hostState.createNewChildElement ("IComponent")->addTextElement (inner.toBase64Encoding());
    juce::AudioProcessor::copyXmlToBinary (hostState, mb);
    plug->setStateInformation (mb.getData(), (int) mb.getSize());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    {
        juce::MemoryBlock chk; plug->getStateInformation (chk);
        auto x = pluginXml (chk);
        std::printf ("state after loading instrument:");
        if (x) for (auto* c : x->getChildIterator()) std::printf (" %s", c->getTagName().toRawUTF8());
        std::printf ("\n");
    }

    // Feed a melody: sawtooth notes
    const int notes[] = { 48, 52, 55, 60, 64, 57, 50, 62 };
    const double noteLen = 0.4, gap = 0.1;
    const int total = (int) (sr * (0.3 + 8 * (noteLen + gap) + 1.0));
    std::vector<float> in ((size_t) total, 0.0f), out ((size_t) total, 0.0f);
    for (int k = 0; k < 8; ++k)
    {
        const int a = (int) ((0.3 + k * (noteLen + gap)) * sr), b = a + (int) (noteLen * sr);
        const double f = juce::MidiMessage::getMidiNoteInHertz (notes[k]);
        for (int i = a; i < b; ++i)
        {
            double v = 0; for (int h = 1; h < 10; ++h) v += std::sin (2 * juce::MathConstants<double>::pi * f * h * (i - a) / sr) / h;
            in[(size_t) i] = (float) (0.25 * v * std::min (1.0, (b - i) / (0.01 * sr)));
        }
    }

    // Simulated Cubase transport: playing at 120 BPM from bar 1, capture enabled.
    struct PlayHead : juce::AudioPlayHead
    {
        int64_t sample = 0; double sr = 48000;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setIsPlaying (true);
            p.setBpm (120.0);
            p.setTimeSignature (TimeSignature { 4, 4 });
            p.setTimeInSamples (sample);
            p.setPpqPosition (sample / sr * 2.0);
            return p;
        }
    } playHead;
    playHead.sr = sr;
    plug->setPlayHead (&playHead);
    for (auto* prm : plug->getParameters())
        if (prm->getName (64) == "Capture MIDI") prm->setValueNotifyingHost (1.0f);

    struct Ev { int note; bool on; int64_t t; };
    std::vector<Ev> midiOut;
    juce::AudioBuffer<float> buf (2, bs);
    juce::MidiBuffer midi;
    for (int p = 0; p + bs <= total; p += bs)
    {
        for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, in.data() + p, bs);
        midi.clear();
        playHead.sample = p;
        plug->processBlock (buf, midi);
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            if (msg.isNoteOnOrOff()) midiOut.push_back ({ msg.getNoteNumber(), msg.isNoteOn(), p + m.samplePosition });
        }
        std::memcpy (out.data() + p, buf.getReadPointer (0), sizeof (float) * bs);
    }
    plug->releaseResources();

    // --- checks ---
    const int lat = plug->getLatencySamples();
    int ok = 0, fails = 0;
    std::printf ("\nMIDI out (time corrected by plugin latency):\n");
    std::vector<Ev> ons; for (auto& e : midiOut) if (e.on) ons.push_back (e);
    for (int k = 0; k < 8; ++k)
    {
        const double expect = 0.3 + k * (noteLen + gap);
        bool found = false;
        for (auto& e : ons)
        {
            const double t = (e.t - lat) / sr;
            if (e.note == notes[k] && std::abs (t - expect) < 0.03) { std::printf ("  note %d expected %.3fs got %.3fs (%+.1f ms)\n", notes[k], expect, t, 1000 * (t - expect)); found = true; break; }
        }
        if (! found) { std::printf ("  MISSING note %d at %.3fs\n", notes[k], expect); ++fails; } else ++ok;
    }
    std::printf ("  %zu note-ons total, %d/8 matched\n", ons.size(), ok);

    std::printf ("\nInstrument audio (output should be the synth's sine, not the sawtooth):\n");
    int pitchOk = 0;
    for (int k = 0; k < 8; ++k)
    {
        const int a = (int) ((0.3 + k * (noteLen + gap) + 0.12) * sr) + lat, len = (int) (0.2 * sr);
        const double f = pitchOf (out.data() + a, len, sr), fe = juce::MidiMessage::getMidiNoteInHertz (notes[k]);
        const double h1 = goertzel (out.data() + a, len, fe, sr), h2 = goertzel (out.data() + a, len, 2 * fe, sr);
        const double purity = h2 / std::max (h1, 1.0e-9);   // sine ~0, sawtooth ~0.5
        const bool good = std::abs (12 * std::log2 (std::max (f, 1.0) / fe)) < 0.3 && purity < 0.05;
        pitchOk += good;
        std::printf ("  note %d: expected %.1f Hz, output %.1f Hz, 2nd-harmonic ratio %.3f %s\n", notes[k], fe, f, purity,
                     good ? "OK (synth)" : "<-- not the instrument");
    }
    // Captured MIDI saved in the plugin state (what Cubase stores in the project)
    juce::MemoryBlock saved;
    plug->getStateInformation (saved);
    int capOk = 0, capCount = 0;
    std::printf ("\nCaptured MIDI in saved state (positions in beats, 120 BPM):\n");
    {
        auto dbg = pluginXml (saved);
        std::printf ("  state bytes=%d xml=%s\n", (int) saved.getSize(), dbg ? dbg->getTagName().toRawUTF8() : "(not xml)");
        if (dbg) for (auto* c : dbg->getChildIterator()) std::printf ("   child %s (%d)\n", c->getTagName().toRawUTF8(), c->getNumChildElements());
    }
    if (auto xml = pluginXml (saved))
        if (auto* cap = xml->getChildByName ("Captured"))
            for (auto* e : cap->getChildIterator())
            {
                const int n = e->getIntAttribute ("n"); const double s0 = e->getDoubleAttribute ("s");
                ++capCount;
                for (int k = 0; k < 8; ++k)
                {
                    const double expect = (0.3 + k * (noteLen + gap)) * 2.0;
                    if (n == notes[k] && std::abs (s0 - expect) < 0.05) { ++capOk; std::printf ("  note %d at beat %.3f (expected %.3f)\n", n, s0, expect); }
                }
            }
    std::printf ("  %d captured, %d/8 at the right position\n", capCount, capOk);

    // Reload the saved state into a fresh instance (project reopen)
    {
        auto plug2 = fm.createPluginInstance (a2mDesc, sr, bs, err);
        plug2->setStateInformation (saved.getData(), (int) saved.getSize());
        juce::MemoryBlock again; plug2->getStateInformation (again);
        auto x2 = pluginXml (again);
        const bool instKept = x2 != nullptr && x2->getChildByName ("Instrument") != nullptr;
        const int capKept = (x2 != nullptr && x2->getChildByName ("Captured") != nullptr) ? x2->getChildByName ("Captured")->getNumChildElements() : 0;
        std::printf ("\nProject reload: instrument restored=%s, captured notes restored=%d\n", instKept ? "yes" : "NO", capKept);
        if (! instKept || capKept != capCount) ++fails;
    }

    // Optional: show the editor and grab a screenshot (used for documentation)
    if (argc > 3)
    {
        std::printf ("opening editor...\n");
        auto* plug3 = fm.createPluginInstance (a2mDesc, sr, bs, err).release();
        std::printf ("instance %p\n", (void*) plug3);
        plug3->setStateInformation (saved.getData(), (int) saved.getSize());
        plug3->prepareToPlay (sr, bs);
        auto* ed = plug3->createEditorIfNeeded();
        std::printf ("editor %p\n", (void*) ed);
        if (ed != nullptr)
        {
            auto* w = new juce::DocumentWindow ("AudioToMidi", juce::Colours::black, 0);
            w->setUsingNativeTitleBar (false);
            w->setTitleBarHeight (0);
            w->setContentNonOwned (ed, true);
            w->setTopLeftPosition (0, 0);
            w->setVisible (true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (2500);
            juce::String cmd = "import -window root -crop " + juce::String (w->getWidth()) + "x" + juce::String (w->getHeight()) + "+0+0 \"" + juce::String (argv[3]) + "\"";
            std::printf ("screenshot: %s -> %d\n", cmd.toRawUTF8(), std::system (cmd.toRawUTF8()));
            w->setVisible (false);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            delete w;
            delete ed;
        }
        delete plug3;
    }

    const bool pass = ok == 8 && pitchOk == 8 && capOk == 8 && fails == 0;
    std::printf ("\nRESULT: %s\n", pass ? "PASS" : "FAIL");
    plug.reset();
    return pass ? 0 : 1;
}
