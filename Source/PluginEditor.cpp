#include "PluginEditor.h"
#include "ProjectDrop.h"

using namespace Theme;

//==============================================================================
void NoteView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    drawLcd (g, b);
    b = b.reduced (6.0f);
    const auto& notes = proc.getCapturedNotes();
    if (notes.empty())
    {
        g.setColour (lcdText.withAlpha (0.8f));
        g.setFont (font (13.0f, false));
        g.drawFittedText ("NO MIDI CAPTURED YET\nPress REC and play your Cubase project, or drop an audio file here.",
                          getLocalBounds().reduced (12), juce::Justification::centred, 3);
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

    g.setColour (lcdDim.withAlpha (0.7f));
    for (double t = t0; t <= t1; t += barLen) g.drawVerticalLine ((int) xOf (t), b.getY(), b.getBottom());
    for (int n = lo; n <= hi; ++n)
        if (n % 12 == 0) g.drawHorizontalLine ((int) (b.getBottom() - (n - lo + 1) * rowH), b.getX(), b.getRight());

    for (const auto& n : notes)
    {
        const float y = b.getBottom() - (float) (n.note - lo + 1) * rowH;
        const float x = xOf (n.startPpq), w = juce::jmax (2.0f, xOf (n.endPpq) - x);
        g.setColour (lcdText.withAlpha (0.45f + 0.55f * (float) n.velocity / 127.0f));
        g.fillRoundedRectangle (x, y, w, juce::jmax (2.0f, rowH - 1.0f), 1.5f);
    }
    g.setColour (lcdText);
    g.setFont (font (11.0f));
    g.drawText (juce::String ((int) notes.size()) + " NOTES", getLocalBounds().reduced (10, 6), juce::Justification::topRight);
}

void MidiDragSource::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (2.0f);
    const bool empty = proc.getCapturedNotes().empty();
    dropShadow (g, b, 8.0f, 6, 0.8f, { 0, 3 });
    fillGold (g, b, 8.0f);
    if (empty) { g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (b, 8.0f); }
    drawEngraved (g, "DRAG MIDI", getLocalBounds().withTrimmedBottom (getHeight() / 2), juce::Justification::centredBottom, 15.0f, true);
    drawEngraved (g, "to Cubase  |  double-click", getLocalBounds().withTrimmedTop (getHeight() / 2 + 2), juce::Justification::centredTop, 11.0f, true);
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
void TunerDial::update()
{
    // needle follows the highest note shown on the keyboard display (detected or previewed)
    int top = -1;
    for (int n = 127; n >= 0 && top < 0; --n)
        if (proc.keyboardState.isNoteOnForChannels (0xffff, n)) top = n;
    const float target = top >= 0 ? juce::jlimit (0.0f, 1.0f, (float) (top - 21) / 87.0f) : needle;
    juce::String l1 = juce::String (proc.getHostBpm(), 1) + " BPM   " + (proc.isHostPlaying() ? "PLAYING" : "STOPPED");
    if (top >= 0) l1 << "   " << juce::MidiMessage::getMidiNoteName (top, true, true, 3);
    const auto inst = proc.instrumentDisplayName();
    juce::String l2 = proc.isPreviewing() ? "PREVIEW: " + proc.getPreviewName().toUpperCase()
                                          : (inst.isEmpty() ? juce::String ("NO INSTRUMENT") : inst.toUpperCase());
    const float next = needle + (target - needle) * 0.35f;
    if (std::abs (next - needle) > 0.002f || l1 != line1 || l2 != line2) { needle = next; line1 = l1; line2 = l2; repaint(); }
}

void TunerDial::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawLcd (g, r);
    auto in = r.reduced (10.0f, 8.0f);
    // frequency-style scale: one mark per octave of the 88 keys
    auto scaleArea = in.removeFromBottom (in.getHeight() * 0.42f);
    g.setColour (lcdText.withAlpha (0.85f));
    g.setFont (font (10.0f, false));
    for (int k = 0; k <= 87; ++k)
    {
        const float x = scaleArea.getX() + scaleArea.getWidth() * (float) k / 87.0f;
        const bool c = (k + 21) % 12 == 0;
        g.drawVerticalLine ((int) x, scaleArea.getBottom() - (c ? 12.0f : 5.0f), scaleArea.getBottom());
        if (c) g.drawText ("C" + juce::String ((k + 21) / 12 - 1), juce::Rectangle<float> (x - 12, scaleArea.getY(), 24, 12).toNearestInt(), juce::Justification::centred);
    }
    // red needle with glow
    const float nx = scaleArea.getX() + scaleArea.getWidth() * needle;
    g.setColour (ledRed.withAlpha (0.3f));
    g.fillRect (nx - 3.0f, r.getY() + 6.0f, 6.0f, r.getHeight() - 12.0f);
    g.setColour (ledRed);
    g.fillRect (nx - 1.0f, r.getY() + 6.0f, 2.0f, r.getHeight() - 12.0f);
    g.setColour (lcdText);
    g.setFont (font (15.0f));
    g.drawFittedText (line1, in.removeFromTop (in.getHeight() * 0.5f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    g.setFont (font (12.5f, false));
    g.drawFittedText (line2, in.toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
}

//==============================================================================
AudioToMidiEditor::AudioToMidiEditor (AudioToMidiProcessor& p)
    : AudioProcessorEditor (&p), proc (p), dial (p), dragSource (p), noteView (p), stemPanel (p), samplerPanel (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);
    body.setLookAndFeel (&lnf);
    addAndMakeVisible (body);

    // transport keys
    for (auto* k : { &recKey, &playKey, &stopKey, &ejectKey }) body.addAndMakeVisible (*k);
    recKey.setClickingTogglesState (true);
    recAtt = std::make_unique<ButtonAtt> (proc.apvts, "record", recKey);
    recKey.setTooltip ("Capture: record the detected notes while Cubase plays");
    playKey.setTooltip ("Preview: play the captured notes (or a demo phrase) through the instrument, right here in Stemidi");
    stopKey.setTooltip ("Stop the preview");
    ejectKey.setTooltip ("Clear the captured notes");
    playKey.onClick = [this] { playPressed(); };
    stopKey.onClick = [this] { proc.stopPreview(); keyboard.repaint(); };
    ejectKey.onClick = [this] { proc.clearCapture(); noteView.repaint(); dragSource.repaint(); setStatus ("Capture cleared."); };

    for (auto* t : { &captureTab, &stemsTab, &samplerTab })
    {
        t->setClickingTogglesState (true);
        t->setRadioGroupId (4711);
        body.addAndMakeVisible (*t);
    }
    captureTab.onClick = [this] { if (captureTab.getToggleState()) showTab (0); };
    stemsTab.onClick = [this] { if (stemsTab.getToggleState()) showTab (1); };
    samplerTab.onClick = [this] { if (samplerTab.getToggleState()) showTab (2); };

    body.addAndMakeVisible (leftSpeaker);
    body.addAndMakeVisible (rightSpeaker);
    body.addAndMakeVisible (vuIn);
    body.addAndMakeVisible (vuOut);
    body.addAndMakeVisible (dial);

    modeBox.addItemList (AudioToMidiProcessor::modeNames(), 1);
    body.addAndMakeVisible (modeBox);
    modeAtt = std::make_unique<ComboAtt> (proc.apvts, "mode", modeBox);

    setupKnob (threshold, "threshold", "THRESHOLD");
    setupKnob (sensitivity, "sensitivity", "SENSITIVITY");
    setupKnob (minLength, "minLength", "MIN LENGTH");
    setupKnob (velocity, "velocity", "DYNAMICS");
    setupKnob (polyphony, "polyphony", "MAX VOICES");
    setupKnob (lowNote, "lowNote", "LOWEST");
    setupKnob (highNote, "highNote", "HIGHEST");
    setupKnob (transpose, "transpose", "TRANSPOSE");
    for (auto* k : { &lowNote, &highNote })
        k->slider.textFromValueFunction = [] (double v) { return juce::MidiMessage::getMidiNoteName ((int) v, true, true, 3); };
    lowNote.slider.updateText(); highNote.slider.updateText();

    instrumentName.setFont (font (14.0f));
    instrumentName.setColour (juce::Label::textColourId, lcdText);
    instrumentName.setInterceptsMouseClicks (false, false);
    body.addAndMakeVisible (instrumentName);
    sourceBox.addItemList ({ "VST3 instrument", "Stemidi Sampler" }, 1);
    sourceBox.setTooltip ("What plays the notes: a VST3 instrument (HALion Sonic, Groove Agent, ...) or the built-in Sampler");
    body.addAndMakeVisible (sourceBox);
    sourceAtt = std::make_unique<ComboAtt> (proc.apvts, "instSource", sourceBox);
    sourceBox.onChange = [this] { updateInstrumentLabel(); };
    for (auto* b : { &chooseButton, &editorButton, &removeButton, &previewButton, &exportButton, &analyseButton, &dropCapture })
        body.addAndMakeVisible (*b);
    chooseButton.onClick = [this] { showInstrumentMenu(); };
    editorButton.onClick = [this] { if (proc.host.isEditorOpen()) proc.host.closeEditor(); else proc.host.showEditor(); };
    removeButton.onClick = [this] { proc.host.unload(); };
    previewButton.setTooltip ("Hear the instrument (or sampler) with a short chord and melody phrase. Each stem also has its own Play button.");
    previewButton.onClick = [this]
    {
        if (proc.isPreviewing()) { proc.stopPreview(); return; }
        if (proc.instrumentDisplayName().isEmpty()) { setStatus ("Choose an instrument or drop a sample into the Sampler first."); return; }
        proc.startDemoPreview (false);
        setStatus ("Previewing " + proc.instrumentDisplayName() + ". Play the keyboard below to try it yourself.");
    };
    body.addAndMakeVisible (playInstrument);
    body.addAndMakeVisible (midiOut);
    playAtt = std::make_unique<ButtonAtt> (proc.apvts, "playInstrument", playInstrument);
    midiOutAtt = std::make_unique<ButtonAtt> (proc.apvts, "midiOut", midiOut);
    setupKnob (mix, "mix", "MIX");
    setupKnob (midiChannel, "midiChannel", "MIDI CH");

    exportButton.onClick = [this] { exportMidi(); };
    analyseButton.onClick = [this] { analyseAudioFile(); };
    dropCapture.setTooltip ("Put the captured MIDI into the Cubase project at its position (Cubase imports it into the open project)");
    dropCapture.onClick = [this] { dropCaptureIntoProject(); };
    quantizeBox.addItemList (AudioToMidiProcessor::quantizeNames(), 1);
    body.addAndMakeVisible (quantizeBox);
    quantizeAtt = std::make_unique<ComboAtt> (proc.apvts, "quantize", quantizeBox);
    quantizeLabel.setText ("QUANTIZE", juce::dontSendNotification);
    quantizeLabel.setFont (font (12.0f));
    quantizeLabel.setColour (juce::Label::textColourId, goldLight);
    body.addAndMakeVisible (quantizeLabel);
    keepPosition.setToggleState (true, juce::dontSendNotification);
    body.addAndMakeVisible (keepPosition);
    dragSource.keepProjectPosition = [this] { return keepPosition.getToggleState(); };
    dragSource.onDoubleClick = [this] { dropCaptureIntoProject(); };
    dragSource.setTooltip ("Drag onto a MIDI or instrument track in Cubase, or double-click to put it into the project");
    body.addAndMakeVisible (dragSource);
    body.addAndMakeVisible (noteView);

    body.addChildComponent (stemPanel);
    stemPanel.onStatus = [this] (const juce::String& m) { setStatus (m); };
    stemPanel.onViewNotes = [this] { showTab (0); noteView.repaint(); dragSource.repaint(); };
    stemPanel.keepProjectPosition = [this] { return keepPosition.getToggleState(); };
    body.addChildComponent (samplerPanel);
    samplerPanel.onStatus = [this] (const juce::String& m) { setStatus (m); };
    samplerPanel.onSourceChanged = [this] { updateInstrumentLabel(); };
    showTab (0);

    keyboard.setAvailableRange (21, 108);
    keyboard.setMidiChannel (1);
    keyboard.setMidiChannelsToDisplay (0xffff);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, lcdText.withAlpha (0.85f));
    keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xfff4ecd8));
    keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff111113));
    keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff6b5a3a));
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, gold.withAlpha (0.35f));
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::black.withAlpha (0.5f));
    body.addAndMakeVisible (keyboard);

    status.setColour (juce::Label::textColourId, lcdText);
    status.setFont (font (12.5f, false));
    body.addAndMakeVisible (status);

    proc.host.addChangeListener (this);
    updateInstrumentLabel();
    setStatus ("Latency " + juce::String (proc.getLatencySamples()) + " samples (compensated by Cubase). Play the keyboard to hear the instrument.");

    setResizable (true, true);
    setResizeLimits (kDesignW / 2, kDesignH / 2, kDesignW * 2, kDesignH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) kDesignW / kDesignH);
    setSize (juce::roundToInt (kDesignW * 0.82f), juce::roundToInt (kDesignH * 0.82f));
    startTimerHz (25);
}

AudioToMidiEditor::~AudioToMidiEditor()
{
    proc.host.removeChangeListener (this);
    scannerWindow.reset();
    body.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void AudioToMidiEditor::setupKnob (Knob& k, const juce::String& paramId, const juce::String& text)
{
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 15);
    body.addAndMakeVisible (k.slider);
    k.label.setText (text, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, goldLight);
    k.label.setFont (font (11.5f));
    body.addAndMakeVisible (k.label);
    k.att = std::make_unique<SliderAtt> (proc.apvts, paramId, k.slider);
}

void AudioToMidiEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff050505));
}

void AudioToMidiEditor::resized()
{
    scale = juce::jmin ((float) getWidth() / kDesignW, (float) getHeight() / kDesignH);
    body.setBounds (0, 0, kDesignW, kDesignH);
    body.setTransform (juce::AffineTransform::scale (scale));
    layoutBody();
}

void AudioToMidiEditor::paintBody (juce::Graphics& g)
{
    const auto W = (float) kDesignW, H = (float) kDesignH;
    g.fillAll (juce::Colour (0xff050505));

    // carry handle: chrome bar on gold-capped posts
    {
        const float hx0 = 300.0f, hx1 = 900.0f;
        for (float x : { hx0, hx1 - 46.0f })
        {
            auto post = juce::Rectangle<float> (x, 14.0f, 46.0f, 46.0f);
            dropShadow (g, post, 8.0f, 6, 0.8f, { 0, 3 });
            fillGold (g, post, 8.0f);
            drawScrew (g, post.getCentre().translated (0, 6), 4.0f, 0.6f);
        }
        auto bar = juce::Rectangle<float> (hx0 + 20.0f, 6.0f, hx1 - hx0 - 40.0f, 22.0f);
        dropShadow (g, bar, 11.0f, 8, 0.8f, { 0, 4 });
        juce::ColourGradient cg (juce::Colour (0xfff1f2f4), 0, bar.getY(), juce::Colour (0xff4a4d53), 0, bar.getBottom(), false);
        cg.addColour (0.35, chrome);
        cg.addColour (0.6, juce::Colour (0xff8a8e95));
        g.setGradientFill (cg);
        g.fillRoundedRectangle (bar, 11.0f);
        // rubber grip
        auto grip = bar.reduced (bar.getWidth() * 0.3f, 3.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2a2e), 0, grip.getY(), juce::Colour (0xff070708), 0, grip.getBottom(), false));
        g.fillRoundedRectangle (grip, 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        for (float x = grip.getX() + 6; x < grip.getRight() - 4; x += 6) g.drawVerticalLine ((int) x, grip.getY() + 3, grip.getBottom() - 3);
    }

    // the boombox body
    auto bodyR = juce::Rectangle<float> (4.0f, 44.0f, W - 8.0f, H - 48.0f);
    dropShadow (g, bodyR, 34.0f, 16, 0.9f, { 0, 6 });
    fillLacquer (g, bodyR, 34.0f);
    // gold pinstripe trim
    g.setColour (gold.withAlpha (0.85f));
    g.drawRoundedRectangle (bodyR.reduced (9.0f), 27.0f, 2.0f);
    g.setColour (goldDeep);
    g.drawRoundedRectangle (bodyR.reduced (12.0f), 24.0f, 1.0f);
    for (auto c : { juce::Point<float> (30, 70), juce::Point<float> (W - 30, 70), juce::Point<float> (30, H - 30), juce::Point<float> (W - 30, H - 30) })
        drawScrew (g, c, 5.0f, 0.7f);

    // top deck: transport key bed
    drawInset (g, deckArea.toFloat(), 8.0f);

    // name plate
    {
        auto pr = plateArea.toFloat();
        dropShadow (g, pr, 6.0f, 6, 0.8f, { 0, 3 });
        fillGold (g, pr, 6.0f);
        drawEngraved (g, "STEMIDI", plateArea.withTrimmedBottom (14), juce::Justification::centred, 26.0f, true);
        drawEngraved (g, "STEREO STEM SEPARATOR  -  AUDIO TO MIDI  -  INSTRUMENT REPLACER", plateArea.withTrimmedTop (plateArea.getHeight() - 18),
                      juce::Justification::centred, 9.5f, true);
        drawScrew (g, { pr.getX() + 10, pr.getCentreY() }, 3.5f, 0.3f);
        drawScrew (g, { pr.getRight() - 10, pr.getCentreY() }, 3.5f, 1.2f);
    }

    // panels
    auto panel = [&] (juce::Rectangle<int> r, const juce::String& title)
    {
        drawInset (g, r.toFloat(), 10.0f);
        if (title.isNotEmpty())
            drawEngraved (g, title, r.reduced (14, 6).removeFromTop (16), juce::Justification::centredLeft, 12.0f, false);
    };
    panel (detectArea, "1  DETECT NOTES");
    panel (instArea, "2  INSTRUMENT");
    drawLcd (g, instrumentName.getBounds().toFloat().expanded (4.0f, 3.0f));

    // cassette door: chrome frame and tinted glass
    {
        auto cr = cassetteArea.toFloat();
        dropShadow (g, cr, 12.0f, 10, 0.9f, { 0, 4 });
        juce::ColourGradient frame (juce::Colour (0xffe4e6ea), 0, cr.getY(), juce::Colour (0xff3e4146), 0, cr.getBottom(), false);
        frame.addColour (0.5, chromeDark);
        g.setGradientFill (frame);
        g.fillRoundedRectangle (cr, 12.0f);
        auto glass = cr.reduced (6.0f);
        g.setColour (juce::Colour (0xff09090b));
        g.fillRoundedRectangle (glass, 8.0f);
        g.setColour (gold.withAlpha (0.55f));
        g.drawRoundedRectangle (glass.reduced (1.0f), 8.0f, 1.2f);
        for (auto c : { cr.getTopLeft().translated (14, 14), cr.getTopRight().translated (-14, 14), cr.getBottomLeft().translated (14, -14), cr.getBottomRight().translated (-14, -14) })
            drawScrew (g, c, 3.0f, 0.4f);
    }

    // keyboard bed and status LCD
    {
        auto kb = keyboard.getBounds().toFloat().expanded (6.0f, 6.0f);
        drawInset (g, kb, 6.0f);
        drawLcd (g, status.getBounds().toFloat().expanded (6.0f, 3.0f));
    }

}

void AudioToMidiEditor::paintOverlay (juce::Graphics& g)
{
    // reflection on the cassette glass (over the content, very subtle)
    auto glass = cassetteArea.toFloat().reduced (6.0f);
    juce::Path sheen;
    sheen.startNewSubPath (glass.getX(), glass.getY());
    sheen.lineTo (glass.getX() + glass.getWidth() * 0.35f, glass.getY());
    sheen.lineTo (glass.getX() + glass.getWidth() * 0.20f, glass.getBottom());
    sheen.lineTo (glass.getX(), glass.getBottom());
    sheen.closeSubPath();
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.035f), glass.getX(), glass.getY(),
                                             juce::Colours::transparentWhite, glass.getX() + glass.getWidth() * 0.3f, glass.getBottom(), false));
    g.fillPath (sheen);

    if (fileHover)
    {
        g.setColour (gold.withAlpha (0.14f));
        g.fillRect (body.getLocalBounds());
        g.setColour (gold);
        g.drawRoundedRectangle (body.getLocalBounds().toFloat().reduced (6.0f), 30.0f, 3.0f);
    }
}

void AudioToMidiEditor::layoutBody()
{
    const int W = kDesignW, H = kDesignH;
    // top key bed
    deckArea = { 300, 62, 600, 44 };
    {
        auto r = deckArea.reduced (8, 6);
        for (auto* k : { &recKey, &playKey, &stopKey, &ejectKey }) { k->setBounds (r.removeFromLeft (76)); r.removeFromLeft (4); }
        r.removeFromLeft (14);
        const int tw = (r.getWidth() - 8) / 3;
        captureTab.setBounds (r.removeFromLeft (tw)); r.removeFromLeft (4);
        stemsTab.setBounds (r.removeFromLeft (tw)); r.removeFromLeft (4);
        samplerTab.setBounds (r);
    }

    // speakers and the centre section
    const int upperY = 116, upperH = 330;
    leftSpeaker.setBounds (28, upperY - 44, 262, upperH + 44);
    rightSpeaker.setBounds (W - 28 - 262, upperY - 44, 262, upperH + 44);
    const int cx = 302, cw = W - 2 * cx;
    plateArea = { cx, upperY, cw, 50 };
    auto dialRow = juce::Rectangle<int> (cx, upperY + 58, cw, 92);
    vuOut.setBounds (dialRow.removeFromRight (116)); dialRow.removeFromRight (6);
    vuIn.setBounds (dialRow.removeFromRight (116)); dialRow.removeFromRight (8);
    dial.setBounds (dialRow);

    detectArea = { cx, upperY + 158, cw, upperH - 158 + 12 };
    {
        auto a = detectArea.reduced (12, 8);
        auto top = a.removeFromTop (22);
        modeBox.setBounds (top.withTrimmedLeft (140).removeFromLeft (250));
        a.removeFromTop (4);
        auto place = [] (juce::Rectangle<int> rowArea, std::initializer_list<Knob*> knobs)
        {
            const int w = rowArea.getWidth() / (int) knobs.size();
            for (auto* k : knobs)
            {
                auto cell = rowArea.removeFromLeft (w);
                k->label.setBounds (cell.removeFromTop (14));
                k->slider.setBounds (cell);
            }
        };
        place (a, { &threshold, &sensitivity, &minLength, &velocity, &lowNote, &highNote, &polyphony, &transpose });
    }

    // instrument strip
    instArea = { 28, upperY + upperH + 12, W - 56, 100 };
    {
        auto a = instArea.reduced (14, 8);
        a.removeFromTop (18);
        a.setTop (instArea.getY() + 8);
        auto knobs = a.removeFromRight (170);
        auto c1 = knobs.removeFromLeft (85), c2 = knobs;
        mix.label.setBounds (c1.removeFromTop (13)); mix.slider.setBounds (c1);
        midiChannel.label.setBounds (c2.removeFromTop (13)); midiChannel.slider.setBounds (c2);
        a.removeFromTop (20);
        auto row1 = a.removeFromTop (28);
        instrumentName.setBounds (row1.removeFromLeft (330).reduced (4, 2));
        row1.removeFromLeft (10);
        sourceBox.setBounds (row1.removeFromLeft (170)); row1.removeFromLeft (8);
        chooseButton.setBounds (row1.removeFromLeft (150)); row1.removeFromLeft (6);
        editorButton.setBounds (row1.removeFromLeft (110)); row1.removeFromLeft (6);
        removeButton.setBounds (row1.removeFromLeft (80)); row1.removeFromLeft (6);
        previewButton.setBounds (row1.removeFromLeft (90));
        a.removeFromTop (8);
        auto row2 = a.removeFromTop (24);
        row2.removeFromLeft (4);
        playInstrument.setBounds (row2.removeFromLeft (160));
        midiOut.setBounds (row2.removeFromLeft (160));
    }

    // cassette door (tab content)
    cassetteArea = { 28, instArea.getBottom() + 12, W - 56, 0 };
    const int kbY = H - 96;
    cassetteArea.setBottom (kbY - 14);
    auto content = cassetteArea.reduced (20, 18);
    stemPanel.setBounds (content);
    samplerPanel.setBounds (content);
    {
        auto a = content;
        auto row = a.removeFromTop (28);
        analyseButton.setBounds (row.removeFromLeft (170)); row.removeFromLeft (14);
        quantizeLabel.setBounds (row.removeFromLeft (72));
        quantizeBox.setBounds (row.removeFromLeft (96)); row.removeFromLeft (14);
        keepPosition.setBounds (row.removeFromLeft (200)); row.removeFromLeft (6);
        exportButton.setBounds (row.removeFromRight (110)); row.removeFromRight (6);
        dropCapture.setBounds (row.removeFromRight (160));
        a.removeFromTop (10);
        dragSource.setBounds (a.removeFromRight (190).withSizeKeepingCentre (190, juce::jmin (a.getHeight(), 84)));
        a.removeFromRight (12);
        noteView.setBounds (a);
    }

    keyboard.setBounds (40, kbY, W - 80, 56);
    keyboard.setKeyWidth ((float) keyboard.getWidth() / 52.0f);
    status.setBounds (48, H - 32, W - 96, 18);
}

void AudioToMidiEditor::timerCallback()
{
    proc.drainCapture();
    const auto count = proc.getCapturedNotes().size();
    if ((count != lastNoteCount || proc.isHostPlaying()) && noteView.isShowing())
    {
        lastNoteCount = count;
        noteView.repaint();
        dragSource.repaint();
    }
    editorButton.setButtonText (proc.host.isEditorOpen() ? "Close Editor" : "Open Editor");
    previewButton.setButtonText (proc.isPreviewing() ? "Stop" : "Preview");
    const float out = proc.getOutputLevel(), in = proc.getInputLevel();
    leftSpeaker.setLevel (out);
    rightSpeaker.setLevel (out);
    vuIn.setLevel (in);
    vuOut.setLevel (out);
    dial.update();
}

void AudioToMidiEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updateInstrumentLabel();
}

void AudioToMidiEditor::updateInstrumentLabel()
{
    const bool has = proc.host.hasInstrument();
    const bool sampler = proc.useSampler();
    instrumentName.setText (sampler ? proc.sampler.describe()
                                    : (has ? proc.host.getInstrumentName() : juce::String ("No instrument - notes go to MIDI out only")),
                            juce::dontSendNotification);
    chooseButton.setEnabled (! sampler);
    editorButton.setEnabled (has && ! sampler);
    removeButton.setEnabled (has && ! sampler);
}

void AudioToMidiEditor::setStatus (const juce::String& s) { status.setText (s, juce::dontSendNotification); }

void AudioToMidiEditor::showTab (int tab)
{
    currentTab = tab;
    (tab == 1 ? stemsTab : tab == 2 ? samplerTab : captureTab).setToggleState (true, juce::dontSendNotification);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &analyseButton, &quantizeLabel, &quantizeBox, &keepPosition, &exportButton,
                                                                        &dropCapture, &dragSource, &noteView })
        c->setVisible (tab == 0);
    stemPanel.setVisible (tab == 1);
    samplerPanel.setVisible (tab == 2);
}

void AudioToMidiEditor::playPressed()
{
    proc.drainCapture();
    if (proc.instrumentDisplayName().isEmpty()) { setStatus ("Choose an instrument in panel 2 or drop a sample into the Sampler first."); return; }
    if (! proc.getCapturedNotes().empty())
    {
        proc.startPreview (proc.getCapturedNotes(), proc.getHostBpm(), (int) proc.apvts.getRawParameterValue ("midiChannel")->load(), "captured notes");
        setStatus ("Playing the captured notes with " + proc.instrumentDisplayName() + ".");
    }
    else
    {
        proc.startDemoPreview (false);
        setStatus ("Playing a demo phrase with " + proc.instrumentDisplayName() + ".");
    }
}

void AudioToMidiEditor::dropCaptureIntoProject()
{
    proc.drainCapture();
    if (proc.getCapturedNotes().empty()) { setStatus ("Nothing captured yet."); return; }
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Stemidi Stems");
    dir.createDirectory();
    const auto f = proc.writeMidiFile (dir.getChildFile ("Stemidi capture for Cubase.mid"), false); // absolute project positions
    if (f == juce::File()) { setStatus ("Could not write the MIDI file."); return; }
    juce::SystemClipboard::copyTextToClipboard (f.getFullPathName());
   #if JUCE_MAC
    const juce::String findIt = "press Cmd+Shift+G, paste with Cmd+V and press Return";
   #else
    const juce::String findIt = "paste the path with Ctrl+V into the file name box and press Enter";
   #endif
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::InfoIcon)
                                      .withTitle ("Put the MIDI into your Cubase project")
                                      .withMessage ("Stemidi wrote the captured notes at their project positions to:\n\n" + f.getFullPathName()
                                                    + "\n\nIn Cubase choose File > Import > MIDI File..., " + findIt
                                                    + " (the path is copied), and choose No when asked about a new project.")
                                      .withButton ("OK").withButton ("Show the file").withAssociatedComponent (this),
                                  [f] (int r) { if (r == 2) f.revealToUser(); });
    setStatus ("MIDI file ready for File > Import > MIDI File (path copied).");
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
            : DocumentWindow ("Stemidi - Plug-in Scanner", Theme::body, DocumentWindow::closeButton), host (h), closeCb (std::move (onClose))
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
        if (currentTab == 1) stemPanel.separateFile (f);
        else if (currentTab == 2) samplerPanel.filesDropped (files, 0, 0);
        else startFileAnalysis (f);
        break;
    }
}
