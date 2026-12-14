#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "AraPanel.h"
#include "StemPanel.h"
#include "SamplerPanel.h"
#include "Theme.h"

//==============================================================================
// Piano-roll preview of the captured notes (amber LCD).
class NoteView : public juce::Component
{
public:
    explicit NoteView (AudioToMidiProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    AudioToMidiProcessor& proc;
};

// Drag this onto a Cubase MIDI/instrument track to drop the captured notes as a MIDI part.
class MidiDragSource : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MidiDragSource (AudioToMidiProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }
    std::function<bool()> keepProjectPosition;
    std::function<void()> onDoubleClick;
private:
    AudioToMidiProcessor& proc;
    bool dragging = false;
};

// Radio-dial style display: tempo, mode, instrument and a needle that follows the detected pitch.
class TunerDial : public juce::Component
{
public:
    explicit TunerDial (AudioToMidiProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
    void update();
private:
    AudioToMidiProcessor& proc;
    float needle = 0.5f;
    juce::String line1, line2;
};

//==============================================================================
class AudioToMidiEditor : public juce::AudioProcessorEditor,
                          public juce::FileDragAndDropTarget,
                          private juce::Timer,
                          private juce::ChangeListener
{
public:
    explicit AudioToMidiEditor (AudioToMidiProcessor&);
    ~AudioToMidiEditor() override;

    static constexpr int kDesignW = 1120, kDesignH = 810;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { fileHover = true; body.repaint(); }
    void fileDragExit (const juce::StringArray&) override { fileHover = false; body.repaint(); }
    void showTab (int tab); // 0 capture, 1 stems, 2 sampler, 3 in project (ARA)

private:
    // All controls live in a resizable workspace that is scaled to the window size.
    struct Body : public juce::Component
    {
        explicit Body (AudioToMidiEditor& e) : ed (e) {}
        void paint (juce::Graphics& g) override { ed.paintBody (g); }
        void paintOverChildren (juce::Graphics& g) override { ed.paintOverlay (g); }
        AudioToMidiEditor& ed;
    };
    void paintBody (juce::Graphics&);
    void paintOverlay (juce::Graphics&);
    void layoutBody();

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void showInstrumentMenu();
    void openScanner();
    void loadInstrumentFromFile();
    void exportMidi();
    void analyseAudioFile();
    void startFileAnalysis (const juce::File&);
    void updateInstrumentLabel();
    void setStatus (const juce::String&);
    void playPressed();
    void dropCaptureIntoProject();

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAtt = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<SliderAtt> att;
    };
    void setupKnob (Knob&, const juce::String& paramId, const juce::String& text);

    AudioToMidiProcessor& proc;
    juce::LookAndFeel_V4 lnf;
    Body body { *this };
    juce::TooltipWindow tooltips { &body, 600 };

    // transport keys on top of the boombox
    juce::TextButton recKey { "Capture" }, playKey { "Play" }, stopKey { "Stop" }, ejectKey { "Clear" };
    std::unique_ptr<ButtonAtt> recAtt;
    juce::TextButton captureTab { "Audio to MIDI" }, stemsTab { "Separate stems" }, samplerTab { "Sampler" }, araTab { "In project" };
    juce::Label tempoReadout;

    SpeakerComponent leftSpeaker { true }, rightSpeaker { true };
    VuMeter vuIn { "INPUT" }, vuOut { "OUTPUT" };
    TunerDial dial;

    // detection
    juce::ComboBox modeBox;
    std::unique_ptr<ComboAtt> modeAtt;
    Knob threshold, sensitivity, minLength, velocity, polyphony, lowNote, highNote, transpose;

    // instrument
    juce::Label instrumentName;
    juce::ComboBox sourceBox;
    std::unique_ptr<ComboAtt> sourceAtt;
    juce::TextButton chooseButton { "Choose Instrument" }, editorButton { "Open Editor" }, removeButton { "Remove" },
                     previewButton { "Preview" };
    juce::ToggleButton playInstrument { "Play instrument" }, midiOut { "Send MIDI out" };
    std::unique_ptr<ButtonAtt> playAtt, midiOutAtt;
    Knob mix, midiChannel, trackGain, trackGate;

    // capture
    juce::TextButton exportButton { "Export .mid" }, analyseButton { "Analyse Audio File" }, dropCapture { "Drop into project" };
    juce::ComboBox quantizeBox;
    std::unique_ptr<ComboAtt> quantizeAtt;
    juce::ToggleButton keepPosition { "Keep project position" };
    juce::Label quantizeLabel;
    MidiDragSource dragSource;
    NoteView noteView;

    StemPanel stemPanel;
    SamplerPanel samplerPanel;
    AraPanel araPanel;
    int currentTab = 0;

    juce::MidiKeyboardComponent keyboard;
    juce::Label status;

    std::unique_ptr<juce::DocumentWindow> scannerWindow;
    std::unique_ptr<juce::FileChooser> chooser;
    size_t lastNoteCount = (size_t) -1;
    juce::String lastHeader;
    juce::Rectangle<int> deckArea, instArea, detectArea, cassetteArea, plateArea;
    bool fileHover = false;
    float scale = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioToMidiEditor)
};
