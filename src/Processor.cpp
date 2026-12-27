#include "Processor.h"
#include "Editor.h"

namespace azoth
{
const std::vector<ScaleDef>& scales()
{
    static const std::vector<ScaleDef> s {
        { "Chromatic", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } }, { "Major", { 0, 2, 4, 5, 7, 9, 11 } }, { "Minor", { 0, 2, 3, 5, 7, 8, 10 } },
        { "Harmonic minor", { 0, 2, 3, 5, 7, 8, 11 } }, { "Melodic minor", { 0, 2, 3, 5, 7, 9, 11 } }, { "Dorian", { 0, 2, 3, 5, 7, 9, 10 } },
        { "Phrygian", { 0, 1, 3, 5, 7, 8, 10 } }, { "Lydian", { 0, 2, 4, 6, 7, 9, 11 } }, { "Mixolydian", { 0, 2, 4, 5, 7, 9, 10 } },
        { "Locrian", { 0, 1, 3, 5, 6, 8, 10 } }, { "Major pentatonic", { 0, 2, 4, 7, 9 } }, { "Minor pentatonic", { 0, 3, 5, 7, 10 } }, { "Blues", { 0, 3, 5, 6, 7, 10 } } };
    return s;
}
float nearestInScale (float midi, int key, int scale)
{
    float best = std::round (midi), gap = 100;
    for (int n = (int) midi - 7; n <= (int) midi + 8; ++n)
        for (int step : scales()[(size_t) juce::jlimit (0, (int) scales().size() - 1, scale)].steps)
            if (((n - key) % 12 + 12) % 12 == step && std::abs ((float) n - midi) < gap) { gap = std::abs ((float) n - midi); best = (float) n; }
    return best;
}

Processor::Processor() : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())), Thread ("Azoth worker")
{
    addParameter (bypass = new juce::AudioParameterBool ({ "bypass", 1 }, "Bypass", false));
    addParameter (output = new juce::AudioParameterFloat ({ "output", 1 }, "Output", juce::NormalisableRange<float> (-24, 12, 0.1f), 0, juce::AudioParameterFloatAttributes().withLabel ("dB")));
    startThread (Priority::normal);
}
Processor::~Processor() { cancelPendingUpdate(); signalThreadShouldExit(); notify(); stopThread (8000); }

//==============================================================================
void Processor::setNotes (std::vector<Note> n) { { const juce::ScopedLock l (model); edits = std::move (n); dirty = true; } notify(); changed(); }
void Processor::pushUndo()
{
    past.push_back (notes()); future.clear();
    if (past.size() > 200) past.erase (past.begin());
}
void Processor::undo() { if (past.empty()) return; future.push_back (notes()); auto n = past.back(); past.pop_back(); setNotes (n); sendSynchronousChangeMessage(); }
void Processor::redo() { if (future.empty()) return; past.push_back (notes()); auto n = future.back(); future.pop_back(); setNotes (n); sendSynchronousChangeMessage(); }

juce::String Processor::openFile (const juce::File& f)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr) return "Azoth can't read this file. Try a WAV, FLAC, AIFF, OGG or MP3.";
    const double seconds = (double) r->lengthInSamples / r->sampleRate;
    if (seconds < 0.1) return "This recording is too short.";
    if (seconds > 900) return "This recording is over 15 minutes. Cut it into shorter pieces first.";
    juce::AudioBuffer<float> b ((int) juce::jmin (2u, r->numChannels), (int) r->lengthInSamples);
    r->read (&b, 0, b.getNumSamples(), 0, true, true);
    auto t = std::make_shared<Take>();
    t->name = f.getFileNameWithoutExtension();
    t->audio.rate = r->sampleRate;
    for (int ch = 0; ch < b.getNumChannels(); ++ch) t->audio.channels.emplace_back (b.getReadPointer (ch), b.getReadPointer (ch) + b.getNumSamples());
    if (std::abs (r->sampleRate - sampleRate) > 1)       // match the project once, at high quality
    {
        for (auto& c : t->audio.channels) c = resample (c, r->sampleRate, sampleRate);
        t->audio.rate = sampleRate;
    }
    { const juce::ScopedLock l (model); incoming = t; }
    takeStart = 0; head = 0; previewing = false;
    notify(); changed();
    return {};
}
void Processor::clearTake()
{
    { const juce::ScopedLock l (model); current.reset(); incoming.reset(); edits.clear(); dirty = false; }
    past.clear(); future.clear(); previewing = false; head = 0;
    publish (nullptr); changed();
}

void Processor::publish (AudioPtr a)
{
    const juce::SpinLock::ScopedLockType l (liveLock);
    if (fading) retired.push_back (fading);              // freed later, never on the audio thread
    fading = live; live = std::move (a); fadeLeft = 256;
}

void Processor::run()
{
    while (! threadShouldExit())
    {
        std::shared_ptr<Take> fresh; TakePtr t; std::vector<Note> n;
        {
            const juce::ScopedLock l (model);
            if (incoming) fresh.swap (incoming);
            else if (dirty && current) { t = current; n = edits; dirty = false; }
        }
        if (fresh)
        {
            working = (int) Work::listening; done = 0; changed();
            fresh->track = trackPitch (fresh->audio, {}, [this] (float p) { done = p; return ! threadShouldExit(); });
            if (threadShouldExit()) break;
            fresh->marks = findMarks (fresh->audio, fresh->track);
            auto found = findNotes (fresh->track);
            { const juce::ScopedLock l (model); current = fresh; edits = std::move (found); dirty = true; }
            juce::MessageManager::callAsync ([w = juce::WeakReference<Processor> (this)] { if (w) { w->past.clear(); w->future.clear(); } });
            working = (int) Work::rendering; changed();
            continue;
        }
        if (t)
        {
            working = (int) Work::rendering;
            publish (std::make_shared<Audio> (render (t->audio, t->track, t->marks, n)));
            { const juce::ScopedLock l (model); if (! dirty && ! incoming) working = (int) Work::idle; }
            changed();
            continue;
        }
        if (state.load() == (int) Capture::running || stopAsked)
        {
            drain();
            if (stopAsked) finishRecording();
        }
        {
            std::vector<AudioPtr> bin;
            const juce::SpinLock::ScopedLockType l (liveLock);
            bin.swap (retired);
            if (fadeLeft <= 0 && fading) bin.push_back (std::move (fading));
            if (! bin.empty()) juce::MessageManager::callAsync ([b = std::move (bin)] {});
        }
        wait (state.load() == (int) Capture::running ? 20 : 250);
    }
}

//==============================================================================
void Processor::armRecording (bool on)
{
    if (on)
    {
        const juce::ScopedLock l (recordLock);
        recording = {}; recording.rate = sampleRate; recording.channels.assign (2, {});
        fifo.reset(); recorded = 0; stopAsked = false; previewing = false;
        state = (int) Capture::waiting;
    }
    else if (capture() == Capture::running) { stopAsked = true; notify(); }
    else state = (int) Capture::off;
    changed();
}
void Processor::drain()
{
    const juce::ScopedLock l (recordLock);
    if (recording.channels.size() < 2) return;
    const auto scope = fifo.read (fifo.getNumReady());
    scope.forEach ([this] (int i) { for (int c = 0; c < 2; ++c) recording.channels[(size_t) c].push_back (fifoData.getSample (c, i)); });
    recorded = recording.seconds();
}
void Processor::finishRecording()
{
    state = (int) Capture::off;
    drain();
    auto t = std::make_shared<Take>();
    {
        const juce::ScopedLock l (recordLock);
        t->audio = std::move (recording); recording = {}; stopAsked = false;
    }
    if (t->audio.seconds() < 0.1) { changed(); return; }
    if (t->audio.channels[0] == t->audio.channels[1]) t->audio.channels.pop_back();
    t->name = "Recorded take";
    const juce::ScopedLock l (model);
    incoming = t;
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo()) && l.getMainInputChannelSet() == o;
}
void Processor::prepareToPlay (double r, int) { sampleRate = r; expected = -1; }

void Processor::mixTake (juce::AudioBuffer<float>& b, double seconds, float gain)
{
    const juce::SpinLock::ScopedTryLockType l (liveLock);
    if (! l.isLocked()) return;
    const int n = b.getNumSamples(), outs = b.getNumChannels();
    const auto read = [] (const Audio& a, size_t c, double p) -> float
    {
        const auto& x = a.channels[juce::jmin (c, a.channels.size() - 1)];
        const auto i = (int64_t) std::floor (p);
        const float f = (float) (p - (double) i);
        const auto at = [&] (int64_t k) { return k >= 0 && k < (int64_t) x.size() ? x[(size_t) k] : 0.0f; };
        if (f < 1e-4f) return at (i);
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);      // only when the project rate has changed
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2 * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    };
    for (int i = 0; i < n; ++i)
    {
        const float mix = fadeLeft > 0 ? (float) fadeLeft / 256.0f : 0.0f;
        if (fadeLeft > 0) --fadeLeft;
        const double t = seconds + i / sampleRate;
        for (int c = 0; c < outs; ++c)
        {
            float v = 0;
            if (live && t >= -0.001 && t < live->seconds()) v += (1 - mix) * read (*live, (size_t) c, std::round (t * live->rate * 4096) / 4096);
            if (mix > 0 && fading && t >= -0.001 && t < fading->seconds()) v += mix * read (*fading, (size_t) c, std::round (t * fading->rate * 4096) / 4096);
            b.addSample (c, i, v * gain);
        }
    }
}

void Processor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals quick;
    const int n = b.getNumSamples();
    bool running = false;
    double song = 0;
    if (auto* p = getPlayHead())
        if (const auto pos = p->getPosition())
        {
            running = pos->getIsPlaying();
            if (const auto s = pos->getTimeInSamples()) song = (double) *s / sampleRate;
            else if (const auto t = pos->getTimeInSeconds()) song = *t;
            if (const auto q = pos->getBpm()) hostBpm = *q;
        }
    const bool alone = wrapperType == wrapperType_Standalone;
    if (alone) running = false;
    hostPlaying = running; hostSeconds = song;

    const auto cap = (Capture) state.load();
    if (cap != Capture::off)
    {
        if (cap == Capture::waiting && (running || alone)) { takeStart = alone ? 0.0 : song; expected = song; state = (int) Capture::running; notify(); }
        // Stop when the song stops or jumps back round a loop.
        else if (cap == Capture::running && ! alone && (! running || std::abs (song - expected) > 0.05)) { stopAsked = true; notify(); return; }
        if ((Capture) state.load() == Capture::running && ! stopAsked)
        {
            // Exporting runs faster than real time, so there we can afford to wait for room.
            for (int tries = 0; isNonRealtime() && fifo.getFreeSpace() < n && tries < 2000; ++tries) { notify(); juce::Thread::sleep (1); }
            const auto w = fifo.write (n);
            int k = 0;
            w.forEach ([&] (int i) { for (int c = 0; c < 2; ++c) fifoData.setSample (c, i, b.getSample (juce::jmin (c, b.getNumChannels() - 1), k)); ++k; });
            expected = song + n / sampleRate;
        }
        return;                                          // hear the dry voice while recording
    }
    if (bypass->get()) return;

    const float gain = juce::Decibels::decibelsToGain (output->get());
    bool have; double length;
    { const juce::SpinLock::ScopedLockType l (liveLock); have = live != nullptr; length = have ? live->seconds() : 0; }
    if (! have) { b.applyGain (gain); return; }

    if (running)
    {
        previewing = false;
        const double t = song - takeStart;
        head = juce::jlimit (0.0, length, t);
        if (t + n / sampleRate > 0 && t < length) { b.clear(); mixTake (b, t, gain); }   // the corrected take replaces the input
        return;
    }
    if (previewing)
    {
        b.clear();
        const double t = head;
        mixTake (b, t, gain);
        if (jump.exchange (false)) for (int c = 0; c < b.getNumChannels(); ++c) b.applyGainRamp (c, 0, juce::jmin (n, 128), 0.0f, 1.0f);
        const double next = t + n / sampleRate;
        if (next >= length) { previewing = false; head = 0.0; } else head = next;
    }
}

//==============================================================================
juce::String Processor::saveWav (const juce::File& f) const
{
    AudioPtr a; { const juce::SpinLock::ScopedLockType l (liveLock); a = live; }
    if (! a) return "There's nothing to save yet.";
    f.deleteFile();
    auto stream = f.createOutputStream();
    if (stream == nullptr) return "Azoth can't write to that folder.";
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (stream.get(), a->rate, (unsigned) a->channels.size(), 32, {}, 0));
    if (w == nullptr) return "Azoth couldn't create the file.";
    stream.release();
    std::vector<const float*> p; for (auto& c : a->channels) p.push_back (c.data());
    return w->writeFromFloatArrays (p.data(), (int) p.size(), (int) a->length()) ? juce::String() : "The disk may be full.";
}
juce::String Processor::saveMidi (const juce::File& f) const
{
    const auto n = notes();
    if (n.empty()) return "There are no notes to save yet.";
    juce::MidiMessageSequence s;
    const double ticks = 960.0 * bpm() / 60;
    for (auto& k : n)
    {
        const int m = juce::jlimit (0, 127, juce::roundToInt (k.dstPitch));
        s.addEvent (juce::MidiMessage::noteOn (1, m, (juce::uint8) 100), k.dstStart * ticks);
        s.addEvent (juce::MidiMessage::noteOff (1, m), k.dstEnd * ticks);
    }
    s.updateMatchedPairs();
    juce::MidiMessageSequence tempo;
    tempo.addEvent (juce::MidiMessage::tempoMetaEvent ((int) (60000000.0 / bpm())), 0);
    juce::MidiFile file;
    file.setTicksPerQuarterNote (960); file.addTrack (tempo); file.addTrack (s);
    f.deleteFile();
    juce::FileOutputStream o (f);
    return o.openedOk() && file.writeTo (o) ? juce::String() : "Azoth can't write to that folder.";
}

//== Everything is stored inside the FL Studio project ==
namespace { constexpr int kMagic = 0x415a3031; }
void Processor::getStateInformation (juce::MemoryBlock& block)
{
    juce::MemoryOutputStream o (block, false);
    o.writeInt (kMagic);
    o.writeFloat (*output); o.writeBool (*bypass); o.writeInt (key); o.writeInt (scale); o.writeBool (snapDrags); o.writeInt (editorWidth); o.writeDouble (takeStart);
    const auto t = take(); const auto n = notes();
    o.writeBool (t != nullptr);
    if (! t) return;
    o.writeString (t->name);
    float peak = 1; for (auto& c : t->audio.channels) for (float v : c) peak = juce::jmax (peak, std::abs (v));
    juce::MemoryBlock flac;
    {
        juce::FlacAudioFormat format;
        auto* mo = new juce::MemoryOutputStream (flac, false);
        std::unique_ptr<juce::AudioFormatWriter> w (format.createWriterFor (mo, t->audio.rate, (unsigned) t->audio.channels.size(), 24, {}, 5));
        if (w == nullptr) { delete mo; }
        else
        {
            juce::AudioBuffer<float> b ((int) t->audio.channels.size(), (int) t->audio.length());
            for (int c = 0; c < b.getNumChannels(); ++c) b.copyFrom (c, 0, t->audio.channels[(size_t) c].data(), b.getNumSamples(), 1 / peak);
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
    }
    o.writeFloat (peak); o.writeDouble (t->audio.rate); o.writeInt64 ((juce::int64) flac.getSize()); o.write (flac.getData(), flac.getSize());
    o.writeInt ((int) t->track.size());
    for (size_t i = 0; i < t->track.size(); ++i) { o.writeFloat (t->track.midi[i]); o.writeFloat (t->track.clarity[i]); o.writeFloat (t->track.level[i]); }
    o.writeInt ((int) n.size());
    for (auto& k : n) { for (double d : { k.srcStart, k.srcEnd, k.dstStart, k.dstEnd }) o.writeDouble (d); for (float f : { k.srcPitch, k.dstPitch, k.drift, k.vibrato, k.gainDb, k.formant }) o.writeFloat (f); }
}
void Processor::setStateInformation (const void* data, int size)
{
    juce::MemoryInputStream i (data, (size_t) size, false);
    if (size < 8 || i.readInt() != kMagic) return;
    *output = i.readFloat(); *bypass = i.readBool(); key = juce::jlimit (0, 11, i.readInt()); scale = juce::jlimit (0, (int) scales().size() - 1, i.readInt());
    snapDrags = i.readBool(); editorWidth = juce::jlimit (826, 2360, i.readInt()); takeStart = i.readDouble();
    if (! i.readBool()) { clearTake(); return; }
    auto t = std::make_shared<Take>();
    t->name = i.readString();
    const float peak = i.readFloat(); t->audio.rate = i.readDouble();
    const auto bytes = i.readInt64();
    if (bytes <= 0 || bytes > i.getNumBytesRemaining()) return;
    juce::MemoryBlock flac; i.readIntoMemoryBlock (flac, (ssize_t) bytes);
    juce::FlacAudioFormat format;
    std::unique_ptr<juce::AudioFormatReader> r (format.createReaderFor (new juce::MemoryInputStream (flac, false), true));
    if (r == nullptr) return;
    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&b, 0, b.getNumSamples(), 0, true, true);
    b.applyGain (peak);
    for (int c = 0; c < b.getNumChannels(); ++c) t->audio.channels.emplace_back (b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples());
    const int frames = i.readInt();
    if (frames < 0 || (juce::int64) frames * 12 > i.getNumBytesRemaining()) return;
    for (int k = 0; k < frames; ++k) { t->track.midi.push_back (i.readFloat()); t->track.clarity.push_back (i.readFloat()); t->track.level.push_back (i.readFloat()); }
    const int count = i.readInt();
    if (count < 0 || (juce::int64) count * 56 > i.getNumBytesRemaining()) return;
    std::vector<Note> n ((size_t) count);
    for (auto& k : n) { for (double* d : { &k.srcStart, &k.srcEnd, &k.dstStart, &k.dstEnd }) *d = i.readDouble(); for (float* f : { &k.srcPitch, &k.dstPitch, &k.drift, &k.vibrato, &k.gainDb, &k.formant }) *f = i.readFloat(); }
    t->marks = findMarks (t->audio, t->track);
    // Ready straight away, so exporting right after loading a project is safe.
    publish (std::make_shared<Audio> (render (t->audio, t->track, t->marks, n)));
    { const juce::ScopedLock l (model); current = t; edits = std::move (n); incoming.reset(); dirty = false; }
    past.clear(); future.clear(); head = 0; previewing = false;
    changed();
}
juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new azoth::Processor(); }
