// Trismigistus sound engine: follows a voice as it is sung and retunes it with a small, fixed delay.
// No JUCE in here, so it can be tested on its own.
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace azoth
{
struct TuneSettings
{
    std::array<bool, 12> notes { { true, true, true, true, true, true, true, true, true, true, true, true } };   // C first
    float speedMs = 20;      // time to reach the note; 0 = instant
    float strength = 1;      // 0..1, how far to move
    float steady = 0.85f;    // 0..1, how much wobble, drift and vibrato to remove
    float throat = 0;        // semitones, voice size
};

struct TunePoint { float sung = 0, heard = 0, target = 0, level = -120, guide = 0; };    // MIDI notes, 0 = no pitch

class Tuner
{
public:
    // Looking further ahead gives better choices of note, at the cost of that much more delay.
    void prepare (double rate, int channels, float lowestHz, float lookAheadSeconds = 0);
    void reset();
    int latency() const { return delay; }
    void process (float* const* io, int samples, const TuneSettings&);        // any block size, in place

    // The tune, if the song supplies one: a note played from now on. It beats the scale.
    void guideOn (int midi);
    void guideOff (int midi);
    // How flat (below zero) or sharp this singer usually is, in semitones. Learned while they sing.
    float usualOffset() const { return usual.load(); }
    void setUsualOffset (float semitones);

    bool guided() const { return guideShown.load(); }

    // What happened, for the display: one point every pointSeconds().
    bool pop (TunePoint&);
    double pointSeconds() const { return hop / rate; }

    // How long each pitch class has been sung, for finding the key.
    std::array<float, 12> heardNotes() const;
    void forgetNotes();

private:
    struct Candidate { float lag, strength; };
    struct Frame { double centre = 0; float midi = 0, shift = 0, target = 0, level = -120; int guide = 0; };

    void analyse (const TuneSettings&);
    void choose (Frame&, const TuneSettings&);
    void retune (Frame&, int state, const TuneSettings&);
    int guideNow();
    void extendMarks();
    void lay (int64_t readyTo, const TuneSettings&);
    const Frame& frameAt (int64_t i) const { return frames[(size_t) (i & (kFrames - 1))]; }
    float valueAt (double sample, float Frame::*, bool pitchOnly) const;
    float read (const std::vector<float>&, double pos) const;

    static constexpr int kFrames = 1024, kMarks = 2048, kRing = 1 << 18, kMax = 6, kLowNote = 24, kNotes = 84;
    double rate = 44100, slowRate = 22050;
    int channels = 1, delay = 0, ahead = 0, hop = 128, factor = 2, window = 0, maxLag = 0, minLag = 0;
    double longest = 0, plain = 220;

    std::vector<std::vector<float>> in, out;       // rings, indexed by absolute time
    std::vector<float> mono, low, slow;
    std::vector<float> fir; double lowA = 0, lowB = 0, dcX = 0, dcY = 0;
    int64_t now = 0, slowCount = 0, laidTo = 0;

    std::vector<Frame> frames; int64_t frameCount = 0;
    std::array<Candidate, kMax> last {}; std::array<float, kMax + 1> lastScore {}; int lastCount = 0;
    std::vector<float> diff, norm;

    struct Mark { double at = 0; bool voiced = false; };
    std::vector<Mark> marks; int64_t markCount = 0;
    double nextOut = 0; int64_t near = 0;

    // Which note was meant: the cheapest path through all the notes on offer.
    std::array<float, kNotes> pathCost {}; std::vector<std::array<uint8_t, kNotes>> cameFrom;
    float quickPitch = 0; int silentFrames = 1000, guideOctave = 0; std::array<float, 5> octaveMiss {};
    std::array<bool, 128> guideHeld {}; std::array<uint8_t, 128> guideOrder {}; int guideCount = 0, guideNote = 0; double guideAge = 0; std::atomic<bool> guideShown { false };
    static constexpr int kOffsets = 19; std::array<float, kOffsets> offsetMiss {}; float offsetHeard = 0; std::atomic<float> usual { 0 }; std::atomic<bool> forget { false }, scaleKnown { false }; std::array<bool, 12> learnedOn {};
    void learnOffset (float midi, float weight, const TuneSettings&);
    // How it gets there.
    float centre = 0, glide = 0, note = 0, given = 0; int restFrames = 1000;

    std::vector<TunePoint> points; std::atomic<uint32_t> pushed { 0 }, popped { 0 };
    std::array<std::atomic<float>, 12> chroma {};
    std::vector<float> sinc;
};

struct KeyGuess { int key = 0; bool minor = false; float sureness = 0; };
KeyGuess guessKey (const std::array<float, 12>& seconds);
}
