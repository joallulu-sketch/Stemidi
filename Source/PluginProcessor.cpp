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

    openCaptured.fill (-1);
    for (int i = 0; i < 128; ++i) playedFor[(size_t) i] = i;
    audioFormats.registerBasicFormats();
    analyzer.prepare (44100.0);
    setLatencySamples (analyzer.getLatency());
}

AudioToMidiProcessor::~AudioToMidiProcessor()
{
    *alive = false;
    filePool.removeAllJobs (true, 10000);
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
    constexpr int tpq = 960;
    const double grid = quantizeGrid ((int) apvts.getRawParameterValue (IDs::quantize)->load());
    const int channel = juce::jlimit (1, 16, (int) pMidiChannel->load());
    const double barLen = getHostTimeSigNum() * 4.0 / juce::jmax (1.0, getHostTimeSigDen());

    auto notes = captured;
    std::sort (notes.begin(), notes.end(), [] (const CapturedNote& a, const CapturedNote& b) { return a.startPpq < b.startPpq; });

    double base = 0.0;
    if (relativeToFirstBar && ! notes.empty()) base = std::floor (notes.front().startPpq / barLen) * barLen;

    juce::MidiMessageSequence tempoTrack, track;
    tempoTrack.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / juce::jmax (1.0, getHostBpm()))), 0.0);
    tempoTrack.addEvent (juce::MidiMessage::timeSignatureMetaEvent ((int) getHostTimeSigNum(), (int) getHostTimeSigDen()), 0.0);
    track.addEvent (juce::MidiMessage::textMetaEvent (3, "AudioToMidi"), 0.0);

    for (const auto& cn : notes)
    {
        double s = cn.startPpq - base, e = cn.endPpq - base;
        if (grid > 0.0)
        {
            const double len = juce::jmax (grid * 0.5, std::round ((e - s) / grid) * grid);
            s = std::round (s / grid) * grid;
            e = s + len;
        }
        if (s < 0.0) { e -= s; s = 0.0; }
        if (e <= s) e = s + 1.0 / 32.0;
        track.addEvent (juce::MidiMessage::noteOn (channel, cn.note, (juce::uint8) juce::jlimit (1, 127, cn.velocity)), s * tpq);
        track.addEvent (juce::MidiMessage::noteOff (channel, cn.note), e * tpq);
    }
    track.updateMatchedPairs();

    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (tpq);
    mf.addTrack (tempoTrack);
    mf.addTrack (track);
    return mf;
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
    auto aliveFlag = alive;

    filePool.addJob ([this, file, settings, bpm, aliveFlag, onDone]
    {
        juce::String result;
        std::vector<CapturedNote> notes;
        std::unique_ptr<juce::AudioFormatReader> reader (audioFormats.createReaderFor (file));
        if (reader == nullptr) result = "Unsupported or unreadable audio file: " + file.getFileName();
        else
        {
            a2m::Analyzer an;
            an.prepare (reader->sampleRate);
            std::vector<a2m::NoteEvent> ev;
            an.setSettings (settings, ev);
            const int chunk = 8192;
            juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), chunk);
            std::vector<float> mono ((size_t) chunk);
            for (juce::int64 posIn = 0; posIn < reader->lengthInSamples && *aliveFlag; posIn += chunk)
            {
                const int len = (int) std::min<juce::int64> ((juce::int64) chunk, reader->lengthInSamples - posIn);
                reader->read (&buf, 0, len, posIn, true, true);
                for (int i = 0; i < len; ++i)
                {
                    float v = 0.0f;
                    for (int ch = 0; ch < buf.getNumChannels(); ++ch) v += buf.getReadPointer (ch)[i];
                    mono[(size_t) i] = v / (float) buf.getNumChannels();
                }
                an.push (mono.data(), len, ev);
            }
            an.finish (ev);
            std::stable_sort (ev.begin(), ev.end(), [] (const a2m::NoteEvent& a, const a2m::NoteEvent& b) { return a.sample < b.sample; });

            const double qPerSample = bpm / 60.0 / reader->sampleRate;
            std::array<int, 128> open; open.fill (-1);
            for (const auto& e : ev)
            {
                int& o = open[(size_t) e.note];
                if (o >= 0) { notes[(size_t) o].endPpq = juce::jmax (notes[(size_t) o].startPpq + 0.03, e.sample * qPerSample); o = -1; }
                if (e.on) { notes.push_back ({ e.note, e.velocity, e.sample * qPerSample, e.sample * qPerSample + 0.25 }); o = (int) notes.size() - 1; }
            }
            result = juce::String ((int) notes.size()) + " notes detected in " + file.getFileName();
        }

        juce::MessageManager::callAsync ([this, aliveFlag, notes = std::move (notes), result, onDone]() mutable
        {
            if (! *aliveFlag) return;
            const int t = (int) apvts.getRawParameterValue (IDs::transpose)->load();
            for (auto& cn : notes) cn.note = juce::jlimit (0, 127, cn.note + t);
            captured = std::move (notes);
            openCaptured.fill (-1);
            fileJobRunning = false;
            if (onDone) onDone (result);
        });
    });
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

    auto apply = [this, notes, inst]
    {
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
