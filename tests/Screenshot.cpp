// Renders the plugin editor to a PNG (layout check / documentation).
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    AudioToMidiProcessor proc;
    proc.prepareToPlay (48000, 256);
    if (argc > 2) proc.host.loadFromFile (juce::File (juce::String (argv[2])));

    // demo content: a short bass line + chords
    std::vector<CapturedNote> notes;
    const int line[] = { 36, 36, 43, 41, 39, 39, 46, 43, 36, 38, 39, 41, 43, 46, 48, 43 };
    for (int i = 0; i < 16; ++i) notes.push_back ({ line[i], 70 + (i % 4) * 14, i * 0.5, i * 0.5 + 0.42 });
    const int chords[][3] = { { 60, 63, 67 }, { 58, 62, 65 }, { 56, 60, 63 }, { 55, 58, 62 } };
    for (int c = 0; c < 4; ++c) for (int k = 0; k < 3; ++k) notes.push_back ({ chords[c][k], 90, c * 2.0, c * 2.0 + 1.8 });
    proc.setCapturedNotes (notes);
    proc.keyboardState.noteOn (1, 48, 1.0f); proc.keyboardState.noteOn (1, 63, 1.0f); proc.keyboardState.noteOn (1, 67, 1.0f);

    // optional argv[3]: folder with separated stems (Drums.wav, ...) -> show the Stems tab
    if (argc > 3)
    {
        const juce::File dir { juce::String (argv[3]) };
        std::vector<StemInfo> list;
        const char* names[] = { "vocals", "lead vocals", "harmonies", "ad-libs", "drums", "kick", "snare", "toms", "cymbals", "bass", "guitar", "piano", "other" };
        int k = 0;
        for (auto* n : names)
        {
            StemInfo si; si.name = n;
            const bool piece = si.name == "kick" || si.name == "snare" || si.name == "toms" || si.name == "cymbals";
            const bool vpart = si.name == "lead vocals" || si.name == "harmonies" || si.name == "ad-libs";
            if (piece) si.parent = "drums";
            if (vpart) si.parent = "vocals";
            si.wavFile = dir.getChildFile ((piece ? "Drums - " : vpart ? "Vocals - " : "") + si.displayName() + ".wav");
            if (! si.wavFile.existsAsFile()) { si.wavFile = dir.getChildFile ("Drums.wav"); }
            const auto rb = dir.getChildFile ("Rebuilt " + si.displayName() + ".wav");
            if (rb.existsAsFile()) si.rebuiltFile = rb;
            if (! si.wavFile.existsAsFile()) continue;
            juce::String label;
            StemSeparator::settingsForStem (si.name, {}, label);
            si.modeLabel = piece ? juce::String ("Drums") : label;
            si.channel = (si.name == "drums" || piece) ? 10 : 1;
            si.silent = si.name == "ad-libs";
            if (! si.silent) for (int i = 0; i < 40 + 37 * k; ++i) si.notes.push_back ({ 40 + i % 20, 100, i * 0.25, i * 0.25 + 0.2 });
            list.push_back (std::move (si));
            ++k;
        }
        TempoInfo t; t.detected = t.songTempoUsed = true; t.songBpm = t.usedBpm = 120.0; t.downbeatSec = 0.52; t.leadInSec = 1.48;
        StemSeparator::Request last; last.audioFile = dir.getChildFile ("song.wav"); last.outputFolder = dir;
        proc.stems.setStems (std::move (list), dir, 120.0, 4, 4, t, last);
    }
    if (const auto s = juce::SystemStats::getEnvironmentVariable ("A2M_SAMPLE", {}); s.isNotEmpty())
    {
        proc.sampler.load (juce::StringArray::fromTokens (s, ";", {}), false);
        if (auto* prm = proc.apvts.getParameter ("instSource")) prm->setValueNotifyingHost (1.0f);
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    const int tab = juce::SystemStats::getEnvironmentVariable ("A2M_TAB", argc > 3 ? "1" : "0").getIntValue();
    if (auto* e = dynamic_cast<AudioToMidiEditor*> (ed.get())) e->showTab (tab);
    if (const auto sc = juce::SystemStats::getEnvironmentVariable ("A2M_SCALE", {}); sc.isNotEmpty())
        ed->setSize ((int) (AudioToMidiEditor::kDesignW * sc.getFloatValue()), (int) (AudioToMidiEditor::kDesignH * sc.getFloatValue()));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    juce::File out (juce::String (argc > 1 ? argv[1] : "screenshot.png"));
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("wrote %s (%dx%d)\n", out.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    ed.reset();
    proc.host.unload();
    return 0;
}
