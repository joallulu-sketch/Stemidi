#include "StemSeparator.h"
#include "Demucs.h"

namespace
{
constexpr const char* kModelBaseUrl = "https://huggingface.co/datasets/Retrobear/demucs.cpp/resolve/main/";
constexpr double kMaxSeconds = 20.0 * 60.0;

int stemOrder (const juce::String& n)
{
    static const juce::StringArray order { "vocals", "drums", "bass", "guitar", "piano", "other" };
    const int i = order.indexOf (n);
    return i < 0 ? 99 : i;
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
    return m == Model::SixStems ? "ggml-model-htdemucs-6s-f16.bin" : "ggml-model-htdemucs-4s-f16.bin";
}

juce::URL StemSeparator::getModelUrl (Model m) { return juce::URL (juce::String (kModelBaseUrl) + getModelFileName (m)); }

juce::int64 StemSeparator::getModelBytes (Model m) { return m == Model::SixStems ? 54855129 : 83994361; }

bool StemSeparator::isModelInstalled (Model m)
{
    const auto f = getModelFile (m);
    return f.existsAsFile() && f.getSize() == getModelBytes (m);
}

bool StemSeparator::isModelFileName (const juce::File& f)
{
    return f.getFileName() == getModelFileName (Model::FourStems) || f.getFileName() == getModelFileName (Model::SixStems);
}

juce::String StemSeparator::installModelFile (const juce::File& source)
{
    if (! isModelFileName (source)) return "Not a supported model file: " + source.getFileName();
    const auto m = source.getFileName() == getModelFileName (Model::SixStems) ? Model::SixStems : Model::FourStems;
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
    else if (stem == "vocals") { s.mode = a2m::Mode::Mono; s.lowNote = 36; s.highNote = 91; modeLabel = "Mono"; }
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

void StemSeparator::setStems (std::vector<StemInfo> s, juce::File folder, double bpm, int num, int den)
{
    stems = std::move (s);
    outputFolder = folder;
    resultBpm = bpm; resultSigNum = num; resultSigDen = den;
}

juce::String StemSeparator::downloadModel (Model m)
{
    const auto dest = getModelFile (m);
    getModelFolder().createDirectory();
    const auto part = dest.withFileExtension ("part");
    part.deleteFile();
    const auto expected = getModelBytes (m);
    const auto mb = juce::String ((double) expected / 1.0e6, 0);
    setStage ("Downloading the separation model (" + mb + " MB, one time only)...");

    auto stream = getModelUrl (m).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                         .withConnectionTimeoutMs (20000)
                                                         .withNumRedirectsToFollow (10));
    if (stream == nullptr)
        return "Could not download the separation model. Download " + getModelUrl (m).toString (false)
               + " and drop the file onto the plug-in window (or copy it to " + getModelFolder().getFullPathName() + ").";
    {
        juce::FileOutputStream os (part);
        if (! os.openedOk()) return "Cannot write to " + part.getFullPathName();
        juce::HeapBlock<char> buf (1 << 16);
        juce::int64 total = 0;
        for (;;)
        {
            if (cancelFlag.load() || threadShouldExit()) { os.flush(); break; }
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
        return "The model download was incomplete. Check your internet connection and try again, or download "
               + getModelUrl (m).toString (false) + " manually and drop it onto the plug-in window.";
    }
    dest.deleteFile();
    return part.moveFileTo (dest) ? juce::String() : "Could not save the model to " + dest.getFullPathName();
}

void StemSeparator::run()
{
    juce::String error;
    std::vector<StemInfo> result;
    const auto r = req;

    auto finish = [this, &error, &result, &r]
    {
        if (r.deleteInputWhenDone) r.audioFile.deleteFile();
        auto aliveFlag = alive;
        const auto msg = error.isEmpty() ? juce::String() : error;
        juce::MessageManager::callAsync ([this, aliveFlag, msg, res = std::move (result), r]() mutable
        {
            if (! *aliveFlag) return;
            if (msg.isEmpty())
            {
                int notes = 0, used = 0;
                for (auto& s : res) if (! s.silent) { notes += (int) s.notes.size(); ++used; }
                setStems (std::move (res), r.outputFolder, r.bpm, r.sigNum, r.sigDen);
                lastMessage = juce::String (used) + " stems separated, " + juce::String (notes) + " MIDI notes. Saved in "
                              + r.outputFolder.getFullPathName();
            }
            else lastMessage = msg == "cancelled" ? juce::String ("Stem separation cancelled.") : "Stem separation failed: " + msg;
            busy = false;
            progress = 0.0f;
            setStage ({});
            sendSynchronousChangeMessage();
        });
    };

    // 1. model
    if (! isModelInstalled (r.model))
    {
        error = downloadModel (r.model);
        if (error.isNotEmpty()) { finish(); return; }
    }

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
    std::vector<float> left ((size_t) len), right ((size_t) len);
    if (std::abs (ratio - 1.0) < 1.0e-9)
    {
        std::copy_n (src.getReadPointer (0), len, left.data());
        std::copy_n (src.getReadPointer (1), len, right.data());
    }
    else
    {
        juce::LagrangeInterpolator li, ri; // ~2 samples latency; source content above 20 kHz is irrelevant here
        li.process (ratio, src.getReadPointer (0), left.data(), len);
        ri.process (ratio, src.getReadPointer (1), right.data(), len);
    }
    src.setSize (1, 1);

    // 3. separate
    setStage ("Separating stems (this can take a few minutes)...");
    const int threads = juce::jlimit (1, 8, juce::SystemStats::getNumCpus() - 1);
    a2m::stems::SeparationOutput out;
    const auto err = a2m::stems::separate (getModelFile (r.model).getFullPathName().toStdString(),
                                           left.data(), right.data(), len, threads, cancelFlag,
                                           [this] (float p) { progress = p; }, out);
    left = {}; right = {};
    if (! err.empty()) { error = juce::String (err); finish(); return; }

    // 4. write stems + convert to MIDI
    r.outputFolder.createDirectory();
    const double barLen = r.sigNum * 4.0 / juce::jmax (1, r.sigDen);
    const double basePpq = std::floor (r.startPpq / barLen + 1.0e-9) * barLen;
    std::vector<float> mono ((size_t) len);
    juce::WavAudioFormat wav;

    for (size_t s = 0; s < out.names.size(); ++s)
    {
        if (cancelFlag.load()) { error = "cancelled"; finish(); return; }
        StemInfo info;
        info.name = juce::String (out.names[s]);
        info.channel = info.name == "drums" ? 10 : 1;
        setStage ("Converting " + info.displayName() + " to MIDI...");
        progress = (float) s / (float) out.names.size();

        float peak = 0.0f;
        double energy = 0.0;
        for (int i = 0; i < len; ++i)
        {
            const float lv = out.left[s][(size_t) i], rv = out.right[s][(size_t) i];
            mono[(size_t) i] = 0.5f * (lv + rv);
            peak = juce::jmax (peak, std::abs (lv), std::abs (rv));
            energy += (double) mono[(size_t) i] * mono[(size_t) i];
        }
        const double rmsDb = juce::Decibels::gainToDecibels (std::sqrt (energy / juce::jmax (1, len)), -120.0);
        info.silent = juce::Decibels::gainToDecibels (peak, -120.0f) < -40.0f || rmsDb < -65.0;

        info.wavFile = r.outputFolder.getChildFile (info.displayName() + ".wav");
        info.wavFile.deleteFile();
        if (auto os = info.wavFile.createOutputStream())
        {
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
            if (w != nullptr)
            {
                os.release();
                const float* chans[] = { out.left[s].data(), out.right[s].data() };
                w->writeFromFloatArrays (chans, 2, len);
            }
        }

        if (! info.silent)
        {
            const auto settings = settingsForStem (info.name, r.baseSettings, info.modeLabel);
            info.notes = NoteTools::analyse (mono.data(), len, sr, settings, r.bpm, r.startPpq, r.transpose);
            info.midiFile = r.outputFolder.getChildFile (info.displayName() + ".mid");
            const std::vector<NoteTools::Track> tracks { { info.displayName(), info.channel, &info.notes } };
            NoteTools::write (NoteTools::build (tracks, r.bpm, r.sigNum, r.sigDen, 0.0, basePpq), info.midiFile);
        }
        out.left[s] = {}; out.right[s] = {};
        result.push_back (std::move (info));
    }

    std::stable_sort (result.begin(), result.end(), [] (const StemInfo& a, const StemInfo& b) { return stemOrder (a.name) < stemOrder (b.name); });

    std::vector<NoteTools::Track> all;
    for (auto& s : result)
        if (! s.silent) all.push_back ({ s.displayName(), s.channel, &s.notes });
    if (! all.empty())
        NoteTools::write (NoteTools::build (all, r.bpm, r.sigNum, r.sigDen, 0.0, basePpq),
                          r.outputFolder.getChildFile ("All stems.mid"));
    finish();
}
