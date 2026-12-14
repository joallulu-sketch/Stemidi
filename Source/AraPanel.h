// "In project" tab: controls for the audio event Stemidi is attached to as an ARA extension.
// The knobs change the event's sound in the Cubase project directly (and can be automated).
#pragma once
#include "PluginProcessor.h"

class AraPanel : public juce::Component, private juce::Timer
{
public:
    explicit AraPanel (AudioToMidiProcessor& p) : proc (p)
    {
        using namespace stemidi::ara;
        for (int i = 0; i < kNumStems; ++i)
        {
            auto& k = knobs[(size_t) i];
            k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 84, 23);
            k.slider.setColour (juce::Slider::rotarySliderFillColourId, colourFor (i));
            k.slider.setTooltip (juce::String ("Level of the ") + kStemNames[i] + " in this event. Drag fully down for Off. Double-click for 0 dB.");
            k.slider.setDoubleClickReturnValue (true, 0.0);
            addAndMakeVisible (k.slider);
            k.label.setText (juce::String (kStemNames[i]).toUpperCase(), juce::dontSendNotification);
            k.label.setJustificationType (juce::Justification::centred);
            k.label.setColour (juce::Label::textColourId, colourFor (i));
            k.label.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            addAndMakeVisible (k.label);
            k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "ara" + juce::String (kStemNames[i]), k.slider);
        }
        focusBox.addItemList (AudioToMidiProcessor::araFocusNames(), 1);
        focusBox.setTooltip ("Quick solo: play only one stem, or everything except vocals / drums. 'Full mix' uses the level knobs.");
        addAndMakeVisible (focusBox);
        focusAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "araFocus", focusBox);
        focusLabel.setText ("Play", juce::dontSendNotification);
        addAndMakeVisible (focusLabel);
        original.setSliderStyle (juce::Slider::LinearHorizontal);
        original.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 24);
        original.setTooltip ("Blend back the untouched event (0% = stems only)");
        addAndMakeVisible (original);
        originalAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "araOriginal", original);
        originalLabel.setText ("Original blend", juce::dontSendNotification);
        addAndMakeVisible (originalLabel);
        resetButton.setTooltip ("All stems back to 0 dB, full mix, no original blend");
        resetButton.onClick = [this]
        {
            for (int i = 0; i < stemidi::ara::kNumStems; ++i)
                if (auto* prm = proc.apvts.getParameter ("ara" + juce::String (stemidi::ara::kStemNames[i]))) prm->setValueNotifyingHost (prm->getDefaultValue());
            for (auto* id : { "araFocus", "araOriginal" })
                if (auto* prm = proc.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->getDefaultValue());
        };
        addAndMakeVisible (resetButton);
        status.setFont (juce::FontOptions (15.0f));
        status.setColour (juce::Label::textColourId, juce::Colour (0xfff1f6fc));
        addAndMakeVisible (status);
        addAndMakeVisible (bar);
        help.setFont (juce::FontOptions (14.0f));
        help.setColour (juce::Label::textColourId, juce::Colour (0xffa9b8c6));
        help.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (help);
        startTimerHz (4);
        timerCallback();
    }

    void resized() override
    {
        auto a = getLocalBounds();
        auto top = a.removeFromTop (30);
        bar.setBounds (top.removeFromRight (260).reduced (0, 5));
        top.removeFromRight (10);
        status.setBounds (top);
        a.removeFromTop (8);
        auto row = a.removeFromTop (124);
        const int w = row.getWidth() / stemidi::ara::kNumStems;
        for (auto& k : knobs)
        {
            auto c = row.removeFromLeft (w);
            k.label.setBounds (c.removeFromTop (22));
            k.slider.setBounds (c);
        }
        a.removeFromTop (8);
        auto r2 = a.removeFromTop (32);
        focusLabel.setBounds (r2.removeFromLeft (40));
        focusBox.setBounds (r2.removeFromLeft (260)); r2.removeFromLeft (24);
        originalLabel.setBounds (r2.removeFromLeft (110));
        resetButton.setBounds (r2.removeFromRight (90)); r2.removeFromRight (12);
        original.setBounds (r2);
        a.removeFromTop (6);
        help.setBounds (a);
    }

    void paint (juce::Graphics& g) override { juce::ignoreUnused (g); }

private:
    static juce::Colour colourFor (int i)
    {
        static const juce::Colour c[] { juce::Colour (0xffe05a5a), juce::Colour (0xff9a7cf0), juce::Colour (0xff55deca),
                                        juce::Colour (0xffe873a8), juce::Colour (0xfff0a640), juce::Colour (0xff6ab4f0) };
        return c[i % 6];
    }

    void timerCallback() override
    {
        const bool ara = proc.isAraEvent();
        for (auto& k : knobs) { k.slider.setEnabled (ara); }
        focusBox.setEnabled (ara); original.setEnabled (ara); resetButton.setEnabled (ara);
        if (! ara)
        {
            status.setText ("Not attached to an audio event", juce::dontSendNotification);
            bar.setVisible (false);
            help.setText ("To control an audio event in your project:\n"
                          "1. Select the audio event in Cubase.\n"
                          "2. Choose Audio > Extensions > Stemidi (or right-click the event > Extensions > Stemidi).\n"
                          "3. Stemidi separates the event into 6 stems in the background (first time only, then cached).\n"
                          "4. Turn the knobs here while Cubase plays: you hear the change in the event immediately.",
                          juce::dontSendNotification);
            return;
        }
        progress = proc.getAraProgress();
        bar.setVisible (progress >= 0.0 && progress < 1.0);
        status.setText (proc.getAraStatus(), juce::dontSendNotification);
        help.setText (progress >= 0.0 && progress < 1.0
                          ? "Separating with BS-RoFormer (6 stems). The event plays unchanged until the stems are ready. Separation runs once per audio file and is cached."
                          : "The knobs change this event in the project right now. "
                            "For separate stem tracks: copy the event to another track and choose a stem under Play.",
                      juce::dontSendNotification);
    }

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    AudioToMidiProcessor& proc;
    std::array<Knob, stemidi::ara::kNumStems> knobs;
    juce::ComboBox focusBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> focusAtt;
    juce::Slider original;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> originalAtt;
    juce::Label focusLabel, originalLabel, status, help;
    juce::TextButton resetButton { "Reset" };
    double progress = 0.0;
    juce::ProgressBar bar { progress };
};
