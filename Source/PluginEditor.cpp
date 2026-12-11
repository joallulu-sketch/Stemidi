#include "PluginEditor.h"

namespace Pal
{
    const juce::Colour bg (0xff15171c), panel (0xff1f232b), panelEdge (0xff2c313b), text (0xffe6e8ec),
                       dim (0xff9aa1ad), accent (0xff3fb6a8), accent2 (0xfff2a33a), rec (0xffe5484d);
}

//==============================================================================
A2MLookAndFeel::A2MLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Pal::bg);
    setColour (juce::Label::textColourId, Pal::text);
    setColour (juce::Slider::textBoxTextColourId, Pal::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::rotarySliderFillColourId, Pal::accent);
    setColour (juce::Slider::rotarySliderOutlineColourId, Pal::panelEdge);
    setColour (juce::TextButton::buttonColourId, Pal::panelEdge);
    setColour (juce::TextButton::textColourOffId, Pal::text);
    setColour (juce::ComboBox::backgroundColourId, Pal::panelEdge);
    setColour (juce::ComboBox::outlineColourId, Pal::panelEdge);
    setColour (juce::ComboBox::textColourId, Pal::text);
    setColour (juce::PopupMenu::backgroundColourId, Pal::panel);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Pal::accent.withAlpha (0.35f));
    setColour (juce::ToggleButton::textColourId, Pal::text);
    setColour (juce::ToggleButton::tickColourId, Pal::accent);
}

void A2MLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto b = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float angle = start + pos * (end - start);
    juce::Path track, value;
    track.addCentredArc (c.x, c.y, r - 3, r - 3, 0, start, end, true);
    value.addCentredArc (c.x, c.y, r - 3, r - 3, 0, start, angle, true);
    g.setColour (s.findColour (juce::Slider::rotarySliderOutlineColourId));
    g.strokePath (track, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId));
    g.strokePath (value, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (Pal::text);
    const juce::Point<float> tip (c.x + (r - 9) * std::sin (angle), c.y - (r - 9) * std::cos (angle));
    g.drawLine ({ c, tip }, 2.0f);
}

juce::Font A2MLookAndFeel::getLabelFont (juce::Label& l)
{
    return juce::Font (juce::FontOptions (l.getFont().getHeight()));
}

//==============================================================================
void NoteView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Pal::bg);
    g.fillRoundedRectangle (b, 4.0f);
    const auto& notes = proc.getCapturedNotes();
    if (notes.empty())
    {
        g.setColour (Pal::dim);
        g.setFont (juce::FontOptions (13.0f));
        g.drawFittedText ("No MIDI captured yet.\nTurn on Capture and play your Cubase project, or drop an audio file here.",
                          getLocalBounds().reduced (10), juce::Justification::centred, 3);
        return;
    }
    double t0 = notes.front().startPpq, t1 = notes.front().endPpq;
    int lo = 127, hi = 0;
    for (const auto& n : notes) { t0 = std::min (t0, n.startPpq); t1 = std::max (t1, n.endPpq); lo = std::min (lo, n.note); hi = std::max (hi, n.note); }
    const double barLen = proc.getHostTimeSigNum() * 4.0 / std::max (1.0, proc.getHostTimeSigDen());
    t0 = std::floor (t0 / barLen) * barLen;
    t1 = std::max (t1, t0 + barLen);
    lo -= 2; hi += 2;
    const float rowH = b.getHeight() / (float) (hi - lo + 1);
    auto xOf = [&] (double t) { return b.getX() + (float) ((t - t0) / (t1 - t0)) * b.getWidth(); };

    g.setColour (Pal::panelEdge);
    for (double t = t0; t <= t1; t += barLen) g.drawVerticalLine ((int) xOf (t), b.getY(), b.getBottom());
    for (int n = lo; n <= hi; ++n)
        if (n % 12 == 0) g.drawHorizontalLine ((int) (b.getBottom() - (n - lo + 1) * rowH), b.getX(), b.getRight());

    for (const auto& n : notes)
    {
        const float y = b.getBottom() - (float) (n.note - lo + 1) * rowH;
        const float x = xOf (n.startPpq), w = juce::jmax (2.0f, xOf (n.endPpq) - x);
        g.setColour (Pal::accent.interpolatedWith (Pal::accent2, n.velocity / 127.0f));
        g.fillRoundedRectangle (x, y, w, juce::jmax (2.0f, rowH - 1.0f), 1.5f);
    }
    g.setColour (Pal::dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (juce::String ((int) notes.size()) + " notes", getLocalBounds().reduced (6, 4), juce::Justification::topRight);
}

void MidiDragSource::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    const bool empty = proc.getCapturedNotes().empty();
    g.setColour (empty ? Pal::panelEdge : Pal::accent.withAlpha (0.25f));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (empty ? Pal::dim : Pal::accent);
    g.drawRoundedRectangle (b, 6.0f, 1.5f);
    g.setColour (Pal::text);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawFittedText ("Drag MIDI to Cubase", getLocalBounds(), juce::Justification::centred, 1);
}

void MidiDragSource::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6) return;
    proc.drainCapture();
    if (proc.getCapturedNotes().empty()) return;
    dragging = true;
    const bool keep = keepProjectPosition ? keepProjectPosition() : false;
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Stemidi");
    dir.createDirectory();
    auto f = dir.getChildFile ("Stemidi " + juce::Time::getCurrentTime().formatted ("%H-%M-%S") + ".mid");
    if (proc.writeMidiFile (f, ! keep).existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this, [this] { dragging = false; });
    else
        dragging = false;
}

//==============================================================================
AudioToMidiEditor::AudioToMidiEditor (AudioToMidiProcessor& p)
    : AudioProcessorEditor (&p), proc (p), dragSource (p), noteView (p), stemPanel (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);

    modeBox.addItemList (AudioToMidiProcessor::modeNames(), 1);
    addAndMakeVisible (modeBox);
    modeAtt = std::make_unique<ComboAtt> (proc.apvts, "mode", modeBox);

    setupKnob (threshold, "threshold", "Threshold");
    setupKnob (sensitivity, "sensitivity", "Sensitivity");
    setupKnob (minLength, "minLength", "Min Length");
    setupKnob (velocity, "velocity", "Dynamics");
    setupKnob (polyphony, "polyphony", "Max Voices");
    setupKnob (lowNote, "lowNote", "Lowest");
    setupKnob (highNote, "highNote", "Highest");
    setupKnob (transpose, "transpose", "Transpose");
    for (auto* k : { &lowNote, &highNote })
        k->slider.textFromValueFunction = [] (double v) { return juce::MidiMessage::getMidiNoteName ((int) v, true, true, 3); };
    lowNote.slider.updateText(); highNote.slider.updateText();

    instrumentName.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    instrumentName.setColour (juce::Label::textColourId, Pal::accent2);
    addAndMakeVisible (instrumentName);
    for (auto* b : { &chooseButton, &editorButton, &removeButton, &clearButton, &exportButton, &analyseButton })
        addAndMakeVisible (*b);
    chooseButton.onClick = [this] { showInstrumentMenu(); };
    editorButton.onClick = [this] { if (proc.host.isEditorOpen()) proc.host.closeEditor(); else proc.host.showEditor(); };
    removeButton.onClick = [this] { proc.host.unload(); };
    addAndMakeVisible (playInstrument);
    addAndMakeVisible (midiOut);
    playAtt = std::make_unique<ButtonAtt> (proc.apvts, "playInstrument", playInstrument);
    midiOutAtt = std::make_unique<ButtonAtt> (proc.apvts, "midiOut", midiOut);
    setupKnob (mix, "mix", "Instrument Mix");
    setupKnob (midiChannel, "midiChannel", "MIDI Ch");

    recordButton.setColour (juce::ToggleButton::tickColourId, Pal::rec);
    addAndMakeVisible (recordButton);
    recordAtt = std::make_unique<ButtonAtt> (proc.apvts, "record", recordButton);
    clearButton.onClick = [this] { proc.clearCapture(); noteView.repaint(); dragSource.repaint(); setStatus ("Capture cleared."); };
    exportButton.onClick = [this] { exportMidi(); };
    analyseButton.onClick = [this] { analyseAudioFile(); };
    quantizeBox.addItemList (AudioToMidiProcessor::quantizeNames(), 1);
    addAndMakeVisible (quantizeBox);
    quantizeAtt = std::make_unique<ComboAtt> (proc.apvts, "quantize", quantizeBox);
    quantizeLabel.setText ("Quantize", juce::dontSendNotification);
    quantizeLabel.setColour (juce::Label::textColourId, Pal::dim);
    addAndMakeVisible (quantizeLabel);
    keepPosition.setToggleState (true, juce::dontSendNotification);
    addAndMakeVisible (keepPosition);
    dragSource.keepProjectPosition = [this] { return keepPosition.getToggleState(); };
    addAndMakeVisible (dragSource);
    addAndMakeVisible (noteView);

    for (auto* t : { &captureTab, &stemsTab })
    {
        t->setClickingTogglesState (true);
        t->setRadioGroupId (4711);
        t->setColour (juce::TextButton::buttonColourId, Pal::panel);
        t->setColour (juce::TextButton::buttonOnColourId, Pal::accent.withAlpha (0.25f));
        t->setColour (juce::TextButton::textColourOffId, Pal::dim);
        t->setColour (juce::TextButton::textColourOnId, Pal::accent);
        addAndMakeVisible (*t);
    }
    captureTab.onClick = [this] { if (captureTab.getToggleState()) showStemsTab (false); };
    stemsTab.onClick = [this] { if (stemsTab.getToggleState()) showStemsTab (true); };
    addChildComponent (stemPanel);
    stemPanel.onStatus = [this] (const juce::String& m) { setStatus (m); };
    stemPanel.onViewNotes = [this] { showStemsTab (false); noteView.repaint(); dragSource.repaint(); };
    stemPanel.keepProjectPosition = [this] { return keepPosition.getToggleState(); };
    showStemsTab (false);

    keyboard.setAvailableRange (21, 108);
    keyboard.setKeyWidth (11.0f);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, Pal::accent);
    keyboard.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (keyboard);

    status.setColour (juce::Label::textColourId, Pal::dim);
    status.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (status);

    proc.host.addChangeListener (this);
    updateInstrumentLabel();
    setStatus ("Latency " + juce::String (proc.getLatencySamples()) + " samples (compensated by Cubase).");
    setSize (980, 800);
    startTimerHz (25);
}

AudioToMidiEditor::~AudioToMidiEditor()
{
    proc.host.removeChangeListener (this);
    scannerWindow.reset();
    setLookAndFeel (nullptr);
}

void AudioToMidiEditor::setupKnob (Knob& k, const juce::String& paramId, const juce::String& text)
{
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    addAndMakeVisible (k.slider);
    k.label.setText (text, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, Pal::dim);
    k.label.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (k.label);
    k.att = std::make_unique<SliderAtt> (proc.apvts, paramId, k.slider);
}

void AudioToMidiEditor::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg);
    auto title = getLocalBounds().removeFromTop (40).reduced (14, 0);
    g.setColour (Pal::text);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("Stemidi", title, juce::Justification::centredLeft);
    g.setColour (Pal::dim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("stems + audio to MIDI  |  play it through any VST3 instrument  |  " + juce::String (proc.getHostBpm(), 1) + " BPM"
                    + (proc.isHostPlaying() ? "  |  playing" : ""),
                title, juce::Justification::centredRight);

    auto drawPanel = [&] (juce::Rectangle<int> r, const juce::String& name)
    {
        g.setColour (Pal::panel);
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setColour (Pal::panelEdge);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
        g.setColour (Pal::accent);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (name.toUpperCase(), r.reduced (12, 8).removeFromTop (16), juce::Justification::centredLeft);
    };
    drawPanel (detectArea, "1  Detect notes");
    drawPanel (instArea, "2  Replace with instrument");
    drawPanel (capArea, {});

    if (fileHover)
    {
        g.setColour (Pal::accent.withAlpha (0.18f));
        g.fillRect (getLocalBounds());
        g.setColour (Pal::accent);
        g.drawRect (getLocalBounds(), 3);
    }
}

void AudioToMidiEditor::resized()
{
    auto r = getLocalBounds().reduced (12);
    r.removeFromTop (30);
    status.setBounds (r.removeFromBottom (18));
    keyboard.setBounds (r.removeFromBottom (54));
    keyboard.setKeyWidth ((float) keyboard.getWidth() / 52.0f); // 52 white keys from A0 to C8
    r.removeFromBottom (8);

    auto top = r.removeFromTop (262);
    detectArea = top.removeFromLeft (560);
    top.removeFromLeft (10);
    instArea = top;
    r.removeFromTop (10);
    capArea = r;

    // detection panel
    {
        auto a = detectArea.reduced (12);
        a.removeFromTop (24);
        auto row = a.removeFromTop (26);
        modeBox.setBounds (row.removeFromLeft (300));
        a.removeFromTop (8);
        auto placeRow = [] (juce::Rectangle<int> rowArea, std::initializer_list<Knob*> knobs)
        {
            const int w = rowArea.getWidth() / (int) knobs.size();
            for (auto* k : knobs)
            {
                auto cell = rowArea.removeFromLeft (w);
                k->label.setBounds (cell.removeFromTop (16));
                k->slider.setBounds (cell);
            }
        };
        const int h = (a.getHeight() - 8) / 2;
        placeRow (a.removeFromTop (h), { &threshold, &sensitivity, &minLength, &velocity });
        a.removeFromTop (8);
        placeRow (a, { &lowNote, &highNote, &polyphony, &transpose });
    }
    // instrument panel
    {
        auto a = instArea.reduced (12);
        a.removeFromTop (24);
        instrumentName.setBounds (a.removeFromTop (24));
        a.removeFromTop (6);
        auto row = a.removeFromTop (28);
        chooseButton.setBounds (row.removeFromLeft (150)); row.removeFromLeft (6);
        editorButton.setBounds (row.removeFromLeft (100)); row.removeFromLeft (6);
        removeButton.setBounds (row.removeFromLeft (70));
        a.removeFromTop (8);
        auto row2 = a.removeFromTop (24);
        playInstrument.setBounds (row2.removeFromLeft (140));
        midiOut.setBounds (row2.removeFromLeft (140));
        a.removeFromTop (4);
        auto knobs = a.removeFromLeft (220);
        auto c1 = knobs.removeFromLeft (110), c2 = knobs;
        mix.label.setBounds (c1.removeFromTop (16)); mix.slider.setBounds (c1);
        midiChannel.label.setBounds (c2.removeFromTop (16)); midiChannel.slider.setBounds (c2);
    }
    // capture panel
    {
        auto a = capArea.reduced (12);
        auto tabs = a.removeFromTop (22).translated (0, -4);
        captureTab.setBounds (tabs.removeFromLeft (150)); tabs.removeFromLeft (6);
        stemsTab.setBounds (tabs.removeFromLeft (170));
        a.removeFromTop (6);
        stemPanel.setBounds (a);
        auto row = a.removeFromTop (28);
        recordButton.setBounds (row.removeFromLeft (210)); row.removeFromLeft (6);
        clearButton.setBounds (row.removeFromLeft (70)); row.removeFromLeft (6);
        analyseButton.setBounds (row.removeFromLeft (150)); row.removeFromLeft (14);
        quantizeLabel.setBounds (row.removeFromLeft (60));
        quantizeBox.setBounds (row.removeFromLeft (90)); row.removeFromLeft (10);
        keepPosition.setBounds (row.removeFromLeft (170)); row.removeFromLeft (6);
        exportButton.setBounds (row);
        a.removeFromTop (8);
        dragSource.setBounds (a.removeFromRight (170).withSizeKeepingCentre (170, juce::jmin (a.getHeight(), 70)));
        a.removeFromRight (10);
        noteView.setBounds (a);
    }
}

void AudioToMidiEditor::timerCallback()
{
    proc.drainCapture();
    const auto count = proc.getCapturedNotes().size();
    // Only redraw what changed: an idle window costs (almost) nothing.
    if ((count != lastNoteCount || proc.isHostPlaying()) && noteView.isShowing())
    {
        lastNoteCount = count;
        noteView.repaint();
        dragSource.repaint();
    }
    editorButton.setButtonText (proc.host.isEditorOpen() ? "Close Editor" : "Open Editor");
    const auto header = juce::String (proc.getHostBpm(), 1) + (proc.isHostPlaying() ? "p" : "s");
    if (header != lastHeader) { lastHeader = header; repaint (getLocalBounds().removeFromTop (40)); }
}

void AudioToMidiEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updateInstrumentLabel();
}

void AudioToMidiEditor::updateInstrumentLabel()
{
    const bool has = proc.host.hasInstrument();
    instrumentName.setText (has ? proc.host.getInstrumentName() : "No instrument loaded - notes go to MIDI out only",
                            juce::dontSendNotification);
    editorButton.setEnabled (has);
    removeButton.setEnabled (has);
}

void AudioToMidiEditor::setStatus (const juce::String& s) { status.setText (s, juce::dontSendNotification); }

void AudioToMidiEditor::showStemsTab (bool stemsOn)
{
    stemsVisible = stemsOn;
    (stemsOn ? stemsTab : captureTab).setToggleState (true, juce::dontSendNotification);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &recordButton, &clearButton, &analyseButton, &quantizeLabel, &quantizeBox,
                                                                        &keepPosition, &exportButton, &dragSource, &noteView })
        c->setVisible (! stemsOn);
    stemPanel.setVisible (stemsOn);
}

void AudioToMidiEditor::showInstrumentMenu()
{
    auto& known = proc.host.getKnownPlugins();
    juce::PopupMenu menu;
    juce::Array<juce::PluginDescription> instruments;
    for (const auto& d : known.getTypes())
        if (d.isInstrument) instruments.add (d);
    std::sort (instruments.begin(), instruments.end(), [] (const auto& a, const auto& b)
               { return a.manufacturerName.compareIgnoreCase (b.manufacturerName) < 0
                        || (a.manufacturerName == b.manufacturerName && a.name.compareIgnoreCase (b.name) < 0); });

    std::map<juce::String, juce::PopupMenu> byMaker;
    for (int i = 0; i < instruments.size(); ++i)
        byMaker[instruments[i].manufacturerName.isEmpty() ? juce::String ("Other") : instruments[i].manufacturerName]
            .addItem (1000 + i, instruments[i].name + " (" + instruments[i].pluginFormatName + ")");
    for (auto& [maker, sub] : byMaker) menu.addSubMenu (maker, sub);
    if (instruments.isEmpty()) menu.addItem (-1, "No instruments scanned yet", false);
    menu.addSeparator();
    menu.addItem (1, "Scan for plug-ins...");
    menu.addItem (2, "Load instrument from file...");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (chooseButton),
                        [this, instruments] (int id)
                        {
                            if (id == 1) openScanner();
                            else if (id == 2) loadInstrumentFromFile();
                            else if (id >= 1000)
                            {
                                const auto err = proc.host.load (instruments[id - 1000]);
                                setStatus (err.isEmpty() ? "Loaded " + instruments[id - 1000].name : "Error: " + err);
                            }
                        });
}

void AudioToMidiEditor::openScanner()
{
    if (scannerWindow != nullptr) { scannerWindow->toFront (true); return; }

    struct ScanWindow : public juce::DocumentWindow
    {
        ScanWindow (InstrumentHost& h, std::function<void()> onClose)
            : DocumentWindow ("Stemidi - Plug-in Scanner", Pal::panel, DocumentWindow::closeButton), host (h), closeCb (std::move (onClose))
        {
            auto deadMans = h.getSettingsFile().getFile().getSiblingFile ("RecentlyCrashedPluginsList");
            auto* list = new juce::PluginListComponent (h.getFormatManager(), h.getKnownPlugins(), deadMans, &h.getSettingsFile(), true);
            list->setSize (720, 480);
            setUsingNativeTitleBar (true);
            setContentOwned (list, true);
            setResizable (true, false);
            setAlwaysOnTop (true);
            centreWithSize (720, 480);
            setVisible (true);
        }
        void closeButtonPressed() override
        {
            host.saveKnownPlugins();
            auto cb = closeCb;
            juce::MessageManager::callAsync ([cb] { cb(); });
        }
        InstrumentHost& host;
        std::function<void()> closeCb;
    };
    juce::Component::SafePointer<AudioToMidiEditor> safe (this);
    scannerWindow = std::make_unique<ScanWindow> (proc.host, [safe] { if (safe != nullptr) safe->scannerWindow.reset(); });
    setStatus ("Use 'Options > Scan for new or updated VST3 plug-ins', then close the window and choose an instrument.");
}

void AudioToMidiEditor::loadInstrumentFromFile()
{
   #if JUCE_MAC
    const juce::String patterns = "*.vst3;*.component";
   #else
    const juce::String patterns = "*.vst3";
   #endif
    chooser = std::make_unique<juce::FileChooser> ("Choose a VST3 instrument", juce::File(), patterns);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f == juce::File()) return;
                              const auto err = proc.host.loadFromFile (f);
                              setStatus (err.isEmpty() ? "Loaded " + proc.host.getInstrumentName() : "Error: " + err);
                          });
}

void AudioToMidiEditor::exportMidi()
{
    proc.drainCapture();
    if (proc.getCapturedNotes().empty()) { setStatus ("Nothing to export yet."); return; }
    chooser = std::make_unique<juce::FileChooser> ("Export MIDI file",
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Stemidi.mid"),
                                                   "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == juce::File()) return;
                              if (! f.hasFileExtension ("mid")) f = f.withFileExtension ("mid");
                              const auto written = proc.writeMidiFile (f, ! keepPosition.getToggleState());
                              setStatus (written.existsAsFile() ? "Saved " + f.getFullPathName() : "Could not write " + f.getFullPathName());
                          });
}

void AudioToMidiEditor::analyseAudioFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose an audio file to convert", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              if (fc.getResult() != juce::File()) startFileAnalysis (fc.getResult());
                          });
}

void AudioToMidiEditor::startFileAnalysis (const juce::File& f)
{
    if (proc.isAnalysingFile()) { setStatus ("Already analysing a file..."); return; }
    setStatus ("Analysing " + f.getFileName() + "...");
    juce::Component::SafePointer<AudioToMidiEditor> safe (this);
    proc.analyseFile (f, [safe] (juce::String msg)
    {
        if (safe != nullptr) { safe->setStatus (msg + "  (positions assume the file starts at bar 1)"); safe->noteView.repaint(); safe->dragSource.repaint(); }
    });
}

bool AudioToMidiEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg;m4a") || StemSeparator::isModelFileName (juce::File (f))) return true;
    return false;
}

void AudioToMidiEditor::filesDropped (const juce::StringArray& files, int, int)
{
    fileHover = false;
    repaint();
    for (auto& path : files)
    {
        const juce::File f (path);
        if (StemSeparator::isModelFileName (f))
        {
            const auto err = StemSeparator::installModelFile (f);
            setStatus (err.isEmpty() ? "Separation model installed: " + f.getFileName() : err);
            return;
        }
    }
    for (auto& path : files)
    {
        const juce::File f (path);
        if (! f.hasFileExtension ("wav;aif;aiff;flac;mp3;ogg;m4a")) continue;
        if (stemsVisible) stemPanel.separateFile (f);
        else startFileAnalysis (f);
        break;
    }
}
