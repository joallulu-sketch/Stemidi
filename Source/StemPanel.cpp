#include "StemPanel.h"

namespace
{
const juce::Colour kText (0xffe6e8ec), kDim (0xff9aa1ad), kEdge (0xff2c313b), kBg (0xff15171c), kAccent (0xff3fb6a8);

juce::Colour stemColour (const juce::String& n)
{
    if (n == "vocals") return juce::Colour (0xffe86fa0);
    if (n == "drums" || n == "kick" || n == "snare" || n == "toms" || n == "cymbals") return juce::Colour (0xffe5484d);
    if (n == "bass")   return juce::Colour (0xff8e7cf0);
    if (n == "guitar") return juce::Colour (0xfff2a33a);
    if (n == "piano")  return juce::Colour (0xff4fb3e8);
    return kAccent;
}

juce::String formatTime (double seconds)
{
    const int s = (int) seconds;
    return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
}
} // namespace

//==============================================================================
void FileDragChip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = isEnabled();
    g.setColour (on ? colour.withAlpha (0.22f) : kEdge);
    g.fillRoundedRectangle (b, 5.0f);
    g.setColour (on ? colour : kDim.withAlpha (0.5f));
    g.drawRoundedRectangle (b, 5.0f, 1.2f);
    g.setColour (on ? kText : kDim);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawFittedText (label, getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
}

void FileDragChip::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || ! isEnabled() || e.getDistanceFromDragStart() < 6 || ! getFiles) return;
    auto files = getFiles();
    if (files.isEmpty()) return;
    dragging = true;
    juce::Component::SafePointer<FileDragChip> safe (this);
    juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, this, [safe] { if (safe != nullptr) safe->dragging = false; });
}

//==============================================================================
StemPanel::Row::Row (StemPanel& o, int i)
    : owner (o), index (i),
      midiChip ("MIDI", kAccent), audioChip ("Audio", juce::Colour (0xfff2a33a)), rebuiltChip ("Rebuilt", juce::Colour (0xff8e7cf0))
{
    const auto& st = owner.proc.stems.getStems()[(size_t) index];
    rebuiltChip.setEnabled (st.rebuiltFile.existsAsFile());
    rebuiltChip.setTooltip (st.rebuiltFile.existsAsFile() ? "Drag the rebuilt, spill-free audio (" + st.rebuiltFile.getFileName() + ") onto an audio track"
                                                         : "Use Rebuild... to play this part through an instrument");
    rebuiltChip.getFiles = [this]
    {
        if (index >= (int) owner.proc.stems.getStems().size()) return juce::StringArray();
        const auto& s = owner.proc.stems.getStems()[(size_t) index];
        return s.rebuiltFile.existsAsFile() ? juce::StringArray { s.rebuiltFile.getFullPathName() } : juce::StringArray();
    };
    rebuildButton.setEnabled (! st.notes.empty());
    rebuildButton.onClick = [this] { owner.showRebuildMenu (index, rebuildButton); };
    addAndMakeVisible (rebuiltChip);
    addAndMakeVisible (rebuildButton);
    midiChip.setEnabled (! st.silent && ! st.notes.empty());
    audioChip.setEnabled (st.wavFile.existsAsFile());
    viewButton.setEnabled (! st.notes.empty());
    midiChip.setTooltip ("Drag onto a MIDI or instrument track in Cubase");
    audioChip.setTooltip ("Drag onto an audio track in Cubase");
    midiChip.getFiles = [this] { return owner.makeMidiFiles (index); };
    audioChip.getFiles = [this]
    {
        if (index >= (int) owner.proc.stems.getStems().size()) return juce::StringArray();
        const auto& s = owner.proc.stems.getStems()[(size_t) index];
        return s.wavFile.existsAsFile() ? juce::StringArray { s.wavFile.getFullPathName() } : juce::StringArray();
    };
    viewButton.onClick = [this]
    {
        if (index >= (int) owner.proc.stems.getStems().size()) return;
        const auto& s = owner.proc.stems.getStems()[(size_t) index];
        owner.proc.setCapturedNotes (s.notes);
        owner.status ("Showing " + s.displayName() + " in MIDI Capture: quantize, export or drag it from there.");
        if (owner.onViewNotes) owner.onViewNotes();
    };
    addAndMakeVisible (midiChip);
    addAndMakeVisible (audioChip);
    addAndMakeVisible (viewButton);
}

void StemPanel::Row::paint (juce::Graphics& g)
{
    if (index >= (int) owner.proc.stems.getStems().size()) return;
    const auto& st = owner.proc.stems.getStems()[(size_t) index];
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (kBg);
    g.fillRoundedRectangle (b, 6.0f);
    const auto c = stemColour (st.name);
    g.setColour (st.silent ? kEdge : c);
    g.fillRoundedRectangle (b.removeFromLeft (5.0f), 2.5f);

    auto text = getLocalBounds().reduced (14, 6).withTrimmedRight (300);
    g.setColour (st.silent ? kDim : kText);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText (st.isDrumPiece() ? "Drums: " + st.displayName() : st.displayName(), text.removeFromTop (text.getHeight() / 2), juce::Justification::bottomLeft);
    g.setColour (kDim);
    g.setFont (juce::FontOptions (12.0f));
    juce::String info;
    if (st.silent) info = "silent - no MIDI";
    else info << (int) st.notes.size() << (st.isDrumPiece() || st.name == "drums" ? " hits | " : " notes | ") << st.modeLabel << " | ch " << st.channel;
    g.drawFittedText (info, text, juce::Justification::topLeft, 1, 0.9f);
}

void StemPanel::Row::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    r = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (26, r.getHeight() - 8));
    rebuildButton.setBounds (r.removeFromRight (72));
    r.removeFromRight (4);
    viewButton.setBounds (r.removeFromRight (46));
    r.removeFromRight (4);
    rebuiltChip.setBounds (r.removeFromRight (62));
    r.removeFromRight (4);
    audioChip.setBounds (r.removeFromRight (54));
    r.removeFromRight (4);
    midiChip.setBounds (r.removeFromRight (50));
}

//==============================================================================
StemPanel::StemPanel (AudioToMidiProcessor& p) : proc (p)
{
    for (auto* b : { &separateFileButton, &separateRecButton, &cancelButton, &folderButton })
        addAndMakeVisible (*b);
    separateFileButton.onClick = [this] { chooseFile(); };
    separateRecButton.onClick = [this]
    {
        const auto err = proc.separateRecordedAudio (selectedModel());
        status (err.isEmpty() ? juce::String ("Separating the recorded track audio...") : err);
    };
    cancelButton.onClick = [this] { proc.stems.cancel(); status ("Cancelling..."); };
    folderButton.onClick = [this]
    {
        auto f = proc.stems.getOutputFolder();
        if (f.isDirectory()) f.revealToUser();
        else status ("No stems folder yet.");
    };

    modelBox.addItemList (StemSeparator::modelNames(), 1);
    modelBox.setSelectedId (1, juce::dontSendNotification);
    modelBox.onChange = [this] { timerCallback(); };
    addAndMakeVisible (modelBox);

    cpuBox.addItemList ({ "CPU: Light", "CPU: Balanced", "CPU: Fastest" }, 1);
    cpuBox.setSelectedId (proc.stemOptions.cpuUse + 1, juce::dontSendNotification);
    cpuBox.setTooltip ("How many processor cores separation may use. Light keeps Cubase fully responsive while it works; "
                       "Fastest finishes sooner. Separation always runs at low priority.");
    cpuBox.onChange = [this] { proc.stemOptions.cpuUse = cpuBox.getSelectedId() - 1; };
    addAndMakeVisible (cpuBox);

    recordAudio.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xffe5484d));
    recordAudio.setToggleState (proc.isRecordingAudioForStems(), juce::dontSendNotification);
    recordAudio.onClick = [this]
    {
        proc.setRecordAudioForStems (recordAudio.getToggleState());
        status (recordAudio.getToggleState()
                    ? "Turn on 'Capture while Cubase plays' and play the song once from start to end, then press 'Separate Recorded Audio'."
                    : "Track audio recording stopped.");
    };
    addAndMakeVisible (recordAudio);

    recLabel.setColour (juce::Label::textColourId, kDim);
    recLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (recLabel);

    progressBar.setColour (juce::ProgressBar::foregroundColourId, kAccent);
    progressBar.setColour (juce::ProgressBar::backgroundColourId, kEdge);
    addAndMakeVisible (progressBar);
    stageLabel.setColour (juce::Label::textColourId, kDim);
    stageLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (stageLabel);

    allMidiChip.getFiles = [this] { return makeMidiFiles (-1); };
    allMidiChip.setTooltip ("Drag every stem's MIDI into Cubase at once (one track per stem)");
    allAudioChip.getFiles = [this]
    {
        juce::StringArray files;
        for (const auto& s : proc.stems.getStems())
            if (! s.silent && s.wavFile.existsAsFile()) files.add (s.wavFile.getFullPathName());
        return files;
    };
    allAudioChip.setTooltip ("Drag every stem's audio into Cubase at once");
    addAndMakeVisible (allMidiChip);
    addAndMakeVisible (allAudioChip);

    const auto& o = proc.stemOptions;
    splitDrums.setToggleState (o.splitDrums, juce::dontSendNotification);
    rebuildDrums.setToggleState (o.rebuildDrums, juce::dontSendNotification);
    songTempo.setToggleState (o.useSongTempo, juce::dontSendNotification);
    alignBars.setToggleState (o.alignToGrid, juce::dontSendNotification);
    splitDrums.setTooltip ("Also split the drums into kick, snare, toms and cymbals (each with its own audio and MIDI). Downloads a 167 MB model once.");
    rebuildDrums.setTooltip ("Re-trigger the cleanest real hit of each drum, so the rebuilt drums have no spill from other instruments");
    songTempo.setTooltip ("Detect the song's tempo and write the MIDI in it. Off: use the Cubase project tempo.");
    alignBars.setTooltip ("Add a short lead-in so the song's first downbeat lands exactly on a bar line in Cubase");
    for (auto* t : { &splitDrums, &rebuildDrums, &songTempo, &alignBars })
    {
        t->setColour (juce::ToggleButton::tickColourId, kAccent);
        t->onClick = [this]
        {
            proc.stemOptions.splitDrums = splitDrums.getToggleState();
            proc.stemOptions.rebuildDrums = rebuildDrums.getToggleState();
            proc.stemOptions.useSongTempo = songTempo.getToggleState();
            proc.stemOptions.alignToGrid = alignBars.getToggleState();
        };
        addAndMakeVisible (*t);
    }
    cleanupLabel.setColour (juce::Label::textColourId, kText);
    cleanupLabel.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (cleanupLabel);
    cleanupSlider.setRange (0.0, 100.0, 1.0);
    cleanupSlider.setTextValueSuffix ("%");
    cleanupSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 46, 20);
    cleanupSlider.setValue (o.cleanup * 100.0, juce::dontSendNotification);
    cleanupSlider.setColour (juce::Slider::trackColourId, kAccent);
    cleanupSlider.setTooltip ("How hard to remove sound that leaks in from other instruments. Higher = cleaner but thinner.");
    cleanupSlider.onValueChange = [this] { proc.stemOptions.cleanup = (float) (cleanupSlider.getValue() / 100.0); };
    addAndMakeVisible (cleanupSlider);

    tempoLabel.setColour (juce::Label::textColourId, kText);
    tempoLabel.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (tempoLabel);
    renderLabel.setColour (juce::Label::textColourId, juce::Colour (0xff8e7cf0));
    renderLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (renderLabel);
    halfButton.setTooltip ("Half the tempo");
    doubleButton.setTooltip ("Double the tempo");
    beatEarlier.setTooltip ("Bar 1 starts one beat earlier");
    beatLater.setTooltip ("Bar 1 starts one beat later");
    reprocessButton.setTooltip ("Apply the options above again without separating from scratch (takes seconds)");
    halfButton.onClick = [this] { const auto& t = proc.stems.getTempo(); reprocess (t.usedBpm / 2.0, t.downbeatSec); };
    doubleButton.onClick = [this] { const auto& t = proc.stems.getTempo(); reprocess (t.usedBpm * 2.0, t.downbeatSec); };
    beatEarlier.onClick = [this] { const auto& t = proc.stems.getTempo(); reprocess (t.usedBpm, juce::jmax (0.0, t.downbeatSec - 60.0 / t.usedBpm)); };
    beatLater.onClick = [this] { const auto& t = proc.stems.getTempo(); reprocess (t.usedBpm, t.downbeatSec + 60.0 / t.usedBpm); };
    reprocessButton.onClick = [this]
    {
        const auto& t = proc.stems.getTempo();
        if (t.songTempoUsed && songTempo.getToggleState()) reprocess (t.usedBpm, t.downbeatSec); // keep any tempo fixes
        else reprocess (0.0, -1.0);
    };
    for (auto* b : { &halfButton, &doubleButton, &beatEarlier, &beatLater, &reprocessButton }) addAndMakeVisible (*b);

    viewport.setViewedComponent (&rowHolder, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    proc.stems.addChangeListener (this);
    rebuildRows();
    timerCallback();
    startTimerHz (8);
}

StemPanel::~StemPanel()
{
    proc.stems.removeChangeListener (this);
}

StemSeparator::Model StemPanel::selectedModel() const
{
    return modelBox.getSelectedId() == 2 ? StemSeparator::Model::SixStems : StemSeparator::Model::FourStems;
}

void StemPanel::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a song to separate into stems", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) separateFile (fc.getResult()); });
}

void StemPanel::separateFile (const juce::File& f)
{
    const auto err = proc.separateFile (f, selectedModel());
    status (err.isEmpty() ? "Separating " + f.getFileName() + "..." : err);
    timerCallback();
}

juce::StringArray StemPanel::makeMidiFiles (int stemIndex)
{
    const auto& list = proc.stems.getStems();
    const double bpm = proc.stems.getBpm();
    const int num = proc.stems.getSigNum(), den = proc.stems.getSigDen();
    const double barLen = num * 4.0 / juce::jmax (1, den);

    // One shared base for every stem so separately dragged parts stay in sync with each other.
    double first = 1.0e12;
    for (const auto& s : list)
        for (const auto& n : s.notes) first = std::min (first, n.startPpq);
    const bool keep = keepProjectPosition ? keepProjectPosition() : false;
    const double base = (keep || first > 1.0e11) ? 0.0 : std::floor (first / barLen + 1.0e-9) * barLen;

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Stemidi")
                   .getChildFile ("Stems MIDI " + juce::Time::getCurrentTime().formatted ("%H-%M-%S"));
    dir.createDirectory();
    juce::StringArray files;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& s = list[(size_t) i];
        if ((stemIndex >= 0 && i != stemIndex) || s.silent || s.notes.empty()) continue;
        const std::vector<NoteTools::Track> tracks { { s.displayName(), s.channel, &s.notes } };
        auto f = dir.getChildFile (s.displayName() + ".mid");
        if (NoteTools::write (NoteTools::build (tracks, bpm, num, den, proc.getQuantizeGrid(), base), f))
            files.add (f.getFullPathName());
    }
    return files;
}

void StemPanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    rebuildRows();
    timerCallback();
    const auto msg = proc.stems.getLastMessage();
    if (msg.isNotEmpty()) status (msg);
}

void StemPanel::rebuildRows()
{
    rows.clear();
    for (int i = 0; i < (int) proc.stems.getStems().size(); ++i)
    {
        rows.push_back (std::make_unique<Row> (*this, i));
        rowHolder.addAndMakeVisible (*rows.back());
    }
    bool anyMidi = false, anyAudio = false;
    for (const auto& s : proc.stems.getStems())
    {
        anyMidi |= ! s.silent && ! s.notes.empty();
        anyAudio |= ! s.silent && s.wavFile.existsAsFile();
    }
    allMidiChip.setEnabled (anyMidi);
    allAudioChip.setEnabled (anyAudio);
    folderButton.setEnabled (proc.stems.getOutputFolder().isDirectory());
    resized();
    repaint();
}

void StemPanel::timerCallback()
{
    const bool busy = proc.stems.isBusy();
    separateFileButton.setEnabled (! busy);
    separateRecButton.setEnabled (! busy && proc.getRecordedAudioSeconds() >= 1.0);
    modelBox.setEnabled (! busy);
    cpuBox.setEnabled (! busy);
    cancelButton.setEnabled (busy);
    if (progressBar.isVisible() != busy) { progressBar.setVisible (busy); resized(); }
    progressValue = busy ? (double) proc.stems.getProgress() : 0.0;

    if (busy) stageLabel.setText (proc.stems.getStage(), juce::dontSendNotification);
    else
    {
        const auto m = selectedModel();
        auto mb = [] (StemSeparator::Model x) { return juce::String ((int) std::lround ((double) StemSeparator::getModelBytes (x) / 1.0e6)) + " MB"; };
        juce::String t = StemSeparator::isModelInstalled (m) ? juce::String ("Separation model installed.")
                                                              : "The separation model (" + mb (m) + ") downloads the first time you separate.";
        if (splitDrums.getToggleState() && ! StemSeparator::isModelInstalled (StemSeparator::Model::DrumPieces))
            t << " The drum-split model (" << mb (StemSeparator::Model::DrumPieces) << ") too.";
        stageLabel.setText (t, juce::dontSendNotification);
    }

    const bool rendering = proc.isRendering();
    const bool canRe = ! busy && proc.stems.hasLastRequest() && ! proc.stems.getStems().empty();
    const bool tempoFix = canRe && proc.stems.getTempo().songTempoUsed;
    reprocessButton.setEnabled (canRe);
    for (auto* b : { &halfButton, &doubleButton, &beatEarlier, &beatLater }) b->setEnabled (tempoFix);
    tempoLabel.setText (tempoText(), juce::dontSendNotification);
    renderLabel.setText (proc.getRenderStatus(), juce::dontSendNotification);
    if (lastRendering && ! rendering && proc.getRenderStatus().isNotEmpty()) status (proc.getRenderStatus());
    lastRendering = rendering;

    const double secs = proc.getRecordedAudioSeconds();
    recordAudio.setToggleState (proc.isRecordingAudioForStems(), juce::dontSendNotification);
    recLabel.setText (secs > 0.0 ? "Recorded " + formatTime (secs) : juce::String(), juce::dontSendNotification);
}

void StemPanel::paint (juce::Graphics& g)
{
    if (! rows.empty()) return;
    g.setColour (kBg);
    g.fillRoundedRectangle (listArea.toFloat(), 6.0f);
    g.setColour (kDim);
    g.setFont (juce::FontOptions (13.0f));
    g.drawFittedText ("Split a song into vocals, drums, bass and other (or 6 stems with guitar and piano),\n"
                      "with the drums split again into kick, snare, toms and cymbals.\n"
                      "Spill from other instruments is cleaned out, the song's tempo is detected,\n"
                      "and every stem is saved as a WAV file plus its own MIDI track.\n"
                      "Drop an audio file here, or record this track while Cubase plays.",
                      listArea.reduced (12), juce::Justification::centred, 6);
}

void StemPanel::resized()
{
    auto a = getLocalBounds();
    auto row = a.removeFromTop (28);
    separateFileButton.setBounds (row.removeFromLeft (170)); row.removeFromLeft (6);
    separateRecButton.setBounds (row.removeFromLeft (190)); row.removeFromLeft (6);
    modelBox.setBounds (row.removeFromLeft (270)); row.removeFromLeft (6);
    cpuBox.setBounds (row.removeFromLeft (128)); row.removeFromLeft (6);
    cancelButton.setBounds (row.removeFromLeft (70)); row.removeFromLeft (6);
    folderButton.setBounds (row);
    a.removeFromTop (6);

    auto opt = a.removeFromTop (24);
    splitDrums.setBounds (opt.removeFromLeft (110));
    rebuildDrums.setBounds (opt.removeFromLeft (240));
    cleanupLabel.setBounds (opt.removeFromLeft (96));
    cleanupSlider.setBounds (opt.removeFromLeft (170));
    opt.removeFromLeft (10);
    songTempo.setBounds (opt.removeFromLeft (130));
    alignBars.setBounds (opt);
    a.removeFromTop (6);

    auto tr = a.removeFromTop (26);
    reprocessButton.setBounds (tr.removeFromRight (100)); tr.removeFromRight (6);
    beatLater.setBounds (tr.removeFromRight (62)); tr.removeFromRight (4);
    beatEarlier.setBounds (tr.removeFromRight (62)); tr.removeFromRight (4);
    doubleButton.setBounds (tr.removeFromRight (36)); tr.removeFromRight (4);
    halfButton.setBounds (tr.removeFromRight (36)); tr.removeFromRight (8);
    tempoLabel.setBounds (tr);
    a.removeFromTop (6);

    auto row2 = a.removeFromTop (24);
    recordAudio.setBounds (row2.removeFromLeft (290));
    recLabel.setBounds (row2.removeFromLeft (110));
    allAudioChip.setBounds (row2.removeFromRight (130)); row2.removeFromRight (6);
    allMidiChip.setBounds (row2.removeFromRight (130));
    a.removeFromTop (6);

    auto row3 = a.removeFromTop (20);
    if (progressBar.isVisible()) { progressBar.setBounds (row3.removeFromLeft (240).reduced (0, 2)); row3.removeFromLeft (8); }
    renderLabel.setBounds (row3.removeFromRight (juce::jmin (420, row3.getWidth() / 2)));
    stageLabel.setBounds (row3);
    a.removeFromTop (6);

    listArea = a;
    viewport.setBounds (a);
    viewport.setVisible (! rows.empty());
    layoutRows();
}

void StemPanel::layoutRows()
{
    if (rows.empty()) { rowHolder.setSize (1, 1); return; }
    const int cols = 2, rowH = 40, gap = 4;
    const int perCol = ((int) rows.size() + cols - 1) / cols;
    const int totalH = perCol * rowH + (perCol - 1) * gap;
    const int w = viewport.getWidth() - (totalH > viewport.getHeight() ? viewport.getScrollBarThickness() + 2 : 0);
    const int colW = (w - 8) / cols;
    rowHolder.setSize (w, totalH);
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const int c = i / perCol, r = i % perCol;
        rows[(size_t) i]->setBounds (c * (colW + 8), r * (rowH + gap), colW, rowH);
    }
}

juce::String StemPanel::tempoText() const
{
    const auto& t = proc.stems.getTempo();
    if (proc.stems.getStems().empty())
        return songTempo.getToggleState() ? "Tempo: detected from the song" : "Tempo: Cubase project tempo";
    juce::String s;
    s << "Tempo " << juce::String (t.usedBpm, 1) << " BPM, " << proc.stems.getSigNum() << "/" << proc.stems.getSigDen();
    if (t.songTempoUsed) s << " (song)";
    else if (t.detected) s << " (project; song is about " << juce::String (t.songBpm, 1) << ")";
    else s << " (project)";
    if (t.leadInSec > 0.0005) s << " | " << juce::String (t.leadInSec, 2) << " s lead-in puts the first downbeat on bar 2";
    else if (t.songTempoUsed) s << " | first downbeat at " << juce::String (t.downbeatSec, 2) << " s";
    return s;
}

void StemPanel::reprocess (double bpm, double downbeat)
{
    const auto err = proc.reprocessStems (bpm, downbeat);
    status (err.isEmpty() ? juce::String ("Re-processing (the separation is reused, so this is quick)...") : err);
    timerCallback();
}

void StemPanel::showRebuildMenu (int index, juce::Component& target)
{
    if (index >= (int) proc.stems.getStems().size()) return;
    const auto st = proc.stems.getStems()[(size_t) index];
    const bool drums = st.isDrumPiece() || st.name == "drums";
    const bool hasInst = proc.host.hasInstrument();
    juce::PopupMenu m;
    m.addSectionHeader ("Rebuild " + st.displayName());
    m.addItem (1, hasInst ? "Play it through " + proc.host.getInstrumentName() + " (panel 2, current preset)"
                          : juce::String ("Play it through an instrument: load one in panel 2 first"),
               hasInst && ! proc.isRendering());
    if (drums)
        m.addItem (2, "Rebuild from its own cleanest hits (re-process)", ! proc.stems.isBusy());
    if (st.rebuiltFile.existsAsFile())
    {
        m.addSeparator();
        m.addItem (3, "Show the rebuilt file");
    }
    m.addSeparator();
    m.addItem (4, drums ? "Tip: Groove Agent SE plays drum MIDI with a real kit" : "Tip: HALion Sonic gives natural bass, keys and strings", false);
    juce::Component::SafePointer<StemPanel> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [safe, index, st] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == 1)
        {
            const auto err = safe->proc.renderStemWithInstrument (index);
            safe->status (err.isEmpty() ? "Rebuilding " + st.displayName() + "..." : err);
        }
        else if (r == 2)
        {
            safe->rebuildDrums.setToggleState (true, juce::sendNotification);
            safe->proc.stemOptions.rebuildDrums = true;
            safe->reprocessButton.triggerClick();
        }
        else if (r == 3) st.rebuiltFile.revealToUser();
    });
}
