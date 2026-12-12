// Background job: (download models) -> detect tempo -> separate stems with Demucs -> clean up spill ->
// split drums into pieces -> convert every stem to MIDI -> rebuild drums from their cleanest hits ->
// write WAV + MIDI files.
#pragma once
#include <JuceHeader.h>
#include "../NoteTools.h"
#include "../dsp/Tempo.h"

struct StemInfo
{
    juce::String name;          // vocals, lead vocals, harmonies, ad-libs, drums, kick, snare, toms, cymbals, bass, guitar, piano, other
    juce::String parent;        // "drums" for drum pieces, "vocals" for lead / harmonies / ad-libs
    juce::File wavFile, midiFile, rebuiltFile;
    std::vector<CapturedNote> notes;
    int channel = 1;
    bool silent = false;
    juce::String modeLabel;

    juce::String displayName() const { return name.substring (0, 1).toUpperCase() + name.substring (1); }
    bool isDrumPiece() const { return parent == "drums"; }
    bool isVocalPart() const { return parent == "vocals"; }
    bool isPart() const { return parent.isNotEmpty(); }
};

struct TempoInfo
{
    bool detected = false;      // a tempo was found in the audio
    bool songTempoUsed = false; // MIDI uses the detected tempo (otherwise the Cubase project tempo)
    double songBpm = 0.0;       // detected
    double usedBpm = 120.0;     // tempo of the written MIDI
    double downbeatSec = 0.0;   // first downbeat in the original audio
    double leadInSec = 0.0;     // silence added before the stems so the downbeat lands on a bar line
    double confidence = 0.0;
};

class StemSeparator : private juce::Thread,
                      public juce::ChangeBroadcaster
{
public:
    enum class Model { FourStems = 0, SixStems = 1, DrumPieces = 2 };

    struct Request
    {
        juce::File audioFile;          // input audio (any format JUCE can read)
        juce::File outputFolder;       // created if needed
        Model model = Model::FourStems;
        a2m::Settings baseSettings;    // user's detection settings (threshold, sensitivity, ...)
        int transpose = 0;
        double bpm = 120.0;            // Cubase project tempo
        int sigNum = 4, sigDen = 4;
        double startPpq = 0.0;         // project position of the first sample (0 = bar 1)
        bool deleteInputWhenDone = false;

        bool useSongTempo = true;      // detect the song's tempo and write MIDI in it
        bool alignToGrid = true;       // add a lead-in so the first downbeat lands on a bar line
        double tempoOverrideBpm = 0.0; // > 0: use this tempo instead of detecting
        double downbeatOverrideSec = -1.0;
        bool splitDrums = true;        // kick / snare / toms / cymbals
        float cleanup = 0.6f;          // 0 = off, 1 = strongest spill removal
        int cpuUse = 1;                // 0 = light (2 cores), 1 = balanced (half the cores), 2 = fastest
        bool rebuildDrums = true;      // re-trigger the cleanest real hits (spill-free drum pieces)
        bool splitVocals = true;       // lead vocals / harmonies / ad-libs (UVR Karaoke 2 model)
        bool chordModel = true;        // Basic Pitch for chords (piano, guitar, other, harmonies)
        bool rebuildInstruments = false; // extra "Rebuilt <stem>.wav" made only of its own notes' harmonics (small gain, costs time)
    };

    StemSeparator();
    ~StemSeparator() override;

    // Message thread
    juce::String start (const Request&); // empty string = started
    void cancel();
    bool isBusy() const noexcept { return busy.load(); }
    float getProgress() const noexcept { return progress.load(); }
    juce::String getStage() const;
    const std::vector<StemInfo>& getStems() const noexcept { return stems; }
    void setStems (std::vector<StemInfo> s, juce::File folder, double bpm, int num, int den, TempoInfo t, Request last);
    void setRebuiltFile (int index, const juce::File& f) { if (index >= 0 && index < (int) stems.size()) { stems[(size_t) index].rebuiltFile = f; sendChangeMessage(); } }
    juce::File getOutputFolder() const { return outputFolder; }
    juce::String getLastMessage() const { return lastMessage; }
    double getBpm() const noexcept { return resultBpm; }
    int getSigNum() const noexcept { return resultSigNum; }
    int getSigDen() const noexcept { return resultSigDen; }
    const TempoInfo& getTempo() const noexcept { return tempoInfo; }
    const Request& getLastRequest() const noexcept { return lastRequest; }
    bool hasLastRequest() const noexcept { return lastRequest.audioFile != juce::File(); }

    // Model files (Demucs v4 weights converted for demucs.cpp, MIT; DrumSep by I. Goyeneche, MIT)
    static juce::File getModelFolder();
    static juce::String getModelFileName (Model);
    static juce::File getModelFile (Model m) { return getModelFolder().getChildFile (getModelFileName (m)); }
    static juce::URL getModelUrl (Model);
    static juce::int64 getModelBytes (Model);
    static bool isModelInstalled (Model);
    static bool isModelFileName (const juce::File&);
    static juce::String installModelFile (const juce::File& source); // empty = ok
    static juce::StringArray modelNames() { return { "4 stems: drums, bass, vocals, other (best quality)",
                                                     "6 stems: + guitar, piano" }; }

    // Detection settings used for each stem
    static int threadsFor (int cpuUse)
    {
        const int cores = juce::SystemStats::getNumCpus();
        if (cpuUse <= 0) return juce::jlimit (1, 2, cores - 1);
        if (cpuUse == 1) return juce::jlimit (1, 8, cores / 2);
        return juce::jlimit (1, 8, cores - 1);
    }
    static a2m::Settings settingsForStem (const juce::String& stem, a2m::Settings base, juce::String& modeLabel);

private:
    void run() override;
    juce::String downloadModel (Model);
    juce::String downloadFile (const juce::URL&, juce::int64 expected, const juce::File& dest, const juce::String& label);
    void setStage (const juce::String&);

    Request req, lastRequest;
    std::atomic<bool> busy { false }, cancelFlag { false };
    std::atomic<float> progress { 0.0f };
    mutable juce::CriticalSection stageLock;
    juce::String stage;

    std::vector<StemInfo> stems;     // message thread
    juce::File outputFolder;
    juce::String lastMessage;
    double resultBpm = 120.0;
    int resultSigNum = 4, resultSigDen = 4;
    TempoInfo tempoInfo;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    juce::AudioFormatManager formats;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StemSeparator)
};
