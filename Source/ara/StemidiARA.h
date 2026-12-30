// ARA2 integration: Cubase hands Stemidi the selected audio event directly (no file chooser).
// Each audio source is separated once in the background (BS-RoFormer SW 6 stems, cached on disk); the playback
// renderer then plays the event as a live mix of its stems, so the stem level knobs change what the
// event sounds like in the project immediately and can be automated.
#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>

namespace stemidi::ara
{
inline constexpr int kNumStems = 6;
inline const char* const kStemNames[kNumStems] { "Drums", "Bass", "Other", "Vocals", "Guitar", "Piano" };

struct StemCache
{
    enum State { idle = 0, analysing = 1, ready = 2, failed = 3 };
    std::atomic<int> state { idle };
    std::atomic<float> progress { 0.0f };
    std::atomic<bool> cancel { false };
    std::atomic<bool> readDone { false }; // the job has copied the audio and no longer needs the host
    std::mutex readMutex;          // held while the job reads host samples
    std::mutex sourceMutex;        // guards source (cleared when the host removes it)
    juce::ARAAudioSource* source = nullptr;
    template <typename Fn> void withSource (Fn&& fn) { const std::lock_guard<std::mutex> lg (sourceMutex); if (source != nullptr) fn (source); }
    juce::String message;          // set before state becomes ready / failed
    double sampleRate = 44100.0;   // = audio source rate
    int64_t numSamples = 0;
    // stems at the source rate, 16-bit, [stem][channel][sample]
    std::array<std::array<std::vector<int16_t>, 2>, kNumStems> data;

    float sample (int stem, int ch, int64_t pos) const noexcept
    {
        if (pos < 0 || pos >= numSamples) return 0.0f;
        return (float) data[(size_t) stem][(size_t) ch][(size_t) pos] * (1.0f / 32767.0f);
    }
};

// Per-track mix (set from the plug-in parameters every block)
struct StemMix
{
    std::array<float, kNumStems> gain { 1, 1, 1, 1, 1, 1 };
    float original = 0.0f; // 1 = original event, 0 = stems
};

class PlaybackRenderer;

class DocumentController final : public juce::ARADocumentControllerSpecialisation
{
public:
    using ARADocumentControllerSpecialisation::ARADocumentControllerSpecialisation;
    ~DocumentController() override;

    std::shared_ptr<StemCache> getCache (juce::ARAAudioSource*) const;
    juce::ReadWriteLock processLock;

    static juce::File getCacheFolder();
    static juce::File getModelFile();

protected:
    void willBeginEditing (juce::ARADocument*) override { processLock.enterWrite(); }
    void didEndEditing (juce::ARADocument*) override    { processLock.exitWrite(); }
    juce::ARAPlaybackRenderer* doCreatePlaybackRenderer() noexcept override;
    juce::ARAAudioSource* doCreateAudioSource (juce::ARADocument*, ARA::ARAAudioSourceHostRef) noexcept override;
    bool doRestoreObjectsFromStream (juce::ARAInputStream&, const juce::ARARestoreObjectsFilter*) noexcept override { return true; }
    bool doStoreObjectsToStream (juce::ARAOutputStream&, const juce::ARAStoreObjectsFilter*) noexcept override { return true; }
    bool doIsAudioSourceContentAnalysisIncomplete (const ARA::PlugIn::AudioSource*, ARA::ARAContentType) noexcept override;

private:
    struct Listener final : juce::ARAAudioSourceListener
    {
        explicit Listener (DocumentController& o) : owner (o) {}
        DocumentController& owner;
        void didEnableAudioSourceSamplesAccess (juce::ARAAudioSource* s, bool e) override  { owner.didEnableAudioSourceSamplesAccess (s, e); }
        void willEnableAudioSourceSamplesAccess (juce::ARAAudioSource* s, bool e) override { owner.willEnableAudioSourceSamplesAccess (s, e); }
        void willUpdateAudioSourceProperties (juce::ARAAudioSource* s, juce::ARAAudioSource::PropertiesPtr p) override { owner.willUpdateAudioSourceProperties (s, p); }
        void willDestroyAudioSource (juce::ARAAudioSource* s) override { owner.willDestroyAudioSource (s); }
    };
    Listener listener { *this };
    void didEnableAudioSourceSamplesAccess (juce::ARAAudioSource*, bool enable);
    void willEnableAudioSourceSamplesAccess (juce::ARAAudioSource*, bool enable);
    void willUpdateAudioSourceProperties (juce::ARAAudioSource*, juce::ARAAudioSource::PropertiesPtr);
    void willDestroyAudioSource (juce::ARAAudioSource*);
    void startAnalysis (juce::ARAAudioSource*);
    void stopAnalysis (juce::ARAAudioSource*, bool forget);

    mutable std::mutex cachesMutex;
    std::map<juce::ARAAudioSource*, std::shared_ptr<StemCache>> caches;
    juce::ThreadPool pool { 1 };
};

class PlaybackRenderer final : public juce::ARAPlaybackRenderer
{
public:
    PlaybackRenderer (ARA::PlugIn::DocumentController* dc, DocumentController& owner)
        : ARAPlaybackRenderer (dc), controller (owner) {}

    void prepareToPlay (double sampleRate, int maximumSamplesPerBlock, int numChannels,
                        juce::AudioProcessor::ProcessingPrecision, AlwaysNonRealtime) override;
    void releaseResources() override;
    bool processBlock (juce::AudioBuffer<float>& buffer, juce::AudioProcessor::Realtime realtime,
                       const juce::AudioPlayHead::PositionInfo& positionInfo) noexcept override;
    using ARAPlaybackRenderer::processBlock;

    void setMix (const StemMix& m) noexcept { const juce::SpinLock::ScopedLockType sl (mixLock); mix = m; }
    // message thread: summary of the events this track renders
    juce::String describe() const;
    float getProgress() const; // -1 = no events

private:
    DocumentController& controller;
    juce::SpinLock mixLock;
    StemMix mix, smoothMix;
    bool smoothInit = false;
    double sampleRate = 44100.0;
    int numChannels = 2, maxBlock = 512;
    juce::AudioBuffer<float> original;
    std::map<juce::ARAAudioSource*, std::unique_ptr<juce::AudioFormatReader>> readers;
};

} // namespace stemidi::ara
