#include "StemPanel.h"

namespace
{
const juce::Colour kText (0xffe6e8ec), kDim (0xff9aa1ad), kEdge (0xff2c313b), kBg (0xff15171c), kAccent (0xff3fb6a8);

juce::Colour stemColour (const juce::String& n)
{
    if (n == "vocals") return juce::Colour (0xffe86fa0);
    if (n == "drums")  return juce::Colour (0xffe5484d);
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
      midiChip ("MIDI", kAccent), audioChip ("Audio", juce::Colour (0xfff2a33a))
{
    const auto& st = owner.proc.stems.getStems()[(size_t) index];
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

    auto text = getLocalBounds().reduced (14, 6).withTrimmedRight (210);
    g.setColour (st.silent ? kDim : kText);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText (st.displayName(), text.removeFromTop (text.getHeight() / 2), juce::Justification::bottomLeft);
    g.setColour (kDim);
    g.setFont (juce::FontOptions (12.0f));
    juce::String info;
    if (st.silent) info = "silent - no MIDI";
    else info << (int) st.notes.size() << " notes  |  " << st.modeLabel << "  |  ch " << st.channel;
    g.drawText (info, text, juce::Justification::topLeft);
}

void StemPanel::Row::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    r = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (26, r.getHeight() - 8));
    viewButton.setBounds (r.removeFromRight (54));
    r.removeFromRight (6);
    audioChip.setBounds (r.removeFromRight (66));
    r.removeFromRight (6);
    midiChip.setBounds (r.removeFromRight (66));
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

    proc.stems.addChangeListener (this);
    rebuildRows();
    timerCallback();
    startTimerHz (10);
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
        addAndMakeVisible (*rows.back());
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
    cancelButton.setEnabled (busy);
    if (progressBar.isVisible() != busy) { progressBar.setVisible (busy); resized(); }
    progressValue = busy ? (double) proc.stems.getProgress() : 0.0;

    if (busy) stageLabel.setText (proc.stems.getStage(), juce::dontSendNotification);
    else
    {
        const auto m = selectedModel();
        stageLabel.setText (StemSeparator::isModelInstalled (m)
                                ? juce::String ("Separation model installed.")
                                : "The separation model (" + juce::String ((double) StemSeparator::getModelBytes (m) / 1.0e6, 0)
                                      + " MB) downloads the first time you separate.",
                            juce::dontSendNotification);
    }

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
    g.drawFittedText ("Split a song into vocals, drums, bass and other (or 6 stems with guitar and piano).\n"
                      "Every stem is saved as a WAV file and converted to its own MIDI track.\n"
                      "Drop an audio file here, or record this track while Cubase plays.",
                      listArea.reduced (12), juce::Justification::centred, 4);
}

void StemPanel::resized()
{
    auto a = getLocalBounds();
    auto row = a.removeFromTop (28);
    separateFileButton.setBounds (row.removeFromLeft (170)); row.removeFromLeft (6);
    separateRecButton.setBounds (row.removeFromLeft (190)); row.removeFromLeft (6);
    modelBox.setBounds (row.removeFromLeft (330)); row.removeFromLeft (6);
    cancelButton.setBounds (row.removeFromLeft (70)); row.removeFromLeft (6);
    folderButton.setBounds (row);
    a.removeFromTop (6);

    auto row2 = a.removeFromTop (24);
    recordAudio.setBounds (row2.removeFromLeft (290));
    recLabel.setBounds (row2.removeFromLeft (110));
    allAudioChip.setBounds (row2.removeFromRight (130)); row2.removeFromRight (6);
    allMidiChip.setBounds (row2.removeFromRight (130));
    a.removeFromTop (6);

    auto row3 = a.removeFromTop (20);
    if (progressBar.isVisible()) { progressBar.setBounds (row3.removeFromLeft (240).reduced (0, 2)); row3.removeFromLeft (8); }
    stageLabel.setBounds (row3);
    a.removeFromTop (6);

    listArea = a;
    if (rows.empty()) return;
    const int cols = 2;
    const int perCol = ((int) rows.size() + cols - 1) / cols;
    const int colW = (a.getWidth() - 8) / cols;
    const int rowH = juce::jmin (52, (a.getHeight() - (perCol - 1) * 4) / juce::jmax (1, perCol));
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const int c = i / perCol, r = i % perCol;
        rows[(size_t) i]->setBounds (a.getX() + c * (colW + 8), a.getY() + r * (rowH + 4), colW, rowH);
    }
}
