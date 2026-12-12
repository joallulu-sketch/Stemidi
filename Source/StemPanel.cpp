#include "StemPanel.h"
#include "ProjectDrop.h"

namespace
{
const juce::Colour kText (0xfff2e6c4), kDim (0xffa89670), kEdge (0xff2e2a22), kBg (0xff141311), kAccent (0xffffb02e);

juce::Colour stemColour (const juce::String& n)
{
    if (n == "vocals" || n == "lead vocals") return juce::Colour (0xffe86fa0);
    if (n == "harmonies") return juce::Colour (0xfff08bd0);
    if (n == "ad-libs") return juce::Colour (0xffc779f0);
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
    g.setColour (on ? colour.withAlpha (hover ? 0.38f : 0.22f) : kEdge);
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
    midiChip.getFiles = [this] { return owner.makeMidiFiles (index); };
    midiChip.onDoubleClick = [this] { owner.dropMidi (index); };
    audioChip.onDoubleClick = [this] { owner.dropAudio (index); };
    rebuiltChip.onDoubleClick = [this] { owner.dropAudio (index, true); };
    midiChip.setTooltip ("Drag onto a MIDI or instrument track in Cubase, or double-click to put it into the project at its position");
    audioChip.setTooltip ("Drag onto an audio track in Cubase, or double-click and paste it into the project at its position");
    previewButton.setEnabled (! st.notes.empty());
    previewButton.setTooltip ("Hear this part played by the current instrument (VST3 or Sampler) right here in Stemidi");
    previewButton.onClick = [this] { owner.previewStem (index); };
    addAndMakeVisible (previewButton);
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

    auto text = getLocalBounds().reduced (14, 6).withTrimmedRight (346);
    g.setColour (st.silent ? kDim : kText);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawFittedText (st.isDrumPiece() ? "Drums: " + st.displayName() : st.displayName(), text.removeFromTop (text.getHeight() / 2), juce::Justification::bottomLeft, 1, 0.8f);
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
    viewButton.setBounds (r.removeFromRight (42));
    r.removeFromRight (4);
    previewButton.setBounds (r.removeFromRight (40));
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

    dropAllMidi.setTooltip ("Puts every stem's MIDI into the Cubase project at the right position (one MIDI file with a track per stem; Cubase imports it into the open project)");
    dropAllAudio.setTooltip ("Copies every stem's audio for Cubase: click an empty spot in the Project window and paste (Cmd+V / Ctrl+V). Each stem lands on its own track at the right position.");
    chordsButton.setTooltip ("Copies the chords played by the instruments for Cubase's chord track: paste into the Project window");
    dropAllMidi.onClick = [this] { dropMidi (-1); };
    dropAllAudio.onClick = [this] { dropAudio (-1); };
    chordsButton.onClick = [this] { copyChords(); };
    for (auto* b : { &dropAllMidi, &dropAllAudio, &chordsButton }) addAndMakeVisible (*b);

    const auto& o = proc.stemOptions;
    splitVocals.setToggleState (o.splitVocals, juce::dontSendNotification);
    chordModel.setToggleState (o.chordModel, juce::dontSendNotification);
    splitVocals.setTooltip ("Separate the lead vocal from the backing vocals, then split the backing into harmonies (sung with the lead) "
                            "and ad-libs (in between). Downloads a 53 MB vocal model and the model runtime once. Needs an Apple silicon Mac or 64-bit Windows.");
    chordModel.setTooltip ("Transcribe piano, guitar, other and harmonies with Spotify's Basic Pitch model: much better chords than the live detector");
    splitDrums.setToggleState (o.splitDrums, juce::dontSendNotification);
    rebuildDrums.setToggleState (o.rebuildDrums, juce::dontSendNotification);
    songTempo.setToggleState (o.useSongTempo, juce::dontSendNotification);
    alignBars.setToggleState (o.alignToGrid, juce::dontSendNotification);
    splitDrums.setTooltip ("Also split the drums into kick, snare, toms and cymbals (each with its own audio and MIDI). Downloads a 167 MB model once.");
    rebuildDrums.setTooltip ("Re-trigger the cleanest real hit of each drum, so the rebuilt drums have no spill from other instruments");
    songTempo.setTooltip ("Detect the song's tempo and write the MIDI in it. Off: use the Cubase project tempo.");
    alignBars.setTooltip ("Add a short lead-in so the song's first downbeat lands exactly on a bar line in Cubase");
    for (auto* t : { &splitDrums, &rebuildDrums, &songTempo, &alignBars, &splitVocals, &chordModel })
    {
        t->setColour (juce::ToggleButton::tickColourId, kAccent);
        t->onClick = [this]
        {
            proc.stemOptions.splitVocals = splitVocals.getToggleState();
            proc.stemOptions.chordModel = chordModel.getToggleState();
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
    dropAllMidi.setEnabled (anyMidi);
    dropAllAudio.setEnabled (anyAudio);
    chordsButton.setEnabled (anyMidi);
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
    splitVocals.setBounds (opt.removeFromLeft (276));
    chordModel.setBounds (opt.removeFromLeft (118));
    splitDrums.setBounds (opt.removeFromLeft (110));
    rebuildDrums.setBounds (opt.removeFromLeft (250));
    opt.removeFromLeft (8);
    cleanupLabel.setBounds (opt.removeFromLeft (96));
    cleanupSlider.setBounds (opt);
    a.removeFromTop (5);

    auto tr = a.removeFromTop (26);
    songTempo.setBounds (tr.removeFromLeft (140));
    alignBars.setBounds (tr.removeFromLeft (200));
    reprocessButton.setBounds (tr.removeFromRight (100)); tr.removeFromRight (6);
    beatLater.setBounds (tr.removeFromRight (62)); tr.removeFromRight (4);
    beatEarlier.setBounds (tr.removeFromRight (62)); tr.removeFromRight (4);
    doubleButton.setBounds (tr.removeFromRight (36)); tr.removeFromRight (4);
    halfButton.setBounds (tr.removeFromRight (36)); tr.removeFromRight (8);
    tempoLabel.setBounds (tr);
    a.removeFromTop (5);

    auto row2 = a.removeFromTop (26);
    recordAudio.setBounds (row2.removeFromLeft (262));
    recLabel.setBounds (row2.removeFromLeft (84));
    allAudioChip.setBounds (row2.removeFromRight (104)); row2.removeFromRight (6);
    allMidiChip.setBounds (row2.removeFromRight (104)); row2.removeFromRight (10);
    chordsButton.setBounds (row2.removeFromRight (160)); row2.removeFromRight (6);
    dropAllAudio.setBounds (row2.removeFromRight (196)); row2.removeFromRight (6);
    dropAllMidi.setBounds (row2.removeFromRight (190));
    a.removeFromTop (5);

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
    const auto instName = proc.instrumentDisplayName();
    const bool hasInst = instName.isNotEmpty() && (! proc.useSampler() || proc.sampler.hasSample());
    juce::PopupMenu m;
    m.addSectionHeader ("Rebuild " + st.displayName());
    m.addItem (1, hasInst ? "Play it through " + instName + (proc.useSampler() ? juce::String() : juce::String (" (panel 2, current preset)"))
                          : juce::String ("Play it through an instrument: load one in panel 2 or drop a sample into the Sampler"),
               hasInst && ! proc.isRendering());
    if (drums)
        m.addItem (2, "Rebuild from its own cleanest hits (re-process)", ! proc.stems.isBusy());
    if (st.rebuiltFile.existsAsFile())
    {
        m.addSeparator();
        m.addItem (3, "Show the rebuilt file");
    }
    m.addSeparator();
    m.addItem (4, drums ? "Tip: Groove Agent SE plays drum MIDI with a real kit" : "Tip: HALion Sonic gives natural bass, keys, brass, synths and strings", false);
    m.addItem (5, "Tip: or drop a sample of the instrument into the Sampler tab", false);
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

//==============================================================================
void StemPanel::dropAudio (int stemIndex, bool rebuilt)
{
    const auto& list = proc.stems.getStems();
    const auto& t = proc.stems.getTempo();
    const double qn = t.songTempoUsed ? 0.0 : proc.stems.getLastRequest().startPpq; // sample 0 of every stem file
    auto hasParts = [&] (const juce::String& name)
    {
        return std::any_of (list.begin(), list.end(), [&] (const StemInfo& s) { return s.parent == name && ! s.silent; });
    };
    std::vector<ProjectDrop::AudioItem> items;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& s = list[(size_t) i];
        if (stemIndex >= 0 && i != stemIndex) continue;
        if (stemIndex < 0 && (s.silent || hasParts (s.name))) continue; // all: the separate parts instead of their sum
        const auto f = rebuilt ? s.rebuiltFile : s.wavFile;
        if (! f.existsAsFile()) continue;
        items.push_back ({ (rebuilt ? "Rebuilt " : "") + (s.isPart() ? s.parent.substring (0, 1).toUpperCase() + s.parent.substring (1) + " - " : juce::String()) + s.displayName(),
                           f, qn, stemColour (s.name) });
    }
    const int n = ProjectDrop::copyAudioToClipboard (items);
   #if JUCE_MAC
    const bool mac = true;
   #else
    const bool mac = false;
   #endif
    if (n == 0) { status ("Nothing to put into the project yet."); return; }
    status (juce::String (n) + (n == 1 ? " audio stem is" : " audio stems are") + " ready: " + ProjectDrop::hint (mac)
            + ". Each stem lands on its own track at its position (bar " + juce::String (1 + qn / (proc.stems.getSigNum() * 4.0 / juce::jmax (1, proc.stems.getSigDen())), 0) + ").");
}

void StemPanel::dropMidi (int stemIndex)
{
    const auto& list = proc.stems.getStems();
    std::vector<NoteTools::Track> tracks;
    juce::String name;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& s = list[(size_t) i];
        if ((stemIndex >= 0 && i != stemIndex) || s.silent || s.notes.empty()) continue;
        tracks.push_back ({ s.displayName(), s.channel, &s.notes });
        name = s.displayName();
    }
    if (tracks.empty()) { status ("No MIDI to put into the project yet."); return; }
    auto folder = proc.stems.getOutputFolder();
    if (! folder.isDirectory()) folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Stemidi");
    const auto dest = folder.getChildFile (stemIndex < 0 ? juce::String ("Stemidi - all MIDI for Cubase.mid") : "Stemidi - " + name + " for Cubase.mid");
    const auto f = ProjectDrop::writeProjectMidi (dest, tracks, proc.stems.getBpm(), proc.stems.getSigNum(), proc.stems.getSigDen(), proc.getQuantizeGrid());
    if (f == juce::File()) { status ("Could not write " + dest.getFullPathName()); return; }
    juce::SystemClipboard::copyTextToClipboard (f.getFullPathName());
   #if JUCE_MAC
    const juce::String findIt = "In the file dialog press Cmd+Shift+G, paste with Cmd+V and press Return";
   #else
    const juce::String findIt = "In the file dialog paste the path with Ctrl+V into the file name box and press Enter";
   #endif
    const auto msg = "Cubase does not let plug-ins add MIDI parts directly, so Stemidi wrote one MIDI file with "
                     + juce::String ((int) tracks.size()) + (tracks.size() == 1 ? " track" : " tracks") + " at the correct project positions:\n\n"
                     + f.getFullPathName() + "\n\n"
                     "1. In Cubase choose File > Import > MIDI File...\n"
                     "2. " + findIt + " (the path is already copied).\n"
                     "3. When Cubase asks whether to create a new project, choose No.\n\n"
                     "Each stem arrives on its own MIDI track starting at the right bar. Tip: dragging the MIDI chip onto a track also works.";
    juce::Component::SafePointer<StemPanel> safe (this);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::InfoIcon)
                                      .withTitle ("Put the MIDI into your Cubase project").withMessage (msg)
                                      .withButton ("OK").withButton ("Show the file").withAssociatedComponent (this),
                                  [f] (int r) { if (r == 2) f.revealToUser(); });
    status ("MIDI file ready for File > Import > MIDI File (path copied): " + f.getFileName());
}

void StemPanel::copyChords()
{
    const auto& list = proc.stems.getStems();
    std::vector<const std::vector<CapturedNote>*> harmony;
    const std::vector<CapturedNote>* bass = nullptr;
    for (const auto& s : list)
    {
        if (s.silent || s.notes.empty()) continue;
        if (s.name == "piano" || s.name == "guitar" || s.name == "other" || s.name == "harmonies") harmony.push_back (&s.notes);
        if (s.name == "bass") bass = &s.notes;
    }
    if (harmony.empty()) { status ("No chord instruments found (piano, guitar, other or harmonies)."); return; }
    const auto chords = ProjectDrop::detectChords (harmony, bass, proc.stems.getSigNum());
    const int n = ProjectDrop::copyChordsToClipboard (chords);
   #if JUCE_MAC
    const bool mac = true;
   #else
    const bool mac = false;
   #endif
    if (n == 0) { status ("No clear chords found."); return; }
    juce::String first;
    for (size_t i = 0; i < chords.size() && i < 6; ++i) first << chords[i].name() << " ";
    status (juce::String (n) + " chords copied (" + first.trim() + "...): add a Chord track in Cubase, then " + ProjectDrop::hint (mac) + ".");
}

void StemPanel::previewStem (int stemIndex)
{
    const auto& list = proc.stems.getStems();
    if (stemIndex < 0 || stemIndex >= (int) list.size()) return;
    const auto& s = list[(size_t) stemIndex];
    if (proc.isPreviewing() && proc.getPreviewName() == s.displayName()) { proc.stopPreview(); status ("Preview stopped."); return; }
    const auto inst = proc.instrumentDisplayName();
    if (inst.isEmpty()) { status ("Load an instrument in panel 2 or drop a sample into the Sampler to hear this part."); return; }
    proc.startPreview (s.notes, proc.stems.getBpm(), s.channel, s.displayName());
    status ("Playing " + s.displayName() + " with " + inst + " (first minute). Press Play again to stop.");
}
