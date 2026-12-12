// Stemidi "boombox" theme: black lacquer body, brushed gold trim, gold knobs, amber LCDs.
#pragma once
#include <JuceHeader.h>

namespace Theme
{
const juce::Colour body (0xff0b0b0d), bodyHi (0xff1f1f24), bodyLo (0xff040405),
                   gold (0xffd4a640), goldLight (0xfff6dc8c), goldDark (0xff7a5512), goldDeep (0xff4a3108),
                   chrome (0xffc9ccd2), chromeDark (0xff5b5f66),
                   lcdBg (0xff120d05), lcdText (0xffffb02e), lcdDim (0xff5a3d10),
                   ledRed (0xffff3b2f), ledGreen (0xff57ff7a), text (0xfff2e6c4), dim (0xffa89670);

// Brushed, lit gold (horizontal grain, soft top light)
void fillGold (juce::Graphics&, juce::Rectangle<float>, float corner, bool brushed = true);
// Piano-black plastic with a soft reflection and fine texture
void fillLacquer (juce::Graphics&, juce::Rectangle<float>, float corner);
// Recessed panel (inset shadow) for control groups
void drawInset (juce::Graphics&, juce::Rectangle<float>, float corner);
// Amber LCD window with glass reflection
void drawLcd (juce::Graphics&, juce::Rectangle<float>);
// Engraved label on gold or black
void drawEngraved (juce::Graphics&, const juce::String&, juce::Rectangle<int>, juce::Justification, float size, bool onGold);
void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius, float angle);
void dropShadow (juce::Graphics&, juce::Rectangle<float>, float corner, int radius, float alpha, juce::Point<int> offset);

juce::Font font (float size, bool bold = true);
} // namespace Theme

//==============================================================================
class BoomboxLookAndFeel : public juce::LookAndFeel_V4
{
public:
    BoomboxLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Theme::font (13.0f); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawProgressBar (juce::Graphics&, juce::ProgressBar&, int w, int h, double progress, const juce::String&) override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return Theme::font (juce::jmin (13.0f, h * 0.5f)); }
    juce::Font getPopupMenuFont() override { return Theme::font (14.0f, false); }
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize, bool over, bool down) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
};

//==============================================================================
// Speaker with gold surround, cone that moves with the output level and a perforated metal grille.
class SpeakerComponent : public juce::Component
{
public:
    explicit SpeakerComponent (bool tweeterAbove) : tweeterTop (tweeterAbove) { setInterceptsMouseClicks (false, false); }
    void setLevel (float l);
    void paint (juce::Graphics&) override;
    void resized() override { grille = {}; }
private:
    void renderGrille (float scale);
    bool tweeterTop;
    float level = 0.0f;
    juce::Image grille;
    float grilleScale = 0.0f;
};

// Analogue VU meter with a needle and peak LED
class VuMeter : public juce::Component
{
public:
    explicit VuMeter (juce::String name) : label (std::move (name)) { setInterceptsMouseClicks (false, false); }
    void setLevel (float linear);
    void paint (juce::Graphics&) override;
private:
    juce::String label;
    float needle = 0.0f, peakHold = 0.0f;
};
