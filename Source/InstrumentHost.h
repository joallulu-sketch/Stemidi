// Hosts one VST3 (or AU on macOS) instrument inside the plugin.
#pragma once
#include <JuceHeader.h>

class InstrumentHost : public juce::ChangeBroadcaster
{
public:
    InstrumentHost();
    ~InstrumentHost() override;

    juce::AudioPluginFormatManager& getFormatManager() noexcept { return formatManager; }
    juce::KnownPluginList& getKnownPlugins() noexcept { return knownPlugins; }
    juce::PropertiesFile& getSettingsFile() noexcept { return *settings; }

    void prepare (double sampleRate, int blockSize);
    void release();

    // Message thread only. Returns an empty string on success, otherwise an error message.
    juce::String load (const juce::PluginDescription& desc);
    juce::String loadFromFile (const juce::File& file);
    void unload();

    bool hasInstrument() const;
    bool isLoadedFast() const noexcept { return loaded.load(); } // audio-thread safe
    juce::String getInstrumentName() const;
    juce::AudioPluginInstance* getInstance() const noexcept { return instance.get(); } // message thread

    // Audio thread. Renders the instrument into 'out' (added with gain).
    void process (juce::AudioBuffer<float>& out, juce::MidiBuffer& midi, float gain);

    // State (message thread)
    std::unique_ptr<juce::XmlElement> saveState() const;
    void restoreState (const juce::XmlElement& xml);

    void saveKnownPlugins();

    // Editor window of the hosted instrument (message thread)
    void showEditor();
    void closeEditor();
    bool isEditorOpen() const noexcept { return editorWindow != nullptr; }

private:
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;
    std::unique_ptr<juce::PropertiesFile> settings;

    std::unique_ptr<juce::DocumentWindow> editorWindow;
    std::unique_ptr<juce::AudioPluginInstance> instance;
    juce::PluginDescription currentDesc;
    juce::CriticalSection lock;
    juce::AudioBuffer<float> scratch;
    double sr = 44100.0;
    int maxBlock = 512;
    std::atomic<bool> loaded { false };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentHost)
};
