#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "StemPanel.h"

//==============================================================================
class A2MLookAndFeel : public juce::LookAndFeel_V4
{
public:
    A2MLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    juce::Font getLabelFont (juce::Label&) override;
};

//==============================================================================
// Piano-roll preview of the captured notes.
class NoteView : public juce::Component
{
public:
    explicit NoteView (AudioToMidiProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    AudioToMidiProcessor& proc;
};

// Drag this onto a Cubase MIDI/instrument track to drop the captured notes as a MIDI part.
class MidiDragSource : public juce::Component
{
public:
    explicit MidiDragSource (AudioToMidiProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
    std::function<bool()> keepProjectPosition;
private:
    AudioToMidiProcessor& proc;
    bool dragging = false;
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

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { fileHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { fileHover = false; repaint(); }
    void showStemsTab (bool);

private:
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
    A2MLookAndFeel lnf;

    // detection
    juce::ComboBox modeBox;
    std::unique_ptr<ComboAtt> modeAtt;
    Knob threshold, sensitivity, minLength, velocity, polyphony, lowNote, highNote, transpose;

    // instrument
    juce::Label instrumentName;
    juce::TextButton chooseButton { "Choose Instrument" }, editorButton { "Open Editor" }, removeButton { "Remove" };
    juce::ToggleButton playInstrument { "Play instrument" }, midiOut { "Send MIDI out" };
    std::unique_ptr<ButtonAtt> playAtt, midiOutAtt;
    Knob mix, midiChannel;

    // capture
    juce::ToggleButton recordButton { "Capture while Cubase plays" };
    std::unique_ptr<ButtonAtt> recordAtt;
    juce::TextButton clearButton { "Clear" }, exportButton { "Export .mid" }, analyseButton { "Analyse Audio File" };
    juce::ComboBox quantizeBox;
    std::unique_ptr<ComboAtt> quantizeAtt;
    juce::ToggleButton keepPosition { "Keep project position" };
    juce::Label quantizeLabel;
    MidiDragSource dragSource;
    NoteView noteView;

    // tabs inside panel 3
    juce::TextButton captureTab { "3  MIDI CAPTURE" }, stemsTab { "4  STEM SEPARATION" };
    StemPanel stemPanel;
    bool stemsVisible = false;

    juce::MidiKeyboardComponent keyboard;
    juce::Label status;

    std::unique_ptr<juce::DocumentWindow> scannerWindow;
    std::unique_ptr<juce::FileChooser> chooser;
    size_t lastNoteCount = (size_t) -1;
    juce::String lastHeader;
    juce::Rectangle<int> detectArea, instArea, capArea;
    bool fileHover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioToMidiEditor)
};
