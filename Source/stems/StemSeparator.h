// Background job: (download model) -> separate stems with Demucs -> write WAV stems ->
// convert every stem to MIDI with a mode suited to it -> write per-stem and combined .mid files.
#pragma once
#include <JuceHeader.h>
#include "../NoteTools.h"

struct StemInfo
{
    juce::String name;          // drums, bass, other, vocals, guitar, piano
    juce::File wavFile, midiFile;
    std::vector<CapturedNote> notes;
    int channel = 1;
    bool silent = false;
    juce::String modeLabel;

    juce::String displayName() const { return name.substring (0, 1).toUpperCase() + name.substring (1); }
};

class StemSeparator : private juce::Thread,
                      public juce::ChangeBroadcaster
{
public:
    enum class Model { FourStems = 0, SixStems = 1 };

    struct Request
    {
        juce::File audioFile;          // input audio (any format JUCE can read)
        juce::File outputFolder;       // created if needed
        Model model = Model::FourStems;
        a2m::Settings baseSettings;    // user's detection settings (threshold, sensitivity, ...)
        int transpose = 0;
        double bpm = 120.0;
        int sigNum = 4, sigDen = 4;
        double startPpq = 0.0;         // project position of the first sample (0 = bar 1)
        bool deleteInputWhenDone = false;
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
    void setStems (std::vector<StemInfo> s, juce::File folder, double bpm, int num, int den);
    juce::File getOutputFolder() const { return outputFolder; }
    juce::String getLastMessage() const { return lastMessage; }
    double getBpm() const noexcept { return resultBpm; }
    int getSigNum() const noexcept { return resultSigNum; }
    int getSigDen() const noexcept { return resultSigDen; }

    // Model files (Demucs v4 weights converted for demucs.cpp, MIT licensed)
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
    static a2m::Settings settingsForStem (const juce::String& stem, a2m::Settings base, juce::String& modeLabel);

private:
    void run() override;
    juce::String downloadModel (Model);
    void setStage (const juce::String&);

    Request req;
    std::atomic<bool> busy { false }, cancelFlag { false };
    std::atomic<float> progress { 0.0f };
    mutable juce::CriticalSection stageLock;
    juce::String stage;

    std::vector<StemInfo> stems;     // message thread
    juce::File outputFolder;
    juce::String lastMessage;
    double resultBpm = 120.0;
    int resultSigNum = 4, resultSigDen = 4;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    juce::AudioFormatManager formats;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StemSeparator)
};
