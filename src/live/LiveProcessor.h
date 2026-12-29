#pragma once
#include "Tuner.h"
#include "../Scales.h"
#include <JuceHeader.h>

namespace azoth
{
class LiveProcessor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater
{
public:
    LiveProcessor();
    ~LiveProcessor() override;

    juce::AudioProcessorValueTreeState params;
    Tuner tuner;
    int editorWidth = 1180;

    static int customScale() { return (int) scales().size(); }      // the choice after the named scales
    std::array<bool, 12> allowedNotes() const;
    void toggleNote (int pitchClass);
    void set (const char* id, float value);
    float get (const char* id) const { return params.getRawParameterValue (id)->load(); }
    double delayMs() const { return tuner.latency() / juce::jmax (1.0, getSampleRate()) * 1000; }

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { tuner.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Trismigistus"; }
    bool acceptsMidi() const override { return true; }      // the piano roll can supply the tune
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return params.getParameter ("bypass"); }

private:
    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override;
    void setUp();
    int preparedRange = -1; bool preparedAhead = false; double preparedRate = 0; int preparedChannels = 0;
    juce::SmoothedValue<float> gain;
    std::atomic<float>*pKey, *pScale, *pSpeed, *pStrength, *pSteady, *pThroat, *pOut, *pBypass; std::array<std::atomic<float>*, 12> pNotes;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiveProcessor)
};
}
