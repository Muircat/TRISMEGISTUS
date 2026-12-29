#include "Look.h"
#include "AzothArt.h"

namespace azoth
{
using namespace juce;
//==============================================================================
Look::Look()
{
    face = Typeface::createSystemTypefaceFor (Art::Jacquard12_ttf, Art::Jacquard12_ttfSize);
    setColour (ComboBox::textColourId, ink); setColour (Label::textColourId, ink); setColour (PopupMenu::textColourId, ink);
    setColour (ToggleButton::textColourId, ink); setColour (TextButton::textColourOffId, ink); setColour (TextButton::textColourOnId, ink);
    setColour (AlertWindow::backgroundColourId, azoth::face); setColour (AlertWindow::textColourId, ink); setColour (AlertWindow::outlineColourId, shade);
}
Font Look::letter (float h) const { return Font (FontOptions (face).withHeight (h)); }
Font Look::plain (float h, bool bold) { return Font (FontOptions ("Tahoma", h, bold ? Font::bold : Font::plain)); }

void Look::raised (Graphics& g, Rectangle<int> r, bool pressed, bool fill)
{
    if (fill) { g.setColour (azoth::face); g.fillRect (r); }
    const auto edge = [&] (Colour tl, Colour br) { g.setColour (tl); g.fillRect (r.getX(), r.getY(), r.getWidth(), 1); g.fillRect (r.getX(), r.getY(), 1, r.getHeight()); g.setColour (br); g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1); g.fillRect (r.getRight() - 1, r.getY(), 1, r.getHeight()); r.reduce (1, 1); };
    if (pressed) { edge (dark, light); edge (shade, soft); } else { edge (light, dark); edge (soft, shade); }
}
void Look::sunken (Graphics& g, Rectangle<int> r)
{
    g.setColour (shade); g.fillRect (r.getX(), r.getY(), r.getWidth(), 1); g.fillRect (r.getX(), r.getY(), 1, r.getHeight());
    g.setColour (light); g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1); g.fillRect (r.getRight() - 1, r.getY(), 1, r.getHeight());
    r.reduce (1, 1);
    g.setColour (dark); g.fillRect (r.getX(), r.getY(), r.getWidth(), 1); g.fillRect (r.getX(), r.getY(), 1, r.getHeight());
    g.setColour (soft); g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1); g.fillRect (r.getRight() - 1, r.getY(), 1, r.getHeight());
}
void Look::group (Graphics& g, Rectangle<int> r, const String& name, const Font& f)
{
    const int w = GlyphArrangement::getStringWidthInt (f, name) + 8, y = r.getY() + 9;
    const auto line = [&] (int o, Colour c)
    {
        g.setColour (c);
        g.fillRect (r.getX() + o, y + o, 8, 1); g.fillRect (r.getX() + 10 + w, y + o, r.getWidth() - w - 12 + o, 1);
        g.fillRect (r.getX() + o, y + o, 1, r.getBottom() - y - 2); g.fillRect (r.getRight() - 2 + o, y + o, 1, r.getBottom() - y - 2);
        g.fillRect (r.getX() + o, r.getBottom() - 2 + o, r.getWidth() - 1, 1);
    };
    line (1, light); line (0, shade);
    g.setColour (ink); g.setFont (f); g.drawText (name, r.getX() + 13, r.getY() - 2, w, 22, Justification::centredLeft, false);
}
void Look::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds();
    if (b.getComponentID() == "menu") { if (over || down) { g.setColour (navy); g.fillRect (r); } return; }
    raised (g, r, down || b.getToggleState());
    if (b.hasKeyboardFocus (false) && ! down) { g.setColour (ink); const float d[] { 1, 1 }; g.drawDashedLine ({ 5.f, 4.5f, (float) r.getWidth() - 5, 4.5f }, d, 2); g.drawDashedLine ({ 5.f, r.getHeight() - 4.5f, (float) r.getWidth() - 5, r.getHeight() - 4.5f }, d, 2); }
}
void Look::drawButtonText (Graphics& g, TextButton& b, bool over, bool down)
{
    const bool menu = b.getComponentID() == "menu";
    auto r = b.getLocalBounds().translated (! menu && down ? 1 : 0, ! menu && down ? 1 : 0);
    g.setFont (letter (menu ? 22.f : 26.f));
    if (! b.isEnabled()) { g.setColour (light); g.drawText (b.getButtonText(), r.translated (1, 1), Justification::centred, false); g.setColour (shade); }
    else g.setColour (menu && (over || down) ? light : ink);
    g.drawText (b.getButtonText(), r, Justification::centred, false);
}
void Look::drawToggleButton (Graphics& g, ToggleButton& b, bool, bool)
{
    const Rectangle<int> box (0, (b.getHeight() - 13) / 2, 13, 13);
    g.setColour (light); g.fillRect (box); sunken (g, box);
    if (b.getToggleState())
    {
        Path p; const float x = (float) box.getX(), y = (float) box.getY();
        p.startNewSubPath (x + 3, y + 6); p.lineTo (x + 5.4f, y + 8.8f); p.lineTo (x + 10, y + 3.6f);
        g.setColour (blood); g.strokePath (p, PathStrokeType (2.2f));
    }
    g.setColour (ink); g.setFont (letter (22)); g.drawText (b.getButtonText(), 19, 0, b.getWidth() - 19, b.getHeight() - 1, Justification::centredLeft, false);
}
void Look::drawComboBox (Graphics& g, int w, int h, bool down, int, int, int, int, ComboBox&)
{
    g.setColour (light); g.fillRect (0, 0, w, h); sunken (g, { 0, 0, w, h });
    const Rectangle<int> b (w - 19, 2, 17, h - 4); raised (g, b, down);
    Path t; const float cx = (float) b.getCentreX() + (down ? 1.f : 0.f), cy = (float) b.getCentreY() + (down ? 1.f : 0.f);
    t.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 2.5f); g.setColour (ink); g.fillPath (t);
}
void Look::positionComboBoxText (ComboBox& c, Label& l) { l.setBounds (5, 0, c.getWidth() - 25, c.getHeight() - 1); l.setFont (letter (22)); l.setBorderSize ({}); }
void Look::drawPopupMenuBackground (Graphics& g, int w, int h) { raised (g, { 0, 0, w, h }); }
void Look::getIdealPopupMenuItemSize (const String& t, bool sep, int, int& w, int& h) { if (sep) { w = 40; h = 9; } else { w = GlyphArrangement::getStringWidthInt (letter (22), t) + 64; h = 24; } }
void Look::drawPopupMenuItem (Graphics& g, const Rectangle<int>& r, bool sep, bool active, bool lit, bool ticked, bool, const String& text, const String& keys, const Drawable*, const Colour*)
{
    if (sep) { g.setColour (shade); g.fillRect (r.getX() + 2, r.getCentreY(), r.getWidth() - 4, 1); g.setColour (light); g.fillRect (r.getX() + 2, r.getCentreY() + 1, r.getWidth() - 4, 1); return; }
    if (lit && active) { g.setColour (navy); g.fillRect (r); }
    const Colour c = active ? (lit ? light : ink) : shade;
    g.setFont (letter (22));
    if (! active && ! lit) { g.setColour (light); g.drawText (text, r.withTrimmedLeft (23).translated (1, 0), Justification::centredLeft, false); }
    g.setColour (c);
    if (ticked) g.fillEllipse ((float) r.getX() + 9, (float) r.getCentreY() - 3, 6, 6);
    g.drawText (text, r.withTrimmedLeft (22).translated (0, -1), Justification::centredLeft, false);
    if (keys.isNotEmpty()) { g.setFont (plain (12)); g.drawText (keys, r.withTrimmedRight (10), Justification::centredRight, false); }
}
void Look::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle, Slider& s)
{
    const int cy = y + h / 2 - 3;
    g.setColour (light); g.fillRect (x - 5, cy - 2, w + 10, 5); sunken (g, { x - 5, cy - 2, w + 10, 5 });
    g.setColour (dark); for (int i = 0; i <= 10; ++i) g.fillRect (x + w * i / 10, cy + 11, 1, i % 5 ? 2 : 4);
    const float px = std::round (pos), t = (float) cy - 9, b = (float) cy + 10;
    Path p; p.startNewSubPath (px - 5, t); p.lineTo (px + 5, t); p.lineTo (px + 5, b - 5); p.lineTo (px, b); p.lineTo (px - 5, b - 5); p.closeSubPath();
    g.setColour (s.isEnabled() ? azoth::face : soft); g.fillPath (p);
    g.setColour (light); g.drawLine (px - 4.5f, t, px - 4.5f, b - 5, 1); g.drawLine (px - 5, t + .5f, px + 4, t + .5f, 1); g.drawLine (px - 4.5f, b - 5, px, b - .5f, 1);
    g.setColour (dark); g.drawLine (px + 4.5f, t, px + 4.5f, b - 5, 1); g.drawLine (px + 4.5f, b - 5, px, b - .5f, 1);
    g.setColour (shade); g.drawLine (px + 3.5f, t + 1, px + 3.5f, b - 5.5f, 1);
}
void Look::drawScrollbar (Graphics& g, ScrollBar&, int x, int y, int w, int h, bool vertical, int start, int size, bool, bool down)
{
    static const Image check = [] { Image i (Image::RGB, 2, 2, true); i.setPixelAt (0, 0, light); i.setPixelAt (1, 1, light); i.setPixelAt (1, 0, azoth::face); i.setPixelAt (0, 1, azoth::face); return i; }();
    g.setTiledImageFill (check, 0, 0, 1); g.fillRect (x, y, w, h);
    if (size > 0) raised (g, vertical ? Rectangle<int> (x, start, w, size) : Rectangle<int> (start, y, size, h), down && false);
}
void Look::drawTooltip (Graphics& g, const String& t, int w, int h)
{
    g.fillAll (Colour (0xffffffe1)); g.setColour (ink); g.drawRect (0, 0, w, h); g.setFont (plain (13)); g.drawFittedText (t, 5, 2, w - 10, h - 4, Justification::centredLeft, 4);
}
Rectangle<int> Look::getTooltipBounds (const String& t, Point<int> p, Rectangle<int> area)
{
    const int full = GlyphArrangement::getStringWidthInt (plain (13), t) + 14, w = jmin (330, full), h = 20 + 16 * ((full - 1) / 316);
    return Rectangle<int> (p.x + 12, p.y + 20, w, h).constrainedWithin (area);
}

Pictures loadPictures()
{
    // Your own pictures win: put any of these files in Documents/Muircat art, at the same size.
    const auto own = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Muircat art");
    const auto im = [&] (const char* name, const void* d, int n)
    {
        const auto built = ImageCache::getFromMemory (d, n); const auto f = own.getChildFile (name);
        if (f.existsAsFile()) { const auto mine = ImageCache::getFromFile (f); if (mine.isValid() && mine.getBounds() == built.getBounds()) return mine; }
        return built;
    };
   #define ART(n, e) im (#n "." #e, Art::n##_##e, Art::n##_##e##Size)
    return { ART (base, jpg), ART (over, png), ART (field, jpg), ART (note, jpg), ART (raw, jpg), ART (bone, jpg), ART (rust, jpg), ART (empty, png), ART (icons, png) };
   #undef ART
}
}
