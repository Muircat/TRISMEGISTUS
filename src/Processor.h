#pragma once
#include "Engine.h"
#include <JuceHeader.h>
#include <memory>

namespace azoth
{
struct Take
{
    Audio audio;
    PitchTrack track;
    PitchMarks marks;
    juce::String name;
};
using TakePtr = std::shared_ptr<const Take>;
using AudioPtr = std::shared_ptr<const Audio>;

class Processor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Thread, private juce::AsyncUpdater
{
public:
    Processor();
    ~Processor() override;

    //== Editing (message thread) ==
    TakePtr take() const                        { const juce::ScopedLock l (model); return current; }
    std::vector<Note> notes() const             { const juce::ScopedLock l (model); return edits; }
    void setNotes (std::vector<Note>);          // live, no undo step
    void pushUndo();                            // call before a change
    void undo(); void redo();
    bool canUndo() const { return ! past.empty(); }
    bool canRedo() const { return ! future.empty(); }
    juce::String openFile (const juce::File&);  // returns a problem, or nothing
    void clearTake();

    //== Transport ==
    enum class Capture { off, waiting, running };
    Capture capture() const                     { return (Capture) state.load(); }
    void armRecording (bool);
    void play (bool on)                         { if (on && head.load() >= lengthSeconds()) head = 0.0; previewing = on; }
    bool isPreviewing() const                   { return previewing; }
    void setHead (double s)                     { head = juce::jmax (0.0, s); jump = true; }
    double headSeconds() const                  { return head; }
    bool hostRunning() const                    { return hostPlaying; }
    double songPosition() const                 { return hostSeconds; }
    double startInSong() const                  { return takeStart; }
    void setStartInSong (double s)              { takeStart = juce::jmax (0.0, s); changed(); }
    double lengthSeconds() const                { const juce::SpinLock::ScopedLockType l (liveLock); return live ? live->seconds() : 0.0; }
    double recordedSeconds() const              { return recorded; }
    double bpm() const                          { return hostBpm; }

    enum class Work { idle, listening, rendering };
    Work work() const                           { return (Work) working.load(); }
    float progress() const                      { return done; }

    juce::String saveWav (const juce::File&) const;
    juce::String saveMidi (const juce::File&) const;

    std::atomic<int> key { 0 }, scale { 0 };
    std::atomic<bool> snapDrags { true };
    int editorWidth = 1180;

    //== AudioProcessor ==
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Azoth"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypass; }

private:
    void run() override;
    void handleAsyncUpdate() override { sendChangeMessage(); }
    void changed() { triggerAsyncUpdate(); }
    void publish (AudioPtr);
    void finishRecording();
    void drain();
    void mixTake (juce::AudioBuffer<float>&, double takeSeconds, float gain);

    juce::CriticalSection model;
    TakePtr current;
    std::vector<Note> edits;
    std::vector<std::vector<Note>> past, future;
    std::shared_ptr<Take> incoming;
    bool dirty = false;

    mutable juce::SpinLock liveLock;
    AudioPtr live, fading;
    int fadeLeft = 0;
    std::vector<AudioPtr> retired;

    juce::AudioParameterBool* bypass = nullptr;
    juce::AudioParameterFloat* output = nullptr;

    double sampleRate = 44100;
    std::atomic<double> head { 0 }, hostSeconds { 0 }, takeStart { 0 }, recorded { 0 }, hostBpm { 120 };
    std::atomic<bool> previewing { false }, hostPlaying { false }, jump { false };
    std::atomic<int> state { 0 }, working { 0 };
    std::atomic<float> done { 0 };
    double expected = -1;
    float edge = 0;

    juce::AbstractFifo fifo { 1 << 17 };
    juce::AudioBuffer<float> fifoData { 2, 1 << 17 };
    juce::CriticalSection recordLock;
    Audio recording;
    std::atomic<bool> stopAsked { false };
    JUCE_DECLARE_WEAK_REFERENCEABLE (Processor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};

//== Music theory shared by the editor ==
struct ScaleDef { const char* name; std::vector<int> steps; };
const std::vector<ScaleDef>& scales();
float nearestInScale (float midi, int key, int scale);
}
