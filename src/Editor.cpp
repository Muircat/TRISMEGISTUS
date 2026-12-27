#include "Editor.h"
#include "AzothArt.h"

namespace azoth
{
using namespace juce;
namespace
{
const Colour face (0xffd4d0c8), light (0xffffffff), soft (0xffece9e3), shade (0xff808080), dark (0xff404040), ink (0xff120404), blood (0xff7a0a12), navy (0xff0a246a), sky (0xffa6caf0);
String noteName (double midi)
{
    static const char* n[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int m = roundToInt (midi);
    return String (n[((m % 12) + 12) % 12]) + String ((int) std::floor (m / 12.0));      // numbered as FL Studio does: middle C is C5
}
String clock (double s) { const int m = (int) (s / 60); return String (m) + ":" + String (s - m * 60, 2).paddedLeft ('0', 5); }
}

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

//==============================================================================
Roll::Roll (Processor& p, Pictures& i, Look& l) : proc (p), pics (i), look (l)
{
    for (auto* s : { &across, &down }) { addAndMakeVisible (s); s->addListener (this); s->setAutoHide (false); }
    setWantsKeyboardFocus (true); setOpaque (true);
}
void Roll::resized()
{
    const auto a = area();
    across.setBounds (a.getX(), a.getBottom(), a.getWidth(), 16); down.setBounds (a.getRight(), a.getY(), 16, a.getHeight());
    clampView();
}
void Roll::clampView()
{
    const auto a = area();
    if (a.getWidth() < 10) return;
    const double len = jmax (4.0, proc.lengthSeconds() + 1.0);
    perSecond = jlimit (a.getWidth() / len, 3000.0, perSecond);
    perSemi = jlimit (9.0, 60.0, perSemi);
    const double shown = a.getWidth() / perSecond, semis = a.getHeight() / perSemi;
    left = jlimit (0.0, jmax (0.0, len - shown), left); top = jlimit (30.0 + semis, 100.0, top);
    across.setRangeLimits (0, len, dontSendNotification); across.setCurrentRange (left, shown, dontSendNotification);
    down.setRangeLimits (-100, -30, dontSendNotification); down.setCurrentRange (-top, semis, dontSendNotification);
}
void Roll::scrollBarMoved (ScrollBar* s, double v) { if (s == &across) left = v; else top = -v; repaint(); }
void Roll::refresh()
{
    const bool fresh = proc.take() != take;
    take = proc.take(); notes = proc.notes();
    plan = take ? std::make_unique<PitchPlan> (take->track, notes) : nullptr;
    if (fresh) { hover = -1; if (take) frameAll(); }
    clampView(); repaint();
}
void Roll::frameAll()
{
    if (notes.empty()) { clampView(); return; }
    double lo = 200, hi = 0; for (auto& n : notes) { lo = jmin (lo, (double) n.dstPitch); hi = jmax (hi, (double) n.dstPitch); }
    const auto a = area();
    perSemi = jlimit (12.0, 30.0, a.getHeight() / (hi - lo + 7)); top = (hi + lo) / 2 + a.getHeight() / perSemi / 2 + 0.5;
    left = 0; perSecond = jmax (a.getWidth() / jmax (4.0, proc.take()->audio.seconds() + 1), 110.0);
    clampView(); repaint();
}
void Roll::zoom (double f, float x)
{
    if (x < 0) x = (float) area().getCentreX();
    const double t = timeAt (x); perSecond *= f; clampView(); left = t - (x - keysW) / perSecond; clampView(); repaint();
}
std::vector<size_t> Roll::chosen() const
{
    std::vector<size_t> v; const bool some = anySelected();
    for (size_t i = 0; i < notes.size(); ++i) if (! some || notes[i].selected) v.push_back (i);
    return v;
}
bool Roll::anySelected() const { return std::any_of (notes.begin(), notes.end(), [] (auto& n) { return n.selected; }); }
void Roll::selectAll (bool on) { for (auto& n : notes) n.selected = on; proc.setNotes (notes); if (selectionChanged) selectionChanged(); repaint(); }

int Roll::hit (Point<float> p, int& part) const
{
    part = 0;
    if (! area().toFloat().contains (p)) return -1;
    for (size_t k = notes.size(); k-- > 0;)
    {
        const auto& n = notes[k];
        const float x0 = xOf (n.dstStart), x1 = xOf (n.dstEnd), y = yOf (n.dstPitch), h = jmax (9.f, (float) perSemi * 0.62f);
        if (p.x >= x0 - 3 && p.x <= x1 + 3 && std::abs (p.y - y) <= h)
        {
            const float grip = jmin (8.f, (x1 - x0) / 4);
            part = p.x < x0 + grip ? -1 : p.x > x1 - grip ? 1 : 0;
            return (int) k;
        }
    }
    return -1;
}
Roll::Spot Roll::describe (Point<float> p) const
{
    int part = 0; const int i = hit (p, part);
    if (i < 0) return { -1, 0, {}, 0 };
    const auto& n = notes[(size_t) i]; return { i, part, { (xOf (n.dstStart) + xOf (n.dstEnd)) / 2, yOf (n.dstPitch) }, xOf (n.dstEnd) };
}
void Roll::moveEdge (std::vector<Note>& v, size_t i, bool end, double to) const
{
    constexpr double least = 0.03;
    auto& n = v[i];
    if (end)
    {
        Note* next = i + 1 < v.size() ? &v[i + 1] : nullptr;
        const bool joined = next && std::abs (next->srcStart - n.srcEnd) < 0.0051 && std::abs (next->dstStart - n.dstEnd) < 0.0051;
        const double most = next ? (joined ? next->dstEnd - least : next->dstStart - 0.002) : n.dstStart + 60;
        n.dstEnd = jlimit (n.dstStart + least, jmax (n.dstStart + least, most), to);
        if (joined) next->dstStart = n.dstEnd;
    }
    else
    {
        Note* prev = i > 0 ? &v[i - 1] : nullptr;
        const bool joined = prev && std::abs (n.srcStart - prev->srcEnd) < 0.0051 && std::abs (n.dstStart - prev->dstEnd) < 0.0051;
        const double lowest = prev ? (joined ? prev->dstStart + least : prev->dstEnd + 0.002) : 0.0;
        n.dstStart = jlimit (jmin (lowest, n.dstEnd - least), n.dstEnd - least, to);
        if (joined) prev->dstEnd = n.dstStart;
    }
}
void Roll::mouseMove (const MouseEvent& e)
{
    int part; const int h = hit (e.position, part);
    if (h != hover) { hover = h; repaint(); }
    if (h >= 0 && tool == Tool::time && part != 0) setMouseCursor (MouseCursor::LeftRightResizeCursor);
    else if (h >= 0) setMouseCursor (tool == Tool::pitch ? MouseCursor::UpDownResizeCursor : tool == Tool::cut ? MouseCursor::IBeamCursor : MouseCursor::DraggingHandCursor);
    else setMouseCursor (MouseCursor::NormalCursor);
    if (! hint) return;
    if (h >= 0)
    {
        const auto& n = notes[(size_t) h]; const double off = (n.dstPitch - std::round (n.dstPitch)) * 100, was = (n.srcPitch - std::round (n.srcPitch)) * 100;
        const auto cents = [] (double c) { return (c >= 0 ? "+" : "") + String (roundToInt (c)) + " cents"; };
        hint (noteName (n.dstPitch) + "  " + cents (off) + "   (sung " + noteName (n.srcPitch) + "  " + cents (was) + ")");
    }
    else hint (area().contains (e.getPosition()) ? noteName (midiAt (e.position.y)) + "   " + clock (jmax (0.0, timeAt (e.position.x))) : String());
}
void Roll::mouseExit (const MouseEvent&) { hover = -1; if (hint) hint ({}); repaint(); }
void Roll::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus(); grabbed = -1; moved = boxing = panning = scrubbing = false;
    if (! take) return;
    if (e.y < rulerH) { scrubbing = true; proc.setHead (jlimit (0.0, proc.lengthSeconds(), timeAt (e.position.x))); repaint(); return; }
    if (e.mods.isMiddleButtonDown()) { panning = true; panLeft = left; panTop = top; return; }
    int part; const int h = hit (e.position, part);
    if (h < 0)
    {
        if (e.mods.isPopupMenu()) { menu (-1); return; }
        if (! e.mods.isShiftDown() && ! e.mods.isCommandDown()) selectAll (false);
        boxing = true; box = { e.position.x, e.position.y, 0, 0 }; return;
    }
    auto& n = notes[(size_t) h];
    if (e.mods.isCommandDown() || e.mods.isShiftDown()) n.selected = ! n.selected || ! e.mods.isCommandDown();
    else if (! n.selected) { for (auto& k : notes) k.selected = false; n.selected = true; }
    proc.setNotes (notes); if (selectionChanged) selectionChanged(); repaint();
    if (e.mods.isPopupMenu()) { menu (h); return; }
    if (tool == Tool::cut) { cutAt ((size_t) h, timeAt (e.position.x)); return; }
    grabbed = h; grabbedPart = part; before = notes;
}
void Roll::mouseDrag (const MouseEvent& e)
{
    if (scrubbing) { proc.setHead (jlimit (0.0, proc.lengthSeconds(), timeAt (e.position.x))); repaint(); return; }
    if (panning) { left = panLeft - e.getDistanceFromDragStartX() / perSecond; top = panTop + e.getDistanceFromDragStartY() / perSemi; clampView(); repaint(); return; }
    if (boxing)
    {
        box = Rectangle<float> (e.mouseDownPosition, e.position);
        for (auto& n : notes) n.selected = Rectangle<float> (xOf (n.dstStart), yOf (n.dstPitch) - 6, (float) ((n.dstEnd - n.dstStart) * perSecond), 12).intersects (box);
        repaint(); return;
    }
    if (grabbed < 0 || (! moved && e.getDistanceFromDragStart() < 3)) return;
    if (! moved) { moved = true; proc.pushUndo(); }
    auto v = before; const auto g = (size_t) grabbed;
    if (tool == Tool::pitch)
    {
        const double fine = e.mods.isShiftDown() ? 0.1 : 1.0;
        double move = -e.getDistanceFromDragStartY() / perSemi * fine;
        if (proc.snapDrags != e.mods.isAltDown() && fine == 1.0) move = nearestInScale ((float) (before[g].dstPitch + move), proc.key, proc.scale) - before[g].dstPitch;
        for (auto& n : v) if (n.selected) n.dstPitch = (float) jlimit (24.0, 108.0, n.dstPitch + move);
        if (hint) hint (noteName (v[g].dstPitch) + "  " + String (roundToInt ((v[g].dstPitch - std::round (v[g].dstPitch)) * 100)) + " cents");
    }
    else
    {
        const double d = e.getDistanceFromDragStartX() / perSecond;
        if (grabbedPart > 0) moveEdge (v, g, true, before[g].dstEnd + d);
        else if (grabbedPart < 0) moveEdge (v, g, false, before[g].dstStart + d);
        else if (d > 0) { moveEdge (v, g, true, before[g].dstEnd + d); moveEdge (v, g, false, before[g].dstStart + (v[g].dstEnd - before[g].dstEnd)); }
        else { moveEdge (v, g, false, before[g].dstStart + d); moveEdge (v, g, true, before[g].dstEnd + (v[g].dstStart - before[g].dstStart)); }
    }
    notes = v; plan = std::make_unique<PitchPlan> (take->track, notes); proc.setNotes (v); repaint();
}
void Roll::mouseUp (const MouseEvent&)
{
    if (boxing) { boxing = false; proc.setNotes (notes); if (selectionChanged) selectionChanged(); repaint(); }
    if (moved && selectionChanged) selectionChanged();
    grabbed = -1; moved = false;
}
void Roll::mouseDoubleClick (const MouseEvent& e) { int part; if (tool != Tool::cut && hit (e.position, part) >= 0) snapChosen(); }
void Roll::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (e.mods.isCommandDown()) { zoom (std::exp (w.deltaY * 1.2), e.position.x); return; }
    if (e.mods.isAltDown()) { const double m = midiAt (e.position.y); perSemi *= std::exp (w.deltaY); clampView(); top = m + (e.position.y - rulerH) / perSemi; clampView(); repaint(); return; }
    if (e.mods.isShiftDown()) left -= w.deltaY * 260 / perSecond; else { top += w.deltaY * 130 / perSemi; left -= w.deltaX * 260 / perSecond; }
    clampView(); repaint();
}
bool Roll::keyPressed (const KeyPress& k)
{
    const auto c = k.getModifiers();
    if (k == KeyPress ('z', ModifierKeys::commandModifier, 0)) { proc.undo(); return true; }
    if (k == KeyPress ('y', ModifierKeys::commandModifier, 0) || k == KeyPress ('z', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0)) { proc.redo(); return true; }
    if (k == KeyPress ('a', ModifierKeys::commandModifier, 0)) { selectAll (true); return true; }
    if (k == KeyPress::spaceKey && ! proc.hostRunning()) { proc.play (! proc.isPreviewing()); return true; }
    if (k.isKeyCode (KeyPress::deleteKey) || k.isKeyCode (KeyPress::backspaceKey)) { if (anySelected()) resetChosen(); return true; }
    const int way = k.isKeyCode (KeyPress::upKey) ? 1 : k.isKeyCode (KeyPress::downKey) ? -1 : 0;
    if (way != 0 && anySelected())
    {
        proc.pushUndo();
        for (auto& n : notes) if (n.selected) n.dstPitch = jlimit (24.f, 108.f, n.dstPitch + (float) way * (c.isCommandDown() ? 0.01f : c.isShiftDown() ? 12.f : 1.f));
        proc.setNotes (notes); if (selectionChanged) selectionChanged(); return true;
    }
    return false;
}
void Roll::snapChosen() { const auto c = chosen(); if (c.empty()) return; proc.pushUndo(); for (auto i : c) notes[i].dstPitch = nearestInScale (notes[i].srcPitch, proc.key, proc.scale); proc.setNotes (notes); if (selectionChanged) selectionChanged(); }
void Roll::resetChosen()
{
    const auto c = chosen(); if (c.empty()) return;
    proc.pushUndo();
    for (auto i : c) { auto& n = notes[i]; n.dstPitch = n.srcPitch; n.drift = n.vibrato = 1; n.gainDb = n.formant = 0; moveEdge (notes, i, true, n.srcEnd); moveEdge (notes, i, false, n.srcStart); moveEdge (notes, i, true, n.srcEnd); }
    proc.setNotes (notes); if (selectionChanged) selectionChanged();
}
void Roll::cutAt (size_t i, double t)
{
    const PitchPlan p (take->track, notes);
    const double s = p.sourceTime (t); auto a = notes[i];
    if (s - a.srcStart < 0.03 || a.srcEnd - s < 0.03) return;
    proc.pushUndo();
    auto b = a; const float moveBy = a.dstPitch - a.srcPitch; const bool shifted = std::abs (moveBy) > 1e-4f;
    a.srcEnd = b.srcStart = s; a.dstEnd = b.dstStart = t;
    for (auto* n : { &a, &b }) { measure (*n, take->track); n->dstPitch = shifted ? n->srcPitch + moveBy : n->srcPitch; n->selected = false; }
    notes[i] = a; notes.insert (notes.begin() + (long) i + 1, b);
    proc.setNotes (notes); if (selectionChanged) selectionChanged();
}
void Roll::joinChosen()
{
    std::vector<Note> out; bool changed = false;
    for (auto& n : notes)
    {
        if (! out.empty() && out.back().selected && n.selected && n.srcStart - out.back().srcEnd < 0.12)
        {
            auto& a = out.back(); const float moveBy = a.dstPitch - a.srcPitch;
            a.srcEnd = n.srcEnd; a.dstEnd = n.dstEnd; measure (a, take->track); a.dstPitch = a.srcPitch + moveBy; changed = true;
        }
        else out.push_back (n);
    }
    if (! changed) return;
    proc.pushUndo(); proc.setNotes (out); notes = out; if (selectionChanged) selectionChanged();
}
void Roll::menu (int i)
{
    PopupMenu m; m.setLookAndFeel (&look);
    const bool any = i >= 0; int count = 0; for (auto& n : notes) count += n.selected;
    m.addItem (1, "Snap to scale", any); m.addItem (2, "Put back as sung", any); m.addSeparator();
    m.addItem (3, "Cut here", any); m.addItem (4, "Join notes", count > 1); m.addSeparator(); m.addItem (5, "Select all");
    const double t = timeAt ((float) getMouseXYRelative().x);
    m.showMenuAsync (PopupMenu::Options().withMousePosition(), [safe = SafePointer<Roll> (this), i, t] (int r)
    {
        if (! safe) return;
        if (r == 1) safe->snapChosen(); else if (r == 2) safe->resetChosen(); else if (r == 3 && i < (int) safe->notes.size()) safe->cutAt ((size_t) i, t);
        else if (r == 4) safe->joinChosen(); else if (r == 5) safe->selectAll (true);
    });
}

Path Roll::blob (const Note& n, const PitchTrack& t) const
{
    // Thickness follows loudness, like a strip of meat.
    Path p; const float x0 = xOf (n.dstStart), x1 = xOf (n.dstEnd), y = yOf (n.dstPitch), full = (float) perSemi * 0.64f;
    float peak = -80; for (float l : t.level) peak = jmax (peak, l);
    std::vector<Point<float>> up;
    const int steps = jlimit (4, 400, (int) ((x1 - x0) / 3));
    for (int i = 0; i <= steps; ++i)
    {
        const double s = n.srcStart + (n.srcEnd - n.srcStart) * i / steps; float l = -80;
        const auto c = (int) (s / kHopSeconds);
        for (int k = -3; k <= 3; ++k) if (c + k >= 0 && c + k < (int) t.level.size()) l = jmax (l, t.level[(size_t) (c + k)]);
        const float e = std::sin (jmin (1.f, jmin ((float) i, (float) (steps - i)) / jmax (1.f, jmin (steps * 0.25f, 4.f))) * MathConstants<float>::halfPi);
        up.push_back ({ x0 + (x1 - x0) * (float) i / (float) steps, full * jlimit (0.4f, 1.f, std::pow (10.f, (l + n.gainDb - peak) / 38)) * (0.35f + 0.65f * e) });
    }
    p.startNewSubPath (up[0].x, y - up[0].y);
    for (auto& q : up) p.lineTo (q.x, y - q.y);
    for (size_t i = up.size(); i-- > 0;) p.lineTo (up[i].x, y + up[i].y * 0.94f);
    p.closeSubPath(); return p.createPathWithRoundedCorners (3);
}
void Roll::drawNote (Graphics& g, const Note& n, const PitchPlan& pl, const PitchTrack& t)
{
    const float x0 = xOf (n.dstStart), x1 = xOf (n.dstEnd);
    if (x1 < keysW - 4 || x0 > getWidth()) return;
    const auto p = blob (n, t);
    const float y = yOf (n.dstPitch), h = (float) perSemi * 0.64f;
    if (std::abs (n.dstPitch - n.srcPitch) > 0.02f || std::abs (n.dstStart - n.srcStart) > 0.004)
    {   // ghost of where it was sung
        g.setColour (light.withAlpha (0.28f)); const float d[] { 2, 2 };
        const Rectangle<float> r (xOf (n.srcStart), yOf (n.srcPitch) - h * 0.7f, (float) ((n.srcEnd - n.srcStart) * perSecond), h * 1.4f);
        for (auto& l : { Line<float> (r.getTopLeft(), r.getTopRight()), Line<float> (r.getBottomLeft(), r.getBottomRight()), Line<float> (r.getTopLeft(), r.getBottomLeft()), Line<float> (r.getTopRight(), r.getBottomRight()) }) g.drawDashedLine (l, d, 2, 1);
    }
    g.setColour (Colours::black.withAlpha (0.6f)); g.fillPath (p, AffineTransform::translation (2, 3));
    const auto& skin = n.selected ? pics.raw : pics.note;
    const float k = h * 2.1f / (float) skin.getHeight();
    g.setFillType (FillType (skin, AffineTransform::scale (jmax (k, 0.2f)).translated (x0 - (float) std::fmod (n.srcStart * 53, 1.0) * 200, y - h))); g.fillPath (p);
    {
        Graphics::ScopedSaveState s (g); g.reduceClipRegion (p);
        g.setColour (light.withAlpha (0.5f)); g.strokePath (p, PathStrokeType (2.4f), AffineTransform::translation (1, 1.4f));
        g.setColour (Colours::black.withAlpha (0.55f)); g.strokePath (p, PathStrokeType (2.6f), AffineTransform::translation (-1, -1.4f));
    }
    g.setColour (n.selected ? sky : Colour (0xff1c0205)); g.strokePath (p, PathStrokeType (n.selected ? 1.8f : 1.f));

    // The pitch you'll hear, in bone, with a dark edge so it reads over meat.
    Path c; bool on = false;
    const float a = jmax (x0, (float) keysW), b = jmin (x1, (float) getWidth());
    for (float x = a; x <= b; x += 1.5f)
    {
        const double s = pl.sourceTime (timeAt (x)); const float m = t.at (s);
        if (m <= 0) { on = false; continue; }
        const float yy = yOf (m + pl.shiftAtSource (s));
        if (on) c.lineTo (x, yy); else c.startNewSubPath (x, yy);
        on = true;
    }
    g.setColour (Colours::black.withAlpha (0.75f)); g.strokePath (c, PathStrokeType (3.6f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colour (0xfffff6dc)); g.strokePath (c, PathStrokeType (1.7f, PathStrokeType::curved, PathStrokeType::rounded));
    if (tool == Tool::time) { g.setColour (sky); g.fillRect (x0, y - h, 2.f, h * 2); g.fillRect (x1 - 2, y - h, 2.f, h * 2); }
    if (x1 - x0 > 34 && perSemi > 14)
    {
        const String s = noteName (n.dstPitch); g.setFont (Look::plain (11, true)); const float w = (float) GlyphArrangement::getStringWidthInt (g.getCurrentFont(), s) + 6;
        const Rectangle<float> r (x0 + 2, y - h - 13, w, 13); g.setColour (Colour (0xffffffe1)); g.fillRect (r); g.setColour (ink); g.drawRect (r, 1.f); g.drawText (s, r, Justification::centred, false);
    }
}
void Roll::drawKeys (Graphics& g)
{
    const auto a = area();
    Graphics::ScopedSaveState s (g); g.reduceClipRegion (0, rulerH, keysW, a.getHeight()); g.setOpacity (1);
    static const bool black[] { false, true, false, true, false, false, true, false, true, false, true, false };
    g.drawImage (pics.bone, Rectangle<float> (0, (float) rulerH, (float) keysW, (float) a.getHeight()), RectanglePlacement::fillDestination);
    const auto& steps = scales()[(size_t) proc.scale.load()].steps;
    for (int m = (int) midiAt ((float) a.getBottom()) - 1; m <= (int) top + 1; ++m)
    {
        const int pc = ((m % 12) + 12) % 12; const float y = yOf (m + 0.5), h = (float) perSemi;
        if (black[pc])
        {
            const Rectangle<float> r (0, y + h * 0.08f, keysW * 0.6f, h * 0.84f);
            g.setColour (Colours::black.withAlpha (0.45f)); g.fillRect (r.translated (1.5f, 1.5f));
            g.setOpacity (1); g.drawImage (pics.rust, r, RectanglePlacement::fillDestination); g.setColour (Colour (0xffb08d7a).withAlpha (0.6f)); g.fillRect (r.withHeight (1)); g.setColour (Colours::black); g.drawRect (r, 1.f);
        }
        else
        {
            const float line = pc == 4 || pc == 11 ? y : y - h * 0.5f, base = pc == 0 || pc == 5 ? y + h : y + h * 1.5f;
            g.setColour (Colour (0xff5b4a34)); g.fillRect (0.f, line, (float) keysW, 1.f); g.setColour (light.withAlpha (0.5f)); g.fillRect (0.f, line + 1, (float) keysW, 1.f); ignoreUnused (base);
        }
        const bool in = std::find (steps.begin(), steps.end(), ((pc - proc.key) % 12 + 12) % 12) != steps.end();
        if (in && proc.scale != 0) { g.setColour (black[pc] ? Colour (0xffff5a4a) : blood); g.fillEllipse (black[pc] ? keysW * 0.6f - 9 : (float) keysW - 9, y + h / 2 - 2.5f, 5, 5); }
        if (pc == 0) { g.setColour (ink); g.setFont (Look::plain (11, true)); g.drawText (noteName (m), Rectangle<float> ((float) keysW - 34, y, 23, h), Justification::centredRight, false); }
    }
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillRect (keysW - 1, rulerH, 1, a.getHeight());
}
void Roll::paint (Graphics& g)
{
    const auto a = area();
    g.fillAll (face);
    {
        Graphics::ScopedSaveState s (g); g.reduceClipRegion (a); g.setOpacity (1);
        g.drawImage (pics.field, a.toFloat(), RectanglePlacement::fillDestination);
        const auto& steps = scales()[(size_t) proc.scale.load()].steps;
        for (int m = (int) midiAt ((float) a.getBottom()) - 1; m <= (int) top + 1; ++m)
        {
            const int pc = ((m % 12) + 12) % 12; const float y = yOf (m + 0.5);
            const bool in = std::find (steps.begin(), steps.end(), ((pc - proc.key) % 12 + 12) % 12) != steps.end();
            const bool blackKey = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            if (! in || (proc.scale == 0 && blackKey)) { g.setColour (Colours::black.withAlpha (0.36f)); g.fillRect ((float) a.getX(), y, (float) a.getWidth(), (float) perSemi); }
            g.setColour (Colour (0xffe8b8a8).withAlpha (pc == 11 ? 0.42f : 0.13f)); g.fillRect ((float) a.getX(), y, (float) a.getWidth(), 1.f);
        }
        double grid = 0.05; for (double c : { 0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 30.0, 60.0 }) { grid = c; if (c * perSecond >= 64) break; }
        for (double t = std::floor (left / grid) * grid; xOf (t) < getWidth(); t += grid) { g.setColour (Colour (0xffe8b8a8).withAlpha (0.14f)); g.fillRect (xOf (t), (float) a.getY(), 1.f, (float) a.getHeight()); }
        if (take && plan)
        {
            for (auto& n : notes) if (! n.selected) drawNote (g, n, *plan, take->track);
            for (auto& n : notes) if (n.selected) drawNote (g, n, *plan, take->track);
        }
        else
        {
            const auto w = proc.work(); const auto cap = proc.capture();
            const float s = jmin ((float) a.getWidth() / 850.f, (float) a.getHeight() / 560.f);
            g.setOpacity (1); g.drawImage (pics.empty, Rectangle<float> (850 * s, 560 * s).withCentre ({ (float) a.getCentreX(), (float) a.getBottom() - 280 * s }), RectanglePlacement::centred);
            String big = "Feed me a voice", small = "Drop a vocal here, or press Record and play your song in FL Studio.";
            if (cap == Processor::Capture::waiting) { big = "Waiting"; small = "Press play in FL Studio. Azoth records until the song stops."; }
            else if (cap == Processor::Capture::running) { big = "Recording  " + clock (proc.recordedSeconds()); small = "Stop the song when the vocal is done."; }
            else if (w == Processor::Work::listening) { big = "Listening  " + String (roundToInt (proc.progress() * 100)) + "%"; small = "Finding the notes."; }
            const auto f = look.letter (58); const Rectangle<int> r (a.getX(), a.getY() + 20, a.getWidth(), 58);
            g.setFont (f); g.setColour (Colours::black); g.drawText (big, r.translated (3, 3), Justification::centred, false); g.setColour (Colour (0xfff3e6cf)); g.drawText (big, r, Justification::centred, false);
            g.setFont (Look::plain (15)); g.setColour (Colours::black); g.drawText (small, r.translated (1, 53).withHeight (24), Justification::centred, false); g.setColour (Colour (0xfff3e6cf)); g.drawText (small, r.translated (0, 52).withHeight (24), Justification::centred, false);
        }
        if (boxing) { g.setColour (sky.withAlpha (0.2f)); g.fillRect (box); g.setColour (light); const float d[] { 1, 1 }; for (auto& l : { Line<float> (box.getTopLeft(), box.getTopRight()), Line<float> (box.getBottomLeft(), box.getBottomRight()), Line<float> (box.getTopLeft(), box.getBottomLeft()), Line<float> (box.getTopRight(), box.getBottomRight()) }) g.drawDashedLine (l, d, 2, 1); }
        paintPlayhead (g);
    }
    drawKeys (g);
    Look::raised (g, { keysW, 0, a.getWidth(), rulerH }); Look::raised (g, { 0, 0, keysW, rulerH }); Look::raised (g, { a.getRight(), 0, 16, rulerH }); Look::raised (g, { 0, a.getBottom(), keysW, 16 }); g.setColour (face); g.fillRect (a.getRight(), a.getBottom(), 16, 16);
    {
        Graphics::ScopedSaveState s (g); g.reduceClipRegion (keysW + 2, 0, a.getWidth() - 4, rulerH); g.setFont (Look::plain (11)); g.setColour (ink);
        double grid = 0.05; for (double c : { 0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 30.0, 60.0 }) { grid = c; if (c * perSecond >= 64) break; }
        for (double t = std::floor (left / grid) * grid; xOf (t) < getWidth(); t += grid) { const float x = xOf (t); g.fillRect (x, 13.f, 1.f, 7.f); g.drawText (clock (t), Rectangle<float> (x + 3, 3, 60, 14), Justification::centredLeft, false); }
        if (take) { const float x = xOf (proc.headSeconds()); Path p; p.addTriangle (x - 6, 9, x + 6, 9, x, 20); g.setColour (blood); g.fillPath (p); }
    }
}
void Roll::paintPlayhead (Graphics& g) { if (! take) return; lastHead = xOf (proc.headSeconds()); g.setColour (Colours::black.withAlpha (0.5f)); g.fillRect (lastHead + 1, (float) rulerH, 1.f, (float) getHeight()); g.setColour (Colour (0xffff3b2f)); g.fillRect (lastHead - 0.5f, (float) rulerH, 1.6f, (float) getHeight()); }
void Roll::tick()
{
    if (! take) { if (proc.capture() == Processor::Capture::running || proc.work() == Processor::Work::listening) repaint(); return; }
    const float x = xOf (proc.headSeconds());
    if (std::abs (x - lastHead) < 0.4f) return;
    if ((proc.isPreviewing() || proc.hostRunning()) && (x > area().getRight() - 20 || x < keysW) && grabbed < 0) { left = proc.headSeconds() - 0.3; clampView(); repaint(); return; }
    repaint ((int) lastHead - 8, 0, 18, getHeight()); repaint ((int) x - 8, 0, 18, getHeight()); 
}

//==============================================================================
class Editor::IconButton : public Button
{
public:
    IconButton (const String& n, Pictures& p, Look& l, int i) : Button (n), pics (p), look (l), index (i) {}
    void paintButton (Graphics& g, bool, bool down) override
    {
        const bool in = down || getToggleState();
        Look::raised (g, getLocalBounds(), in);
        const int o = in ? 1 : 0; const Rectangle<int> r (getWidth() / 2 - 15 + o, 4 + o, 30, 30);
        g.setOpacity (isEnabled() ? 1.f : 0.35f); g.drawImage (pics.icons, r.getX(), r.getY(), 30, 30, index * 96, 0, 96, 96);
        g.setOpacity (1); g.setColour (shade); g.drawRect (r.expanded (1));
        g.setFont (look.letter (22)); const auto t = getLocalBounds().withTop (33).translated (o, o);
        if (! isEnabled()) { g.setColour (light); g.drawText (getName(), t.translated (1, 1), Justification::centred, false); g.setColour (shade); }
        else g.setColour (alert ? Colour (0xffb00010) : ink);
        g.drawText (getName(), t, Justification::centred, false);
    }
    bool alert = false;
private:
    Pictures& pics; Look& look; int index;
};
class Editor::DragOut : public Component, public SettableTooltipClient
{
public:
    DragOut (Editor& e) : ed (e) { setMouseCursor (MouseCursor::DraggingHandCursor); }
    void paint (Graphics& g) override
    {
        Look::raised (g, getLocalBounds()); const bool ok = ed.proc.lengthSeconds() > 0;
        g.setOpacity (ok ? 1.f : 0.35f); g.drawImage (ed.pics.icons, getWidth() / 2 - 15, 4, 30, 30, 8 * 96, 0, 96, 96); g.setOpacity (1); g.setColour (shade); g.drawRect (getWidth() / 2 - 16, 3, 32, 32);
        g.setFont (ed.look.letter (22)); g.setColour (ok ? ink : shade); g.drawText ("Drag to FL", getLocalBounds().withTop (33), Justification::centred, false);
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (busy || e.getDistanceFromDragStart() < 6 || ed.proc.lengthSeconds() <= 0) return;
        busy = true;
        const auto t = ed.proc.take();
        const auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("Azoth").getNonexistentChildFile (File::createLegalFileName ((t ? t->name : String ("Azoth")) + " (Azoth)"), ".wav");
        f.getParentDirectory().createDirectory();
        const auto problem = ed.proc.saveWav (f);
        if (problem.isEmpty()) DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this, [s = SafePointer<DragOut> (this)] { if (s) s->busy = false; });
        else { busy = false; ed.tell ("Couldn't drag", problem); }
    }
    void mouseUp (const MouseEvent&) override { busy = false; }
private:
    Editor& ed; bool busy = false;
};
// Grey dialog, torn open.
class Editor::Desk : public Component
{
public:
    Desk (Editor& e) : ed (e) { setOpaque (true); }
    void paint (Graphics& g) override
    {
        g.drawImage (ed.pics.base, getLocalBounds().toFloat());
        Look::raised (g, getLocalBounds(), false, false);
        g.setGradientFill (ColourGradient (navy, 4, 0, sky, 900, 0, false)); g.fillRect (4, 4, 912, 22);
        g.drawImage (ed.pics.icons, 7, 6, 18, 18, 0, 0, 96, 96);
        const auto t = ed.proc.take();
        g.setFont (ed.look.letter (24)); g.setColour (light); g.drawText ("Azoth" + (t ? "  -  " + t->name : String()), 31, 3, 860, 22, Justification::centredLeft, true);
        g.setColour (shade); g.fillRect (4, 50, 912, 1); g.setColour (light); g.fillRect (4, 51, 912, 1);
        for (int x : { 246, 402, 636 }) { g.setColour (shade); g.fillRect (x, 57, 1, 50); g.setColour (light); g.fillRect (x + 1, 57, 1, 50); }
        Look::sunken (g, ed.roll->getBounds().expanded (2));
        const auto f = ed.look.letter (24);
        Look::group (g, { 942, 154, 226, 112 }, "Scale", f); Look::group (g, { 942, 270, 226, 244 }, "Shape", f);
        struct Row { const char* n; const Slider* s; String v; };
        const auto pc = [] (double v) { return String (roundToInt (v)) + "%"; };
        const auto sg = [] (double v, const char* u) { return (v > 0 ? "+" : "") + String (v, 1) + u; };
        const Row rows[] { { "Pull to scale", &ed.centre, pc (ed.centre.getValue()) }, { "Drift", &ed.drift, pc (ed.drift.getValue()) }, { "Vibrato", &ed.vibrato, pc (ed.vibrato.getValue()) }, { "Throat", &ed.throat, sg (ed.throat.getValue(), " st") }, { "Loudness", &ed.loud, sg (ed.loud.getValue(), " dB") } };
        for (auto& r : rows)
        {
            const int y = r.s->getY() - 17; g.setColour (r.s->isEnabled() ? ink : shade); g.setFont (ed.look.letter (22)); g.drawText (r.n, 954, y, 130, 20, Justification::centredLeft, false);
            g.setFont (Look::plain (12)); g.drawText (r.v, 1088, y + 1, 70, 18, Justification::centredRight, false);
        }
        // status bar
        const Rectangle<int> panes[] { { 6, 714, 470, 21 }, { 479, 714, 208, 21 }, { 690, 714, 240, 21 } };
        for (auto& p : panes) { g.setColour (face.withAlpha (0.93f)); g.fillRect (p); g.setColour (shade); g.fillRect (p.getX(), p.getY(), p.getWidth(), 1); g.fillRect (p.getX(), p.getY(), 1, p.getHeight()); g.setColour (light); g.fillRect (p.getX(), p.getBottom() - 1, p.getWidth(), 1); g.fillRect (p.getRight() - 1, p.getY(), 1, p.getHeight()); }
        g.setFont (Look::plain (12)); g.setColour (ink);
        g.drawText (ed.message.isNotEmpty() ? ed.message : ed.hintText, panes[0].reduced (6, 0), Justification::centredLeft, true);
        int edited = 0, picked = 0; for (auto& n : ed.roll->notes) { edited += n.edited(); picked += n.selected; }
        g.drawText (t ? String (ed.roll->notes.size()) + " notes, " + (picked ? String (picked) + " selected" : String (edited) + " changed") : String ("No vocal loaded"), panes[1].reduced (6, 0), Justification::centredLeft, true);
        String right = t ? "Plays at " + clock (ed.proc.startInSong()) + " in the song" : String();
        const auto w = ed.proc.work(); const auto cap = ed.proc.capture();
        if (cap == Processor::Capture::waiting) right = "Waiting for FL Studio to play"; else if (cap == Processor::Capture::running) right = "Recording " + clock (ed.proc.recordedSeconds());
        else if (w == Processor::Work::listening) right = "Finding notes " + String (roundToInt (ed.proc.progress() * 100)) + "%";
        g.drawText (right, panes[2].reduced (6, 0), Justification::centredLeft, true);
        if (w == Processor::Work::listening) { const auto p = panes[2]; g.setColour (blood); for (int x = 0; x < (int) (ed.proc.progress() * 9); ++x) g.fillRect (p.getRight() - 96 + x * 10, p.getY() + 5, 8, 11); }
    }
private:
    Editor& ed;
};
// The skull sits on top of everything but never gets in the way of the mouse.
class Editor::Crawl : public Component
{
public:
    Crawl (Pictures& p) : pics (p) { setInterceptsMouseClicks (false, false); }
    void paint (Graphics& g) override { g.drawImage (pics.over, getLocalBounds().toFloat()); }
private:
    Pictures& pics;
};

Editor::Editor (Processor& p) : AudioProcessorEditor (p), proc (p)
{
    const auto im = [] (const void* d, int n) { return ImageCache::getFromMemory (d, n); };
    pics = { im (Art::base_jpg, Art::base_jpgSize), im (Art::over_png, Art::over_pngSize), im (Art::field_jpg, Art::field_jpgSize), im (Art::note_jpg, Art::note_jpgSize), im (Art::raw_jpg, Art::raw_jpgSize), im (Art::bone_jpg, Art::bone_jpgSize), im (Art::rust_jpg, Art::rust_jpgSize), im (Art::empty_png, Art::empty_pngSize), im (Art::icons_png, Art::icons_pngSize) };
    setLookAndFeel (&look); tips.setLookAndFeel (&look);
    roll = std::make_unique<Roll> (proc, pics, look);
    desk = std::make_unique<Desk> (*this); crawl = std::make_unique<Crawl> (pics);
    addAndMakeVisible (*desk); desk->setSize (W, H);

    TextButton* menus[] { &fileB, &editB, &helpB }; int x = 6;
    for (auto* b : menus) { b->setComponentID ("menu"); b->setWantsKeyboardFocus (false); desk->addAndMakeVisible (b); b->setBounds (x, 28, 48, 21); x += 50; }
    fileB.onClick = [this] { fileMenu(); }; editB.onClick = [this] { editMenu(); }; helpB.onClick = [this] { helpMenu(); };

    struct Def { const char* name; const char* tip; int x; std::function<void()> go; };
    const Def defs[] {
        { "Open", "Open a vocal from your computer. You can also drop a file anywhere on this window.", 8, [this] { open(); } },
        { "Record", "Record from FL Studio: put Azoth on the vocal's mixer track, press this, then play the song.", 86, [this] { proc.armRecording (proc.capture() == Processor::Capture::off); } },
        { "Play", "Hear the corrected vocal on its own (Space)", 164, [this] { proc.play (! proc.isPreviewing()); } },
        { "Undo", "Undo (Ctrl+Z)", 252, [this] { proc.undo(); } },
        { "Redo", "Redo (Ctrl+Y)", 326, [this] { proc.redo(); } },
        { "Pitch", "Drag notes up and down. Hold Shift for fine moves, Alt to turn snapping on or off.", 408, [this] { roll->setTool (Roll::Tool::pitch); showStatus(); } },
        { "Time", "Drag notes sideways, or drag their ends to stretch them.", 482, [this] { roll->setTool (Roll::Tool::time); showStatus(); } },
        { "Cut", "Click a note to cut it in two.", 556, [this] { roll->setTool (Roll::Tool::cut); showStatus(); } } };
    int i = 0;
    for (auto& d : defs)
    {
        auto b = std::make_unique<IconButton> (d.name, pics, look, i); b->setTooltip (d.tip); b->onClick = d.go; b->setWantsKeyboardFocus (false);
        if (i >= 5) { b->setRadioGroupId (7); b->setClickingTogglesState (true); }
        b->setBounds (d.x, 55, i < 3 ? 76 : 72, 56); desk->addAndMakeVisible (*b); tools.push_back (std::move (b)); ++i;
    }
    tools[5]->setToggleState (true, dontSendNotification);
    dragOut = std::make_unique<DragOut> (*this); dragOut->setTooltip ("Drag this into FL Studio's playlist, or any folder, to drop in the corrected vocal."); dragOut->setBounds (642, 55, 104, 56); desk->addAndMakeVisible (*dragOut);

    desk->addAndMakeVisible (*roll); roll->setBounds (8, 119, 922, 589);
    roll->selectionChanged = [this] { syncControls(); }; roll->hint = [this] (String s) { if (s != hintText) { hintText = s; desk->repaint (0, 712, W, 28); } };

    static const char* names[] { "C", "C sharp", "D", "D sharp", "E", "F", "F sharp", "G", "G sharp", "A", "A sharp", "B" };
    for (int k = 0; k < 12; ++k) keyBox.addItem (names[k], k + 1);
    for (size_t k = 0; k < scales().size(); ++k) scaleBox.addItem (scales()[k].name, (int) k + 1);
    for (auto* c : { &keyBox, &scaleBox }) { desk->addAndMakeVisible (c); c->setWantsKeyboardFocus (false); }
    keyBox.setBounds (954, 177, 202, 25); scaleBox.setBounds (954, 206, 202, 25); keyBox.setTooltip ("The song's key"); scaleBox.setTooltip ("The song's scale. Red dots on the keys show which notes are in it.");
    keyBox.onChange = [this] { proc.key = keyBox.getSelectedId() - 1; roll->repaint(); syncControls(); }; scaleBox.onChange = [this] { proc.scale = scaleBox.getSelectedId() - 1; roll->repaint(); syncControls(); };
    desk->addAndMakeVisible (snap); snap.setBounds (954, 236, 206, 22); snap.setWantsKeyboardFocus (false); snap.onClick = [this] { proc.snapDrags = snap.getToggleState(); };

    struct Knob { Slider* s; double lo, hi, step, rest; const char* tip; std::function<void (Note&, const Note&, float)> set; };
    const Knob knobs[] {
        { &centre, 0, 100, 1, 0, "How far each note moves from where it was sung to the nearest note in the scale.", [this] (Note& n, const Note& o, float v) { n.dstPitch = o.srcPitch + (nearestInScale (o.srcPitch, proc.key, proc.scale) - o.srcPitch) * v / 100; } },
        { &drift, 0, 200, 1, 100, "Slow wandering within a note. 100% is as sung, 0% holds it steady.", [] (Note& n, const Note&, float v) { n.drift = v / 100; } },
        { &vibrato, 0, 200, 1, 100, "100% is as sung, 0% removes it.", [] (Note& n, const Note&, float v) { n.vibrato = v / 100; } },
        { &throat, -12, 12, 0.1, 0, "Makes the voice sound bigger or smaller without changing its pitch.", [] (Note& n, const Note&, float v) { n.formant = v; } },
        { &loud, -24, 12, 0.1, 0, "Volume of the chosen notes.", [] (Note& n, const Note&, float v) { n.gainDb = v; } } };
    int y = 307;
    for (auto& k : knobs)
    {
        auto& s = *k.s; s.setSliderStyle (Slider::LinearHorizontal); s.setTextBoxStyle (Slider::NoTextBox, true, 0, 0); s.setRange (k.lo, k.hi, k.step); s.setValue (k.rest, dontSendNotification); s.setDoubleClickReturnValue (true, k.rest);
        s.setTooltip (k.tip); s.setWantsKeyboardFocus (false); desk->addAndMakeVisible (s); s.setBounds (952, y, 206, 26); y += 43;
        s.onDragStart = [this] { proc.pushUndo(); slideFrom = roll->notes; };
        s.onValueChange = [this, &s, set = k.set] { slid (s, set); };
        s.onDragEnd = [this] { slideFrom.clear(); };
    }
    desk->addAndMakeVisible (correctB); correctB.setBounds (944, 520, 111, 30); correctB.setTooltip ("Pull the chosen notes, or all of them, fully onto the scale."); correctB.onClick = [this] { roll->snapChosen(); }; correctB.setWantsKeyboardFocus (false);
    desk->addAndMakeVisible (resetB); resetB.setBounds (1059, 520, 111, 30); resetB.setTooltip ("Put the chosen notes, or all of them, back as they were sung."); resetB.onClick = [this] { roll->resetChosen(); }; resetB.setWantsKeyboardFocus (false);

    desk->addAndMakeVisible (*crawl); crawl->setBounds (0, 0, W, H);
    proc.addChangeListener (this);
    setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) W / H); getConstrainer()->setSizeLimits (826, 518, 2360, 1480);
    setSize (proc.editorWidth, roundToInt (proc.editorWidth * (double) H / W));
    changeListenerCallback (nullptr); startTimerHz (30);
}
Editor::~Editor() { proc.removeChangeListener (this); for (auto* s : { &centre, &drift, &vibrato, &throat, &loud }) s->setLookAndFeel (nullptr); tips.setLookAndFeel (nullptr); setLookAndFeel (nullptr); }
void Editor::resized() { if (desk) desk->setTransform (AffineTransform::scale ((float) getWidth() / W, (float) getHeight() / H)); proc.editorWidth = getWidth(); }

void Editor::slid (Slider& s, std::function<void (Note&, const Note&, float)> set)
{
    if (roll->notes.empty()) return;
    if (slideFrom.empty()) { proc.pushUndo(); }                              // a double-click or wheel move
    const auto from = slideFrom.empty() ? roll->notes : slideFrom;
    auto n = from; for (auto i : roll->chosen()) if (i < n.size()) set (n[i], from[i], (float) s.getValue());
    for (size_t i = 0; i < n.size() && i < roll->notes.size(); ++i) n[i].selected = roll->notes[i].selected;
    roll->notes = n; proc.setNotes (n); desk->repaint (936, 268, 240, 250);
}
void Editor::syncControls()
{
    const auto c = roll->chosen(); const bool on = ! c.empty();
    for (auto* s : { &centre, &drift, &vibrato, &throat, &loud }) s->setEnabled (on);
    correctB.setEnabled (on); resetB.setEnabled (on);
    if (on && slideFrom.empty())
    {
        double d = 0, v = 0, t = 0, l = 0, pull = 0, w = 0;
        for (auto i : c)
        {
            const auto& n = roll->notes[i]; d += n.drift; v += n.vibrato; t += n.formant; l += n.gainDb;
            const double want = nearestInScale (n.srcPitch, proc.key, proc.scale) - n.srcPitch;
            if (std::abs (want) > 0.03) { pull += jlimit (0.0, 1.0, (n.dstPitch - n.srcPitch) / want); w += 1; }
        }
        const double k = (double) c.size();
        centre.setValue (w > 0 ? pull / w * 100 : 0, dontSendNotification); drift.setValue (d / k * 100, dontSendNotification); vibrato.setValue (v / k * 100, dontSendNotification); throat.setValue (t / k, dontSendNotification); loud.setValue (l / k, dontSendNotification);
    }
    desk->repaint();
}
void Editor::changeListenerCallback (ChangeBroadcaster*)
{
    roll->refresh();
    keyBox.setSelectedId (proc.key + 1, dontSendNotification); scaleBox.setSelectedId (proc.scale + 1, dontSendNotification); snap.setToggleState (proc.snapDrags, dontSendNotification);
    syncControls(); timerCallback();
}
void Editor::timerCallback()
{
    const bool has = proc.take() != nullptr; const auto cap = proc.capture();
    tools[1]->alert = cap != Processor::Capture::off;
    if (tools[1]->getToggleState() != tools[1]->alert) tools[1]->setToggleState (tools[1]->alert, dontSendNotification);
    if (tools[2]->getToggleState() != proc.isPreviewing()) tools[2]->setToggleState (proc.isPreviewing(), dontSendNotification);
    tools[2]->setEnabled (has && ! proc.hostRunning()); tools[3]->setEnabled (proc.canUndo()); tools[4]->setEnabled (proc.canRedo()); for (int i = 5; i < 8; ++i) tools[(size_t) i]->setEnabled (has);
    roll->tick();
    if (messageUntil != 0 && Time::getMillisecondCounter() > messageUntil) { message.clear(); messageUntil = 0; desk->repaint (0, 712, W, 28); }
    if (cap == Processor::Capture::running || proc.work() == Processor::Work::listening) desk->repaint (0, 712, W, 28);
}
void Editor::showStatus() {}
void Editor::tell (const String& title, const String& text) { ignoreUnused (title); message = text; messageUntil = Time::getMillisecondCounter() + 7000; desk->repaint (0, 712, W, 28); }

bool Editor::isInterestedInFileDrag (const StringArray& f) { return f.size() > 0 && File (f[0]).hasFileExtension ("wav;flac;aif;aiff;ogg;mp3"); }
void Editor::fileDragEnter (const StringArray&, int, int) { tell ({}, "Let go to load this vocal."); }
void Editor::fileDragExit (const StringArray&) { message.clear(); desk->repaint (0, 712, W, 28); }
void Editor::filesDropped (const StringArray& f, int, int) { message.clear(); load (File (f[0])); }
void Editor::load (const File& f)
{
    const auto problem = proc.openFile (f);
    if (problem.isNotEmpty()) tell ({}, problem);
}
void Editor::open()
{
    chooser = std::make_unique<FileChooser> ("Open a vocal", File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.flac;*.aif;*.aiff;*.ogg;*.mp3");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [s = SafePointer<Editor> (this)] (const FileChooser& c) { if (s && c.getResult().existsAsFile()) s->load (c.getResult()); });
}
void Editor::saveAudio()
{
    chooser = std::make_unique<FileChooser> ("Save the corrected vocal", File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Azoth vocal.wav"), "*.wav");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [s = SafePointer<Editor> (this)] (const FileChooser& c) { if (! s || c.getResult() == File()) return; const auto f = c.getResult().withFileExtension ("wav"); const auto p = s->proc.saveWav (f); s->tell ({}, p.isEmpty() ? "Saved " + f.getFileName() : p); });
}
void Editor::saveNotes()
{
    chooser = std::make_unique<FileChooser> ("Save the melody as MIDI", File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Azoth melody.mid"), "*.mid");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [s = SafePointer<Editor> (this)] (const FileChooser& c) { if (! s || c.getResult() == File()) return; const auto f = c.getResult().withFileExtension ("mid"); const auto p = s->proc.saveMidi (f); s->tell ({}, p.isEmpty() ? "Saved " + f.getFileName() : p); });
}
void Editor::fileMenu()
{
    const bool has = proc.take() != nullptr; PopupMenu m; m.setLookAndFeel (&look);
    m.addItem ("Open a vocal...", [this] { open(); }); m.addSeparator(); m.addItem ("Save corrected vocal...", has, false, [this] { saveAudio(); }); m.addItem ("Save melody as MIDI...", has, false, [this] { saveNotes(); }); m.addSeparator();
    m.addItem ("Start vocal at song position", has, false, [this] { proc.setStartInSong (proc.songPosition()); }); m.addItem ("Start vocal at the beginning", has, false, [this] { proc.setStartInSong (0); }); m.addSeparator(); m.addItem ("Remove vocal", has, false, [this] { proc.clearTake(); });
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (fileB));
}
void Editor::editMenu()
{
    const bool has = proc.take() != nullptr; PopupMenu m; m.setLookAndFeel (&look);
    m.addItem ("Undo", proc.canUndo(), false, [this] { proc.undo(); }); m.addItem ("Redo", proc.canRedo(), false, [this] { proc.redo(); }); m.addSeparator();
    m.addItem ("Select all", has, false, [this] { roll->selectAll (true); }); m.addItem ("Snap to scale", has, false, [this] { roll->snapChosen(); }); m.addItem ("Join notes", roll->anySelected(), false, [this] { roll->joinChosen(); }); m.addItem ("Put back as sung", has, false, [this] { roll->resetChosen(); }); m.addSeparator();
    m.addItem ("Zoom in", has, false, [this] { roll->zoom (1.5); }); m.addItem ("Zoom out", has, false, [this] { roll->zoom (1 / 1.5); }); m.addItem ("Show everything", has, false, [this] { roll->frameAll(); roll->zoom (0.001); });
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (editB));
}
void Editor::helpMenu()
{
    PopupMenu m; m.setLookAndFeel (&look);
    for (auto* t : { "Wheel: up and down", "Shift and wheel: sideways", "Ctrl and wheel: zoom", "Double click: snap a note", "Right click: more for a note", "Arrow keys: move by a semitone", "Ctrl and arrows: move by a cent", "Delete: put back as sung" }) m.addItem (t, [] {});
    m.addSeparator(); m.addItem ("Azoth " JucePlugin_VersionString, false, false, [] {});
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (helpB));
}
}
