#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace IDs
{
    static const juce::String mode = "mode", threshold = "threshold", sensitivity = "sensitivity", lowNote = "lowNote",
                              highNote = "highNote", transpose = "transpose", velocity = "velocity", minLength = "minLength",
                              polyphony = "polyphony", mix = "mix", playInstrument = "playInstrument", midiOut = "midiOut",
                              record = "record", midiChannel = "midiChannel", quantize = "quantize";
}

AudioToMidiProcessor::AudioToMidiProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pMode = apvts.getRawParameterValue (IDs::mode);
    pThreshold = apvts.getRawParameterValue (IDs::threshold);
    pSens = apvts.getRawParameterValue (IDs::sensitivity);
    pLow = apvts.getRawParameterValue (IDs::lowNote);
    pHigh = apvts.getRawParameterValue (IDs::highNote);
    pTranspose = apvts.getRawParameterValue (IDs::transpose);
    pVel = apvts.getRawParameterValue (IDs::velocity);
    pMinLen = apvts.getRawParameterValue (IDs::minLength);
    pPoly = apvts.getRawParameterValue (IDs::polyphony);
    pMix = apvts.getRawParameterValue (IDs::mix);
    pPlayInst = apvts.getRawParameterValue (IDs::playInstrument);
    pMidiOut = apvts.getRawParameterValue (IDs::midiOut);
    pRecord = apvts.getRawParameterValue (IDs::record);
    pMidiChannel = apvts.getRawParameterValue (IDs::midiChannel);
    stems.addChangeListener (this);

    openCaptured.fill (-1);
    for (int i = 0; i < 128; ++i) playedFor[(size_t) i] = i;
    audioFormats.registerBasicFormats();
    analyzer.prepare (44100.0);
    setLatencySamples (analyzer.getLatency());
}

AudioToMidiProcessor::~AudioToMidiProcessor()
{
    *alive = false;
    stems.removeChangeListener (this);
    stems.cancel();
    filePool.removeAllJobs (true, 10000);
    renderPool.removeAllJobs (true, 20000);
    host.unload();
}

juce::AudioProcessorValueTreeState::ParameterLayout AudioToMidiProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = AudioParameterFloatAttributes().withLabel ("%");
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { IDs::mode, 1 }, "Detection Mode", modeNames(), 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { IDs::threshold, 1 }, "Threshold", NormalisableRange<float> (-80.0f, -10.0f, 0.5f), -45.0f,
                                                        AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { IDs::sensitivity, 1 }, "Sensitivity", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 50.0f, pct));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { IDs::lowNote, 1 }, "Lowest Note", 12, 120, 28));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { IDs::highNote, 1 }, "Highest Note", 12, 120, 96));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { IDs::transpose, 1 }, "Transpose", -36, 36, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { IDs::velocity, 1 }, "Velocity Dynamics", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 70.0f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { IDs::minLength, 1 }, "Min Note Length", NormalisableRange<float> (10.0f, 500.0f, 1.0f), 60.0f,
                                                        AudioParameterFloatAttributes().withLabel ("ms")));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { IDs::polyphony, 1 }, "Max Polyphony", 1, 8, 4));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { IDs::mix, 1 }, "Instrument Mix", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pct));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::playInstrument, 1 }, "Play Instrument", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::midiOut, 1 }, "MIDI Output", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::record, 1 }, "Capture MIDI", false));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { IDs::midiChannel, 1 }, "MIDI Channel", 1, 16, 1));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { IDs::quantize, 1 }, "Export Quantize", quantizeNames(), 0));
    return { p.begin(), p.end() };
}

double AudioToMidiProcessor::quantizeGrid (int index)
{
    switch (index)
    {
        case 1: return 1.0;
        case 2: return 0.5;
        case 3: return 0.25;
        case 4: return 0.125;
        case 5: return 1.0 / 3.0;
        case 6: return 1.0 / 6.0;
        default: return 0.0;
    }
}

a2m::Settings AudioToMidiProcessor::readSettings() const
{
    a2m::Settings s;
    s.mode = (a2m::Mode) juce::jlimit (0, 2, (int) pMode->load());
    s.thresholdDb = pThreshold->load();
    s.sensitivity = pSens->load() * 0.01f;
    s.lowNote = (int) pLow->load();
    s.highNote = (int) pHigh->load();
    s.velocitySens = pVel->load() * 0.01f;
    s.minLengthMs = pMinLen->load();
    s.maxPolyphony = (int) pPoly->load();
    return s;
}

void AudioToMidiProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSr = sampleRate;
    analyzer.prepare (sampleRate);
    latencySamples = analyzer.getLatency();
    setLatencySamples (latencySamples);

    dryDelay.setSize (juce::jmax (2, getTotalNumInputChannels()), latencySamples + samplesPerBlock + 1);
    dryDelay.clear();
    dryWrite = 0;
    monoBuf.assign ((size_t) juce::jmax (samplesPerBlock, 1), 0.0f);
    pending.clear();
    pending.reserve (1024);
    scratchEvents.reserve (256);
    streamPos = 0;
    instrumentMidi.ensureSize (4096);
    host.prepare (sampleRate, samplesPerBlock);
    keyboardState.allNotesOff (0);
}

void AudioToMidiProcessor::releaseResources()
{
    host.release();
}

bool AudioToMidiProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void AudioToMidiProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    for (int ch = numIn; ch < numOut; ++ch) buffer.clear (ch, 0, n);

    // --- host transport ---
    double ppqStart = 0.0, bpm = lastBpm.load();
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) ppqStart = *q;
            if (auto ts = pos->getTimeSignature()) { lastSigNum = ts->numerator; lastSigDen = ts->denominator; }
            playing = pos->getIsPlaying();
        }
    lastBpm = bpm;
    lastPlaying = playing;
    if (stemRecArmed.load (std::memory_order_relaxed))
        recordStemAudio (buffer, numIn, n, playing && pRecord->load() > 0.5f, ppqStart, bpm);

    // --- analysis ---
    if ((int) monoBuf.size() < n) monoBuf.resize ((size_t) n); // only if the host breaks its block-size promise
    const float inv = numIn > 0 ? 1.0f / (float) numIn : 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float v = 0.0f;
        for (int ch = 0; ch < numIn; ++ch) v += buffer.getReadPointer (ch)[i];
        monoBuf[(size_t) i] = v * inv;
    }
    scratchEvents.clear();
    analyzer.setSettings (readSettings(), scratchEvents);
    analyzer.push (monoBuf.data(), n, scratchEvents);
    pending.insert (pending.end(), scratchEvents.begin(), scratchEvents.end());
    if (pending.size() > 1)
        std::stable_sort (pending.begin(), pending.end(), [] (const a2m::NoteEvent& a, const a2m::NoteEvent& b) { return a.sample < b.sample; });

    // --- schedule note events (aligned with the delayed dry signal) ---
    midiMessages.clear();
    instrumentMidi.clear();
    const bool playInst = pPlayInst->load() > 0.5f;
    const bool midiOut = pMidiOut->load() > 0.5f;
    const bool record = pRecord->load() > 0.5f && playing;
    const int channel = juce::jlimit (1, 16, (int) pMidiChannel->load());
    const int transpose = (int) pTranspose->load();
    const double ppqPerSample = bpm / 60.0 / currentSr;

    size_t consumed = 0;
    for (; consumed < pending.size(); ++consumed)
    {
        const auto& ev = pending[consumed];
        const int64_t offset = ev.sample + latencySamples - streamPos;
        if (offset >= n) break;
        const int at = (int) juce::jlimit<int64_t> (0, n - 1, offset);

        int played;
        if (ev.on) { played = juce::jlimit (0, 127, ev.note + transpose); playedFor[(size_t) ev.note] = played; }
        else played = playedFor[(size_t) ev.note];

        const auto msg = ev.on ? juce::MidiMessage::noteOn (channel, played, (juce::uint8) ev.velocity)
                               : juce::MidiMessage::noteOff (channel, played);
        if (playInst) instrumentMidi.addEvent (msg, at);
        if (midiOut) midiMessages.addEvent (msg, at);
        if (ev.on) keyboardState.noteOn (channel, played, ev.velocity / 127.0f);
        else keyboardState.noteOff (channel, played, 0.0f);

        if (record)
        {
            // Position of the detected sound on the project timeline (the input stream is what the
            // playhead describes; the output is shifted by the reported latency and compensated by the host).
            const double ppq = ppqStart + (double) (ev.sample - streamPos) * ppqPerSample;
            if (capFifo.getFreeSpace() > 0)
            {
                const auto scope = capFifo.write (1);
                if (scope.blockSize1 > 0) capBuffer[(size_t) scope.startIndex1] = { ev.on, played, ev.velocity, ppq };
                else if (scope.blockSize2 > 0) capBuffer[(size_t) scope.startIndex2] = { ev.on, played, ev.velocity, ppq };
            }
        }
    }
    pending.erase (pending.begin(), pending.begin() + (std::ptrdiff_t) consumed);

    // transport stopped: close notes that are still open in the capture
    if (wasPlaying && ! playing && capFifo.getFreeSpace() > 0)
    {
        const auto scope = capFifo.write (1);
        if (scope.blockSize1 > 0) capBuffer[(size_t) scope.startIndex1] = { false, -1, 0, ppqStart };
    }
    wasPlaying = playing;

    // --- dry delay ---
    const int dl = dryDelay.getNumSamples();
    for (int ch = 0; ch < numOut; ++ch)
    {
        auto* io = buffer.getWritePointer (ch);
        auto* d = dryDelay.getWritePointer (juce::jmin (ch, dryDelay.getNumChannels() - 1));
        int w = dryWrite;
        for (int i = 0; i < n; ++i)
        {
            d[w] = ch < numIn ? io[i] : 0.0f;
            int r = w - latencySamples;
            if (r < 0) r += dl;
            io[i] = d[r];
            if (++w == dl) w = 0;
        }
    }
    dryWrite = (dryWrite + n) % dl;

    // --- mix with the hosted instrument ---
    const float mix = pMix->load() * 0.01f;
    if (playInst && host.isLoadedFast())
    {
        buffer.applyGain (1.0f - mix);
        host.process (buffer, instrumentMidi, mix);
    }

    streamPos += n;
}

//==============================================================================
void AudioToMidiProcessor::drainCapture()
{
    const auto scope = capFifo.read (capFifo.getNumReady());
    auto handle = [this] (int start, int size)
    {
        for (int i = 0; i < size; ++i)
        {
            const auto& e = capBuffer[(size_t) (start + i)];
            if (e.note < 0) // close everything
            {
                for (int k = 0; k < 128; ++k)
                    if (openCaptured[(size_t) k] >= 0)
                    {
                        auto& cn = captured[(size_t) openCaptured[(size_t) k]];
                        cn.endPpq = juce::jmax (cn.startPpq + 0.03, e.ppq);
                        openCaptured[(size_t) k] = -1;
                    }
                continue;
            }
            int& open = openCaptured[(size_t) e.note];
            if (open >= 0)
            {
                auto& cn = captured[(size_t) open];
                cn.endPpq = juce::jmax (cn.startPpq + 0.03, e.ppq);
                open = -1;
            }
            if (e.on)
            {
                captured.push_back ({ e.note, e.vel, e.ppq, e.ppq + 0.25 });
                open = (int) captured.size() - 1;
            }
        }
    };
    handle (scope.startIndex1, scope.blockSize1);
    handle (scope.startIndex2, scope.blockSize2);
}

void AudioToMidiProcessor::clearCapture()
{
    drainCapture();
    captured.clear();
    openCaptured.fill (-1);
}

juce::MidiFile AudioToMidiProcessor::buildMidiFile (bool relativeToFirstBar) const
{
    const int channel = juce::jlimit (1, 16, (int) pMidiChannel->load());
    const double barLen = getHostTimeSigNum() * 4.0 / juce::jmax (1.0, getHostTimeSigDen());
    double base = 0.0;
    if (relativeToFirstBar && ! captured.empty())
    {
        double first = captured.front().startPpq;
        for (const auto& cn : captured) first = std::min (first, cn.startPpq);
        base = std::floor (first / barLen) * barLen;
    }
    const std::vector<NoteTools::Track> tracks { { "Stemidi", channel, &captured } };
    return NoteTools::build (tracks, getHostBpm(), (int) getHostTimeSigNum(), (int) getHostTimeSigDen(), getQuantizeGrid(), base);
}

int AudioToMidiProcessor::getTranspose() const { return (int) pTranspose->load(); }

double AudioToMidiProcessor::getQuantizeGrid() const
{
    return quantizeGrid ((int) apvts.getRawParameterValue (IDs::quantize)->load());
}

juce::File AudioToMidiProcessor::writeMidiFile (const juce::File& dest, bool relativeToFirstBar) const
{
    auto mf = buildMidiFile (relativeToFirstBar);
    dest.deleteFile();
    juce::FileOutputStream os (dest);
    if (! os.openedOk()) return {};
    mf.writeTo (os, 1);
    os.flush();
    return dest;
}

//==============================================================================
void AudioToMidiProcessor::analyseFile (const juce::File& file, std::function<void (juce::String)> onDone)
{
    if (fileJobRunning.exchange (true)) return;
    const auto settings = readSettings();
    const double bpm = getHostBpm();
    const int transpose = getTranspose();
    auto aliveFlag = alive;

    filePool.addJob ([this, file, settings, bpm, transpose, aliveFlag, onDone]
    {
        juce::String result;
        std::vector<CapturedNote> notes;
        std::unique_ptr<juce::AudioFormatReader> reader (audioFormats.createReaderFor (file));
        if (reader == nullptr) result = "Unsupported or unreadable audio file: " + file.getFileName();
        else if (reader->lengthInSamples > (juce::int64) (reader->sampleRate * 60.0 * 30.0)) result = "The file is longer than 30 minutes.";
        else
        {
            const int len = (int) reader->lengthInSamples;
            juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), len);
            reader->read (&buf, 0, len, 0, true, true);
            std::vector<float> mono ((size_t) len);
            for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                juce::FloatVectorOperations::addWithMultiply (mono.data(), buf.getReadPointer (ch), 1.0f / (float) buf.getNumChannels(), len);
            notes = NoteTools::analyse (mono.data(), len, reader->sampleRate, settings, bpm, 0.0, transpose, aliveFlag.get());
            result = juce::String ((int) notes.size()) + " notes detected in " + file.getFileName();
        }

        juce::MessageManager::callAsync ([this, aliveFlag, notes = std::move (notes), result, onDone]() mutable
        {
            if (! *aliveFlag) return;
            captured = std::move (notes);
            openCaptured.fill (-1);
            fileJobRunning = false;
            if (onDone) onDone (result);
        });
    });
}

//==============================================================================
juce::File AudioToMidiProcessor::getStemsRootFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Stemidi Stems");
}

juce::String AudioToMidiProcessor::separateFile (const juce::File& file, StemSeparator::Model model)
{
    StemSeparator::Request r;
    r.audioFile = file;
    auto folder = file.getParentDirectory().getChildFile (file.getFileNameWithoutExtension() + " - stems");
    if (! folder.createDirectory() || ! folder.hasWriteAccess())
        folder = getStemsRootFolder().getChildFile (file.getFileNameWithoutExtension());
    r.outputFolder = folder;
    r.model = model;
    r.baseSettings = readSettings();
    r.transpose = getTranspose();
    r.bpm = getHostBpm();
    r.sigNum = (int) getHostTimeSigNum();
    r.sigDen = (int) getHostTimeSigDen();
    r.startPpq = 0.0;
    r.useSongTempo = stemOptions.useSongTempo;
    r.alignToGrid = stemOptions.alignToGrid;
    r.splitDrums = stemOptions.splitDrums;
    r.rebuildDrums = stemOptions.rebuildDrums;
    r.cleanup = stemOptions.cleanup;
    r.cpuUse = stemOptions.cpuUse;
    return stems.start (r);
}

juce::String AudioToMidiProcessor::renderStemWithInstrument (int stemIndex)
{
    if (rendering.load()) return "A render is already running.";
    const auto& list = stems.getStems();
    if (stemIndex < 0 || stemIndex >= (int) list.size()) return "Unknown stem.";
    const auto st = list[(size_t) stemIndex];
    if (st.notes.empty()) return st.displayName() + " has no notes to play.";
    auto state = host.saveState();
    if (state == nullptr) return "Load an instrument in panel 2 first (for example Groove Agent SE for drums or HALion Sonic for bass and keys), pick the kit or preset, then try again.";

    juce::PluginDescription desc;
    if (auto* d = state->getFirstChildElement()) desc.loadFromXml (*d);
    juce::String err;
    static constexpr double sr = 44100.0;
    static constexpr int block = 512;
    auto inst = host.getFormatManager().createPluginInstance (desc, sr, block, err);
    if (inst == nullptr) return "Could not open " + desc.name + ": " + err;
    juce::MemoryBlock mb;
    if (mb.fromBase64Encoding (state->getStringAttribute ("state"))) inst->setStateInformation (mb.getData(), (int) mb.getSize());

    const auto& t = stems.getTempo();
    const double notesStartPpq = t.songTempoUsed ? 0.0 : stems.getLastRequest().startPpq;
    const double samplesPerPpq = 60.0 / juce::jmax (1.0, t.usedBpm) * sr;
    juce::int64 length = 0;
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (st.wavFile)); rd != nullptr)
            length = (juce::int64) ((double) rd->lengthInSamples * sr / rd->sampleRate);
    }
    for (const auto& n : st.notes) length = juce::jmax (length, (juce::int64) ((n.endPpq - notesStartPpq) * samplesPerPpq));
    length += (juce::int64) (3.0 * sr); // release tail

    const auto instName = juce::File::createLegalFileName (desc.name);
    const auto outFile = st.wavFile.getParentDirectory().getChildFile ("Rebuilt " + st.displayName() + " (" + instName + ").wav");
    const int channel = juce::jlimit (1, 16, st.channel);
    rendering = true;
    setRenderStatus ("Rebuilding " + st.displayName() + " with " + desc.name + "...");

    std::shared_ptr<juce::AudioPluginInstance> shared (inst.release());
    auto aliveFlag = alive;
    renderPool.addJob ([this, aliveFlag, shared, st, notesStartPpq, samplesPerPpq, length, outFile, channel, stemIndex, name = desc.name]
    {
        struct Ev { juce::int64 pos; juce::MidiMessage m; };
        std::vector<Ev> evs;
        for (const auto& n : st.notes)
        {
            const auto on = (juce::int64) std::llround ((n.startPpq - notesStartPpq) * samplesPerPpq);
            const auto off = juce::jmax (on + 1, (juce::int64) std::llround ((n.endPpq - notesStartPpq) * samplesPerPpq));
            if (on < 0) continue;
            evs.push_back ({ on, juce::MidiMessage::noteOn (channel, n.note, (juce::uint8) juce::jlimit (1, 127, n.velocity)) });
            evs.push_back ({ off, juce::MidiMessage::noteOff (channel, n.note) });
        }
        std::stable_sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b)
                          { return a.pos != b.pos ? a.pos < b.pos : (a.m.isNoteOff() && ! b.m.isNoteOff()); });

        juce::String result;
        auto& p = *shared;
        p.setPlayConfigDetails (0, 2, sr, block);
        p.setNonRealtime (true);
        p.prepareToPlay (sr, block);
        const int outCh = juce::jmax (2, p.getTotalNumOutputChannels());
        juce::AudioBuffer<float> buf (outCh, block);
        juce::MidiBuffer midi;
        // let sample-based instruments finish loading their samples before the first note
        for (int i = 0; i < (int) (2.0 * sr / block); ++i) { buf.clear(); midi.clear(); p.processBlock (buf, midi); }

        outFile.deleteFile();
        std::unique_ptr<juce::FileOutputStream> os (outFile.createOutputStream());
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w;
        if (os != nullptr) w.reset (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
        if (w == nullptr) result = "Could not write " + outFile.getFullPathName();
        else
        {
            os.release();
            size_t e = 0;
            float peak = 0.0f;
            for (juce::int64 pos = 0; pos < length && *aliveFlag; pos += block)
            {
                const int num = (int) juce::jmin ((juce::int64) block, length - pos);
                buf.clear(); midi.clear();
                while (e < evs.size() && evs[e].pos < pos + num) { midi.addEvent (evs[e].m, (int) juce::jmax ((juce::int64) 0, evs[e].pos - pos)); ++e; }
                juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), outCh, num);
                p.processBlock (view, midi);
                if (p.getTotalNumOutputChannels() == 1) view.copyFrom (1, 0, view, 0, 0, num);
                peak = juce::jmax (peak, view.getMagnitude (0, num));
                w->writeFromAudioSampleBuffer (view, 0, num);
                if ((pos / block) % 200 == 0) setRenderStatus ("Rebuilding " + st.displayName() + " with " + name + ": " + juce::String ((int) (100 * pos / length)) + "%");
            }
            w.reset();
            if (peak < 1.0e-5f) result = name + " stayed silent. Check that its kit or preset is loaded and that it listens on MIDI channel " + juce::String (channel) + ".";
        }
        p.releaseResources();
        juce::MessageManager::callAsync ([this, aliveFlag, shared, result, outFile, stemIndex, st, name]() mutable
        {
            shared.reset(); // plugin instances are deleted on the message thread
            if (! *aliveFlag) return;
            if (result.isEmpty())
            {
                stems.setRebuiltFile (stemIndex, outFile);
                setRenderStatus ("Rebuilt " + st.displayName() + " with " + name + ". Drag the Rebuilt chip into Cubase.");
            }
            else setRenderStatus (result);
            rendering = false;
        });
    });
    return {};
}

juce::String AudioToMidiProcessor::reprocessStems (double tempoOverrideBpm, double downbeatOverrideSec)
{
    if (! stems.hasLastRequest()) return "Separate a song first.";
    auto r = stems.getLastRequest();
    if (! r.audioFile.existsAsFile()) return "The original audio is no longer available: " + r.audioFile.getFullPathName();
    r.baseSettings = readSettings();
    r.transpose = getTranspose();
    if (r.startPpq == 0.0) { r.bpm = getHostBpm(); r.sigNum = (int) getHostTimeSigNum(); r.sigDen = (int) getHostTimeSigDen(); }
    const bool recorded = r.startPpq != 0.0 || r.audioFile.getParentDirectory() == juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Stemidi");
    r.useSongTempo = recorded ? false : stemOptions.useSongTempo;
    r.alignToGrid = stemOptions.alignToGrid;
    r.splitDrums = stemOptions.splitDrums;
    r.rebuildDrums = stemOptions.rebuildDrums;
    r.cleanup = stemOptions.cleanup;
    r.cpuUse = stemOptions.cpuUse;
    r.tempoOverrideBpm = tempoOverrideBpm;
    r.downbeatOverrideSec = downbeatOverrideSec;
    r.deleteInputWhenDone = false;
    return stems.start (r);
}

void AudioToMidiProcessor::setRecordAudioForStems (bool shouldRecord)
{
    if (shouldRecord == stemRecArmed.load()) return;
    if (! shouldRecord) { stemRecArmed = false; return; }
    const juce::SpinLock::ScopedLockType sl (stemRecLock);
    const double sr = currentSr > 0.0 ? currentSr : 48000.0;
    const int maxSamples = (int) (sr * 60.0 * 10.0); // up to 10 minutes
    if (stemRecBuffer.getNumSamples() != maxSamples || stemRecSr != sr)
        stemRecBuffer.setSize (2, maxSamples, false, true, false);
    stemRecLen = 0;          // every new arm starts a fresh take
    stemRecNextPpq = -1.0;
    stemRecSr = sr;
    stemRecArmed = true;
}

void AudioToMidiProcessor::clearRecordedAudio()
{
    const juce::SpinLock::ScopedLockType sl (stemRecLock);
    stemRecLen = 0;
    stemRecNextPpq = -1.0;
}

void AudioToMidiProcessor::recordStemAudio (const juce::AudioBuffer<float>& in, int numIn, int n, bool active, double ppqStart, double bpm)
{
    if (! active || numIn <= 0) { stemRecNextPpq = -1.0; return; }
    const juce::SpinLock::ScopedTryLockType tl (stemRecLock);
    if (! tl.isLocked() || stemRecSr != currentSr) return;
    int pos = stemRecLen.load (std::memory_order_relaxed);
    const double ppqPerSample = bpm / 60.0 / currentSr;
    // Keep one continuous pass: a jump (loop, locate) after recording started ends the take.
    if (pos > 0 && stemRecNextPpq >= 0.0 && std::abs (ppqStart - stemRecNextPpq) > 0.05) return;
    if (pos > 0 && stemRecNextPpq < 0.0) return; // transport restarted: keep the first take
    if (pos == 0) stemRecStartPpq = ppqStart;
    const int count = juce::jmin (n, stemRecBuffer.getNumSamples() - pos);
    if (count <= 0) return;
    stemRecBuffer.copyFrom (0, pos, in, 0, 0, count);
    stemRecBuffer.copyFrom (1, pos, in, juce::jmin (1, numIn - 1), 0, count);
    stemRecLen.store (pos + count, std::memory_order_release);
    stemRecNextPpq = ppqStart + n * ppqPerSample;
}

juce::String AudioToMidiProcessor::separateRecordedAudio (StemSeparator::Model model)
{
    if (stems.isBusy()) return "A separation is already running.";
    juce::File tmp;
    double startPpq = 0.0, sr = 0.0;
    {
        const juce::SpinLock::ScopedLockType sl (stemRecLock);
        const int len = stemRecLen.load();
        if (len < (int) (stemRecSr * 1.0)) return "No track audio recorded yet. Turn on 'Record audio for stems' and 'Capture', then play the section in Cubase.";
        sr = stemRecSr;
        startPpq = stemRecStartPpq;
        // kept (and replaced by the next recording) so the stems can be re-processed
        tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Stemidi").getChildFile ("Recorded track.wav");
        tmp.getParentDirectory().createDirectory();
        tmp.deleteFile();
        juce::WavAudioFormat wav;
        auto os = tmp.createOutputStream();
        if (os == nullptr) return "Cannot write " + tmp.getFullPathName();
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 32, {}, 0));
        if (w == nullptr) return "Cannot write " + tmp.getFullPathName();
        os.release();
        w->writeFromAudioSampleBuffer (stemRecBuffer, 0, len);
    }
    StemSeparator::Request r;
    r.audioFile = tmp;
    r.outputFolder = getStemsRootFolder().getChildFile ("Recorded " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"));
    r.model = model;
    r.baseSettings = readSettings();
    r.transpose = getTranspose();
    r.bpm = getHostBpm();
    r.sigNum = (int) getHostTimeSigNum();
    r.sigDen = (int) getHostTimeSigDen();
    r.startPpq = startPpq;
    r.deleteInputWhenDone = false;
    r.useSongTempo = false; // the recording sits on Cubase's timeline already
    r.alignToGrid = false;
    r.splitDrums = stemOptions.splitDrums;
    r.rebuildDrums = stemOptions.rebuildDrums;
    r.cleanup = stemOptions.cleanup;
    r.cpuUse = stemOptions.cpuUse;
    return stems.start (r);
}

void AudioToMidiProcessor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    auto x = std::make_unique<juce::XmlElement> ("Stems");
    x->setAttribute ("folder", stems.getOutputFolder().getFullPathName());
    x->setAttribute ("bpm", stems.getBpm());
    x->setAttribute ("num", stems.getSigNum());
    x->setAttribute ("den", stems.getSigDen());
    const auto& t = stems.getTempo();
    x->setAttribute ("tDetected", t.detected);
    x->setAttribute ("tSongUsed", t.songTempoUsed);
    x->setAttribute ("tSong", t.songBpm);
    x->setAttribute ("tUsed", t.usedBpm);
    x->setAttribute ("tDown", t.downbeatSec);
    x->setAttribute ("tLead", t.leadInSec);
    if (stems.hasLastRequest())
    {
        const auto& lr = stems.getLastRequest();
        x->setAttribute ("src", lr.audioFile.getFullPathName());
        x->setAttribute ("model", (int) lr.model);
        x->setAttribute ("startPpq", lr.startPpq);
    }
    for (const auto& st : stems.getStems())
    {
        auto* e = x->createNewChildElement ("Stem");
        e->setAttribute ("name", st.name);
        e->setAttribute ("wav", st.wavFile.getFullPathName());
        e->setAttribute ("mid", st.midiFile.getFullPathName());
        e->setAttribute ("ch", st.channel);
        e->setAttribute ("silent", st.silent);
        e->setAttribute ("mode", st.modeLabel);
        e->setAttribute ("parent", st.parent);
        e->setAttribute ("rebuilt", st.rebuiltFile.getFullPathName());
        juce::String packed;
        for (const auto& cn : st.notes)
            packed << cn.note << ',' << cn.velocity << ',' << juce::String (cn.startPpq, 4) << ',' << juce::String (cn.endPpq, 4) << ';';
        e->setAttribute ("notes", packed);
    }
    const juce::ScopedLock sl (stemsStateLock);
    stemsState = std::move (x);
}

//==============================================================================
void AudioToMidiProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (juce::MessageManager::existsAndIsCurrentThread()) drainCapture();
    juce::XmlElement root ("AudioToMidiState");
    root.setAttribute ("version", 1);
    if (auto params = apvts.copyState().createXml()) root.addChildElement (params.release());
    if (auto inst = host.saveState()) root.addChildElement (inst.release());

    auto* cap = root.createNewChildElement ("Captured");
    for (const auto& cn : captured)
    {
        auto* e = cap->createNewChildElement ("N");
        e->setAttribute ("n", cn.note);
        e->setAttribute ("v", cn.velocity);
        e->setAttribute ("s", cn.startPpq);
        e->setAttribute ("e", cn.endPpq);
    }
    {
        const juce::ScopedLock sl (stemsStateLock);
        if (stemsState != nullptr && stemsState->getNumChildElements() > 0) root.addChildElement (new juce::XmlElement (*stemsState));
    }
    auto* so = root.createNewChildElement ("StemOptions");
    so->setAttribute ("songTempo", stemOptions.useSongTempo);
    so->setAttribute ("align", stemOptions.alignToGrid);
    so->setAttribute ("split", stemOptions.splitDrums);
    so->setAttribute ("rebuild", stemOptions.rebuildDrums);
    so->setAttribute ("cleanup", (double) stemOptions.cleanup);
    so->setAttribute ("cpu", stemOptions.cpuUse);
    copyXmlToBinary (root, destData);
}

void AudioToMidiProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto root = getXmlFromBinary (data, sizeInBytes);
    if (root == nullptr || ! root->hasTagName ("AudioToMidiState")) return;

    if (auto* params = root->getChildByName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*params));

    std::vector<CapturedNote> notes;
    if (auto* cap = root->getChildByName ("Captured"))
        for (auto* e : cap->getChildIterator())
            notes.push_back ({ e->getIntAttribute ("n"), e->getIntAttribute ("v"), e->getDoubleAttribute ("s"), e->getDoubleAttribute ("e") });

    std::shared_ptr<juce::XmlElement> inst;
    if (auto* i = root->getChildByName ("Instrument")) inst = std::make_shared<juce::XmlElement> (*i);

    if (auto* so = root->getChildByName ("StemOptions"))
    {
        StemOptions o;
        o.useSongTempo = so->getBoolAttribute ("songTempo", true);
        o.alignToGrid = so->getBoolAttribute ("align", true);
        o.splitDrums = so->getBoolAttribute ("split", true);
        o.rebuildDrums = so->getBoolAttribute ("rebuild", true);
        o.cleanup = (float) so->getDoubleAttribute ("cleanup", 0.6);
        o.cpuUse = juce::jlimit (0, 2, so->getIntAttribute ("cpu", 1));
        auto apply = [this, o] { stemOptions = o; };
        if (juce::MessageManager::getInstance()->isThisTheMessageThread()) apply();
        else { auto aliveFlag = alive; juce::MessageManager::callAsync ([aliveFlag, apply] { if (*aliveFlag) apply(); }); }
    }
    std::shared_ptr<juce::XmlElement> stemsXml;
    if (auto* st = root->getChildByName ("Stems")) stemsXml = std::make_shared<juce::XmlElement> (*st);

    auto apply = [this, notes, inst, stemsXml]
    {
        if (stemsXml != nullptr && ! stems.isBusy())
        {
            std::vector<StemInfo> list;
            for (auto* e : stemsXml->getChildIterator())
            {
                StemInfo si;
                si.name = e->getStringAttribute ("name");
                si.wavFile = juce::File (e->getStringAttribute ("wav"));
                if (e->getStringAttribute ("mid").isNotEmpty()) si.midiFile = juce::File (e->getStringAttribute ("mid"));
                si.channel = e->getIntAttribute ("ch", 1);
                si.silent = e->getBoolAttribute ("silent");
                si.modeLabel = e->getStringAttribute ("mode");
                si.parent = e->getStringAttribute ("parent");
                if (e->getStringAttribute ("rebuilt").isNotEmpty()) si.rebuiltFile = juce::File (e->getStringAttribute ("rebuilt"));
                for (auto& tok : juce::StringArray::fromTokens (e->getStringAttribute ("notes"), ";", {}))
                {
                    auto f = juce::StringArray::fromTokens (tok, ",", {});
                    if (f.size() == 4) si.notes.push_back ({ f[0].getIntValue(), f[1].getIntValue(), f[2].getDoubleValue(), f[3].getDoubleValue() });
                }
                list.push_back (std::move (si));
            }
            TempoInfo t;
            t.detected = stemsXml->getBoolAttribute ("tDetected");
            t.songTempoUsed = stemsXml->getBoolAttribute ("tSongUsed");
            t.songBpm = stemsXml->getDoubleAttribute ("tSong");
            t.usedBpm = stemsXml->getDoubleAttribute ("tUsed", stemsXml->getDoubleAttribute ("bpm", 120.0));
            t.downbeatSec = stemsXml->getDoubleAttribute ("tDown");
            t.leadInSec = stemsXml->getDoubleAttribute ("tLead");
            StemSeparator::Request last;
            last.audioFile = juce::File (stemsXml->getStringAttribute ("src"));
            last.model = (StemSeparator::Model) stemsXml->getIntAttribute ("model", 0);
            last.startPpq = stemsXml->getDoubleAttribute ("startPpq");
            last.outputFolder = juce::File (stemsXml->getStringAttribute ("folder"));
            last.sigNum = stemsXml->getIntAttribute ("num", 4);
            last.sigDen = stemsXml->getIntAttribute ("den", 4);
            stems.setStems (std::move (list), juce::File (stemsXml->getStringAttribute ("folder")), stemsXml->getDoubleAttribute ("bpm", 120.0),
                            stemsXml->getIntAttribute ("num", 4), stemsXml->getIntAttribute ("den", 4), t, last);
            stems.sendSynchronousChangeMessage(); // refreshes the saved-state snapshot and any open editor
        }
        captured = notes;
        openCaptured.fill (-1);
        if (inst != nullptr) host.restoreState (*inst);
        else host.unload();
    };

    if (juce::MessageManager::getInstance()->isThisTheMessageThread()) apply();
    else
    {
        auto aliveFlag = alive;
        juce::MessageManager::callAsync ([aliveFlag, apply] { if (*aliveFlag) apply(); });
    }
}

juce::AudioProcessorEditor* AudioToMidiProcessor::createEditor()
{
    return new AudioToMidiEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AudioToMidiProcessor();
}
