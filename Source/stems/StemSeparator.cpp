#include "StemSeparator.h"
#include "Demucs.h"
#include "StemDsp.h"
#include "../ml/MlModels.h"

namespace
{
constexpr const char* kModelBaseUrl = "https://huggingface.co/datasets/Retrobear/demucs.cpp/resolve/main/";
constexpr const char* kDrumModelUrl = "https://github.com/joallulu-sketch/Stemidi/releases/download/models-v1/ggml-model-drumsep-v3-f16.bin";
constexpr double kMaxSeconds = 20.0 * 60.0;

int stemOrder (const juce::String& n)
{
    static const juce::StringArray order { "vocals", "lead vocals", "harmonies", "ad-libs", "drums", "kick", "snare", "toms", "cymbals", "bass", "guitar", "piano", "other" };
    const int i = order.indexOf (n);
    return i < 0 ? 99 : i;
}
using a2m::stems::StereoStem;

bool writeWav (const juce::File& f, const std::vector<float>& l, const std::vector<float>& r, int len, int pad, double sr, int bits)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    auto os = f.createOutputStream();
    if (os == nullptr) return false;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, bits, {}, 0));
    if (w == nullptr) return false;
    os.release();
    if (pad > 0)
    {
        juce::AudioBuffer<float> z (2, juce::jmin (pad, 65536));
        z.clear();
        for (int done = 0; done < pad; done += z.getNumSamples())
            w->writeFromAudioSampleBuffer (z, 0, juce::jmin (z.getNumSamples(), pad - done));
    }
    const float* ch[] = { l.data(), r.data() };
    return w->writeFromFloatArrays (ch, 2, len);
}

bool readWav (juce::AudioFormatManager& fm, const juce::File& f, StereoStem& out, int expectedLen)
{
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
    if (rd == nullptr || (int) rd->lengthInSamples != expectedLen || rd->numChannels != 2) return false;
    juce::AudioBuffer<float> b (2, expectedLen);
    if (! rd->read (&b, 0, expectedLen, 0, true, true)) return false;
    out.l.assign (b.getReadPointer (0), b.getReadPointer (0) + expectedLen);
    out.r.assign (b.getReadPointer (1), b.getReadPointer (1) + expectedLen);
    return true;
}

// Separation results are cached (32-bit float WAV) so tempo corrections and clean-up changes re-process in seconds.
juce::File cacheFolder (const juce::File& input, const juce::String& model)
{
    const auto key = input.getFullPathName() + "|" + juce::String (input.getSize()) + "|"
                     + juce::String (input.getLastModificationTime().toMilliseconds()) + "|" + model;
    return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Stemidi").getChildFile ("StemCache")
        .getChildFile (juce::String::toHexString (key.hashCode64()));
}

void pruneCache (const juce::File& keep)
{
    auto root = keep.getParentDirectory();
    auto dirs = root.findChildFiles (juce::File::findDirectories, false);
    std::sort (dirs.begin(), dirs.end(), [] (const juce::File& a, const juce::File& b) { return a.getLastModificationTime() > b.getLastModificationTime(); });
    for (int i = 0; i < dirs.size(); ++i)
        if (i >= 3 && dirs[i] != keep) dirs[i].deleteRecursively();
}
} // namespace

StemSeparator::StemSeparator() : juce::Thread ("Stemidi stem separation")
{
    formats.registerBasicFormats();
}

StemSeparator::~StemSeparator()
{
    *alive = false;
    cancelFlag = true;
    stopThread (30000);
}

//==============================================================================
juce::File StemSeparator::getModelFolder()
{
    if (auto env = juce::SystemStats::getEnvironmentVariable ("A2M_MODEL_DIR", {}); env.isNotEmpty())
        return juce::File (env);
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Application Support").getChildFile ("Stemidi").getChildFile ("Models");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Stemidi").getChildFile ("Models");
   #endif
}

juce::String StemSeparator::getModelFileName (Model m)
{
    if (m == Model::DrumPieces) return "ggml-model-drumsep-v3-f16.bin";
    return m == Model::SixStems ? "ggml-model-htdemucs-6s-f16.bin" : "ggml-model-htdemucs-4s-f16.bin";
}

juce::URL StemSeparator::getModelUrl (Model m)
{
    if (m == Model::DrumPieces) return juce::URL (kDrumModelUrl);
    return juce::URL (juce::String (kModelBaseUrl) + getModelFileName (m));
}

juce::int64 StemSeparator::getModelBytes (Model m)
{
    if (m == Model::DrumPieces) return 167294211;
    return m == Model::SixStems ? 54855129 : 83994361;
}

bool StemSeparator::isModelInstalled (Model m)
{
    const auto f = getModelFile (m);
    return f.existsAsFile() && f.getSize() == getModelBytes (m);
}

bool StemSeparator::isModelFileName (const juce::File& f)
{
    for (auto m : { Model::FourStems, Model::SixStems, Model::DrumPieces })
        if (f.getFileName() == getModelFileName (m)) return true;
    return false;
}

juce::String StemSeparator::installModelFile (const juce::File& source)
{
    if (! isModelFileName (source)) return "Not a supported model file: " + source.getFileName();
    auto m = Model::FourStems;
    for (auto c : { Model::FourStems, Model::SixStems, Model::DrumPieces })
        if (source.getFileName() == getModelFileName (c)) m = c;
    if (source.getSize() != getModelBytes (m)) return "The model file looks incomplete (wrong size): " + source.getFileName();
    getModelFolder().createDirectory();
    const auto dest = getModelFile (m);
    if (source == dest) return {};
    return source.copyFileTo (dest) ? juce::String() : "Could not copy the model to " + dest.getFullPathName();
}

a2m::Settings StemSeparator::settingsForStem (const juce::String& stem, a2m::Settings s, juce::String& modeLabel)
{
    if (stem == "drums")       { s.mode = a2m::Mode::Drums; modeLabel = "Drums"; }
    else if (stem == "bass")   { s.mode = a2m::Mode::Mono; s.lowNote = 23; s.highNote = 67; modeLabel = "Mono"; }
    else if (stem == "vocals" || stem == "lead vocals" || stem == "ad-libs") { s.mode = a2m::Mode::Mono; s.lowNote = 36; s.highNote = 91; modeLabel = "Mono"; }
    else if (stem == "harmonies") { s.mode = a2m::Mode::Poly; s.lowNote = 36; s.highNote = 91; s.maxPolyphony = 4; modeLabel = "Poly"; }
    else if (stem == "guitar") { s.mode = a2m::Mode::Poly; s.lowNote = 40; s.highNote = 88; s.maxPolyphony = 6; modeLabel = "Poly"; }
    else if (stem == "piano")  { s.mode = a2m::Mode::Poly; s.lowNote = 21; s.highNote = 108; s.maxPolyphony = 8; modeLabel = "Poly"; }
    else                       { s.mode = a2m::Mode::Poly; s.maxPolyphony = juce::jmax (4, s.maxPolyphony); modeLabel = "Poly"; }
    return s;
}

//==============================================================================
juce::String StemSeparator::start (const Request& r)
{
    if (busy.load() || isThreadRunning()) return "A separation is already running.";
    if (! r.audioFile.existsAsFile()) return "Audio file not found: " + r.audioFile.getFullPathName();
    stopThread (1000);
    req = r;
    cancelFlag = false;
    progress = 0.0f;
    setStage ("Starting...");
    busy = true;
    startThread (juce::Thread::Priority::low);
    return {};
}

void StemSeparator::cancel() { cancelFlag = true; }

juce::String StemSeparator::getStage() const
{
    const juce::ScopedLock sl (stageLock);
    return stage;
}

void StemSeparator::setStage (const juce::String& s)
{
    const juce::ScopedLock sl (stageLock);
    stage = s;
}

void StemSeparator::setStems (std::vector<StemInfo> s, juce::File folder, double bpm, int num, int den, TempoInfo t, Request last)
{
    stems = std::move (s);
    outputFolder = folder;
    resultBpm = bpm; resultSigNum = num; resultSigDen = den;
    tempoInfo = t;
    lastRequest = last;
}

juce::String StemSeparator::downloadFile (const juce::URL& url, juce::int64 expected, const juce::File& dest, const juce::String& label)
{
    dest.getParentDirectory().createDirectory();
    const auto part = dest.withFileExtension (dest.getFileExtension().substring (1) + ".part");
    part.deleteFile();
    setStage ("Downloading the " + label + " (" + juce::String ((double) expected / 1.0e6, 0) + " MB, one time only)...");
    progress = 0.0f;
    auto stream = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                             .withConnectionTimeoutMs (20000)
                                             .withNumRedirectsToFollow (10));
    if (stream == nullptr) return "Could not download the " + label + " from " + url.toString (false) + ". Check your internet connection.";
    {
        juce::FileOutputStream os (part);
        if (! os.openedOk()) return "Cannot write to " + part.getFullPathName();
        juce::HeapBlock<char> buf (1 << 16);
        juce::int64 total = 0;
        for (;;)
        {
            if (cancelFlag.load() || threadShouldExit()) break;
            const int got = stream->read (buf.get(), 1 << 16);
            if (got <= 0) break;
            os.write (buf.get(), (size_t) got);
            total += got;
            progress = (float) juce::jlimit (0.0, 1.0, (double) total / (double) expected);
        }
        os.flush();
    }
    if (cancelFlag.load()) { part.deleteFile(); return "cancelled"; }
    if (part.getSize() != expected)
    {
        part.deleteFile();
        return "The " + label + " download was incomplete. Check your internet connection and try again.";
    }
    dest.deleteFile();
    return part.moveFileTo (dest) ? juce::String() : "Could not save " + dest.getFullPathName();
}

juce::String StemSeparator::downloadModel (Model m)
{
    const auto err = downloadFile (getModelUrl (m), getModelBytes (m), getModelFile (m), "separation model");
    if (err.isEmpty() || err == "cancelled") return err;
    return err + " You can also download " + getModelUrl (m).toString (false) + " and drop the file onto the plug-in window (or copy it to "
           + getModelFolder().getFullPathName() + ").";
}

void StemSeparator::run()
{
    using namespace a2m::stems;
    juce::String error, warning;
    std::vector<StemInfo> result;
    TempoInfo tempo;
    const auto r = req;

    auto finish = [this, &error, &warning, &result, &r, &tempo]
    {
        if (r.deleteInputWhenDone) r.audioFile.deleteFile();
        auto aliveFlag = alive;
        const auto msg = error, warn = warning;
        const auto t = tempo;
        juce::MessageManager::callAsync ([this, aliveFlag, msg, warn, res = std::move (result), r, t]() mutable
        {
            if (! *aliveFlag) return;
            if (msg.isEmpty())
            {
                int notes = 0, used = 0;
                for (auto& s : res) if (! s.silent && ! s.isPart()) { notes += (int) s.notes.size(); ++used; }
                setStems (std::move (res), r.outputFolder, t.usedBpm, r.sigNum, r.sigDen, t, r);
                lastMessage = juce::String (used) + " stems separated, " + juce::String (notes) + " MIDI notes";
                if (t.detected) lastMessage << ", song tempo " << juce::String (t.songBpm, 1) << " BPM";
                lastMessage << ". Saved in " << r.outputFolder.getFullPathName();
                if (warn.isNotEmpty()) lastMessage << ". Note: " << warn;
            }
            else lastMessage = msg == "cancelled" ? juce::String ("Stem separation cancelled.") : "Stem separation failed: " + msg;
            busy = false;
            progress = 0.0f;
            setStage ({});
            sendSynchronousChangeMessage();
        });
    };
    auto cancelled = [&] { if (cancelFlag.load()) { error = "cancelled"; return true; } return false; };

    // 1. models
    for (auto m : { r.model, Model::DrumPieces })
    {
        if (m == Model::DrumPieces && ! r.splitDrums) continue;
        if (! isModelInstalled (m))
        {
            error = downloadModel (m);
            if (error.isNotEmpty()) { finish(); return; }
        }
    }

    // 1b. vocal split + chord model (ONNX). Not fatal: without them Stemidi works as before.
    juce::String mlNote;
    bool mlReady = false;
    if (r.splitVocals || r.chordModel)
    {
        if (! a2m::ml::Models::runtimeSupported()) mlNote = a2m::ml::Models::unsupportedReason();
        else
        {
            setStage ("Loading the vocal and chord models...");
            const auto err = a2m::ml::Models::prepare (r.splitVocals, [this] (const a2m::ml::Download& d, const juce::File& dest)
                                                       { return downloadFile (d.url, d.bytes, dest, d.label); });
            if (err == "cancelled" || cancelFlag.load()) { error = "cancelled"; finish(); return; }
            mlReady = err.isEmpty();
            if (! mlReady) mlNote = err;
        }
    }
    const bool splitVocals = mlReady && r.splitVocals, chordModel = mlReady && r.chordModel;

    // 2. read + resample to 44.1 kHz stereo
    setStage ("Reading " + r.audioFile.getFileName() + "...");
    progress = 0.0f;
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (r.audioFile));
    if (reader == nullptr) { error = "Unsupported or unreadable audio file: " + r.audioFile.getFileName(); finish(); return; }
    const double srcSr = reader->sampleRate;
    if (srcSr <= 0.0 || reader->lengthInSamples <= 0) { error = "The audio file is empty."; finish(); return; }
    if ((double) reader->lengthInSamples / srcSr > kMaxSeconds) { error = "The audio is longer than 20 minutes."; finish(); return; }

    const int srcLen = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> src (2, srcLen + 64);
    src.clear();
    {
        juce::AudioBuffer<float> tmp ((int) juce::jmax (1u, reader->numChannels), srcLen);
        reader->read (&tmp, 0, srcLen, 0, true, true);
        src.copyFrom (0, 0, tmp, 0, 0, srcLen);
        src.copyFrom (1, 0, tmp, juce::jmin (1, tmp.getNumChannels() - 1), 0, srcLen);
    }
    reader.reset();

    const double sr = a2m::stems::kDemucsSampleRate;
    const double ratio = srcSr / sr;
    const int len = juce::jmax (1, (int) std::floor ((double) srcLen / ratio));
    std::vector<float> mixL ((size_t) len), mixR ((size_t) len);
    if (std::abs (ratio - 1.0) < 1.0e-9)
    {
        std::copy_n (src.getReadPointer (0), len, mixL.data());
        std::copy_n (src.getReadPointer (1), len, mixR.data());
    }
    else
    {
        juce::LagrangeInterpolator li, ri; // ~2 samples latency; content above 20 kHz is irrelevant here
        li.process (ratio, src.getReadPointer (0), mixL.data(), len);
        ri.process (ratio, src.getReadPointer (1), mixR.data(), len);
    }
    src.setSize (1, 1);

    // 3. tempo
    setStage ("Detecting the tempo...");
    {
        std::vector<float> mono ((size_t) len);
        for (int i = 0; i < len; ++i) mono[(size_t) i] = 0.5f * (mixL[(size_t) i] + mixR[(size_t) i]);
        const auto t = a2m::detectTempo (mono.data(), len, sr, r.sigNum);
        tempo.detected = t.valid;
        tempo.songBpm = t.valid ? t.bpm : 0.0;
        tempo.downbeatSec = t.valid ? t.downbeatSec : 0.0;
        tempo.confidence = t.confidence;
        if (r.tempoOverrideBpm > 0.0) { tempo.detected = true; tempo.songBpm = r.tempoOverrideBpm; }
        if (r.downbeatOverrideSec >= 0.0) tempo.downbeatSec = r.downbeatOverrideSec;
    }
    tempo.songTempoUsed = r.useSongTempo && tempo.detected;
    tempo.usedBpm = tempo.songTempoUsed ? tempo.songBpm : r.bpm;
    const double beatSec = 60.0 / tempo.usedBpm;
    const double barSec = beatSec * r.sigNum * 4.0 / juce::jmax (1, r.sigDen);
    if (tempo.songTempoUsed && r.alignToGrid)
    {
        const double d = tempo.downbeatSec;
        tempo.leadInSec = d < 0.005 ? 0.0 : std::ceil (d / barSec - 1.0e-9) * barSec - d;
    }
    const int padSamples = (int) std::lround (tempo.leadInSec * sr);
    // project position of sample 0 of the (padded) stems
    const double notesStartPpq = (tempo.songTempoUsed ? 0.0 : r.startPpq);
    const double ppqPerSample = tempo.usedBpm / 60.0 / sr;
    const double basePpq = std::floor (notesStartPpq / (barSec / beatSec) + 1.0e-9) * (barSec / beatSec);

    // 4. separate (or load the cached result)
    const auto cache = cacheFolder (r.audioFile, getModelFileName (r.model));
    std::vector<std::string> names;
    std::vector<StereoStem> stemsAudio;
    {
        const juce::StringArray four { "drums", "bass", "other", "vocals" }, six { "drums", "bass", "other", "vocals", "guitar", "piano" };
        const auto& expect = r.model == Model::SixStems ? six : four;
        bool loaded = cache.isDirectory();
        if (loaded)
        {
            setStage ("Loading the separated stems from the cache...");
            for (auto& n : expect)
            {
                StereoStem st;
                if (! readWav (formats, cache.getChildFile (n + ".wav"), st, len)) { loaded = false; break; }
                names.push_back (n.toStdString());
                stemsAudio.push_back (std::move (st));
            }
        }
        if (! loaded)
        {
            names.clear(); stemsAudio.clear();
            setStage ("Separating stems (this can take a few minutes)...");
            const int threads = threadsFor (r.cpuUse);
            SeparationOutput out;
            const auto err = separate (getModelFile (r.model).getFullPathName().toStdString(), mixL.data(), mixR.data(), len,
                                       threads, cancelFlag, [this] (float p) { progress = p; }, out);
            if (! err.empty()) { error = juce::String (err); finish(); return; }
            cache.deleteRecursively();
            cache.createDirectory();
            for (size_t i = 0; i < out.names.size(); ++i)
            {
                names.push_back (out.names[i]);
                stemsAudio.push_back ({ std::move (out.left[i]), std::move (out.right[i]) });
                writeWav (cache.getChildFile (juce::String (out.names[i]) + ".wav"), stemsAudio.back().l, stemsAudio.back().r, len, 0, sr, 32);
            }
            pruneCache (cache);
        }
    }
    if (cancelled()) { finish(); return; }

    const int drumsIndex = (int) (std::find (names.begin(), names.end(), std::string ("drums")) - names.begin());
    StereoStem rawDrums;
    if (drumsIndex < (int) names.size() && r.splitDrums) rawDrums = stemsAudio[(size_t) drumsIndex];
    const int vocalsIndex = (int) (std::find (names.begin(), names.end(), std::string ("vocals")) - names.begin());
    StereoStem rawVocals;
    if (vocalsIndex < (int) names.size() && splitVocals) rawVocals = stemsAudio[(size_t) vocalsIndex];

    // 5. clean-up: sharpened re-masking against the mix, then an activity gate per stem
    if (r.cleanup > 0.0f)
    {
        setStage ("Removing spill between stems...");
        progress = 0.0f;
        suppressBleed (stemsAudio, len, r.cleanup, cancelFlag, [this] (float p) { progress = p; });
        if (cancelled()) { finish(); return; }
        for (auto& st : stemsAudio) activityGate (st, mixL.data(), mixR.data(), sr, r.cleanup);
    }

    // 5b. lead vocals / harmonies / ad-libs
    std::vector<std::string> vocalNames;
    std::vector<StereoStem> vocalParts;
    if (! rawVocals.l.empty())
    {
        const auto vcache = cache.getChildFile ("vocal-parts");
        StereoStem lead, backing;
        bool loaded = vcache.isDirectory() && readWav (formats, vcache.getChildFile ("lead.wav"), lead, len)
                      && readWav (formats, vcache.getChildFile ("backing.wav"), backing, len);
        if (! loaded)
        {
            setStage ("Separating the lead vocal from the backing vocals...");
            progress = 0.0f;
            a2m::ml::Stereo L, B;
            std::string err;
            try
            {
                err = a2m::ml::splitLeadBacking (a2m::ml::Models::karaokeRunner(), rawVocals.l.data(), rawVocals.r.data(), len,
                                                 threadsFor (r.cpuUse), cancelFlag, [this] (float p) { progress = p; }, L, B);
            }
            catch (const std::exception& e) { err = e.what(); }
            if (cancelled()) { finish(); return; }
            if (err.empty())
            {
                lead = { std::move (L.l), std::move (L.r) };
                backing = { std::move (B.l), std::move (B.r) };
                vcache.createDirectory();
                writeWav (vcache.getChildFile ("lead.wav"), lead.l, lead.r, len, 0, sr, 32);
                writeWav (vcache.getChildFile ("backing.wav"), backing.l, backing.r, len, 0, sr, 32);
                loaded = true;
            }
            else mlNote = "Vocal split failed (" + juce::String (err) + ")";
        }
        if (loaded)
        {
            a2m::ml::Stereo l { lead.l, lead.r }, b { backing.l, backing.r }, harm, adl;
            a2m::ml::splitBackingByRole (l, b, sr, harm, adl);
            vocalNames = { "lead vocals", "harmonies", "ad-libs" };
            vocalParts.push_back (std::move (lead));
            vocalParts.push_back ({ std::move (harm.l), std::move (harm.r) });
            vocalParts.push_back ({ std::move (adl.l), std::move (adl.r) });
            if (r.cleanup > 0.0f)
                for (auto& vp : vocalParts) activityGate (vp, mixL.data(), mixR.data(), sr, r.cleanup * 0.7f);
        }
        rawVocals = {};
    }

    // 6. drum pieces
    std::vector<std::string> pieceNames;
    std::vector<StereoStem> pieces;
    if (! rawDrums.l.empty())
    {
        bool loaded = false;
        const juce::StringArray pn { "kick", "snare", "cymbals", "toms" };
        const auto dcache = cache.getChildFile ("drum-pieces");
        if (dcache.isDirectory())
        {
            loaded = true;
            for (auto& n : pn)
            {
                StereoStem st;
                if (! readWav (formats, dcache.getChildFile (n + ".wav"), st, len)) { loaded = false; break; }
                pieceNames.push_back (n.toStdString());
                pieces.push_back (std::move (st));
            }
        }
        if (! loaded)
        {
            pieceNames.clear(); pieces.clear();
            setStage ("Splitting the drums into kick, snare, toms and cymbals...");
            progress = 0.0f;
            const int threads = threadsFor (r.cpuUse);
            SeparationOutput out;
            const auto err = separate (getModelFile (Model::DrumPieces).getFullPathName().toStdString(), rawDrums.l.data(), rawDrums.r.data(), len,
                                       threads, cancelFlag, [this] (float p) { progress = p; }, out,
                                       { "kick", "snare", "cymbals", "toms" });
            if (! err.empty()) { error = juce::String (err); finish(); return; }
            dcache.createDirectory();
            for (size_t i = 0; i < out.names.size(); ++i)
            {
                pieceNames.push_back (out.names[i]);
                pieces.push_back ({ std::move (out.left[i]), std::move (out.right[i]) });
                writeWav (dcache.getChildFile (juce::String (out.names[i]) + ".wav"), pieces.back().l, pieces.back().r, len, 0, sr, 32);
            }
        }
        rawDrums = {};
        if (r.cleanup > 0.0f)
        {
            // e.g. snare ringing into the kick track, hi-hat bleeding into the snare
            setStage ("Removing spill between drum pieces...");
            suppressBleed (pieces, len, r.cleanup, cancelFlag, [this] (float p) { progress = p; });
            if (cancelled()) { finish(); return; }
        }
    }

    // 7. MIDI + per-stem processing, then write the files
    r.outputFolder.createDirectory();
    auto toNote = [&] (const DrumHit& h) -> CapturedNote
    {
        const double s = notesStartPpq + (double) (h.sample + padSamples) * ppqPerSample;
        return { h.note, h.velocity, s, s + 0.1 };
    };
    std::vector<CapturedNote> drumNotesFromPieces;
    std::vector<std::vector<DrumHit>> pieceHits (pieces.size());
    const size_t total = stemsAudio.size() + pieces.size();
    size_t step = 0;

    // drum pieces first (their hits drive the gate, the rebuild and the drum MIDI)
    std::vector<StemInfo> pieceInfos;
    for (size_t i = 0; i < pieces.size(); ++i)
    {
        if (cancelled()) { finish(); return; }
        StemInfo info;
        info.name = juce::String (pieceNames[i]);
        info.parent = "drums";
        info.channel = 10;
        info.modeLabel = "Drums";
        setStage ("Converting " + info.displayName() + " to MIDI...");
        progress = (float) step++ / (float) total;
        auto& st = pieces[i];
        const int note = info.name == "kick" ? 36 : info.name == "snare" ? 38 : info.name == "toms" ? 47 : 42;
        const double gap = info.name == "cymbals" ? 0.06 : 0.05;
        auto hits = detectHits (st, sr, r.baseSettings, note, gap);
        if (info.name == "toms") classifyToms (hits, st, sr);
        if (info.name == "cymbals") classifyCymbals (hits, st, sr);
        if (r.cleanup > 0.0f && info.name != "cymbals")
        {
            std::vector<int> on;
            for (auto& h : hits) on.push_back (h.sample);
            hitGate (st, on, sr, info.name == "kick" ? 0.4 : info.name == "snare" ? 0.5 : 0.9, r.cleanup);
        }
        else if (r.cleanup > 0.0f) activityGate (st, mixL.data(), mixR.data(), sr, r.cleanup * 0.7f);
        for (auto& h : hits) { info.notes.push_back (toNote (h)); drumNotesFromPieces.push_back (toNote (h)); }
        pieceHits[i] = hits;
        info.silent = hits.empty();
        pieceInfos.push_back (std::move (info));
    }
    juce::File rebuiltDrums;
    if (! pieces.empty() && r.rebuildDrums)
    {
        setStage ("Rebuilding the drums from their cleanest hits...");
        StereoStem sum { std::vector<float> ((size_t) len, 0.0f), std::vector<float> ((size_t) len, 0.0f) };
        for (size_t i = 0; i < pieces.size(); ++i)
        {
            if (pieceInfos[i].silent) continue;
            std::vector<const StereoStem*> others;
            for (size_t j = 0; j < pieces.size(); ++j) if (j != i) others.push_back (&pieces[j]);
            const double maxLen = pieceInfos[i].name == "cymbals" ? 4.0 : pieceInfos[i].name == "toms" ? 1.5 : 0.9;
            auto rb = rebuildFromHits (pieces[i], pieceHits[i], sr, others, maxLen);
            for (int k = 0; k < len; ++k) { sum.l[(size_t) k] += rb.l[(size_t) k]; sum.r[(size_t) k] += rb.r[(size_t) k]; }
            pieceInfos[i].rebuiltFile = r.outputFolder.getChildFile ("Rebuilt " + pieceInfos[i].displayName() + ".wav");
            writeWav (pieceInfos[i].rebuiltFile, rb.l, rb.r, len, padSamples, sr, 24);
        }
        rebuiltDrums = r.outputFolder.getChildFile ("Rebuilt Drums.wav");
        writeWav (rebuiltDrums, sum.l, sum.r, len, padSamples, sr, 24);
    }

    auto isChordStem = [] (const juce::String& n) { return n == "piano" || n == "guitar" || n == "other" || n == "harmonies"; };
    // note-guided clean-up / rebuild: instruments only (on voices it would strip consonants and breaths)
    auto isPitched = [] (const juce::String& n) { return n == "bass" || n == "piano" || n == "guitar" || n == "other"; };
    const size_t totalSteps = total + vocalParts.size();

    // MIDI, clean-up, rebuild and files for one pitched (or full-drums) stem
    auto processStem = [&] (StemInfo& info, StereoStem& st, const juce::String& baseName) -> bool
    {
        if (cancelled()) return false;
        setStage ("Converting " + info.displayName() + " to MIDI...");
        progress = (float) step++ / (float) totalSteps;

        std::vector<float> mono ((size_t) len);
        float peak = 0.0f;
        double energy = 0.0;
        for (int k = 0; k < len; ++k)
        {
            const float lv = st.l[(size_t) k], rv = st.r[(size_t) k];
            mono[(size_t) k] = 0.5f * (lv + rv);
            peak = juce::jmax (peak, std::abs (lv), std::abs (rv));
            energy += (double) mono[(size_t) k] * mono[(size_t) k];
        }
        const double rmsDb = juce::Decibels::gainToDecibels (std::sqrt (energy / juce::jmax (1, len)), -120.0);
        info.silent = juce::Decibels::gainToDecibels (peak, -120.0f) < -40.0f || rmsDb < -65.0;

        if (! info.silent)
        {
            const auto settings = settingsForStem (info.name, r.baseSettings, info.modeLabel);
            bool done = false;
            if (info.name == "drums" && ! pieces.empty()) { info.notes = drumNotesFromPieces; done = true; }
            else if (chordModel && isChordStem (info.name))
            {
                // Basic Pitch: much better than the real-time detector on chords (piano F1 0.79 vs 0.52 in our tests)
                a2m::ml::bp::Params bpp;
                bpp.lowMidi = settings.lowNote;
                bpp.highMidi = settings.highNote;
                bpp.onsetThresh = juce::jlimit (0.3f, 0.7f, 0.7f - 0.4f * settings.sensitivity);
                std::vector<a2m::ml::bp::Note> bpNotes;
                std::string err;
                try
                {
                    err = a2m::ml::transcribePoly (a2m::ml::Models::basicPitchRunner(), mono.data(), len, threadsFor (r.cpuUse), bpp,
                                                   cancelFlag, {}, bpNotes);
                }
                catch (const std::exception& e) { err = e.what(); }
                if (cancelled()) return false;
                if (err.empty())
                {
                    for (auto& n : bpNotes)
                    {
                        const double s0 = notesStartPpq + (n.start * sr + padSamples) * ppqPerSample;
                        const double s1 = notesStartPpq + (n.end * sr + padSamples) * ppqPerSample;
                        const int full = juce::jlimit (1, 127, (int) std::lround (127.0f * std::sqrt (juce::jlimit (0.0f, 1.0f, n.amplitude))));
                        const int vel = juce::jlimit (1, 127, (int) std::lround (100.0f + settings.velocitySens * (float) (full - 100)));
                        info.notes.push_back ({ juce::jlimit (0, 127, n.pitch + r.transpose), vel, s0, juce::jmax (s0 + 0.03, s1) });
                    }
                    info.modeLabel = "Chords";
                    done = true;
                }
                else mlNote = "Chord model failed on " + info.displayName() + " (" + juce::String (err) + "), used the standard detector";
            }
            if (! done)
                info.notes = NoteTools::analyse (mono.data(), len, sr, settings, tempo.usedBpm, notesStartPpq + padSamples * ppqPerSample, r.transpose);
            std::sort (info.notes.begin(), info.notes.end(), [] (const CapturedNote& a, const CapturedNote& b) { return a.startPpq < b.startPpq; });

            if (isPitched (info.name) && ! info.notes.empty() && (r.cleanup >= 0.4f || r.rebuildInstruments))
            {
                std::vector<NoteSpan> spans;
                for (auto& n : info.notes)
                    spans.push_back ({ (n.startPpq - notesStartPpq) / ppqPerSample / sr - tempo.leadInSec,
                                       (n.endPpq - notesStartPpq) / ppqPerSample / sr - tempo.leadInSec, n.note - r.transpose });
                std::sort (spans.begin(), spans.end(), [] (const NoteSpan& a, const NoteSpan& b) { return a.startSec < b.startSec; });
                const double attack = info.name == "bass" ? 0.0 : 0.035;
                if (r.rebuildInstruments)
                {
                    // spill-free version made only of the harmonics of its own notes
                    setStage ("Rebuilding " + info.displayName() + " from its own notes...");
                    StereoStem rb = st;
                    harmonicMask (rb, spans, sr, 1.0f, cancelFlag, attack * 0.5, true, 35.0);
                    if (cancelled()) return false;
                    info.rebuiltFile = r.outputFolder.getChildFile ("Rebuilt " + baseName + ".wav");
                    writeWav (info.rebuiltFile, rb.l, rb.r, len, padSamples, sr, 24);
                }
                if (r.cleanup >= 0.4f)
                {
                    setStage ("Cleaning " + info.displayName() + " around its notes...");
                    // "other" can hold sounds the transcription misses (pads, effects): clean it more gently
                    harmonicMask (st, spans, sr, info.name == "other" ? r.cleanup * 0.5f : r.cleanup, cancelFlag, attack);
                    if (cancelled()) return false;
                }
            }
            info.midiFile = r.outputFolder.getChildFile (baseName + ".mid");
            const std::vector<NoteTools::Track> tracks { { info.displayName(), info.channel, &info.notes } };
            NoteTools::write (NoteTools::build (tracks, tempo.usedBpm, r.sigNum, r.sigDen, 0.0, basePpq), info.midiFile);
        }
        info.wavFile = r.outputFolder.getChildFile (baseName + ".wav");
        writeWav (info.wavFile, st.l, st.r, len, padSamples, sr, 24);
        return true;
    };

    for (size_t i = 0; i < stemsAudio.size(); ++i)
    {
        StemInfo info;
        info.name = juce::String (names[i]);
        info.channel = info.name == "drums" ? 10 : 1;
        if (! processStem (info, stemsAudio[i], info.displayName())) { finish(); return; }
        if (info.name == "drums") info.rebuiltFile = rebuiltDrums;
        stemsAudio[i] = {};
        result.push_back (std::move (info));

        if (result.back().name == "vocals")
            for (size_t p = 0; p < vocalParts.size(); ++p)
            {
                StemInfo vi;
                vi.name = juce::String (vocalNames[p]);
                vi.parent = "vocals";
                vi.channel = 1 + (int) p;
                if (! processStem (vi, vocalParts[p], "Vocals - " + vi.displayName())) { finish(); return; }
                vocalParts[p] = {};
                result.push_back (std::move (vi));
            }

        if (result.back().name == "drums")
            for (size_t p = 0; p < pieceInfos.size(); ++p)
            {
                auto pi = pieceInfos[p];
                pi.wavFile = r.outputFolder.getChildFile ("Drums - " + pi.displayName() + ".wav");
                writeWav (pi.wavFile, pieces[p].l, pieces[p].r, len, padSamples, sr, 24);
                if (! pi.silent)
                {
                    pi.midiFile = r.outputFolder.getChildFile ("Drums - " + pi.displayName() + ".mid");
                    const std::vector<NoteTools::Track> tracks { { pi.displayName(), 10, &pi.notes } };
                    NoteTools::write (NoteTools::build (tracks, tempo.usedBpm, r.sigNum, r.sigDen, 0.0, basePpq), pi.midiFile);
                }
                result.push_back (std::move (pi));
            }
    }

    std::stable_sort (result.begin(), result.end(), [] (const StemInfo& a, const StemInfo& b) { return stemOrder (a.name) < stemOrder (b.name); });

    const bool haveVocalParts = std::any_of (result.begin(), result.end(), [] (const StemInfo& s) { return s.isVocalPart(); });
    std::vector<NoteTools::Track> all;
    for (auto& s : result)
        if (! s.silent && ! s.isDrumPiece() && ! (haveVocalParts && s.name == "vocals")) all.push_back ({ s.displayName(), s.channel, &s.notes });
    if (! all.empty())
        NoteTools::write (NoteTools::build (all, tempo.usedBpm, r.sigNum, r.sigDen, 0.0, basePpq),
                          r.outputFolder.getChildFile ("All stems.mid"));
    warning = mlNote;
    finish();
}
