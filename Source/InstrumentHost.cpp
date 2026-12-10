#include "InstrumentHost.h"

namespace
{
class HostedEditorWindow : public juce::DocumentWindow
{
public:
    HostedEditorWindow (juce::AudioProcessorEditor* ed, const juce::String& title, std::function<void()> onCloseIn)
        : DocumentWindow (title, juce::Colour (0xff1c1f26), DocumentWindow::closeButton), onClose (std::move (onCloseIn))
    {
        setUsingNativeTitleBar (true);
        setContentOwned (ed, true);
        setResizable (ed->isResizable(), false);
        setAlwaysOnTop (true);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }
    void closeButtonPressed() override
    {
        auto cb = onClose;
        juce::MessageManager::callAsync ([cb] { if (cb) cb(); });
    }
private:
    std::function<void()> onClose;
};
}

InstrumentHost::InstrumentHost()
{
    formatManager.addDefaultFormats();

    juce::PropertiesFile::Options opts;
    opts.applicationName = "AudioToMidi";
    opts.filenameSuffix = ".settings";
    opts.folderName = "AudioToMidi";
    opts.osxLibrarySubFolder = "Application Support";
    opts.commonToAllUsers = false;
    settings = std::make_unique<juce::PropertiesFile> (opts);

    if (auto xml = settings->getXmlValue ("knownPlugins"))
        knownPlugins.recreateFromXml (*xml);
}

InstrumentHost::~InstrumentHost()
{
    *alive = false;
    unload();
}

void InstrumentHost::showEditor()
{
    if (editorWindow != nullptr) { editorWindow->toFront (true); return; }
    if (instance == nullptr) return;
    auto* ed = instance->hasEditor() ? instance->createEditorIfNeeded() : nullptr;
    if (ed == nullptr) ed = new juce::GenericAudioProcessorEditor (*instance);
    auto aliveFlag = alive;
    editorWindow = std::make_unique<HostedEditorWindow> (ed, currentDesc.name, [this, aliveFlag] { if (*aliveFlag) closeEditor(); });
    sendChangeMessage();
}

void InstrumentHost::closeEditor()
{
    if (editorWindow == nullptr) return;
    editorWindow.reset(); // deletes the plugin editor before the instance can go away
    sendChangeMessage();
}

void InstrumentHost::saveKnownPlugins()
{
    if (auto xml = knownPlugins.createXml())
    {
        settings->setValue ("knownPlugins", xml.get());
        settings->saveIfNeeded();
    }
}

void InstrumentHost::prepare (double sampleRate, int blockSize)
{
    const juce::ScopedLock sl (lock);
    sr = sampleRate;
    maxBlock = juce::jmax (1, blockSize);
    if (instance != nullptr)
    {
        instance->releaseResources();
        instance->setRateAndBufferSizeDetails (sr, maxBlock);
        instance->prepareToPlay (sr, maxBlock);
        scratch.setSize (juce::jmax (2, instance->getTotalNumInputChannels(), instance->getTotalNumOutputChannels()), maxBlock, false, true, true);
    }
}

void InstrumentHost::release()
{
    const juce::ScopedLock sl (lock);
    if (instance != nullptr) instance->releaseResources();
}

juce::String InstrumentHost::load (const juce::PluginDescription& desc)
{
    juce::String error;
    auto created = formatManager.createPluginInstance (desc, sr, maxBlock, error);
    if (created == nullptr)
        return error.isNotEmpty() ? error : juce::String ("Could not create the plugin instance.");

    // Prefer a plain stereo output with no audio inputs.
    {
        auto layout = created->getBusesLayout();
        for (auto& in : layout.inputBuses) in = juce::AudioChannelSet::disabled();
        if (layout.outputBuses.size() > 0) layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        if (! created->setBusesLayout (layout))
            created->enableAllBuses();
    }
    created->setRateAndBufferSizeDetails (sr, maxBlock);
    created->prepareToPlay (sr, maxBlock);

    closeEditor();
    juce::AudioBuffer<float> newScratch (juce::jmax (2, created->getTotalNumInputChannels(), created->getTotalNumOutputChannels()), maxBlock);

    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (lock);
        old = std::move (instance);
        instance = std::move (created);
        scratch = std::move (newScratch);
        currentDesc = desc;
        loaded = true;
    }
    old.reset(); // destroyed on the message thread, outside the lock
    sendChangeMessage();
    return {};
}

juce::String InstrumentHost::loadFromFile (const juce::File& file)
{
    juce::OwnedArray<juce::PluginDescription> found;
    for (auto* format : formatManager.getFormats())
        if (format->fileMightContainThisPluginType (file.getFullPathName()))
            knownPlugins.scanAndAddFile (file.getFullPathName(), true, found, *format);

    saveKnownPlugins();

    const juce::PluginDescription* pick = nullptr;
    for (auto* d : found) if (d->isInstrument) { pick = d; break; }
    if (pick == nullptr && found.size() > 0) pick = found[0];
    if (pick == nullptr) return "No plugin found in " + file.getFileName();
    return load (*pick);
}

void InstrumentHost::unload()
{
    closeEditor();
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (lock);
        old = std::move (instance);
        currentDesc = {};
        loaded = false;
    }
    if (old != nullptr) old->releaseResources();
    old.reset();
    sendChangeMessage();
}

bool InstrumentHost::hasInstrument() const
{
    const juce::ScopedLock sl (lock);
    return instance != nullptr;
}

juce::String InstrumentHost::getInstrumentName() const
{
    const juce::ScopedLock sl (lock);
    return instance != nullptr ? currentDesc.name : juce::String();
}

void InstrumentHost::process (juce::AudioBuffer<float>& out, juce::MidiBuffer& midi, float gain)
{
    const juce::ScopedTryLock sl (lock);
    if (! sl.isLocked() || instance == nullptr) return;

    const int n = out.getNumSamples();
    if (n > scratch.getNumSamples()) return; // host exceeded the announced block size
    juce::AudioBuffer<float> view (scratch.getArrayOfWritePointers(), scratch.getNumChannels(), n);
    view.clear();
    instance->processBlock (view, midi);

    const int outCh = instance->getTotalNumOutputChannels();
    if (outCh <= 0) return;
    for (int ch = 0; ch < out.getNumChannels(); ++ch)
        out.addFrom (ch, 0, view, juce::jmin (ch, outCh - 1), 0, n, gain);
}

std::unique_ptr<juce::XmlElement> InstrumentHost::saveState() const
{
    const juce::ScopedLock sl (lock);
    if (instance == nullptr) return nullptr;
    auto xml = std::make_unique<juce::XmlElement> ("Instrument");
    xml->addChildElement (currentDesc.createXml().release());
    juce::MemoryBlock mb;
    instance->getStateInformation (mb);
    xml->setAttribute ("state", mb.toBase64Encoding());
    return xml;
}

void InstrumentHost::restoreState (const juce::XmlElement& xml)
{
    juce::PluginDescription desc;
    if (auto* d = xml.getFirstChildElement())
        if (desc.loadFromXml (*d))
        {
            if (load (desc).isEmpty())
            {
                juce::MemoryBlock mb;
                if (mb.fromBase64Encoding (xml.getStringAttribute ("state")))
                {
                    const juce::ScopedLock sl (lock);
                    if (instance != nullptr) instance->setStateInformation (mb.getData(), (int) mb.getSize());
                }
            }
        }
}
