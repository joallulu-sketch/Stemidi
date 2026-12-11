#pragma once
#include <JuceHeader.h>
#include "dsp/Analyzer.h"
#include "NoteTools.h"
#include "InstrumentHost.h"
#include "stems/StemSeparator.h"

class AudioToMidiProcessor : public juce::AudioProcessor,
                             private juce::ChangeListener
{
public:
    AudioToMidiProcessor();
    ~AudioToMidiProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    juce::AudioProcessorValueTreeState apvts;
    InstrumentHost host;
    juce::MidiKeyboardState keyboardState; // live display of generated notes

    // Capture (message thread API)
    void drainCapture();                         // pull pending events from the audio thread
    const std::vector<CapturedNote>& getCapturedNotes() const noexcept { return captured; }
    void clearCapture();
    void setCapturedNotes (std::vector<CapturedNote> notes) { captured = std::move (notes); }
    juce::MidiFile buildMidiFile (bool relativeToFirstBar) const;
    juce::File writeMidiFile (const juce::File& dest, bool relativeToFirstBar) const;
    double getHostBpm() const noexcept { return lastBpm.load(); }
    double getHostTimeSigNum() const noexcept { return lastSigNum.load(); }
    double getHostTimeSigDen() const noexcept { return lastSigDen.load(); }
    bool isHostPlaying() const noexcept { return lastPlaying.load(); }

    // Offline analysis of an audio file (message thread, runs in a background thread)
    void analyseFile (const juce::File& file, std::function<void (juce::String)> onDone);
    bool isAnalysingFile() const noexcept { return fileJobRunning.load(); }

    // Stem separation
    StemSeparator stems;
    a2m::Settings getDetectionSettings() const { return readSettings(); }
    int getTranspose() const;
    double getQuantizeGrid() const;
    struct StemOptions
    {
        bool useSongTempo = true, alignToGrid = true, splitDrums = true, rebuildDrums = true;
        float cleanup = 0.6f;
        int cpuUse = 1;
    };
    StemOptions stemOptions;                                                          // message thread
    juce::String separateFile (const juce::File& file, StemSeparator::Model model);   // message thread
    // Runs the last separation again with the current options (uses the cached stems: seconds, not minutes).
    // Plays a stem's MIDI through a copy of the instrument loaded in panel 2 (same preset / kit) and writes
    // "Rebuilt <Stem> (<Instrument>).wav" next to the stem, on the same timeline. Message thread.
    juce::String renderStemWithInstrument (int stemIndex);
    bool isRendering() const noexcept { return rendering.load(); }
    juce::String getRenderStatus() const { const juce::ScopedLock sl (renderLock); return renderStatus; }
    juce::String reprocessStems (double tempoOverrideBpm = 0.0, double downbeatOverrideSec = -1.0);
    juce::String separateRecordedAudio (StemSeparator::Model model);                  // message thread

    // Records the track's audio while "Capture" is on and Cubase plays, for stem separation.
    void setRecordAudioForStems (bool shouldRecord);   // message thread (allocates)
    bool isRecordingAudioForStems() const noexcept { return stemRecArmed.load(); }
    double getRecordedAudioSeconds() const noexcept { return stemRecSr > 0.0 ? stemRecLen.load() / stemRecSr : 0.0; }
    void clearRecordedAudio();
    static juce::File getStemsRootFolder();

    static juce::StringArray modeNames() { return { "Mono (melody / bass / vocal)", "Poly (chords)", "Drums" }; }
    static juce::StringArray quantizeNames() { return { "Off", "1/4", "1/8", "1/16", "1/32", "1/8 T", "1/16 T" }; }
    static double quantizeGrid (int index); // in quarter notes, 0 = off

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    a2m::Settings readSettings() const;

    a2m::Analyzer analyzer;
    std::vector<a2m::NoteEvent> pending, scratchEvents;
    std::array<int, 128> playedFor {}; // detected note -> note actually played (after transpose)

    // dry delay line to align the original signal with the generated instrument
    juce::AudioBuffer<float> dryDelay;
    int dryWrite = 0, latencySamples = 0;

    juce::MidiBuffer instrumentMidi;
    int64_t streamPos = 0;
    double currentSr = 44100.0;

    // audio -> message thread capture queue
    struct CapEvent { bool on; int note; int vel; double ppq; };
    juce::AbstractFifo capFifo { 4096 };
    std::vector<CapEvent> capBuffer = std::vector<CapEvent> (4096);
    std::vector<CapturedNote> captured;
    std::array<int, 128> openCaptured {};

    std::atomic<double> lastBpm { 120.0 }, lastSigNum { 4.0 }, lastSigDen { 4.0 };
    std::atomic<bool> lastPlaying { false };
    bool wasPlaying = false;

    std::atomic<bool> fileJobRunning { false };
    juce::ThreadPool filePool { 1 };
    juce::ThreadPool renderPool { 1 };
    std::atomic<bool> rendering { false };
    juce::CriticalSection renderLock;
    juce::String renderStatus;
    void setRenderStatus (const juce::String& s) { const juce::ScopedLock sl (renderLock); renderStatus = s; }
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::vector<float> monoBuf;

    juce::AudioFormatManager audioFormats;

    // stem audio recording (audio thread writes under stemRecLock.tryEnter)
    juce::SpinLock stemRecLock;
    juce::AudioBuffer<float> stemRecBuffer;
    std::atomic<bool> stemRecArmed { false };
    std::atomic<int> stemRecLen { 0 };
    double stemRecSr = 0.0, stemRecStartPpq = 0.0, stemRecNextPpq = -1.0;
    void changeListenerCallback (juce::ChangeBroadcaster*) override; // stems finished -> refresh saved state
    juce::CriticalSection stemsStateLock;
    std::unique_ptr<juce::XmlElement> stemsState;
    void recordStemAudio (const juce::AudioBuffer<float>& in, int numIn, int n, bool playing, double ppqStart, double bpm);

    std::atomic<float>* pMode = nullptr; std::atomic<float>* pThreshold = nullptr; std::atomic<float>* pSens = nullptr;
    std::atomic<float>* pLow = nullptr; std::atomic<float>* pHigh = nullptr; std::atomic<float>* pTranspose = nullptr;
    std::atomic<float>* pVel = nullptr; std::atomic<float>* pMinLen = nullptr; std::atomic<float>* pPoly = nullptr;
    std::atomic<float>* pMix = nullptr; std::atomic<float>* pPlayInst = nullptr; std::atomic<float>* pMidiOut = nullptr;
    std::atomic<float>* pRecord = nullptr; std::atomic<float>* pMidiChannel = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioToMidiProcessor)
};
