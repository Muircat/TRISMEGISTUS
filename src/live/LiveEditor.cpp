#include "LiveEditor.h"

namespace azoth
{
using namespace juce;
namespace
{
const bool blackKey[] { false, true, false, true, false, false, true, false, true, false, true, false };
String cents (double m) { const int c = roundToInt ((m - std::round (m)) * 100); return (c >= 0 ? "+" : "") + String (c) + " cents"; }
}

LiveRoll::LiveRoll (LiveProcessor& p, Pictures& i, Look& l) : proc (p), pics (i), look (l) { setOpaque (true); TunePoint old; while (proc.tuner.pop (old)) {} }
TunePoint LiveRoll::newest() const { return past.empty() ? TunePoint() : past.back(); }
void LiveRoll::tick()
{
    TunePoint p; bool any = false; const double step = proc.tuner.pointSeconds();
    while (proc.tuner.pop (p))
    {
        if (hold) continue;
        silent = p.sung > 0 ? 0 : silent + step;
        if (p.sung > 0) heard = true;
        if (silent > 1.5) { if (! past.empty() && past.back().sung > 0) past.push_back ({}); continue; }       // keep the last phrase on show
        past.push_back (p); any = true;
        while ((double) past.size() * step > seconds + 1) past.pop_front();
        if (p.target > 0)
        {   // follow the singer up and down, without chasing every note
            const double half = getHeight() / perSemi / 2, middle = aim - half;
            if (p.target > middle + half - 3) aim = p.target + 3; else if (p.target < middle - half + 3.5) aim = p.target - 3.5 + half * 2;
        }
    }
    if (std::abs (aim - top) > 0.01) { top += (aim - top) * 0.18; any = true; }
    if (const auto now = proc.allowedNotes(); now != shown) { shown = now; any = true; }       // the scale changed, perhaps while stopped
    if (any || ! heard) repaint();
}
void LiveRoll::mouseMove (const MouseEvent& e)
{
    const int m = roundToInt (top - e.position.y / perSemi);
    setMouseCursor (e.x < keysW ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    if (hint) hint (e.x < keysW ? "Click to switch " + noteName (m).trimCharactersAtEnd ("-0123456789") + " on or off" : String());
}
void LiveRoll::mouseDown (const MouseEvent& e) { if (e.x < keysW) { const int m = roundToInt (top - e.position.y / perSemi); proc.toggleNote (((m % 12) + 12) % 12); repaint(); } }

void LiveRoll::paint (Graphics& g)
{
    const auto a = getLocalBounds().withTrimmedLeft (keysW); const auto allowed = proc.allowedNotes(); const float h = (float) perSemi;
    const int lo = (int) std::floor (top - getHeight() / perSemi) - 1, hi = (int) std::ceil (top) + 1;
    {
        Graphics::ScopedSaveState s (g); g.reduceClipRegion (a);
        g.drawImage (pics.field, a.toFloat(), RectanglePlacement::fillDestination);
        for (int m = lo; m <= hi; ++m)
        {
            const int pc = ((m % 12) + 12) % 12; const float y = yOf (m + 0.5);
            if (! allowed[(size_t) pc]) { g.setColour (Colours::black.withAlpha (0.42f)); g.fillRect ((float) a.getX(), y, (float) a.getWidth(), h); }
            g.setColour (Colour (0xffe8b8a8).withAlpha (pc == 11 ? 0.42f : 0.13f)); g.fillRect ((float) a.getX(), y, (float) a.getWidth(), 1.f);
        }
        const double step = proc.tuner.pointSeconds(); const float px = (float) (a.getWidth() / seconds * step), right = (float) a.getRight() - 26;
        const auto xOf = [&] (size_t i) { return right - (float) (past.size() - 1 - i) * px; };
        if (heard)
        {
            // The tune from the piano roll, as empty boxes to sing into.
            for (size_t i = 0; i < past.size();)
            {
                if (past[i].guide <= 0) { ++i; continue; }
                size_t j = i; while (j + 1 < past.size() && approximatelyEqual (past[j + 1].guide, past[i].guide)) ++j;
                const Rectangle<float> r (xOf (i), yOf (past[i].guide + 0.5), xOf (j) + px - xOf (i), h);
                g.setColour (sky.withAlpha (0.2f)); g.fillRect (r); g.setColour (sky.withAlpha (0.7f)); g.drawRect (r, 1.f); i = j + 1;
            }
            for (size_t i = 0; i < past.size();)
            {   // one strip of meat per note held
                if (past[i].target <= 0) { ++i; continue; }
                size_t j = i; while (j + 1 < past.size() && approximatelyEqual (past[j + 1].target, past[i].target)) ++j;
                const float x0 = xOf (i), x1 = xOf (j) + px, y = yOf (past[i].target);
                if (x1 > (float) a.getX() && x1 - x0 > 4)
                {
                    Path p; std::vector<Point<float>> e; const int n = jlimit (3, 240, (int) ((x1 - x0) / 4));
                    for (int k = 0; k <= n; ++k)
                    {
                        float l = -80; const auto c = i + (j - i) * (size_t) k / (size_t) n; for (size_t q = c > i + 8 ? c - 8 : i; q <= jmin (j, c + 8); ++q) l = jmax (l, past[q].level);
                        const float round = std::sin (jmin (1.f, (float) jmin (k, n - k) / jmax (1.f, jmin ((float) n * 0.3f, 3.f))) * MathConstants<float>::halfPi);
                        e.push_back ({ x0 + (x1 - x0) * (float) k / (float) n, h * 0.6f * jlimit (0.4f, 1.f, std::pow (10.f, (l + 14) / 42)) * (0.35f + 0.65f * round) });
                    }
                    p.startNewSubPath (e[0].x, y - e[0].y); for (auto& q : e) p.lineTo (q.x, y - q.y); for (size_t k = e.size(); k-- > 0;) p.lineTo (e[k].x, y + e[k].y * 0.94f);
                    p.closeSubPath(); p = p.createPathWithRoundedCorners (3);
                    const bool current = j + 3 >= past.size(); const auto& skin = current ? pics.raw : pics.note;
                    g.setColour (Colours::black.withAlpha (0.6f)); g.fillPath (p, AffineTransform::translation (2, 3));
                    g.setFillType (FillType (skin, AffineTransform::scale (h * 1.3f / (float) skin.getHeight()).translated (x1 - 900, y - h * 0.62f))); g.fillPath (p);
                    { Graphics::ScopedSaveState t (g); g.reduceClipRegion (p); g.setColour (light.withAlpha (0.5f)); g.strokePath (p, PathStrokeType (2.4f), AffineTransform::translation (1, 1.4f)); g.setColour (Colours::black.withAlpha (0.55f)); g.strokePath (p, PathStrokeType (2.6f), AffineTransform::translation (-1, -1.4f)); }
                    g.setColour (current ? sky : Colour (0xff1c0205)); g.strokePath (p, PathStrokeType (current ? 1.8f : 1.f));
                    if (x1 - x0 > 30)
                    {
                        const String s2 = noteName (past[i].target); g.setFont (Look::plain (11, true)); const float w = (float) GlyphArrangement::getStringWidthInt (g.getCurrentFont(), s2) + 6;
                        const Rectangle<float> r (jmax (x0 + 2, (float) a.getX() + 2), y - h * 0.64f - 13, w, 13); g.setColour (Colour (0xffffffe1)); g.fillRect (r); g.setColour (ink); g.drawRect (r, 1.f); g.drawText (s2, r, Justification::centred, false);
                    }
                }
                i = j + 1;
            }
            // Dashed: what was sung. Bone: what comes out.
            const auto line = [&] (float TunePoint::*f) { Path p; bool on = false; float before = 0; const size_t skip = jmax<size_t> (1, (size_t) (1.2f / px)); for (size_t i = 0; i < past.size(); i += skip) { const float v = past[i].*f; if (v <= 0) { on = false; continue; } if (on && std::abs (v - before) < 9) p.lineTo (xOf (i), yOf (v)); else p.startNewSubPath (xOf (i), yOf (v)); before = v; on = true; } return p; };
            { const auto p = line (&TunePoint::sung); Path d; const float dash[] { 3, 3 }; PathStrokeType (1.4f).createDashedStroke (d, p, dash, 2); g.setColour (sky.withAlpha (0.9f)); g.fillPath (d); }
            const auto p = line (&TunePoint::heard); g.setColour (Colours::black.withAlpha (0.75f)); g.strokePath (p, PathStrokeType (3.6f, PathStrokeType::curved, PathStrokeType::rounded)); g.setColour (Colour (0xfffff6dc)); g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (Colour (0xffff3b2f)); g.fillRect (right + px, 0.f, 1.6f, (float) getHeight());
        }
        else
        {
            const float s2 = jmin ((float) a.getWidth() / 850.f, (float) a.getHeight() / 560.f);
            g.setOpacity (1); g.drawImage (pics.empty, Rectangle<float> (850 * s2, 560 * s2).withCentre ({ (float) a.getCentreX(), (float) a.getBottom() - 280 * s2 }), RectanglePlacement::centred);
            const Rectangle<int> r (a.getX(), a.getY() + 26, a.getWidth(), 58); const String big ("Sing to me"), small ("Put Trismigistus on your vocal's mixer track, then sing or play the song.");
            g.setFont (look.letter (58)); g.setColour (Colours::black); g.drawText (big, r.translated (3, 3), Justification::centred, false); g.setColour (Colour (0xfff3e6cf)); g.drawText (big, r, Justification::centred, false);
            g.setFont (Look::plain (15)); g.setColour (Colours::black); g.drawText (small, r.translated (1, 53).withHeight (24), Justification::centred, false); g.setColour (Colour (0xfff3e6cf)); g.drawText (small, r.translated (0, 52).withHeight (24), Justification::centred, false);
        }
    }
    // Bone keys. A red dot means the note is on.
    Graphics::ScopedSaveState s (g); g.reduceClipRegion (0, 0, keysW, getHeight()); g.setOpacity (1);
    g.drawImage (pics.bone, Rectangle<float> (0, 0, (float) keysW, (float) getHeight()), RectanglePlacement::fillDestination);
    const int singing = past.empty() ? 0 : roundToInt (past.back().target);
    for (int m = lo; m <= hi; ++m)
    {
        const int pc = ((m % 12) + 12) % 12; const float y = yOf (m + 0.5);
        if (blackKey[pc])
        {
            const Rectangle<float> r (0, y + h * 0.08f, keysW * 0.6f, h * 0.84f); g.setColour (Colours::black.withAlpha (0.45f)); g.fillRect (r.translated (1.5f, 1.5f)); g.setOpacity (1); g.drawImage (pics.rust, r, RectanglePlacement::stretchToFit);
            g.setColour (Colour (0xffb08d7a).withAlpha (0.6f)); g.fillRect (r.withHeight (1)); g.setColour (Colours::black); g.drawRect (r, 1.f);
        }
        else { const float line = pc == 4 || pc == 11 ? y : y - h * 0.5f; g.setColour (Colour (0xff5b4a34)); g.fillRect (0.f, line, (float) keysW, 1.f); g.setColour (light.withAlpha (0.5f)); g.fillRect (0.f, line + 1, (float) keysW, 1.f); }
        const float dx = blackKey[pc] ? keysW * 0.6f - 11 : (float) keysW - 12;
        if (m == singing) { g.setColour (Colour (0xffff3b2f).withAlpha (0.45f)); g.fillRect (blackKey[pc] ? 1.f : keysW * 0.6f + 2, y + 3, blackKey[pc] ? keysW * 0.6f - 2 : keysW * 0.4f - 4, h - 6); }
        if (allowed[(size_t) pc]) { g.setColour (blackKey[pc] ? Colour (0xffff5a4a) : blood); g.fillEllipse (dx, y + h / 2 - 3.5f, 7, 7); }
        else { g.setColour (blackKey[pc] ? Colour (0xffb08d7a) : Colour (0xff8a7a5c)); g.drawEllipse (dx + 0.5f, y + h / 2 - 3, 6, 6, 1); }
        if (pc == 0) { g.setColour (ink); g.setFont (Look::plain (11, true)); g.drawText (noteName (m), Rectangle<float> (4, y, 26, h), Justification::centredLeft, false); }
    }
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillRect (keysW - 1, 0, 1, getHeight());
}

//==============================================================================
class LiveEditor::Desk : public Component
{
public:
    Desk (LiveEditor& e) : ed (e) { setOpaque (true); }
    void paint (Graphics& g) override
    {
        g.drawImage (ed.pics.base, getLocalBounds().toFloat()); Look::raised (g, getLocalBounds(), false, false);
        g.setGradientFill (ColourGradient (navy, 4, 0, sky, 900, 0, false)); g.fillRect (4, 4, 912, 22); g.setOpacity (1); g.drawImage (ed.pics.icons, 7, 6, 18, 18, 0, 0, 96, 96);
        g.setFont (ed.look.letter (24)); g.setColour (light); g.drawText ("Trismigistus", 31, 3, 860, 22, Justification::centredLeft, true);
        for (int x : { 246, 486, 652 }) { g.setColour (shade); g.fillRect (x, 35, 1, 72); g.setColour (light); g.fillRect (x + 1, 35, 1, 72); }
        const auto f = ed.look.letter (24); g.setColour (ink); g.setFont (ed.look.letter (22)); g.drawText ("Style", 12, 29, 200, 22, Justification::centredLeft, false); g.drawText ("Voice", 256, 29, 200, 22, Justification::centredLeft, false); g.drawText ("Use", 500, 29, 150, 22, Justification::centredLeft, false);
        Look::sunken (g, ed.roll->getBounds().expanded (2)); Look::group (g, { 942, 154, 226, 112 }, "Scale", f); Look::group (g, { 942, 270, 226, 244 }, "Tuning", f);
        const bool roll = ed.proc.tuner.guided(), all = ! roll && ed.scaleBox.getSelectedId() == 1;
        g.setFont (Look::plain (12, all)); g.setColour (all ? Colour (0xffb00010) : ink); g.drawText (roll ? "Following your piano roll" : all ? "Set the key to fix bad singing" : "Click the bone keys to pick notes", 954, 235, 206, 22, Justification::centredLeft, false);
        struct Row { const char* n; const Slider* s; String v; }; const auto pc = [] (double v) { return String (roundToInt (v)) + "%"; }; const auto sg = [] (double v, const char* u) { return (v > 0.04 ? "+" : "") + String (v, 1) + u; };
        const Row rows[] { { "Speed", &ed.speed, ed.speed.getValue() < 0.5 ? String ("instant") : String (roundToInt (ed.speed.getValue())) + " ms" }, { "Strength", &ed.strength, pc (ed.strength.getValue()) }, { "Steady", &ed.steady, pc (ed.steady.getValue()) }, { "Throat", &ed.throat, sg (ed.throat.getValue(), " st") }, { "Loudness", &ed.loud, sg (ed.loud.getValue(), " dB") } };
        for (auto& r : rows) { const int y = r.s->getY() - 17; g.setColour (ink); g.setFont (ed.look.letter (22)); g.drawText (r.n, 954, y, 130, 20, Justification::centredLeft, false); g.setFont (Look::plain (12)); g.drawText (r.v, 1088, y + 1, 70, 18, Justification::centredRight, false); }
        const Rectangle<int> panes[] { { 6, 714, 470, 21 }, { 479, 714, 208, 21 }, { 690, 714, 240, 21 } };
        for (auto& p : panes) { g.setColour (face.withAlpha (0.93f)); g.fillRect (p); g.setColour (shade); g.fillRect (p.getX(), p.getY(), p.getWidth(), 1); g.fillRect (p.getX(), p.getY(), 1, p.getHeight()); g.setColour (light); g.fillRect (p.getX(), p.getBottom() - 1, p.getWidth(), 1); g.fillRect (p.getRight() - 1, p.getY(), 1, p.getHeight()); }
        const auto n = ed.roll->newest(); g.setFont (Look::plain (12)); g.setColour (ink); String t = ed.message.isNotEmpty() ? ed.message : ed.hintText;
        if (t.isEmpty() && n.sung > 0) t = "Sung " + noteName (n.sung) + "  " + cents (n.sung) + (n.target > 0 ? ",  tuned to " + noteName (n.target) : String());
        const int usual = roundToInt (ed.proc.tuner.usualOffset() * 100);
        if (! roll && t.isNotEmpty() && ed.message.isEmpty() && ed.hintText.isEmpty() && std::abs (usual) >= 20) t << ".  Usually " << std::abs (usual) << " cents " << (usual < 0 ? "flat" : "sharp");
        g.drawText (t, panes[0].reduced (6, 0), Justification::centredLeft, true); g.drawText (ed.bypassB.getToggleState() ? "Bypassed" : "Dashed: sung.  Bone: tuned.", panes[1].reduced (6, 0), Justification::centredLeft, true); g.drawText ("Delay " + String (roundToInt (ed.proc.delayMs())) + " ms", panes[2].reduced (6, 0), Justification::centredLeft, true);
    }
private:
    LiveEditor& ed;
};
class LiveEditor::Crawl : public Component
{
public:
    Crawl (Pictures& p) : pics (p) { setInterceptsMouseClicks (false, false); }
    void paint (Graphics& g) override { g.drawImage (pics.over, getLocalBounds().toFloat()); }
private:
    Pictures& pics;
};

LiveEditor::LiveEditor (LiveProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    pics = loadPictures(); setLookAndFeel (&look); tips.setLookAndFeel (&look);
    roll = std::make_unique<LiveRoll> (proc, pics, look); desk = std::make_unique<Desk> (*this); crawl = std::make_unique<Crawl> (pics); addAndMakeVisible (*desk); desk->setSize (W, H);
    struct Def { const char* name; const char* tip; int x, icon; std::function<void()> go; };
    const Def defs[] {
        { "Natural", "Gentle. Keeps vibrato and slides, and most people won't notice it.", 8, 5, [this] { preset (60, 90, 35); } },
        { "Tight", "Clearly in tune, like a modern pop vocal.", 86, 3, [this] { preset (15, 100, 90); } },
        { "Robot", "Snaps straight to each note.", 164, 6, [this] { preset (0, 100, 100); } },
        { "Low", "For deep voices. Adds about 30 ms of delay.", 252, 2, [this] { proc.set ("range", 0); } },
        { "Middle", "For most voices. Adds about 26 ms of delay.", 330, 1, [this] { proc.set ("range", 1); } },
        { "High", "For high voices that stay above E4. Adds about 14 ms of delay.", 408, 0, [this] { proc.set ("range", 2); } },
        { "Live", "For singing into. Almost no delay.", 496, 7, [this] { proc.set ("use", 0); } },
        { "Playback", "For vocals already recorded. Looks 0.3 seconds ahead, so it picks notes better. FL Studio lines the song up again.", 574, 4, [this] { proc.set ("use", 1); } },
        { "Hold", "Freeze the picture. The sound carries on.", 662, 8, [this] { roll->hold = ! roll->hold; } } };
    for (auto& d : defs) { auto b = std::make_unique<IconButton> (d.name, pics, look, d.icon); b->setTooltip (d.tip); b->onClick = d.go; b->setWantsKeyboardFocus (false); b->setBounds (d.x, 55, 76, 56); desk->addAndMakeVisible (*b); tools.push_back (std::move (b)); }
    desk->addAndMakeVisible (*roll); roll->setBounds (8, 119, 922, 589); roll->hint = [this] (String s) { if (s != hintText) { hintText = s; desk->repaint (0, 712, W, 28); } };

    int i = 1; for (auto* box : { &keyBox, &scaleBox }) { auto* c = dynamic_cast<AudioParameterChoice*> (proc.params.getParameter (box == &keyBox ? "key" : "scale")); i = 1; for (auto& n : c->choices) box->addItem (n, i++); desk->addAndMakeVisible (box); box->setWantsKeyboardFocus (false); }
    keyBox.setBounds (954, 177, 202, 25); scaleBox.setBounds (954, 206, 202, 25); keyBox.setTooltip ("The song's key"); scaleBox.setTooltip ("Only notes in this scale are used. They have a red dot on the keys.");
    boxLinks.push_back (std::make_unique<BoxLink> (proc.params, "key", keyBox)); boxLinks.push_back (std::make_unique<BoxLink> (proc.params, "scale", scaleBox));
    struct Knob { Slider* s; const char* id; const char* tip; };
    const Knob knobs[] { { &speed, "speed", "How quickly it reaches the note. Instant is the robot sound; slower keeps more of the singer." }, { &strength, "strength", "How far each note is moved. Lower leaves some of the original tuning." }, { &steady, "steady", "Irons out wobble, drift and vibrato. Lower keeps more of the singer." }, { &throat, "throat", "Makes the voice sound bigger or smaller without changing its pitch." }, { &loud, "output", "Output volume" } };
    int y = 307;
    for (auto& k : knobs) { auto& s = *k.s; s.setSliderStyle (Slider::LinearHorizontal); s.setTextBoxStyle (Slider::NoTextBox, true, 0, 0); s.setTooltip (k.tip); s.setWantsKeyboardFocus (false); desk->addAndMakeVisible (s); s.setBounds (952, y, 206, 26); y += 43; sliderLinks.push_back (std::make_unique<SliderLink> (proc.params, k.id, s)); auto* q = proc.params.getParameter (k.id); s.setDoubleClickReturnValue (true, q->convertFrom0to1 (q->getDefaultValue())); s.onValueChange = [this] { desk->repaint (936, 268, 240, 250); }; }
    for (auto* b : { &findB, &bypassB }) { desk->addAndMakeVisible (b); b->setWantsKeyboardFocus (false); }
    findB.setBounds (944, 520, 111, 30); findB.setTooltip ("Works out the key from what has been sung so far."); findB.onClick = [this] { findKey(); };
    bypassB.setBounds (1059, 520, 111, 30); bypassB.setTooltip ("Hear the voice without tuning."); bypassB.setClickingTogglesState (true); bypassLink = std::make_unique<ButtonLink> (proc.params, "bypass", bypassB);
    desk->addAndMakeVisible (*crawl); crawl->setBounds (0, 0, W, H);
    setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) W / H); getConstrainer()->setSizeLimits (826, 518, 2360, 1480); setSize (proc.editorWidth, roundToInt (proc.editorWidth * (double) H / W));
    timerCallback(); startTimerHz (40);
}
LiveEditor::~LiveEditor() { sliderLinks.clear(); boxLinks.clear(); bypassLink.reset(); tips.setLookAndFeel (nullptr); setLookAndFeel (nullptr); }
void LiveEditor::resized() { if (desk) desk->setTransform (AffineTransform::scale ((float) getWidth() / W, (float) getHeight() / H)); proc.editorWidth = getWidth(); }
void LiveEditor::preset (float a, float b, float c) { proc.set ("speed", a); proc.set ("strength", b); proc.set ("steady", c); }
void LiveEditor::findKey()
{
    const auto h = proc.tuner.heardNotes(); float total = 0; for (float v : h) total += v;
    if (total < 5) message = "Sing or play a bit more first, then press Find key.";
    else
    {
        const auto g = guessKey (h); proc.set ("key", (float) g.key); proc.set ("scale", g.minor ? 2.f : 1.f);
        message = "Sounds like " + keyBox.getItemText (g.key) + (g.minor ? " minor" : " major") + (g.sureness < 0.08f ? ", but it's a close call. Check it by ear." : "."); proc.tuner.forgetNotes();
    }
    messageUntil = Time::getMillisecondCounter() + 8000;
}
void LiveEditor::timerCallback()
{
    roll->tick();
    const float a = proc.get ("speed"), b = proc.get ("strength"), c = proc.get ("steady"), ahead = proc.get ("use"); const int r = (int) proc.get ("range"); const auto is = [&] (float x, float y, float z) { return std::abs (a - x) < 0.5f && std::abs (b - y) < 0.5f && std::abs (c - z) < 0.5f; };
    const bool on[] { is (60, 90, 35), is (15, 100, 90), is (0, 100, 100), r == 0, r == 1, r == 2, ahead < 0.5f, ahead > 0.5f, roll->hold };
    for (size_t i = 0; i < tools.size(); ++i) if (tools[i]->getToggleState() != on[i]) tools[i]->setToggleState (on[i], dontSendNotification);
    if (messageUntil != 0 && Time::getMillisecondCounter() > messageUntil) { message.clear(); messageUntil = 0; }
    desk->repaint (0, 712, 936, 28); desk->repaint (950, 233, 212, 26);
}
}
