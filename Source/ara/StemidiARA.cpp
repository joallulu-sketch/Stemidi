#include "StemidiARA.h"
#include "../stems/Demucs.h"
#include "../stems/StemSeparator.h"
#include "../stems/RoFormer.h"
#include "../ml/MlModels.h"

namespace stemidi::ara
{
namespace
{
constexpr int kCacheVersion = 2;

juce::String cacheKey (const juce::ARAAudioSource* src)
{
    juce::String id (src->getPersistentID());
    id << "|" << (juce::int64) src->getSampleCount() << "|" << src->getSampleRate() << "|" << src->getChannelCount() << "|v" << kCacheVersion;
    return juce::String::toHexString ((juce::int64) id.hashCode64());
}

int16_t toI16 (float v) noexcept { return (int16_t) juce::jlimit (-32767, 32767, (int) std::lrint (v * 32767.0f)); }

std::vector<float> resample (const std::vector<float>& in, double fromRate, double toRate, size_t outLen)
{
    std::vector<float> out (outLen, 0.0f);
    if (fromRate == toRate) { std::copy_n (in.begin(), std::min (in.size(), outLen), out.begin()); return out; }
    juce::LagrangeInterpolator interp;
    std::vector<float> padded (in);
    padded.resize (in.size() + 64, 0.0f);
    interp.process (fromRate / toRate, padded.data(), out.data(), (int) outLen, (int) padded.size(), 0);
    return out;
}

bool loadCache (const juce::File& f, StemCache& c)
{
    juce::FileInputStream in (f);
    if (! in.openedOk() || in.readInt() != 0x53544d43 || in.readInt() != kCacheVersion) return false;
    const auto n = in.readInt64();
    if (n != c.numSamples) return false;
    for (auto& stem : c.data)
        for (auto& ch : stem)
        {
            ch.resize ((size_t) n);
            if (in.read (ch.data(), (int) (n * 2)) != (int) (n * 2)) return false;
        }
    return true;
}

void saveCache (const juce::File& f, const StemCache& c)
{
    f.getParentDirectory().createDirectory();
    const auto tmp = f.getSiblingFile (f.getFileName() + ".part");
    {
        juce::FileOutputStream out (tmp);
        if (! out.openedOk()) return;
        out.setPosition (0); out.truncate();
        out.writeInt (0x53544d43); out.writeInt (kCacheVersion); out.writeInt64 (c.numSamples);
        for (auto& stem : c.data)
            for (auto& ch : stem)
                out.write (ch.data(), ch.size() * 2);
    }
    tmp.moveFileTo (f);
}

juce::String download (const juce::URL& url, const juce::File& dest, juce::int64 expected, const std::atomic<bool>& cancel)
{
    dest.getParentDirectory().createDirectory();
    auto stream = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (15000));
    if (stream == nullptr) return "Could not download the separation model. Check the internet connection.";
    const auto part = dest.getSiblingFile (dest.getFileName() + ".part");
    {
        juce::FileOutputStream out (part);
        out.setPosition (0); out.truncate();
        juce::HeapBlock<char> buf (1 << 16);
        while (! stream->isExhausted())
        {
            if (cancel) return "cancelled";
            const auto got = stream->read (buf, 1 << 16);
            if (got <= 0) break;
            out.write (buf, (size_t) got);
        }
    }
    if (part.getSize() != expected) { part.deleteFile(); return "The separation model download was incomplete."; }
    return part.moveFileTo (dest) ? juce::String() : "Could not save the separation model.";
}
} // namespace

//==============================================================================
juce::File DocumentController::getCacheFolder()
{
    return juce::File::getSpecialLocation (juce::File::tempDirectory).getParentDirectory()
        .getChildFile ("Stemidi").getChildFile ("ARA cache");
}

juce::File DocumentController::getModelFile() { return StemSeparator::getModelFolder().getChildFile (a2m::stems::roformer::kFileName); }

DocumentController::~DocumentController()
{
    {
        const std::lock_guard<std::mutex> lg (cachesMutex);
        for (auto& [src, c] : caches) c->cancel = true;
    }
    pool.removeAllJobs (true, 60000);
}

std::shared_ptr<StemCache> DocumentController::getCache (juce::ARAAudioSource* src) const
{
    const std::lock_guard<std::mutex> lg (cachesMutex);
    const auto it = caches.find (src);
    return it != caches.end() ? it->second : nullptr;
}

juce::ARAPlaybackRenderer* DocumentController::doCreatePlaybackRenderer() noexcept
{
    return new PlaybackRenderer (getDocumentController(), *this);
}

juce::ARAAudioSource* DocumentController::doCreateAudioSource (juce::ARADocument* doc, ARA::ARAAudioSourceHostRef ref) noexcept
{
    auto* src = new juce::ARAAudioSource (doc, ref);
    src->addListener (&listener);
    return src;
}

bool DocumentController::doIsAudioSourceContentAnalysisIncomplete (const ARA::PlugIn::AudioSource* s, ARA::ARAContentType) noexcept
{
    const auto c = getCache (const_cast<juce::ARAAudioSource*> (static_cast<const juce::ARAAudioSource*> (s)));
    return c == nullptr || c->state.load() != StemCache::ready;
}

void DocumentController::didEnableAudioSourceSamplesAccess (juce::ARAAudioSource* src, bool enable)
{
    if (enable) startAnalysis (src);
}

void DocumentController::willEnableAudioSourceSamplesAccess (juce::ARAAudioSource* src, bool enable)
{
    if (enable) return;
    // Hosts withdraw access during ordinary edits. Once the audio is copied the separation can carry on.
    if (const auto c = getCache (src); c != nullptr && c->readDone.load()) return;
    stopAnalysis (src, false);
}

void DocumentController::willUpdateAudioSourceProperties (juce::ARAAudioSource* src, juce::ARAAudioSource::PropertiesPtr p)
{
    if (p->sampleCount != src->getSampleCount() || p->sampleRate != src->getSampleRate() || p->channelCount != src->getChannelCount())
        stopAnalysis (src, true);
}

void DocumentController::willDestroyAudioSource (juce::ARAAudioSource* src)
{
    stopAnalysis (src, true);
    src->removeListener (&listener);
}

void DocumentController::stopAnalysis (juce::ARAAudioSource* src, bool forget)
{
    auto c = getCache (src);
    if (c == nullptr) return;
    if (c->state.load() == StemCache::analysing)
    {
        c->cancel = true;
        const std::lock_guard<std::mutex> wait (c->readMutex); // job has finished with the host reader
    }
    { const std::lock_guard<std::mutex> lg (c->sourceMutex); c->source = nullptr; }
    if (forget || c->state.load() != StemCache::ready)
    {
        const std::lock_guard<std::mutex> lg (cachesMutex);
        caches.erase (src);
    }
}

void DocumentController::startAnalysis (juce::ARAAudioSource* src)
{
    if (auto existing = getCache (src))
        if (existing->state.load() == StemCache::ready || existing->state.load() == StemCache::analysing)
            return;

    auto cache = std::make_shared<StemCache>();
    cache->sampleRate = src->getSampleRate();
    cache->numSamples = src->getSampleCount();
    cache->state = StemCache::analysing;
    cache->source = src;
    {
        const std::lock_guard<std::mutex> lg (cachesMutex);
        caches[src] = cache;
    }
    // The host reader must be created in an audio-source management call (this one); it is
    // only used by the job while readMutex is held and released before the job returns.
    auto reader = std::make_shared<ARA::PlugIn::HostAudioReader> (src);
    const auto channels = juce::jmax (1, src->getChannelCount());
    const auto cacheFile = getCacheFolder().getChildFile (cacheKey (src) + ".stems");
    src->notifyAnalysisProgressStarted();

    pool.addJob ([cache, reader, channels, cacheFile]() mutable
    {
        auto fail = [&] (const juce::String& why)
        {
            cache->message = why;
            cache->state = why == "cancelled" ? StemCache::idle : StemCache::failed;
            if (why != "cancelled") cache->withSource ([] (auto* s) { s->notifyAnalysisProgressCompleted(); });
        };
        const auto n = (size_t) cache->numSamples;
        std::vector<float> l (n), r (n);
        {
            std::unique_lock<std::mutex> lock (cache->readMutex);
            constexpr int chunk = 1 << 16;
            std::vector<std::vector<float>> tmp ((size_t) channels, std::vector<float> (chunk));
            std::vector<void*> ptrs;
            for (auto& t : tmp) ptrs.push_back (t.data());
            for (size_t pos = 0; pos < n; pos += chunk)
            {
                if (cache->cancel) { reader.reset(); lock.unlock(); fail ("cancelled"); return; }
                const auto len = (int) std::min<size_t> (chunk, n - pos);
                if (! reader->readAudioSamples ((ARA::ARASamplePosition) pos, len, ptrs.data()))
                {
                    reader.reset(); lock.unlock(); fail ("Cubase could not provide the event's audio."); return;
                }
                for (int i = 0; i < len; ++i)
                {
                    l[pos + (size_t) i] = tmp[0][(size_t) i];
                    r[pos + (size_t) i] = tmp[(size_t) (channels > 1 ? 1 : 0)][(size_t) i];
                }
            }
            reader.reset();
            cache->readDone = true;
        }

        if (loadCache (cacheFile, *cache))
        {
            cache->message = "Stems ready (cached)";
            cache->progress = 1.0f;
            cache->state = StemCache::ready;
            cache->withSource ([] (auto* s) { s->notifyAnalysisProgressCompleted(); });
            return;
        }

        const double sr = cache->sampleRate, dr = a2m::stems::kDemucsSampleRate;
        const auto n44 = (size_t) std::ceil ((double) n * dr / sr);
        const auto l44 = resample (l, sr, dr, n44), r44 = resample (r, sr, dr, n44);
        l = {}; r = {};
        a2m::stems::SeparationOutput out;
        auto report = [cache] (float p) { cache->progress = p * 0.97f; cache->withSource ([p] (auto* s) { s->notifyAnalysisProgressUpdated (p * 0.97f); }); };
        auto fetch = [cache] (const a2m::ml::Download& d, const juce::File& dest)
        {
            cache->message = "Downloading the " + d.label + "...";
            return download (d.url, dest, d.bytes, cache->cancel);
        };
        std::string err;
        if (a2m::ml::Models::runtimeSupported())
        {
            if (auto e = a2m::ml::Models::prepare (false, fetch); e.isNotEmpty()) { fail (e); return; }
            const auto model = DocumentController::getModelFile();
            if (model.getSize() != a2m::stems::roformer::kFileBytes)
                if (auto e = fetch ({ "BS-RoFormer separation model", juce::URL (a2m::stems::roformer::kUrl), a2m::stems::roformer::kFileBytes }, model); e.isNotEmpty()) { fail (e); return; }
            cache->message = "Separating 6 stems (BS-RoFormer)...";
            err = a2m::stems::roformer::separate (model, l44.data(), r44.data(), (int) n44, StemSeparator::threadsFor (2), 2,
                                                  cache->cancel, report, out);
        }
        else
        {
            // Intel Macs: Demucs v4 (4 stems; guitar and piano stay silent)
            const auto model = StemSeparator::getModelFile (StemSeparator::Model::FourStems);
            if (! StemSeparator::isModelInstalled (StemSeparator::Model::FourStems))
                if (auto e = fetch ({ "separation model", StemSeparator::getModelUrl (StemSeparator::Model::FourStems), StemSeparator::getModelBytes (StemSeparator::Model::FourStems) }, model); e.isNotEmpty()) { fail (e); return; }
            cache->message = "Separating 4 stems (Demucs)...";
            err = a2m::stems::separate (model.getFullPathName().toStdString(), l44.data(), r44.data(), (int) n44,
                                        StemSeparator::threadsFor (2), cache->cancel, report, out);
        }
        if (err.size() > 0) { fail (juce::String (err)); return; }

        for (int s = 0; s < kNumStems; ++s)
        {
            int index = -1;
            for (size_t k = 0; k < out.names.size(); ++k)
                if (juce::String (out.names[k]).equalsIgnoreCase (kStemNames[s])) index = (int) k;
            auto& stemData = cache->data[(size_t) s];
            if (index < 0) { for (auto& ch : stemData) ch.assign (n, 0); continue; }
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto back = resample (ch == 0 ? out.left[(size_t) index] : out.right[(size_t) index], dr, sr, n);
                auto& dst = cache->data[(size_t) s][(size_t) ch];
                dst.resize (n);
                for (size_t i = 0; i < n; ++i) dst[i] = toI16 (back[i]);
            }
        }
        saveCache (cacheFile, *cache);
        cache->message = "Stems ready";
        cache->progress = 1.0f;
        cache->state = StemCache::ready;
        cache->withSource ([] (auto* s) { s->notifyAnalysisProgressCompleted(); });
    });
}

//==============================================================================
void PlaybackRenderer::prepareToPlay (double rate, int maximumSamplesPerBlock, int channels,
                                      juce::AudioProcessor::ProcessingPrecision, AlwaysNonRealtime)
{
    sampleRate = rate;
    maxBlock = maximumSamplesPerBlock;
    numChannels = channels;
    smoothInit = false;
    for (auto* region : getPlaybackRegions())
    {
        auto* src = region->getAudioModification()->getAudioSource();
        if (readers.find (src) == readers.end())
            readers[src] = std::make_unique<juce::ARAAudioSourceReader> (src);
    }
}

void PlaybackRenderer::releaseResources() { readers.clear(); }

bool PlaybackRenderer::processBlock (juce::AudioBuffer<float>& buffer, juce::AudioProcessor::Realtime,
                                     const juce::AudioPlayHead::PositionInfo& pos) noexcept
{
    const int n = buffer.getNumSamples();
    buffer.clear();
    const juce::ScopedTryReadLock lock (controller.processLock);
    if (! lock.isLocked() || ! pos.getIsPlaying()) return true;

    StemMix target;
    { const juce::SpinLock::ScopedLockType sl (mixLock); target = mix; }
    if (! smoothInit) { smoothMix = target; smoothInit = true; }
    const auto from = smoothMix;
    smoothMix = target;

    const auto blockStart = pos.getTimeInSamples().orFallback (0);
    const auto blockRange = juce::Range<juce::int64>::withStartAndLength (blockStart, n);
    const int outCh = buffer.getNumChannels();

    for (auto* region : getPlaybackRegions())
    {
        const auto songRange = region->getSampleRange (sampleRate, juce::ARAPlaybackRegion::IncludeHeadAndTail::no);
        const auto render = blockRange.getIntersectionWith (songRange);
        if (render.isEmpty()) continue;
        auto* src = region->getAudioModification()->getAudioSource();
        const auto cache = controller.getCache (src);
        const bool stemsReady = cache != nullptr && cache->state.load (std::memory_order_acquire) == StemCache::ready;

        const double playStart = region->getStartInPlaybackTime(), modStart = region->getStartInAudioModificationTime();
        const double playDur = region->getDurationInPlaybackTime(), modDur = region->getDurationInAudioModificationTime();
        const double stretch = playDur > 0.0 ? modDur / playDur : 1.0;
        const double srcRate = src->getSampleRate();
        const int offset = (int) (render.getStart() - blockStart);
        const int len = (int) render.getLength();

        // original audio, used while analysing (and for the "Original" blend)
        bool haveOriginal = false;
        if (! stemsReady || target.original > 0.0f || from.original > 0.0f)
        {
            const auto it = readers.find (src);
            if (it != readers.end() && srcRate == sampleRate && stretch == 1.0)
            {
                original.setSize (juce::jmax (2, outCh), juce::jmax (len, maxBlock), false, false, true);
                const auto srcStart = (juce::int64) std::llround ((((double) render.getStart() / sampleRate) - playStart + modStart) * srcRate);
                haveOriginal = it->second->read (&original, 0, len, srcStart, true, true);
                if (it->second->numChannels == 1) original.copyFrom (1, 0, original, 0, 0, len);
            }
        }

        for (int i = 0; i < len; ++i)
        {
            const float t = n > 1 ? (float) (offset + i) / (float) (n - 1) : 1.0f;
            const double songSec = (double) (render.getStart() + i) / sampleRate;
            const double srcPos = ((songSec - playStart) * stretch + modStart) * srcRate;
            float outL = 0.0f, outR = 0.0f;
            if (stemsReady)
            {
                const auto p0 = (int64_t) std::floor (srcPos);
                const float frac = (float) (srcPos - (double) p0);
                for (int s = 0; s < kNumStems; ++s)
                {
                    const float g = from.gain[(size_t) s] + (target.gain[(size_t) s] - from.gain[(size_t) s]) * t;
                    if (g == 0.0f) continue;
                    const float a = cache->sample (s, 0, p0), b = cache->sample (s, 0, p0 + 1);
                    const float c = cache->sample (s, 1, p0), d = cache->sample (s, 1, p0 + 1);
                    outL += g * (a + (b - a) * frac);
                    outR += g * (c + (d - c) * frac);
                }
                const float o = from.original + (target.original - from.original) * t;
                if (haveOriginal && o > 0.0f)
                {
                    outL = outL * (1.0f - o) + o * original.getSample (0, i);
                    outR = outR * (1.0f - o) + o * original.getSample (1, i);
                }
            }
            else if (haveOriginal)
            {
                outL = original.getSample (0, i);
                outR = original.getSample (1, i);
            }
            if (outCh == 1) buffer.addSample (0, offset + i, 0.5f * (outL + outR));
            else { buffer.addSample (0, offset + i, outL); buffer.addSample (1, offset + i, outR); }
        }
    }
    return true;
}

juce::String PlaybackRenderer::describe() const
{
    const auto regions = getPlaybackRegions();
    if (regions.empty()) return "No audio event uses Stemidi on this track yet.";
    int ready = 0, busy = 0, failed = 0;
    juce::String note;
    std::set<juce::ARAAudioSource*> seen;
    for (auto* region : regions)
    {
        auto* src = region->getAudioModification()->getAudioSource();
        if (! seen.insert (src).second) continue;
        const auto c = controller.getCache (src);
        const int st = c ? c->state.load() : StemCache::idle;
        if (st == StemCache::ready) ++ready;
        else if (st == StemCache::failed) { ++failed; note = c->message; }
        else ++busy;
    }
    juce::String s;
    s << (int) seen.size() << (seen.size() == 1 ? " event" : " events") << ": " << ready << " ready";
    if (busy > 0) s << ", " << busy << " separating (" << juce::roundToInt (getProgress() * 100.0f) << "%)";
    if (failed > 0) s << ", " << failed << " failed: " << note;
    return s;
}

float PlaybackRenderer::getProgress() const
{
    const auto regions = getPlaybackRegions();
    if (regions.empty()) return -1.0f;
    float sum = 0.0f; int count = 0;
    for (auto* region : regions)
        if (const auto c = controller.getCache (region->getAudioModification()->getAudioSource()))
        {
            sum += c->state.load() == StemCache::ready ? 1.0f : c->progress.load();
            ++count;
        }
    return count > 0 ? sum / (float) count : 0.0f;
}

} // namespace stemidi::ara

const ARA::ARAFactory* JUCE_CALLTYPE createARAFactory()
{
    return juce::ARADocumentControllerSpecialisation::createARAFactory<stemidi::ara::DocumentController>();
}
