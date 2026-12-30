// Headless ARA2 host test (what Cubase does with an audio event that uses Stemidi as an extension):
// loads Stemidi.vst3 with ARA, gives it one audio event, waits for the stem analysis, then renders
// the event several times while changing Stemidi's knobs and measures the audio that comes out.
// Usage: A2MAraTest <Stemidi.vst3> <mix.wav> [vocals reference .wav]
// Based on the ARA host classes in JUCE/extras/AudioPluginHost/Source/Plugins/ARAPlugin.h.
#include <JuceHeader.h>
#include <ARA_API/ARAInterface.h>
#include <ARA_Library/Dispatch/ARAHostDispatch.h>

using namespace juce;

namespace
{
struct FileSource
{
    std::unique_ptr<MemoryMappedAudioFormatReader> reader;
    String path;
    auto props() const
    {
        auto p = ARAHostModel::AudioSource::getEmptyProperties();
        p.name = path.toRawUTF8(); p.persistentID = path.toRawUTF8();
        p.sampleCount = reader->lengthInSamples; p.sampleRate = reader->sampleRate;
        p.channelCount = (int) reader->numChannels; p.merits64BitSamples = false;
        return p;
    }
    FileSource (ARA::Host::DocumentController& dc, const File& f)
        : reader ([&] { auto r = rawToUniquePtr (WavAudioFormat().createMemoryMappedReader (f)); r->mapEntireFile(); return r; }()),
          path (f.getFullPathName()),
          source (Converter::toHostRef (this), dc, props())
    {
        source.enableAudioSourceSamplesAccess (true);
    }
    bool read (float* const* b, int64 start, int64 n) { return reader->read (b, (int) reader->numChannels, start, (int) n); }
    using Converter = ARAHostModel::ConversionFunctions<FileSource*, ARA::ARAAudioSourceHostRef>;
    ARAHostModel::AudioSource source;
};

struct Audio final : ARA::Host::AudioAccessControllerInterface
{
    struct R { ARA::ARAAudioSourceHostRef src; bool use64; };
    using Converter = ARAHostModel::ConversionFunctions<R*, ARA::ARAAudioReaderHostRef>;
    std::mutex lock;
    std::map<R*, std::unique_ptr<R>> readers;
    ARA::ARAAudioReaderHostRef createAudioReaderForSource (ARA::ARAAudioSourceHostRef s, bool use64) noexcept override
    {
        auto r = std::make_unique<R> (R { s, use64 });
        auto* p = r.get();
        const std::lock_guard<std::mutex> lg (lock);
        readers.emplace (p, std::move (r));
        return Converter::toHostRef (p);
    }
    bool readAudioSamples (ARA::ARAAudioReaderHostRef ref, ARA::ARASamplePosition pos, ARA::ARASampleCount n, void* const* buffers) noexcept override
    {
        auto* r = Converter::fromHostRef (ref);
        if (r->use64) return false;
        return FileSource::Converter::fromHostRef (r->src)->read (reinterpret_cast<float* const*> (buffers), pos, n);
    }
    void destroyAudioReader (ARA::ARAAudioReaderHostRef ref) noexcept override
    {
        const std::lock_guard<std::mutex> lg (lock);
        readers.erase (Converter::fromHostRef (ref));
    }
};

struct Archive final : ARA::Host::ArchivingControllerInterface
{
    ARA::ARASize getArchiveSize (ARA::ARAArchiveReaderHostRef) noexcept override { return 0; }
    bool readBytesFromArchive (ARA::ARAArchiveReaderHostRef, ARA::ARASize, ARA::ARASize, ARA::ARAByte*) noexcept override { return false; }
    bool writeBytesToArchive (ARA::ARAArchiveWriterHostRef, ARA::ARASize, ARA::ARASize, const ARA::ARAByte*) noexcept override { return true; }
    void notifyDocumentArchivingProgress (float) noexcept override {}
    void notifyDocumentUnarchivingProgress (float) noexcept override {}
    ARA::ARAPersistentID getDocumentArchiveID (ARA::ARAArchiveReaderHostRef) noexcept override { return nullptr; }
};

struct Content final : ARA::Host::ContentAccessControllerInterface
{
    bool isMusicalContextContentAvailable (ARA::ARAMusicalContextHostRef, ARA::ARAContentType) noexcept override { return false; }
    ARA::ARAContentGrade getMusicalContextContentGrade (ARA::ARAMusicalContextHostRef, ARA::ARAContentType) noexcept override { return 0; }
    ARA::ARAContentReaderHostRef createMusicalContextContentReader (ARA::ARAMusicalContextHostRef, ARA::ARAContentType, const ARA::ARAContentTimeRange*) noexcept override { return nullptr; }
    bool isAudioSourceContentAvailable (ARA::ARAAudioSourceHostRef, ARA::ARAContentType) noexcept override { return false; }
    ARA::ARAContentGrade getAudioSourceContentGrade (ARA::ARAAudioSourceHostRef, ARA::ARAContentType) noexcept override { return 0; }
    ARA::ARAContentReaderHostRef createAudioSourceContentReader (ARA::ARAAudioSourceHostRef, ARA::ARAContentType, const ARA::ARAContentTimeRange*) noexcept override { return nullptr; }
    ARA::ARAInt32 getContentReaderEventCount (ARA::ARAContentReaderHostRef) noexcept override { return 0; }
    const void* getContentReaderDataForEvent (ARA::ARAContentReaderHostRef, ARA::ARAInt32) noexcept override { return nullptr; }
    void destroyContentReader (ARA::ARAContentReaderHostRef) noexcept override {}
};

struct Updates final : ARA::Host::ModelUpdateControllerInterface
{
    std::atomic<int> completed { 0 };
    std::atomic<float> progress { 0 };
    void notifyAudioSourceAnalysisProgress (ARA::ARAAudioSourceHostRef, ARA::ARAAnalysisProgressState s, float v) noexcept override
    {
        progress = v;
        if (s == ARA::kARAAnalysisProgressCompleted) ++completed;
    }
    void notifyAudioSourceContentChanged (ARA::ARAAudioSourceHostRef, const ARA::ARAContentTimeRange*, ARA::ContentUpdateScopes) noexcept override {}
    void notifyAudioModificationContentChanged (ARA::ARAAudioModificationHostRef, const ARA::ARAContentTimeRange*, ARA::ContentUpdateScopes) noexcept override {}
    void notifyPlaybackRegionContentChanged (ARA::ARAPlaybackRegionHostRef, const ARA::ARAContentTimeRange*, ARA::ContentUpdateScopes) noexcept override {}
};

struct Playback final : ARA::Host::PlaybackControllerInterface
{
    void requestStartPlayback() noexcept override {}
    void requestStopPlayback() noexcept override {}
    void requestSetPlaybackPosition (ARA::ARATimePosition) noexcept override {}
    void requestSetCycleRange (ARA::ARATimePosition, ARA::ARATimeDuration) noexcept override {}
    void requestEnableCycle (bool) noexcept override {}
};

struct PlayHead final : AudioPlayHead
{
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setTimeInSamples (time); p.setTimeInSeconds ((double) time / rate); p.setIsPlaying (true); return p;
    }
    int64 time = 0;
    double rate = 44100.0;
};

AudioBuffer<float> render (AudioPluginInstance& p, PlayHead& ph, int n)
{
    constexpr int block = 512;
    AudioBuffer<float> out (2, n), buf (2, block);
    MidiBuffer midi;
    for (int pos = 0; pos < n; pos += block)
    {
        const int len = jmin (block, n - pos);
        ph.time = pos;
        buf.setSize (2, len, false, false, true);
        buf.clear();
        p.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, buf, c, 0, len);
    }
    return out;
}

double rmsDb (const AudioBuffer<float>& b)
{
    double s = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) s += (double) b.getSample (c, i) * b.getSample (c, i);
    return 10.0 * std::log10 (s / (double) (b.getNumChannels() * b.getNumSamples()) + 1e-20);
}

// signal-to-distortion ratio of estimate e against reference r (dB)
double sdr (const AudioBuffer<float>& e, const AudioBuffer<float>& r)
{
    double num = 0, den = 0;
    const int n = jmin (e.getNumSamples(), r.getNumSamples());
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
        {
            const double a = r.getSample (c, i), d = a - e.getSample (c, i);
            num += a * a; den += d * d;
        }
    return 10.0 * std::log10 ((num + 1e-12) / (den + 1e-12));
}

AudioBuffer<float> loadWav (const File& f)
{
    std::unique_ptr<AudioFormatReader> r (WavAudioFormat().createReaderFor (new FileInputStream (f), true));
    AudioBuffer<float> b (2, (int) r->lengthInSamples);
    r->read (&b, 0, b.getNumSamples(), 0, true, true);
    return b;
}

void setParam (AudioPluginInstance& p, const String& name, float plainValue)
{
    for (auto* prm : p.getParameters())
        if (prm->getName (100) == name)
        {
            // map plain value through the parameter's text conversion
            prm->setValueNotifyingHost (prm->getValueForText (String (plainValue)));
            return;
        }
    std::printf ("parameter not found: %s\n", name.toRawUTF8());
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 3) { std::puts ("usage: A2MAraTest <Stemidi.vst3> <mix.wav> [vocals.wav]"); return 2; }
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    ScopedJuceInitialiser_GUI gui;
    AudioPluginFormatManager fm;
    fm.addFormat (new VST3PluginFormat());
    OwnedArray<PluginDescription> types;
    VST3PluginFormat vst3;
    vst3.findAllTypesForFile (types, argv[1]);
    if (types.isEmpty()) { std::puts ("FAIL: plug-in not found"); return 1; }
    std::printf ("plug-in: %s, ARA extension: %s\n", types[0]->name.toRawUTF8(), types[0]->hasARAExtension ? "yes" : "no");
    if (! types[0]->hasARAExtension) { std::puts ("FAIL: no ARA"); return 1; }
    String err;
    auto plugin = fm.createPluginInstance (*types[0], 44100.0, 512, err);
    if (plugin == nullptr) { std::printf ("FAIL: %s\n", err.toRawUTF8()); return 1; }

    ARAFactoryWrapper factory;
    bool gotFactory = false;
    createARAFactoryAsync (*plugin, [&] (ARAFactoryWrapper f) { factory = std::move (f); gotFactory = true; });
    for (int i = 0; i < 500 && ! gotFactory; ++i) MessageManager::getInstance()->runDispatchLoopUntil (10);
    if (factory.get() == nullptr) { std::puts ("FAIL: no ARA factory"); return 1; }

    auto updatesOwner = std::make_unique<Updates>();
    auto* updates = updatesOwner.get();
    auto doc = ARAHostDocumentController::create (std::move (factory), "Test", std::make_unique<Audio>(), std::make_unique<Archive>(),
                                                  std::make_unique<Content>(), std::move (updatesOwner), std::make_unique<Playback>());
    if (doc == nullptr) { std::puts ("FAIL: document controller"); return 1; }
    auto& dc = doc->getDocumentController();

    const auto roles = ARA::kARAPlaybackRendererRole | ARA::kARAEditorRendererRole | ARA::kARAEditorViewRole;
    auto ext = doc->bindDocumentToPluginInstance (*plugin, roles, roles);
    auto renderer = ext.getPlaybackRendererInterface();

    std::unique_ptr<FileSource> source;
    std::unique_ptr<ARAHostModel::MusicalContext> context;
    std::unique_ptr<ARAHostModel::RegionSequence> sequence;
    std::unique_ptr<ARAHostModel::AudioModification> modification;
    std::unique_ptr<ARAHostModel::PlaybackRegion> region;
    const File mixFile (argv[2]);
    {
        const ARAEditGuard guard (dc);
        auto cp = ARAHostModel::MusicalContext::getEmptyProperties(); cp.name = "Context";
        context = std::make_unique<ARAHostModel::MusicalContext> (nullptr, dc, cp);
        auto sp = ARAHostModel::RegionSequence::getEmptyProperties(); sp.name = "Track"; sp.musicalContextRef = context->getPluginRef();
        sequence = std::make_unique<ARAHostModel::RegionSequence> (nullptr, dc, sp);
        source = std::make_unique<FileSource> (dc, mixFile);
        auto mp = ARAHostModel::AudioModification::getEmptyProperties(); mp.persistentID = "mod1";
        modification = std::make_unique<ARAHostModel::AudioModification> (nullptr, dc, source->source, mp);
        auto rp = ARAHostModel::PlaybackRegion::getEmptyProperties();
        rp.transformationFlags = ARA::kARAPlaybackTransformationNoChanges;
        rp.startInModificationTime = 0; rp.durationInModificationTime = (double) source->reader->lengthInSamples / source->reader->sampleRate;
        rp.startInPlaybackTime = 0; rp.durationInPlaybackTime = rp.durationInModificationTime;
        rp.musicalContextRef = context->getPluginRef(); rp.regionSequenceRef = sequence->getPluginRef();
        region = std::make_unique<ARAHostModel::PlaybackRegion> (nullptr, dc, *modification, rp);
        renderer.add (*region);
    }

    PlayHead ph;
    plugin->setPlayHead (&ph);
    const double rate = source->reader->sampleRate;
    ph.rate = rate;
    plugin->setPlayConfigDetails (2, 2, rate, 512);
    plugin->prepareToPlay (rate, 512);
    const int n = (int) source->reader->lengthInSamples;
    const auto mix = loadWav (mixFile);
    int fails = 0;

    // before analysis finishes the event must still play (original audio)
    const auto early = render (*plugin, ph, jmin (n, (int) rate));
    std::printf ("while analysing: %.1f dBFS\n", rmsDb (early));

    bool accessFail = false;
    const auto t0 = Time::getMillisecondCounterHiRes();
    while (updates->completed.load() == 0)
    {
        dc.notifyModelUpdates();
        MessageManager::getInstance()->runDispatchLoopUntil (200);
        static double lastPrint = 0;
        if (Time::getMillisecondCounterHiRes() - lastPrint > 15000.0)
        {
            lastPrint = Time::getMillisecondCounterHiRes();
            static bool toggled = false;
            if (! toggled && updates->progress.load() > 0.05f)
            {
                // what a DAW does around edits: must not cancel or restart the separation
                toggled = true;
                const float before = updates->progress.load();
                source->source.enableAudioSourceSamplesAccess (false);
                source->source.enableAudioSourceSamplesAccess (true);
                for (int i = 0; i < 20; ++i) { dc.notifyModelUpdates(); MessageManager::getInstance()->runDispatchLoopUntil (100); }
                std::printf ("  audio access withdrawn and restored: analysis %.0f%% -> %.0f%%\n", before * 100.0f, updates->progress.load() * 100.0f);
                if (updates->progress.load() < before) { std::puts ("  -> the separation restarted"); accessFail = true; }
            }
            std::printf ("  %.0f s: analysis %.0f%%\n", (lastPrint - t0) / 1000.0, updates->progress.load() * 100.0);
        }
        if (Time::getMillisecondCounterHiRes() - t0 > 3600.0 * 1000.0) { std::puts ("FAIL: analysis timed out"); return 1; }
    }
    const double analysis = (Time::getMillisecondCounterHiRes() - t0) / 1000.0;
    std::printf ("analysis: %.1f s for %.1f s of audio\n", analysis, n / rate);

    if (accessFail) ++fails;
    const auto full = render (*plugin, ph, n);
    const double sdrFull = sdr (full, mix);
    std::printf ("all stems at 0 dB: %.1f dBFS, matches the original event to %.1f dB SDR\n", rmsDb (full), sdrFull);
    if (sdrFull < 20.0) { std::puts ("  -> stems do not add back up to the event"); ++fails; }

    setParam (*plugin, "Vocals level", -60.0f);
    const auto noVox = render (*plugin, ph, n);
    const double drop = rmsDb (full) - rmsDb (noVox);
    std::printf ("Vocals knob to Off: %.1f dBFS (%.1f dB quieter)\n", rmsDb (noVox), drop);
    if (drop < 0.5) { std::puts ("  -> turning the vocals off made no audible change"); ++fails; }

    if (argc > 3)
    {
        const auto vox = loadWav (File (argv[3]));
        AudioBuffer<float> target (mix);
        for (int c = 0; c < 2; ++c) target.addFrom (c, 0, vox, c, 0, jmin (n, vox.getNumSamples()), -1.0f);
        std::printf ("  event with vocals off vs true instrumental: %.1f dB SDR\n", sdr (noVox, target));
        setParam (*plugin, "Vocals level", 0.0f);
        for (auto* prm : plugin->getParameters())
            if (prm->getName (100) == "Stem focus") prm->setValueNotifyingHost (prm->getValueForText ("Vocals only"));
        const auto onlyVox = render (*plugin, ph, n);
        const double s = sdr (onlyVox, vox);
        std::printf ("Stem focus = Vocals only vs true vocals: %.1f dB SDR\n", s);
        if (s < 5.0) ++fails;
        for (auto* prm : plugin->getParameters())
            if (prm->getName (100) == "Stem focus") prm->setValueNotifyingHost (0.0f);
    }

    setParam (*plugin, "Vocals level", 0.0f);
    setParam (*plugin, "Drums level", 6.0f);
    const auto loudDrums = render (*plugin, ph, n);
    std::printf ("Drums knob +6 dB: %.1f dBFS (%+.1f dB)\n", rmsDb (loudDrums), rmsDb (loudDrums) - rmsDb (full));
    if (std::abs (rmsDb (loudDrums) - rmsDb (full)) < 0.3) ++fails;

    // A2M_OUT=<folder>: also save what the event sounds like with each stem selected under Play
    if (const auto outDir = SystemStats::getEnvironmentVariable ("A2M_OUT", {}); outDir.isNotEmpty())
    {
        setParam (*plugin, "Drums level", 0.0f);
        for (auto* prm : plugin->getParameters())
            if (prm->getName (100) == "Stem focus")
                for (auto* choice : { "Vocals only", "Drums only", "Bass only", "Guitar only", "Piano only", "Other only", "No vocals (karaoke)" })
                {
                    prm->setValueNotifyingHost (prm->getValueForText (choice));
                    const auto b = render (*plugin, ph, n);
                    auto f = File (outDir).getChildFile (String (choice).upToFirstOccurrenceOf (" (", false, false) + ".wav");
                    f.getParentDirectory().createDirectory();
                    f.deleteFile();
                    std::unique_ptr<AudioFormatWriter> w (WavAudioFormat().createWriterFor (new FileOutputStream (f), rate, 2, 24, {}, 0));
                    w->writeFromAudioSampleBuffer (b, 0, n);
                    std::printf ("saved %s (%.1f dBFS)\n", f.getFileName().toRawUTF8(), rmsDb (b));
                }
    }

    plugin->releaseResources();
    {
        const ARAEditGuard guard (dc);
        renderer.remove (*region);
        region.reset(); modification.reset(); source.reset(); sequence.reset(); context.reset();
    }
    plugin.reset();
    doc.reset();
    std::puts (fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
