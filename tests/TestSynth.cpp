// Tiny sine synth used only by the end-to-end host test.
#include <JuceHeader.h>
class TestSynth : public juce::AudioProcessor
{
public:
    TestSynth() : AudioProcessor (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true)) {}
    void prepareToPlay (double sr, int) override { rate = sr; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override
    {
        b.clear();
        int pos = 0;
        auto render = [&] (int end) {
            for (; pos < end; ++pos)
                if (note >= 0) {
                    const float v = 0.3f * (float) std::sin (phase);
                    phase += 2.0 * juce::MathConstants<double>::pi * juce::MidiMessage::getMidiNoteInHertz (note) / rate;
                    for (int c = 0; c < b.getNumChannels(); ++c) b.setSample (c, pos, v);
                } };
        for (const auto meta : m)
        {
            render (meta.samplePosition);
            const auto msg = meta.getMessage();
            if (msg.isNoteOn()) note = msg.getNoteNumber();
            else if (msg.isNoteOff() && msg.getNoteNumber() == note) note = -1;
        }
        render (b.getNumSamples());
    }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "A2M Test Synth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
private:
    double rate = 44100, phase = 0; int note = -1;
};
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestSynth(); }
