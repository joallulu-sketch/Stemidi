// "Sampler" tab: drop audio samples to build an instrument, play it from the keyboard, preview stems with it.
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class SamplerPanel : public juce::Component,
                     public juce::FileDragAndDropTarget,
                     private juce::Timer
{
public:
    explicit SamplerPanel (AudioToMidiProcessor&);
    ~SamplerPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override { if (isShowing()) startTimerHz (10); else stopTimer(); }

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { hover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { hover = false; repaint(); }

    std::function<void (const juce::String&)> onStatus;
    std::function<void()> onSourceChanged;

private:
    void timerCallback() override;
    void loadFiles (const juce::StringArray&, bool add);
    void refresh();
    void status (const juce::String& s) { if (onStatus) onStatus (s); }
    void setUseSampler (bool);

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
    };
    void setupKnob (Knob&, const juce::String& name, double lo, double hi, double step, double value, const juce::String& suffix);

    AudioToMidiProcessor& proc;
    juce::TextButton loadButton { "Load sample..." }, addButton { "Add sample..." }, clearButton { "Clear" },
                     useButton { "Use the Sampler as the instrument" }, demoButton { "Play demo" }, stopButton { "Stop" };
    juce::ToggleButton oneShot { "One-shot (drums)" };
    Knob root, attack, release, gain, tune;
    juce::Label info;
    juce::Rectangle<int> waveArea;
    bool hover = false;
    std::shared_ptr<const StemidiSampler::Program> shownProgram;
    std::vector<std::vector<float>> peaks; // per zone
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SamplerPanel)
};
