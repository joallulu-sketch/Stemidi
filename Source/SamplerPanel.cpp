#include "SamplerPanel.h"
#include "Theme.h"

SamplerPanel::SamplerPanel (AudioToMidiProcessor& p) : proc (p)
{
    for (auto* b : { &loadButton, &addButton, &clearButton, &useButton, &demoButton, &stopButton }) addAndMakeVisible (*b);
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose one or more samples", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc)
                              {
                                  juce::StringArray files;
                                  for (auto& f : fc.getResults()) files.add (f.getFullPathName());
                                  if (! files.isEmpty()) loadFiles (files, false);
                              });
    };
    addButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Add samples (one per note)", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc)
                              {
                                  juce::StringArray files;
                                  for (auto& f : fc.getResults()) files.add (f.getFullPathName());
                                  if (! files.isEmpty()) loadFiles (files, true);
                              });
    };
    clearButton.onClick = [this] { proc.sampler.clear(); refresh(); status ("Sampler cleared."); };
    useButton.setClickingTogglesState (true);
    useButton.onClick = [this] { setUseSampler (useButton.getToggleState()); };
    useButton.setTooltip ("Detected notes, the keyboard, previews and Rebuild... then play this sampler instead of the VST3 instrument");
    demoButton.setTooltip ("Play a short chord and melody phrase through the current instrument");
    demoButton.onClick = [this] { proc.startDemoPreview (proc.sampler.oneShot.load()); status ("Playing a demo phrase with " + proc.instrumentDisplayName()); };
    stopButton.onClick = [this] { proc.stopPreview(); };

    oneShot.setToggleState (proc.sampler.oneShot.load(), juce::dontSendNotification);
    oneShot.setTooltip ("Play the whole sample on every note, ignoring how long the note is held (for drum hits)");
    oneShot.onClick = [this] { proc.sampler.oneShot = oneShot.getToggleState(); };
    addAndMakeVisible (oneShot);

    setupKnob (root, "Root note", 24, 108, 1, 60, {});
    root.slider.textFromValueFunction = [] (double v) { return juce::MidiMessage::getMidiNoteName ((int) v, true, true, 3); };
    root.slider.updateText();
    root.slider.onValueChange = [this] { proc.sampler.setRootNote (0, (int) root.slider.getValue()); refresh(); };
    setupKnob (attack, "Attack", 0, 500, 1, proc.sampler.attackMs.load(), " ms");
    attack.slider.onValueChange = [this] { proc.sampler.attackMs = (float) attack.slider.getValue(); };
    setupKnob (release, "Release", 5, 4000, 1, proc.sampler.releaseMs.load(), " ms");
    release.slider.setSkewFactorFromMidPoint (400.0);
    release.slider.onValueChange = [this] { proc.sampler.releaseMs = (float) release.slider.getValue(); };
    setupKnob (gain, "Level", -24, 12, 0.5, proc.sampler.gainDb.load(), " dB");
    gain.slider.onValueChange = [this] { proc.sampler.gainDb = (float) gain.slider.getValue(); };
    setupKnob (tune, "Fine tune", -100, 100, 1, proc.sampler.tuneCents.load(), " ct");
    tune.slider.onValueChange = [this] { proc.sampler.tuneCents = (float) tune.slider.getValue(); };

    info.setFont (juce::FontOptions (13.0f));
    info.setColour (juce::Label::textColourId, Theme::lcdText);
    addAndMakeVisible (info);
    refresh();
}

SamplerPanel::~SamplerPanel() = default;

void SamplerPanel::setupKnob (Knob& k, const juce::String& name, double lo, double hi, double step, double value, const juce::String& suffix)
{
    k.slider.setRange (lo, hi, step);
    k.slider.setValue (value, juce::dontSendNotification);
    k.slider.setTextValueSuffix (suffix);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    k.label.setColour (juce::Label::textColourId, Theme::goldLight);
    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
}

void SamplerPanel::setUseSampler (bool on)
{
    if (auto* prm = proc.apvts.getParameter ("instSource")) prm->setValueNotifyingHost (on ? 1.0f : 0.0f);
    if (on && ! proc.sampler.hasSample()) status ("Drop a sample here first: then detected notes, the keyboard and previews play it.");
    else status (on ? "The Sampler is now the instrument." : "The VST3 instrument in panel 2 is the instrument again.");
    if (onSourceChanged) onSourceChanged();
}

bool SamplerPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg")) return true;
    return false;
}

void SamplerPanel::filesDropped (const juce::StringArray& files, int, int)
{
    hover = false;
    juce::StringArray audio;
    for (auto& f : files) if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg")) audio.add (f);
    // holding Shift (or dropping several files) builds a multi-sample instrument
    const bool add = juce::ModifierKeys::currentModifiers.isShiftDown();
    loadFiles (audio, add);
}

void SamplerPanel::loadFiles (const juce::StringArray& files, bool add)
{
    const auto err = proc.sampler.load (files, add);
    refresh();
    if (proc.sampler.hasSample() && ! proc.useSampler()) setUseSampler (true);
    status (err.isNotEmpty() ? err : "Sampler: " + proc.sampler.describe() + ". Play the keyboard below or press Play on a stem.");
}

void SamplerPanel::refresh()
{
    auto prog = proc.sampler.getProgram();
    shownProgram = prog;
    peaks.clear();
    if (prog != nullptr)
        for (auto& z : prog->zones)
        {
            const int bins = 240, n = z->data.getNumSamples();
            std::vector<float> pk ((size_t) bins, 0.0f);
            for (int b = 0; b < bins; ++b)
            {
                const int a = (int) ((juce::int64) n * b / bins), e = (int) ((juce::int64) n * (b + 1) / bins);
                if (e > a) pk[(size_t) b] = juce::jmax (z->data.getMagnitude (0, a, e - a), z->data.getMagnitude (1, a, e - a));
            }
            peaks.push_back (std::move (pk));
        }
    const bool has = prog != nullptr && ! prog->zones.empty();
    root.slider.setEnabled (has && prog->zones.size() == 1);
    if (has) root.slider.setValue (prog->zones.front()->rootNote, juce::dontSendNotification);
    addButton.setEnabled (has);
    clearButton.setEnabled (has);
    info.setText (proc.sampler.describe(), juce::dontSendNotification);
    useButton.setToggleState (proc.useSampler(), juce::dontSendNotification);
    repaint();
}

void SamplerPanel::timerCallback()
{
    if (proc.sampler.getProgram() != shownProgram || useButton.getToggleState() != proc.useSampler()) refresh();
    stopButton.setEnabled (proc.isPreviewing());
}

void SamplerPanel::paint (juce::Graphics& g)
{
    Theme::drawLcd (g, waveArea.toFloat());
    auto a = waveArea.reduced (10, 8);
    if (peaks.empty())
    {
        g.setColour (hover ? Theme::lcdText : Theme::lcdText.withAlpha (0.75f));
        auto t = a.withSizeKeepingCentre (a.getWidth(), 70);
        g.setFont (Theme::font (17.0f));
        g.drawFittedText ("DROP A SAMPLE HERE", t.removeFromTop (26), juce::Justification::centred, 1);
        g.setFont (Theme::font (12.5f, false));
        g.drawFittedText ("One note becomes a playable instrument across the keyboard. Drop several notes at once\n"
                          "(or hold Shift) to build a multi-sample. Stems from the Stems tab can be dropped too.",
                          t, juce::Justification::centred, 3);
    }
    else
    {
        const int nz = (int) peaks.size();
        const float h = (float) a.getHeight() / (float) nz;
        for (int z = 0; z < nz; ++z)
        {
            const auto lane = juce::Rectangle<float> ((float) a.getX(), (float) a.getY() + z * h, (float) a.getWidth(), h).reduced (0, 2);
            const auto& pk = peaks[(size_t) z];
            juce::Path wave;
            const float mid = lane.getCentreY();
            wave.startNewSubPath (lane.getX(), mid);
            for (size_t b = 0; b < pk.size(); ++b) wave.lineTo (lane.getX() + lane.getWidth() * (float) b / (float) pk.size(), mid - pk[b] * lane.getHeight() * 0.48f);
            for (size_t b = pk.size(); b-- > 0;) wave.lineTo (lane.getX() + lane.getWidth() * (float) b / (float) pk.size(), mid + pk[b] * lane.getHeight() * 0.48f);
            wave.closeSubPath();
            g.setColour (Theme::lcdText.withAlpha (0.28f));
            g.fillPath (wave);
            g.setColour (Theme::lcdText.withAlpha (0.9f));
            g.strokePath (wave, juce::PathStrokeType (1.0f));
            if (shownProgram != nullptr && (size_t) z < shownProgram->zones.size())
            {
                g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
                g.drawText (shownProgram->zones[(size_t) z]->name + "  " + juce::MidiMessage::getMidiNoteName (shownProgram->zones[(size_t) z]->rootNote, true, true, 3),
                            lane.toNearestInt().reduced (4, 0), juce::Justification::topLeft);
            }
        }
    }
    if (hover)
    {
        g.setColour (Theme::gold.withAlpha (0.8f));
        g.drawRoundedRectangle (waveArea.toFloat().reduced (1.5f), 6.0f, 2.5f);
    }
}

void SamplerPanel::resized()
{
    auto a = getLocalBounds();
    auto top = a.removeFromTop (28);
    loadButton.setBounds (top.removeFromLeft (130)); top.removeFromLeft (6);
    addButton.setBounds (top.removeFromLeft (120)); top.removeFromLeft (6);
    clearButton.setBounds (top.removeFromLeft (70)); top.removeFromLeft (14);
    useButton.setBounds (top.removeFromLeft (270)); top.removeFromLeft (14);
    demoButton.setBounds (top.removeFromLeft (100)); top.removeFromLeft (6);
    stopButton.setBounds (top.removeFromLeft (70));
    a.removeFromTop (8);
    auto bottom = a.removeFromBottom (96);
    info.setBounds (a.removeFromBottom (22));
    waveArea = a.reduced (0, 2);
    auto knobs = bottom;
    oneShot.setBounds (knobs.removeFromRight (160).withSizeKeepingCentre (160, 26));
    const int w = knobs.getWidth() / 5;
    for (auto* k : { &root, &attack, &release, &gain, &tune })
    {
        auto c = knobs.removeFromLeft (w);
        k->label.setBounds (c.removeFromTop (16));
        k->slider.setBounds (c.withSizeKeepingCentre (juce::jmin (c.getWidth(), 90), c.getHeight()));
    }
}
