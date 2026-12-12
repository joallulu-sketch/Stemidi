#include "Theme.h"

namespace Theme
{
juce::Font font (float size, bool bold)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

void dropShadow (juce::Graphics& g, juce::Rectangle<float> r, float corner, int radius, float alpha, juce::Point<int> offset)
{
    juce::Path p;
    p.addRoundedRectangle (r, corner);
    juce::DropShadow (juce::Colours::black.withAlpha (alpha), radius, offset).drawForPath (g, p);
}

void fillGold (juce::Graphics& g, juce::Rectangle<float> r, float corner, bool brushed)
{
    juce::ColourGradient cg (goldLight, r.getX(), r.getY(), goldDark, r.getX(), r.getBottom(), false);
    cg.addColour (0.18, juce::Colour (0xffeacb6e));
    cg.addColour (0.45, gold);
    cg.addColour (0.55, juce::Colour (0xffb98a2a));
    cg.addColour (0.85, juce::Colour (0xff9a6c1c));
    g.setGradientFill (cg);
    g.fillRoundedRectangle (r, corner);
    if (brushed && r.getHeight() > 3.0f)
    {
        // fine horizontal grain (deterministic so repaints do not shimmer)
        juce::Graphics::ScopedSaveState s (g);
        juce::Path clip;
        clip.addRoundedRectangle (r, corner);
        g.reduceClipRegion (clip);
        juce::Random rnd (1234);
        for (float y = r.getY(); y < r.getBottom(); y += 1.0f)
        {
            const float a = rnd.nextFloat() * 0.10f;
            g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (a));
            g.fillRect (r.getX(), y, r.getWidth(), 0.6f);
        }
    }
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.drawLine (r.getX() + corner, r.getY() + 0.6f, r.getRight() - corner, r.getY() + 0.6f, 1.0f);
    g.setColour (goldDeep.withAlpha (0.9f));
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}

void fillLacquer (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    juce::ColourGradient cg (bodyHi, r.getX(), r.getY(), bodyLo, r.getX(), r.getBottom(), false);
    cg.addColour (0.35, body);
    g.setGradientFill (cg);
    g.fillRoundedRectangle (r, corner);
    // diagonal studio-light reflection
    {
        juce::Graphics::ScopedSaveState s (g);
        juce::Path clip;
        clip.addRoundedRectangle (r, corner);
        g.reduceClipRegion (clip);
        juce::Path sheen;
        sheen.startNewSubPath (r.getX(), r.getY());
        sheen.lineTo (r.getX() + r.getWidth() * 0.42f, r.getY());
        sheen.lineTo (r.getX() + r.getWidth() * 0.22f, r.getBottom());
        sheen.lineTo (r.getX(), r.getBottom());
        sheen.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.055f), r.getX(), r.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), r.getX() + r.getWidth() * 0.4f, r.getBottom(), false));
        g.fillPath (sheen);
    }
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}

void drawInset (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    g.setColour (juce::Colour (0xff060607));
    g.fillRoundedRectangle (r, corner);
    juce::Graphics::ScopedSaveState s (g);
    juce::Path clip;
    clip.addRoundedRectangle (r, corner);
    g.reduceClipRegion (clip);
    // inner shadow from the top, light catching the bottom edge
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.85f), r.getX(), r.getY(),
                                             juce::Colours::transparentBlack, r.getX(), r.getY() + 14.0f, false));
    g.fillRect (r);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawLine (r.getX() + corner, r.getBottom() - 0.7f, r.getRight() - corner, r.getBottom() - 0.7f, 1.2f);
    g.setColour (gold.withAlpha (0.35f));
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}

void drawLcd (juce::Graphics& g, juce::Rectangle<float> r)
{
    dropShadow (g, r, 6.0f, 6, 0.7f, { 0, 2 });
    // chrome bezel
    juce::ColourGradient bez (chrome, r.getX(), r.getY(), chromeDark, r.getX(), r.getBottom(), false);
    g.setGradientFill (bez);
    g.fillRoundedRectangle (r, 7.0f);
    auto in = r.reduced (3.0f);
    juce::ColourGradient bg (juce::Colour (0xff22170a), in.getCentreX(), in.getCentreY(), lcdBg, in.getX(), in.getY(), true);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (in, 5.0f);
    // scanlines
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (in.toNearestInt());
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        for (float y = in.getY(); y < in.getBottom(); y += 3.0f) g.fillRect (in.getX(), y, in.getWidth(), 1.0f);
    }
    // glass reflection
    juce::Path glass;
    glass.addRoundedRectangle (in.withHeight (in.getHeight() * 0.42f), 5.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.10f), in.getX(), in.getY(),
                                             juce::Colours::white.withAlpha (0.0f), in.getX(), in.getY() + in.getHeight() * 0.42f, false));
    g.fillPath (glass);
}

void drawEngraved (juce::Graphics& g, const juce::String& t, juce::Rectangle<int> r, juce::Justification j, float size, bool onGold)
{
    g.setFont (font (size));
    if (onGold)
    {
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.drawText (t, r.translated (0, 1), j, true);
        g.setColour (goldDeep);
        g.drawText (t, r, j, true);
    }
    else
    {
        g.setColour (juce::Colours::black);
        g.drawText (t, r.translated (0, 1), j, true);
        juce::ColourGradient cg (goldLight, 0.0f, (float) r.getY(), goldDark, 0.0f, (float) r.getBottom(), false);
        g.setGradientFill (cg);
        g.drawText (t, r, j, true);
    }
}

void drawScrew (juce::Graphics& g, juce::Point<float> c, float rad, float angle)
{
    g.setGradientFill (juce::ColourGradient (chrome, c.x - rad, c.y - rad, chromeDark, c.x + rad, c.y + rad, false));
    g.fillEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2, 0.8f);
    const juce::Point<float> d (std::cos (angle) * rad * 0.7f, std::sin (angle) * rad * 0.7f);
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawLine ({ c - d, c + d }, 1.4f);
}
} // namespace Theme

//==============================================================================
BoomboxLookAndFeel::BoomboxLookAndFeel()
{
    using namespace Theme;
    setColour (juce::ResizableWindow::backgroundColourId, body);
    setColour (juce::Label::textColourId, text);
    setColour (juce::Slider::textBoxTextColourId, lcdText);
    setColour (juce::Slider::textBoxBackgroundColourId, lcdBg);
    setColour (juce::Slider::textBoxOutlineColourId, gold.withAlpha (0.35f));
    setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, gold.withAlpha (0.4f));
    setColour (juce::TextButton::buttonColourId, body);
    setColour (juce::TextButton::textColourOffId, goldLight);
    setColour (juce::TextButton::textColourOnId, lcdText);
    setColour (juce::ComboBox::backgroundColourId, lcdBg);
    setColour (juce::ComboBox::textColourId, lcdText);
    setColour (juce::ComboBox::arrowColourId, gold);
    setColour (juce::ComboBox::outlineColourId, gold.withAlpha (0.5f));
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff141416));
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, gold.withAlpha (0.85f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::black);
    setColour (juce::PopupMenu::headerTextColourId, goldLight);
    setColour (juce::ToggleButton::textColourId, text);
    setColour (juce::ToggleButton::tickColourId, lcdText);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff17130b));
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, gold);
    setColour (juce::ScrollBar::thumbColourId, gold);
    setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff141416));
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::AlertWindow::outlineColourId, gold);
    setColour (juce::ProgressBar::foregroundColourId, lcdText);
    setColour (juce::ProgressBar::backgroundColourId, lcdBg);
    setColour (juce::TextEditor::backgroundColourId, lcdBg);
    setColour (juce::TextEditor::textColourId, lcdText);
    setColour (juce::TextEditor::outlineColourId, gold.withAlpha (0.5f));
    setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff0e0e10));
    setColour (juce::ListBox::textColourId, text);
    setColour (juce::TableHeaderComponent::backgroundColourId, juce::Colour (0xff1a1a1d));
    setColour (juce::TableHeaderComponent::textColourId, goldLight);
    setColour (juce::DocumentWindow::textColourId, text);
}

juce::Font BoomboxLookAndFeel::getLabelFont (juce::Label& l)
{
    return Theme::font (l.getFont().getHeight(), l.getFont().isBold());
}

void BoomboxLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    using namespace Theme;
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
    const float rOuter = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 1.0f;
    const auto c = area.getCentre();
    const float angle = start + pos * (end - start);
    const bool on = s.isEnabled();

    // scale ticks and the lit value arc around the knob
    for (int i = 0; i <= 10; ++i)
    {
        const float a = start + (end - start) * (float) i / 10.0f;
        const float r0 = rOuter - 1.0f, r1 = rOuter - (i % 5 == 0 ? 6.0f : 4.0f);
        g.setColour ((a <= angle + 0.001f && on ? lcdText : gold.withAlpha (0.45f)));
        g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), i % 5 == 0 ? 1.6f : 1.0f);
    }
    const float rk = rOuter - 8.0f;
    if (rk < 6.0f) return;

    // shadow under the knob
    g.setColour (juce::Colours::black.withAlpha (0.65f));
    g.fillEllipse (c.x - rk + 1.5f, c.y - rk + 3.5f, rk * 2.0f, rk * 2.0f);

    // knurled skirt (alternating ridges catch the light differently)
    const int ridges = juce::jlimit (24, 60, (int) (rk * 2.2f));
    for (int i = 0; i < ridges; ++i)
    {
        const float a0 = juce::MathConstants<float>::twoPi * (float) i / (float) ridges + angle;
        const float a1 = a0 + juce::MathConstants<float>::twoPi / (float) ridges;
        juce::Path wedge;
        wedge.addPieSegment (c.x - rk, c.y - rk, rk * 2.0f, rk * 2.0f, a0, a1, 0.78f);
        const float light = 0.5f + 0.5f * std::cos (a0 + 0.8f); // light from the upper left
        g.setColour (goldDark.interpolatedWith (goldLight, juce::jlimit (0.0f, 1.0f, light * (i % 2 ? 1.0f : 0.75f))));
        g.fillPath (wedge);
    }
    // cap: brushed radial gold with a specular highlight
    const float rc = rk * 0.80f;
    juce::ColourGradient cap (goldLight, c.x - rc * 0.6f, c.y - rc * 0.7f, goldDark, c.x + rc * 0.7f, c.y + rc * 0.9f, false);
    cap.addColour (0.45, gold);
    g.setGradientFill (cap);
    g.fillEllipse (c.x - rc, c.y - rc, rc * 2.0f, rc * 2.0f);
    for (int i = 0; i < 6; ++i) // concentric machining rings
    {
        const float rr = rc * (0.25f + 0.12f * (float) i);
        g.setColour (juce::Colours::white.withAlpha (i % 2 ? 0.05f : 0.09f));
        g.drawEllipse (c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f, 0.7f);
    }
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.55f), c.x - rc * 0.35f, c.y - rc * 0.55f,
                                             juce::Colours::white.withAlpha (0.0f), c.x, c.y, true));
    g.fillEllipse (c.x - rc * 0.85f, c.y - rc * 0.9f, rc * 1.1f, rc * 0.9f);
    g.setColour (goldDeep);
    g.drawEllipse (c.x - rc, c.y - rc, rc * 2.0f, rc * 2.0f, 1.0f);

    // engraved pointer
    const juce::Point<float> p0 (c.x + rc * 0.25f * std::sin (angle), c.y - rc * 0.25f * std::cos (angle));
    const juce::Point<float> p1 (c.x + rc * 0.9f * std::sin (angle), c.y - rc * 0.9f * std::cos (angle));
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.drawLine ({ p0.translated (0.6f, 0.8f), p1.translated (0.6f, 0.8f) }, 2.6f);
    g.setColour (juce::Colour (0xff1a0f02));
    g.drawLine ({ p0, p1 }, 2.0f);
    if (! on)
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (c.x - rk, c.y - rk, rk * 2.0f, rk * 2.0f);
    }
}

void BoomboxLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                           juce::Slider::SliderStyle style, juce::Slider& s)
{
    using namespace Theme;
    if (style != juce::Slider::LinearHorizontal) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s); return; }
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    auto slot = r.withSizeKeepingCentre (r.getWidth(), 6.0f);
    drawInset (g, slot, 3.0f);
    g.setColour (lcdText.withAlpha (s.isEnabled() ? 0.8f : 0.3f));
    g.fillRoundedRectangle (slot.withRight (pos).reduced (1.5f), 2.0f);
    auto cap = juce::Rectangle<float> (14.0f, juce::jmin (r.getHeight(), 22.0f)).withCentre ({ pos, r.getCentreY() });
    dropShadow (g, cap, 3.0f, 4, 0.8f, { 0, 2 });
    fillGold (g, cap, 3.0f, false);
    g.setColour (goldDeep);
    g.drawLine (cap.getCentreX(), cap.getY() + 3, cap.getCentreX(), cap.getBottom() - 3, 1.5f);
}

void BoomboxLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    using namespace Theme;
    auto r = b.getLocalBounds().toFloat().reduced (1.0f, 1.0f);
    const bool on = b.getToggleState();
    const bool pressed = down || on;
    const float depth = pressed ? 1.0f : 3.0f;
    // the key's side (gives it physical height)
    dropShadow (g, r, 4.0f, pressed ? 2 : 5, 0.8f, { 0, pressed ? 1 : 3 });
    g.setColour (juce::Colour (0xff000000));
    g.fillRoundedRectangle (r, 4.0f);
    auto top = r.withTrimmedBottom (depth);
    if (pressed) top = top.translated (0, depth - 1.0f);
    juce::ColourGradient cg (pressed ? juce::Colour (0xff1c1c20) : juce::Colour (0xff34343a), top.getX(), top.getY(),
                             pressed ? juce::Colour (0xff0b0b0c) : juce::Colour (0xff111113), top.getX(), top.getBottom(), false);
    g.setGradientFill (cg);
    g.fillRoundedRectangle (top, 3.5f);
    g.setColour (juce::Colours::white.withAlpha (highlighted && b.isEnabled() ? 0.18f : 0.09f));
    g.drawLine (top.getX() + 3, top.getY() + 0.8f, top.getRight() - 3, top.getY() + 0.8f, 1.0f);
    g.setColour ((on ? lcdText : gold).withAlpha (b.isEnabled() ? (highlighted ? 0.95f : 0.6f) : 0.25f));
    g.drawRoundedRectangle (top.reduced (0.5f), 3.5f, 1.0f);
    if (on) // lit indicator LED on toggled keys
    {
        const auto led = juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ top.getX() + 9.0f, top.getCentreY() });
        g.setColour (ledRed.withAlpha (0.35f));
        g.fillEllipse (led.expanded (3.0f));
        g.setColour (ledRed);
        g.fillEllipse (led);
    }
}

void BoomboxLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    using namespace Theme;
    const bool pressed = down || b.getToggleState();
    auto r = b.getLocalBounds().reduced (4, 2).translated (0, pressed ? 1 : -1);
    if (b.getToggleState()) r.removeFromLeft (10);
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (juce::Colours::black);
    g.drawFittedText (b.getButtonText(), r.translated (0, 1), juce::Justification::centred, 1, 0.8f);
    g.setColour ((b.getToggleState() ? lcdText : goldLight).withAlpha (b.isEnabled() ? 1.0f : 0.35f));
    g.drawFittedText (b.getButtonText(), r, juce::Justification::centred, 1, 0.8f);
}

void BoomboxLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    using namespace Theme;
    const float h = (float) b.getHeight();
    const float sw = juce::jmin (28.0f, h * 1.3f), sh = juce::jmin (14.0f, h * 0.62f);
    auto sl = juce::Rectangle<float> (2.0f, (h - sh) * 0.5f, sw, sh);
    drawInset (g, sl, sh * 0.5f);
    const bool on = b.getToggleState();
    // chrome slide switch with an LED next to it
    auto knob = juce::Rectangle<float> (sh - 2.0f, sh - 2.0f).withCentre ({ on ? sl.getRight() - sh * 0.5f : sl.getX() + sh * 0.5f, sl.getCentreY() });
    g.setGradientFill (juce::ColourGradient (chrome, knob.getX(), knob.getY(), chromeDark, knob.getX(), knob.getBottom(), false));
    g.fillEllipse (knob);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawEllipse (knob, 0.8f);
    if (on)
    {
        g.setColour (lcdText.withAlpha (0.25f));
        g.fillRoundedRectangle (sl.reduced (2.0f).withRight (knob.getX()), sh * 0.4f);
    }
    g.setColour ((on ? lcdText : text.withAlpha (highlighted ? 0.95f : 0.8f)).withAlpha (b.isEnabled() ? 1.0f : 0.4f));
    g.setFont (font (juce::jmin (13.0f, h * 0.6f), on));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft ((int) sw + 8), juce::Justification::centredLeft, 1, 0.8f);
}

void BoomboxLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    using namespace Theme;
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    drawInset (g, r, 4.0f);
    g.setColour (lcdBg);
    g.fillRoundedRectangle (r.reduced (2.0f), 3.0f);
    juce::Path arrow;
    const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 5, ay - 2.5f, ax + 5, ay - 2.5f, ax, ay + 3.5f);
    g.setColour (gold.withAlpha (box.isEnabled() ? 1.0f : 0.3f));
    g.fillPath (arrow);
}

void BoomboxLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& l)
{
    l.setBounds (6, 1, box.getWidth() - 28, box.getHeight() - 2);
    l.setFont (getComboBoxFont (box));
}

void BoomboxLookAndFeel::drawProgressBar (juce::Graphics& g, juce::ProgressBar&, int w, int h, double progress, const juce::String&)
{
    using namespace Theme;
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (lcdBg);
    g.fillRoundedRectangle (r, 3.0f);
    const int segs = juce::jmax (8, w / 8);
    const int lit = (int) std::round (juce::jlimit (0.0, 1.0, progress) * segs);
    const float sw = r.getWidth() / (float) segs;
    for (int i = 0; i < segs; ++i)
    {
        g.setColour (i < lit ? lcdText : lcdDim.withAlpha (0.5f));
        g.fillRect (r.getX() + i * sw + 1.0f, r.getY() + 2.0f, sw - 2.0f, r.getHeight() - 4.0f);
    }
}

void BoomboxLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (Theme::gold.withAlpha (0.6f));
    g.drawRect (0, 0, w, h, 1);
}

void BoomboxLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize, bool over, bool)
{
    auto track = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (track, 3.0f);
    auto thumb = vertical ? juce::Rectangle<float> (track.getX(), (float) thumbStart, track.getWidth(), (float) thumbSize)
                          : juce::Rectangle<float> ((float) thumbStart, track.getY(), (float) thumbSize, track.getHeight());
    Theme::fillGold (g, thumb.reduced (0.5f, 1.0f), 3.0f, false);
    if (over) { g.setColour (juce::Colours::white.withAlpha (0.15f)); g.fillRoundedRectangle (thumb, 3.0f); }
}

juce::Rectangle<int> BoomboxLookAndFeel::getTooltipBounds (const juce::String& tip, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    juce::AttributedString s;
    s.append (tip, Theme::font (13.0f, false), Theme::text);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, 340.0f);
    const int w = (int) tl.getWidth() + 20, h = (int) tl.getHeight() + 14;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
}

void BoomboxLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& tip, int w, int h)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (findColour (juce::TooltipWindow::backgroundColourId));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (Theme::gold);
    g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
    juce::AttributedString s;
    s.append (tip, Theme::font (13.0f, false), Theme::text);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, 340.0f);
    tl.draw (g, r.reduced (10.0f, 7.0f));
}

//==============================================================================
void SpeakerComponent::setLevel (float l)
{
    // cone excursion follows the output level with a fast attack and slow release
    const float target = juce::jlimit (0.0f, 1.0f, std::sqrt (l));
    const float next = target > level ? target : level * 0.82f;
    if (std::abs (next - level) > 0.004f || (next == 0.0f) != (level == 0.0f)) { level = next; repaint(); }
}

void SpeakerComponent::renderGrille (float scale)
{
    const int w = juce::roundToInt ((float) getWidth() * scale), h = juce::roundToInt ((float) getHeight() * scale);
    grille = juce::Image (juce::Image::ARGB, juce::jmax (1, w), juce::jmax (1, h), true);
    grilleScale = scale;
    juce::Graphics g (grille);
    g.addTransform (juce::AffineTransform::scale (scale));
    auto r = getLocalBounds().toFloat();
    // perforated metal: a grid of holes, with a slight dome shading
    const float pitch = 5.0f, hole = 2.6f;
    juce::Path holes;
    for (float y = r.getY() + 2; y < r.getBottom() - 2; y += pitch)
        for (float x = r.getX() + 2 + (std::fmod (y, pitch * 2.0f) < pitch ? 0.0f : pitch * 0.5f); x < r.getRight() - 2; x += pitch)
            holes.addEllipse (x, y, hole, hole);
    juce::Path plate;
    plate.addRoundedRectangle (r.reduced (6.0f), 18.0f);
    plate.setUsingNonZeroWinding (false);
    plate.addPath (holes);
    juce::ColourGradient metal (juce::Colour (0xff3a3a40), r.getX(), r.getY(), juce::Colour (0xff121214), r.getRight(), r.getBottom(), false);
    metal.addColour (0.4, juce::Colour (0xff26262b));
    g.setGradientFill (metal);
    g.fillPath (plate);
    // soft dome highlight
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.10f), r.getCentreX() - r.getWidth() * 0.2f, r.getY() + r.getHeight() * 0.25f,
                                             juce::Colours::transparentWhite, r.getCentreX(), r.getCentreY() + r.getHeight() * 0.3f, true));
    g.fillPath (plate);
}

void SpeakerComponent::paint (juce::Graphics& g)
{
    using namespace Theme;
    auto r = getLocalBounds().toFloat();
    // cabinet recess
    drawInset (g, r.reduced (2.0f), 22.0f);
    const float tweeterH = r.getHeight() * 0.24f;
    auto tweeterArea = tweeterTop ? r.removeFromTop (tweeterH) : r.removeFromBottom (tweeterH);
    auto drawDriver = [&] (juce::Point<float> c, float rad, float excursion, bool tweeter)
    {
        // gold surround ring
        g.setGradientFill (juce::ColourGradient (goldLight, c.x - rad, c.y - rad, goldDark, c.x + rad, c.y + rad, false));
        g.fillEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2);
        g.setColour (goldDeep);
        g.drawEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2, 1.0f);
        // screws on the ring
        for (int i = 0; i < 6; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 6.0f + 0.3f;
            drawScrew (g, { c.x + std::cos (a) * rad * 0.9f, c.y + std::sin (a) * rad * 0.9f }, juce::jmax (1.5f, rad * 0.035f), a * 2.0f);
        }
        // rubber surround
        const float rs = rad * 0.82f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2c30), c.x - rs * 0.5f, c.y - rs * 0.6f, juce::Colour (0xff050505), c.x + rs * 0.6f, c.y + rs * 0.8f, false));
        g.fillEllipse (c.x - rs, c.y - rs, rs * 2, rs * 2);
        // cone (moves with the music: grows and catches more light)
        const float rcone = rs * (0.86f + 0.035f * excursion);
        juce::ColourGradient cone (juce::Colour (0xff1d1d21).brighter (0.25f * excursion), c.x - rcone * 0.4f, c.y - rcone * 0.5f,
                                   juce::Colour (0xff050506), c.x + rcone * 0.6f, c.y + rcone * 0.7f, false);
        g.setGradientFill (cone);
        g.fillEllipse (c.x - rcone, c.y - rcone, rcone * 2, rcone * 2);
        for (int i = 1; i <= (tweeter ? 2 : 5); ++i) // ribs on the paper cone
        {
            const float rr = rcone * (0.35f + 0.12f * (float) i);
            g.setColour (juce::Colours::white.withAlpha (0.035f + 0.02f * excursion));
            g.drawEllipse (c.x - rr, c.y - rr, rr * 2, rr * 2, 1.0f);
        }
        // gold dust cap with highlight
        const float rd = rcone * (tweeter ? 0.55f : 0.3f) * (1.0f + 0.06f * excursion);
        g.setGradientFill (juce::ColourGradient (goldLight, c.x - rd * 0.5f, c.y - rd * 0.6f, goldDark, c.x + rd * 0.6f, c.y + rd * 0.8f, false));
        g.fillEllipse (c.x - rd, c.y - rd, rd * 2, rd * 2);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.7f), c.x - rd * 0.35f, c.y - rd * 0.45f,
                                                 juce::Colours::transparentWhite, c.x, c.y, true));
        g.fillEllipse (c.x - rd * 0.8f, c.y - rd * 0.85f, rd, rd * 0.8f);
    };
    const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.46f;
    drawDriver (r.getCentre(), rad, level, false);
    const float trad = juce::jmin (tweeterArea.getWidth() * 0.3f, tweeterArea.getHeight() * 0.42f);
    drawDriver (tweeterArea.getCentre(), trad, level * 0.6f, true);

    // grille over everything (cached image)
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (grille.isNull() || std::abs (grilleScale - scale) > 0.01f) renderGrille (scale);
    g.drawImage (grille, getLocalBounds().toFloat());
}

//==============================================================================
void VuMeter::setLevel (float linear)
{
    const float db = juce::Decibels::gainToDecibels (linear, -60.0f);
    const float target = juce::jlimit (0.0f, 1.0f, (db + 40.0f) / 43.0f); // -40 .. +3 dBFS
    const float next = needle + (target - needle) * (target > needle ? 0.5f : 0.12f); // VU ballistics
    peakHold = db > -1.0f ? 1.0f : peakHold * 0.9f;
    if (std::abs (next - needle) > 0.003f || peakHold > 0.05f) { needle = next; repaint(); }
}

void VuMeter::paint (juce::Graphics& g)
{
    using namespace Theme;
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    dropShadow (g, r, 5.0f, 5, 0.8f, { 0, 2 });
    g.setGradientFill (juce::ColourGradient (chrome, r.getX(), r.getY(), chromeDark, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 5.0f);
    auto face = r.reduced (3.0f);
    // warm backlit face
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffff0c2), face.getCentreX(), face.getBottom(),
                                             juce::Colour (0xffd9a441), face.getX(), face.getY(), true));
    g.fillRoundedRectangle (face, 3.0f);
    const juce::Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.35f);
    const float len = face.getHeight() * 1.05f;
    const float a0 = -0.78f, a1 = 0.78f;
    // scale: black up to 0 VU, red above
    for (int i = 0; i <= 20; ++i)
    {
        const float t = (float) i / 20.0f, a = a0 + (a1 - a0) * t;
        const float rIn = len * (i % 5 == 0 ? 0.80f : 0.85f), rOut = len * 0.92f;
        g.setColour (t > 0.93f ? juce::Colour (0xffc0201a) : juce::Colour (0xff2a1d08));
        g.drawLine (pivot.x + rIn * std::sin (a), pivot.y - rIn * std::cos (a), pivot.x + rOut * std::sin (a), pivot.y - rOut * std::cos (a), i % 5 == 0 ? 1.5f : 0.8f);
    }
    juce::Path redArc;
    redArc.addCentredArc (pivot.x, pivot.y, len * 0.9f, len * 0.9f, 0, a0 + (a1 - a0) * 0.93f, a1, true);
    g.setColour (juce::Colour (0xffc0201a));
    g.strokePath (redArc, juce::PathStrokeType (2.5f));
    g.setColour (juce::Colour (0xff2a1d08));
    g.setFont (font (10.0f));
    g.drawText ("VU", face.withTrimmedTop (face.getHeight() * 0.45f).toNearestInt(), juce::Justification::centredTop);
    g.setFont (font (9.0f, false));
    g.drawText (label, face.reduced (4.0f).toNearestInt(), juce::Justification::bottomLeft);
    // needle with shadow
    const float a = a0 + (a1 - a0) * needle;
    const juce::Point<float> tip (pivot.x + len * 0.93f * std::sin (a), pivot.y - len * 0.93f * std::cos (a));
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (face.toNearestInt());
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawLine ({ pivot.translated (2, 2), tip.translated (2, 2) }, 1.6f);
        g.setColour (juce::Colour (0xff1a1206));
        g.drawLine ({ pivot, tip }, 1.4f);
    }
    // peak LED
    const auto led = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ face.getRight() - 8.0f, face.getY() + 8.0f });
    g.setColour (ledRed.withAlpha (0.25f + 0.75f * peakHold));
    g.fillEllipse (led);
    // glass
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.35f), face.getX(), face.getY(),
                                             juce::Colours::transparentWhite, face.getX(), face.getCentreY(), false));
    g.fillRoundedRectangle (face.withHeight (face.getHeight() * 0.45f), 3.0f);
}
