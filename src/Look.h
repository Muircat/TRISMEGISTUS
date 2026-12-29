#pragma once
#include <JuceHeader.h>

namespace azoth
{
inline const juce::Colour face (0xffd4d0c8), light (0xffffffff), soft (0xffece9e3), shade (0xff808080), dark (0xff404040), ink (0xff120404), blood (0xff7a0a12), navy (0xff0a246a), sky (0xffa6caf0);
inline juce::String noteName (double midi)
{
    static const char* n[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int m = juce::roundToInt (midi);
    return juce::String (n[((m % 12) + 12) % 12]) + juce::String ((int) std::floor (m / 12.0));      // numbered as FL Studio does: middle C is C5
}
inline juce::String clockText (double s) { const int m = (int) (s / 60); return juce::String (m) + ":" + juce::String (s - m * 60, 2).paddedLeft ('0', 5); }

// Windows 2000, lettered in pixel blackletter.
class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    juce::Font letter (float height) const;
    static juce::Font plain (float height, bool bold = false);
    static void raised (juce::Graphics&, juce::Rectangle<int>, bool pressed = false, bool fill = true);
    static void sunken (juce::Graphics&, juce::Rectangle<int>);
    static void group (juce::Graphics&, juce::Rectangle<int>, const juce::String&, const juce::Font&);

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return letter (22); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawPopupMenuBackground (juce::Graphics&, int, int) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool, bool, bool, bool, bool, const juce::String&, const juce::String&, const juce::Drawable*, const juce::Colour*) override;
    juce::Font getPopupMenuFont() override { return letter (22); }
    void getIdealPopupMenuItemSize (const juce::String&, bool, int, int&, int&) override;
    int getPopupMenuBorderSize() override { return 3; }
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 6; }
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int, int, int, int, bool, int, int, bool, bool) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
private:
    juce::Typeface::Ptr face;
};

struct Pictures { juce::Image base, over, field, note, raw, bone, rust, empty, icons; };

Pictures loadPictures();

// A toolbar button with a photo on it.
class IconButton : public juce::Button
{
public:
    IconButton (const juce::String& n, Pictures& p, Look& l, int i) : juce::Button (n), pics (p), look (l), index (i) {}
    void paintButton (juce::Graphics& g, bool, bool down) override
    {
        const bool in = down || getToggleState();
        Look::raised (g, getLocalBounds(), in);
        const int o = in ? 1 : 0; const juce::Rectangle<int> r (getWidth() / 2 - 15 + o, 4 + o, 30, 30);
        g.setOpacity (isEnabled() ? 1.f : 0.35f); g.drawImage (pics.icons, r.getX(), r.getY(), 30, 30, index * 96, 0, 96, 96);
        g.setOpacity (1); g.setColour (shade); g.drawRect (r.expanded (1));
        g.setFont (look.letter (22)); const auto t = getLocalBounds().withTop (33).translated (o, o);
        if (! isEnabled()) { g.setColour (light); g.drawText (getName(), t.translated (1, 1), juce::Justification::centred, false); g.setColour (shade); }
        else g.setColour (alert ? juce::Colour (0xffb00010) : ink);
        g.drawText (getName(), t, juce::Justification::centred, false);
    }
    bool alert = false;
private:
    Pictures& pics; Look& look; int index;
};
}
