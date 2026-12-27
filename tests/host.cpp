// Pretends to be a music program: records, plays in time, edits, saves, reloads and draws the window.
#include "../src/Editor.h"
#include <iostream>
#include <thread>
using namespace juce;
struct Song : AudioPlayHead { bool on = false; int64 at = 0; Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setIsPlaying (on); p.setTimeInSamples (at); p.setBpm (128.0); return p; } };
static int failed = 0;
static void check (bool ok, const String& what) { std::cout << (ok ? "pass  " : "FAIL  ") << what << std::endl; failed += ! ok; }
static std::unique_ptr<MessageManagerLock> hold;
static void pump (int ms) { hold.reset(); Thread::sleep (ms); hold = std::make_unique<MessageManagerLock>(); }
static void settle (azoth::Processor& p) { for (int i = 0; i < 1200; ++i) { pump (25); if (p.take() && p.work() == azoth::Processor::Work::idle && p.lengthSeconds() > 0) return; } }
static void shoot (Component& c, const File& f, float s = 1) { auto im = c.createComponentSnapshot (c.getLocalBounds(), true, s); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (im, o); }
static double diff (const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t to) { double m = 0; for (size_t i = from; i < to && i < a.size() && i < b.size(); ++i) m = jmax (m, (double) std::abs (a[i] - b[i])); return m; }

static void body (int argc, char** argv)
{
    hold = std::make_unique<MessageManagerLock>();
    const File voice = File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "voice.wav"), out = File::getCurrentWorkingDirectory().getChildFile (argc > 2 ? argv[2] : "shots");
    out.createDirectory();
    Song song; auto p = std::make_unique<azoth::Processor>(); p->setPlayHead (&song); p->setRateAndBufferSizeDetails (44100, 512); p->prepareToPlay (44100, 512);
    std::unique_ptr<AudioProcessorEditor> e (p->createEditor()); e->setSize (1180, 740); pump (100);
    shoot (*e, out.getChildFile ("empty.png"));

    AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (voice)); jassert (r);
    AudioBuffer<float> v (2, (int) r->lengthInSamples); r->read (&v, 0, v.getNumSamples(), 0, true, true); if (r->numChannels == 1) v.copyFrom (1, 0, v, 0, 0, v.getNumSamples());
    MidiBuffer midi;
    const auto runSong = [&] (int64 from, int blocks, bool feed) { AudioBuffer<float> o (2, blocks * 512); song.on = true; song.at = from; for (int b = 0; b < blocks; ++b) { AudioBuffer<float> x (2, 512); x.clear(); if (feed) for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) if (b * 512 + i < v.getNumSamples()) x.setSample (c, i, v.getSample (c, b * 512 + i)); p->processBlock (x, midi); for (int c = 0; c < 2; ++c) o.copyFrom (c, b * 512, x, c, 0, 512); song.at += 512; if (feed && b % 40 == 0) pump (30); } song.on = false; AudioBuffer<float> x (2, 512); x.clear(); p->processBlock (x, midi); return o; };

    // Record from bar 3 or so of a song
    p->armRecording (true); const int64 start = 100000; const int blocks = v.getNumSamples() / 512;
    runSong (start, blocks, true); settle (*p);
    auto t = p->take(); check (t != nullptr, "recorded a take from the song");
    check (std::abs (t->audio.length() - (int64_t) blocks * 512) < 1, "nothing lost while recording: " + String (t->audio.length()));
    std::vector<float> first (v.getReadPointer (0), v.getReadPointer (0) + blocks * 512);
    check (diff (t->audio.channels[0], first, 0, first.size()) == 0, "recording is exact");
    check (std::abs (p->startInSong() - start / 44100.0) < 1e-9, "remembers where it sits in the song");
    check (p->notes().size() > 8, String (p->notes().size()) + " notes found");
    auto play = runSong (start, blocks, false); std::vector<float> h (play.getReadPointer (0), play.getReadPointer (0) + play.getNumSamples());
    check (diff (h, first, 512, h.size() - 512) < 1e-6, "unedited playback is identical and in time, error " + String (diff (h, first, 512, h.size() - 512)));
    auto off = runSong (start + 22050, 20, false); std::vector<float> h2 (off.getReadPointer (0), off.getReadPointer (0) + 512 * 20), w2 (first.begin() + 22050, first.end());
    check (diff (h2, w2, 0, h2.size()) < 1e-6, "in time when started part-way");
    pump (100); shoot (*e, out.getChildFile ("loaded.png"));

    // Edit with the mouse
    {
        azoth::Roll* roll = nullptr; std::function<void (Component*)> look = [&] (Component* c) { if (auto* q = dynamic_cast<azoth::Roll*> (c)) roll = q; for (auto* k : c->getChildren()) look (k); }; look (e.get());
        const auto ev = [&] (Point<float> at, Point<float> from, int mods, bool dragged) { const auto now = Time::getCurrentTime(); return MouseEvent (Desktop::getInstance().getMainMouseSource(), at, ModifierKeys (mods), MouseInputSource::defaultPressure, 0, 0, 0, 0, roll, roll, now, from, now, 1, dragged); };
        const auto drag = [&] (Point<float> a, Point<float> b, int mods = ModifierKeys::leftButtonModifier) { roll->mouseMove (ev (a, a, 0, false)); roll->mouseDown (ev (a, a, mods, false)); for (int i = 1; i <= 6; ++i) roll->mouseDrag (ev (a + (b - a) * (i / 6.f), a, mods, true)); roll->mouseUp (ev (b, a, mods, true)); settle (*p); };
        size_t i = 0; for (size_t k = 1; k < 8 && k < p->notes().size(); ++k) if (p->notes()[k].srcEnd - p->notes()[k].srcStart > 0.2) { i = k; break; }
        const auto was = p->notes()[i];
        const auto centreOf = [&] (const azoth::Note& k) { for (float y = 24; y < (float) roll->getHeight(); y += 2) for (float x = 60; x < (float) roll->getWidth() - 20; x += 3) { const auto s = roll->describe ({ x, y }); if (s.index >= 0 && s.part == 0 && std::abs (roll->notes[(size_t) s.index].srcStart - k.srcStart) < 1e-9 && x > s.middle.x - 3) return s.middle; } return Point<float>(); };
        auto c = centreOf (was); check (c.x > 0, "note is where it is drawn"); p->snapDrags = true;
        drag (c, c.translated (0, -60)); auto now = p->notes()[i]; check (now.dstPitch > was.dstPitch + 1 && std::abs (now.dstPitch - std::round (now.dstPitch)) < 1e-4f, "dragging a note up snaps to a semitone: " + String (was.srcPitch, 2) + " to " + String (now.dstPitch, 2));
        p->undo(); settle (*p); check (std::abs (p->notes()[i].dstPitch - was.dstPitch) < 1e-6f, "one drag is one undo step");
        drag (c, c.translated (0, -60), ModifierKeys::leftButtonModifier | ModifierKeys::shiftModifier); check (std::abs (p->notes()[i].dstPitch - was.dstPitch) < 0.6f && ! approximatelyEqual (p->notes()[i].dstPitch, was.dstPitch), "Shift makes fine moves"); p->undo(); settle (*p);
        roll->setTool (azoth::Roll::Tool::time); const auto edge = roll->describe (c).right; drag ({ edge - 2, c.y }, { edge + 26, c.y }); now = p->notes()[i]; const auto after = p->notes()[i + 1];
        check (now.dstEnd > was.dstEnd + 0.01 && std::abs (now.srcEnd - was.srcEnd) < 1e-9, "dragging an end stretches the note"); check (after.dstStart >= now.dstEnd - 1e-9, "its neighbour gives way"); p->undo(); settle (*p);
        roll->setTool (azoth::Roll::Tool::cut); const auto many = p->notes().size(); roll->mouseDown (ev (c, c, ModifierKeys::leftButtonModifier, false)); settle (*p); check (p->notes().size() == many + 1, "cutting makes two notes"); p->undo(); settle (*p); check (p->notes().size() == many, "cut can be undone");
        roll->setTool (azoth::Roll::Tool::pitch); roll->selectAll (true); roll->snapChosen(); settle (*p); bool all = true; for (auto& k : p->notes()) all = all && std::abs (k.dstPitch - std::round (k.dstPitch)) < 1e-4f; check (all, "Correct puts every note on pitch"); p->undo(); roll->selectAll (false); settle (*p);
    }

    // Correct everything, then save and reload the project
    p->key = 2; p->scale = 1; auto n = p->notes(); p->pushUndo(); for (auto& k : n) { k.dstPitch = azoth::nearestInScale (k.srcPitch, 2, 1); k.drift = 0.3f; } n[2].dstPitch += 2; n[4].selected = n[5].selected = true; n[6].formant = 3; p->setNotes (n); settle (*p); pump (150);
    shoot (*e, out.getChildFile ("edited.png")); shoot (*e, out.getChildFile ("edited2x.png"), 2);
    auto a = runSong (start, blocks, false);
    MemoryBlock saved; p->getStateInformation (saved); std::cout << "      project data " << saved.getSize() / 1024 << " KB for " << t->audio.seconds() << " s" << std::endl;
    e.reset();
    auto q = std::make_unique<azoth::Processor>(); q->setPlayHead (&song); q->setRateAndBufferSizeDetails (44100, 512); q->prepareToPlay (44100, 512); q->setStateInformation (saved.getData(), (int) saved.getSize());
    std::swap (p, q); auto b = runSong (start, blocks, false); std::vector<float> x (a.getReadPointer (0) + 512, a.getReadPointer (0) + a.getNumSamples()), y (b.getReadPointer (0) + 512, b.getReadPointer (0) + b.getNumSamples());
    check (diff (x, y, 0, x.size()) < 2e-4, "reloaded project sounds the same, error " + String (diff (x, y, 0, x.size())));
    check (p->notes().size() == n.size() && p->key == 2 && p->scale == 1, "reloaded edits and scale");
    std::swap (p, q); p->undo(); settle (*p); check (std::abs (p->notes()[2].dstPitch - n[2].srcPitch) < 1e-5, "undo restores the sung pitch");
    // bad project data must not crash
    for (int cut : { 4, 9, 40, 200, 5000 }) { auto z = std::make_unique<azoth::Processor>(); z->setStateInformation (saved.getData(), jmin (cut, (int) saved.getSize())); } check (true, "survives damaged project data");
    const auto wav = out.getChildFile ("out.wav"), mid = out.getChildFile ("out.mid"); check (p->saveWav (wav).isEmpty() && wav.getSize() > 1000, "saves WAV"); check (p->saveMidi (mid).isEmpty() && mid.getSize() > 50, "saves MIDI");
    // 48 kHz file into a 44.1 kHz project
    { AudioBuffer<float> s (1, 96000); for (int i = 0; i < 96000; ++i) s.setSample (0, i, 0.4f * (float) std::sin (2 * MathConstants<double>::pi * 220 * i / 48000.0)); const auto f = out.getChildFile ("tone48.wav"); f.deleteFile(); WavAudioFormat wf; std::unique_ptr<AudioFormatWriter> w (wf.createWriterFor (f.createOutputStream().release(), 48000, 1, 24, {}, 0)); w->writeFromAudioSampleBuffer (s, 0, 96000); w.reset(); check (p->openFile (f).isEmpty(), "opens a file"); pump (200); settle (*p); auto tt = p->take(); double err = 0; for (int i = 4000; i < 80000; ++i) err = jmax (err, std::abs (tt->audio.channels[0][(size_t) i] - 0.4 * std::sin (2 * MathConstants<double>::pi * 220 * i / 44100.0))); check (tt->audio.rate == 44100.0 && err < 0.0005, "matches the project's rate, in time, error " + String (err)); check (p->notes().size() == 1 && std::abs (p->notes()[0].srcPitch - 57) < 0.01, "hears A as A"); }
    // time taken by the audio callback
    { const double t0 = Time::getMillisecondCounterHiRes(); auto z = runSong ((int64) (p->startInSong() * 44100), 160, false); const double ms = Time::getMillisecondCounterHiRes() - t0; std::cout << "      playback uses " << ms / (160 * 512 / 44.1) * 100 << "% of one core" << std::endl; }
    // edits while playing
    { auto k = p->notes(); for (int i = 0; i < 60; ++i) { k[0].dstPitch = 57 + (float) (i % 5); p->setNotes (k); AudioBuffer<float> z (2, 512); z.clear(); song.on = true; song.at = 20000 + i * 512; p->processBlock (z, midi); pump (3); } song.on = false; check (true, "survives editing during playback"); }
    p.reset(); q.reset();
    std::cout << (failed ? String (failed) + " FAILED" : String ("ALL PASSED")) << std::endl;
    hold.reset();
}
int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    std::thread t ([&] { body (argc, argv); MessageManager::getInstance()->stopDispatchLoop(); });
    MessageManager::getInstance()->runDispatchLoop();
    t.join();
    return failed != 0;
}
