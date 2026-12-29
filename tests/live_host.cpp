// Pretends to be a music program running Trismigistus.
#include "live/LiveEditor.h"
#include <iostream>
#include <thread>
using namespace juce;
static int failed = 0;
static void check (bool ok, const String& what) { std::cout << (ok ? "pass  " : "FAIL  ") << what << std::endl; failed += ! ok; }
static std::unique_ptr<MessageManagerLock> hold;
static void pump (int ms) { hold.reset(); Thread::sleep (ms); hold = std::make_unique<MessageManagerLock>(); }
static void shoot (Component& c, const File& f, float s = 1) { auto im = c.createComponentSnapshot (c.getLocalBounds(), true, s); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (im, o); }
static void body (int argc, char** argv)
{
    hold = std::make_unique<MessageManagerLock>();
    const File voice = File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "voice.flac"), out = File::getCurrentWorkingDirectory().getChildFile (argc > 2 ? argv[2] : "shots"); out.createDirectory();
    AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (voice)); AudioBuffer<float> v (2, (int) r->lengthInSamples); r->read (&v, 0, v.getNumSamples(), 0, true, true); if (r->numChannels == 1) v.copyFrom (1, 0, v, 0, 0, v.getNumSamples());
    auto p = std::make_unique<azoth::LiveProcessor>(); p->setRateAndBufferSizeDetails (44100, 256); p->prepareToPlay (44100, 256); std::unique_ptr<AudioProcessorEditor> e (p->createEditor()); pump (100); shoot (*e, out.getChildFile ("live-empty.png"));
    MidiBuffer midi; const auto run = [&] (azoth::LiveProcessor& q, int to, int pace) { AudioBuffer<float> o (2, to); for (int i = 0; i + 256 <= to; i += 256) { AudioBuffer<float> b (2, 256); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, v, c, i, 256); q.processBlock (b, midi); for (int c = 0; c < 2; ++c) o.copyFrom (c, i, b, c, 0, 256); if (pace && i % (256 * 16) == 0) pump (pace); } return o; };
    const int all = v.getNumSamples() / 256 * 256, d = p->getLatencySamples(); check (d > 500 && d < 1400, "tells the host its delay: " + String (d) + " samples");
    p->set ("bypass", 1); auto o = run (*p, all, 0); double err = 0; for (int i = 8000; i < all - 300; ++i) err = jmax (err, (double) std::abs (o.getSample (0, i) - v.getSample (0, i - d))); check (err < 1e-4, "bypass is clean and lines up, error " + String (err)); p->set ("bypass", 0);
    p->reset(); p->tuner.forgetNotes(); p->set ("key", 9); p->set ("scale", 1); p->set ("speed", 20); o = run (*p, (int) (44100 * 5.4), 25); pump (300); shoot (*e, out.getChildFile ("live.png")); shoot (*e, out.getChildFile ("live2x.png"), 2);
    double diff = 0; for (int i = 8000; i < 200000; ++i) diff = jmax (diff, (double) std::abs (o.getSample (0, i) - v.getSample (0, i - d))); check (diff > 0.05, "tuning changes the sound"); double lr = 0; for (int i = 0; i < 200000; ++i) lr = jmax (lr, (double) std::abs (o.getSample (0, i) - o.getSample (1, i))); check (lr == 0, "left and right stay together");
    float heard = 0; for (float x : p->tuner.heardNotes()) heard += x; check (heard > 3, "listens for the key: " + String (heard, 1) + " s");
    const auto was = p->allowedNotes(); p->toggleNote (1); auto now = p->allowedNotes(); check (now[1] != was[1] && now[4] == was[4] && (int) p->get ("scale") == azoth::LiveProcessor::customScale(), "clicking a key switches one note"); pump (200); check (p->allowedNotes() == now && (int) p->get ("scale") == azoth::LiveProcessor::customScale(), "and it stays switched"); shoot (*e, out.getChildFile ("live-custom.png"));
    {   // the piano roll: ask for notes well away from what is sung
        p->set ("use", 1); pump (150); const int da = p->getLatencySamples(); check (da > d + 12000, "Playback tells the host its longer delay: " + String (da)); p->tuner.reset();
        for (int i = 0; i + 256 <= 44100 * 5; i += 256) { AudioBuffer<float> b (2, 256); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, v, c, i, 256); MidiBuffer mm; if (i == 0) mm.addEvent (MidiMessage::noteOn (1, 56, 0.8f), 100); if (i / 256 == 430) { mm.addEvent (MidiMessage::noteOff (1, 56), 10); mm.addEvent (MidiMessage::noteOn (1, 59, 0.8f), 10); } p->processBlock (b, mm); if (i % (256 * 16) == 0) pump (25); }
        check (p->tuner.guided(), "hears the piano roll"); pump (100); shoot (*e, out.getChildFile ("live-roll.png")); for (int i = 0; i < 128; ++i) p->tuner.guideOff (i); p->set ("use", 0); pump (120);
    }
    p->set ("range", 2); pump (120); check (p->getLatencySamples() < d, "High voice lowers the delay to " + String (p->getLatencySamples())); run (*p, 44100, 0);
    MemoryBlock m; p->set ("throat", 2.5f); p->getStateInformation (m); auto q = std::make_unique<azoth::LiveProcessor>(); q->setStateInformation (m.getData(), (int) m.getSize()); q->setRateAndBufferSizeDetails (48000, 128); q->prepareToPlay (48000, 128); check (std::abs (q->get ("throat") - 2.5f) < 0.05f && q->allowedNotes() == p->allowedNotes() && (int) q->get ("range") == 2, "settings save and reload"); q->setStateInformation (m.getData(), 20); check (true, "survives damaged settings");
    p->set ("throat", 0); const double t0 = Time::getMillisecondCounterHiRes(); run (*p, all, 0); std::cout << "      uses " << (Time::getMillisecondCounterHiRes() - t0) / (all / 44.1) * 100 << "% of one core" << std::endl;
    e.reset(); p.reset(); q.reset(); std::cout << (failed ? String (failed) + " FAILED" : String ("ALL PASSED")) << std::endl; hold.reset();
}
int main (int argc, char** argv) { ScopedJuceInitialiser_GUI gui; std::thread t ([&] { body (argc, argv); MessageManager::getInstance()->stopDispatchLoop(); }); MessageManager::getInstance()->runDispatchLoop(); t.join(); return failed != 0; }
