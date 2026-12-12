// "Stems" tab: separate a song into stems, convert each stem to MIDI, drag the results into Cubase.
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// A small chip that drags one or more files out of the plug-in (onto Cubase tracks, Finder, Explorer...).
class FileDragChip : public juce::Component, public juce::SettableTooltipClient
{
public:
    FileDragChip (juce::String text, juce::Colour c) : label (std::move (text)), colour (c)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }
    std::function<juce::StringArray()> getFiles;
    std::function<void()> onDoubleClick; // drop into the Cubase project
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override { if (isEnabled() && onDoubleClick) onDoubleClick(); }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
    void setLabel (const juce::String& t) { label = t; repaint(); }
private:
    juce::String label;
    juce::Colour colour;
    bool dragging = false, hover = false;
};

class StemPanel : public juce::Component,
                  private juce::Timer,
                  private juce::ChangeListener
{
public:
    explicit StemPanel (AudioToMidiProcessor&);
    ~StemPanel() override;

    void resized() override;
    void visibilityChanged() override { if (isShowing()) { timerCallback(); startTimerHz (8); } else stopTimer(); }
    void paint (juce::Graphics&) override;

    void separateFile (const juce::File&);
    std::function<void (const juce::String&)> onStatus;
    std::function<void()> onViewNotes;           // a stem was loaded into the capture view
    std::function<bool()> keepProjectPosition;

    // MIDI for one stem (or all) written to temp files with the current quantize / position options
    juce::StringArray makeMidiFiles (int stemIndex /* -1 = all */);

    // Double-click / "Drop all" into the Cubase project
    void dropAudio (int stemIndex /* -1 = all */, bool rebuilt = false);
    void dropMidi (int stemIndex /* -1 = all */);
    void copyChords();
    void previewStem (int stemIndex);

private:
    struct Row : public juce::Component
    {
        Row (StemPanel& owner, int index);
        void paint (juce::Graphics&) override;
        void resized() override;
        StemPanel& owner;
        int index;
        FileDragChip midiChip, audioChip, rebuiltChip;
        juce::TextButton viewButton { "View" }, rebuildButton { "Rebuild..." }, previewButton { "Play" };
    };

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void rebuildRows();
    void layoutRows();
    void reprocess (double bpm, double downbeat);
    void showRebuildMenu (int index, juce::Component& target);
    juce::String tempoText() const;
    void chooseFile();
    StemSeparator::Model selectedModel() const;
    void status (const juce::String& s) { if (onStatus) onStatus (s); }

    AudioToMidiProcessor& proc;
    juce::TextButton separateFileButton { "Separate Audio File..." }, separateRecButton { "Separate Recorded Audio" },
                     cancelButton { "Cancel" }, folderButton { "Show Folder" };
    juce::ToggleButton recordAudio { "Record track audio during Capture" };
    juce::ComboBox modelBox, cpuBox;
    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };
    juce::Label stageLabel, recLabel;
    FileDragChip allMidiChip { "Drag all MIDI", juce::Colour (0xffffb02e) }, allAudioChip { "Drag all audio", juce::Colour (0xfff2a33a) };
    juce::TextButton dropAllMidi { "Drop all MIDI into project" }, dropAllAudio { "Drop all audio into project" },
                     chordsButton { "Chords to chord track" };
    juce::ToggleButton splitVocals { "Split vocals (lead / harmonies / ad-libs)" }, chordModel { "Chord model" };
    juce::ToggleButton splitDrums { "Split drums" }, rebuildDrums { "Rebuild drums from their own hits" },
                       songTempo { "Use song tempo" }, alignBars { "Line up bars with Cubase" };
    juce::Label cleanupLabel { {}, "Clean up spill" }, tempoLabel, renderLabel;
    juce::Slider cleanupSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::TextButton halfButton { "/2" }, doubleButton { "x2" }, beatEarlier { "< Beat" }, beatLater { "Beat >" },
                     reprocessButton { "Re-process" };
    juce::Viewport viewport;
    juce::Component rowHolder;
    std::vector<std::unique_ptr<Row>> rows;
    bool lastRendering = false;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> listArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StemPanel)
};
