// Azoth sound engine: pitch tracking, note finding and pitch-synchronous resynthesis.
// No JUCE in here, so it can be tested on its own.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>

namespace azoth
{
constexpr double kHopSeconds = 0.005;

struct Audio
{
    double rate = 44100.0;
    std::vector<std::vector<float>> channels;
    int64_t length() const { return channels.empty() ? 0 : (int64_t) channels[0].size(); }
    double seconds() const { return length() / rate; }
};

// Pitch on an even 5 ms grid. midi is NaN-free: unvoiced frames hold 0.
struct PitchTrack
{
    std::vector<float> midi;      // fractional MIDI note, 0 when unvoiced
    std::vector<float> clarity;   // 0..1, how periodic the sound is
    std::vector<float> level;     // RMS in dB
    double timeOf (size_t i) const { return i * kHopSeconds; }
    size_t size() const { return midi.size(); }
    float at (double seconds) const;   // interpolated, 0 when unvoiced
};

struct Note
{
    double srcStart = 0, srcEnd = 0;   // where it was sung
    double dstStart = 0, dstEnd = 0;   // where it plays
    float srcPitch = 60;               // sung centre, fractional MIDI
    float dstPitch = 60;               // where the user wants it
    float drift = 1;                   // slow wander: 1 = as sung, 0 = flat
    float vibrato = 1;                 // fast movement: 1 = as sung, 0 = none
    float gainDb = 0;
    float formant = 0;                 // semitones
    bool selected = false;

    bool pitchEdited() const;
    bool timeEdited() const;
    bool edited() const { return pitchEdited() || timeEdited() || gainDb != 0 || formant != 0; }
};

struct TrackerSettings
{
    float lowestHz = 60, highestHz = 1100;
    float voicing = 0.5f;              // higher accepts breathier sounds as pitched
};

using Progress = std::function<bool (float)>;   // return false to stop

std::vector<float> resample (const std::vector<float>&, double fromRate, double toRate);
PitchTrack trackPitch (const Audio&, const TrackerSettings&, Progress = {});
std::vector<Note> findNotes (const PitchTrack&);
void measure (Note&, const PitchTrack&);        // recompute srcPitch from its time span

// The curve the listener will hear, in fractional MIDI at an output time. 0 = unpitched.
class PitchPlan
{
public:
    PitchPlan (const PitchTrack&, const std::vector<Note>&);
    double sourceTime (double outputSeconds) const;
    double outputTime (double sourceSeconds) const;
    float shiftAtSource (double sourceSeconds) const;    // semitones to move
    float gainAtSource (double sourceSeconds) const;     // linear
    float formantAtSource (double sourceSeconds) const;  // semitones
    bool untouched (double srcA, double srcB) const;
    double outputLength (double sourceLength) const;

private:
    std::vector<double> src, dst;                        // time-warp anchors
    std::vector<float> shift, gain, formant;             // on the 5 ms grid
};

// Marks one point per vocal-cord pulse. Done once per recording.
struct PitchMarks
{
    std::vector<double> at;       // samples, fractional
    std::vector<uint8_t> voiced;
};
PitchMarks findMarks (const Audio&, const PitchTrack&);

Audio render (const Audio&, const PitchTrack&, const PitchMarks&, const std::vector<Note>&, const std::atomic<bool>* cancel = nullptr);
}
