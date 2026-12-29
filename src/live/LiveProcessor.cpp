#include "LiveProcessor.h"
#include "LiveEditor.h"

namespace azoth
{
using namespace juce;
namespace
{
const char* noteNames[] { "C", "C sharp", "D", "D sharp", "E", "F", "F sharp", "G", "G sharp", "A", "A sharp", "B" };
constexpr float lowest[] { 75, 85, 165 };
constexpr float lookAhead = 0.3f;

AudioProcessorValueTreeState::ParameterLayout layout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    const auto number = [&] (const char* id, const char* name, NormalisableRange<float> r, float d, const char* unit) { l.add (std::make_unique<AudioParameterFloat> (ParameterID (id, 1), name, r, d, AudioParameterFloatAttributes().withLabel (unit))); };
    StringArray keys, sc; for (auto* n : noteNames) keys.add (n); for (auto& s : scales()) sc.add (s.name); sc.add ("Custom");
    l.add (std::make_unique<AudioParameterChoice> (ParameterID ("key", 1), "Key", keys, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID ("scale", 1), "Scale", sc, 0));
    number ("speed", "Speed", { 0, 400, 1, 0.4f }, 15, "ms");
    number ("strength", "Strength", { 0, 100, 1 }, 100, "%");
    number ("steady", "Steady", { 0, 100, 1 }, 90, "%");
    number ("throat", "Throat", { -12, 12, 0.1f }, 0, "st");
    number ("output", "Loudness", { -24, 12, 0.1f }, 0, "dB");
    l.add (std::make_unique<AudioParameterChoice> (ParameterID ("range", 1), "Voice", StringArray { "Low", "Middle", "High" }, 1, AudioParameterChoiceAttributes().withAutomatable (false)));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID ("use", 1), "Use", StringArray { "Live", "Playback" }, 0, AudioParameterChoiceAttributes().withAutomatable (false)));
    for (int i = 0; i < 12; ++i) l.add (std::make_unique<AudioParameterBool> (ParameterID ("note" + String (i), 1), String ("Note ") + noteNames[i], true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID ("bypass", 1), "Bypass", false));
    return l;
}
}

LiveProcessor::LiveProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo()).withOutput ("Output", AudioChannelSet::stereo())), params (*this, nullptr, "Trismigistus", layout())
{
    const auto raw = [this] (const String& id) { return params.getRawParameterValue (id); };
    pKey = raw ("key"); pScale = raw ("scale"); pSpeed = raw ("speed"); pStrength = raw ("strength"); pSteady = raw ("steady"); pThroat = raw ("throat"); pOut = raw ("output"); pBypass = raw ("bypass");
    for (int i = 0; i < 12; ++i) pNotes[(size_t) i] = raw ("note" + String (i));
    for (auto* id : { "range", "use" }) params.addParameterListener (id, this);
    tuner.prepare (44100, 2, lowest[1]);
}
LiveProcessor::~LiveProcessor() { for (auto* id : { "range", "use" }) params.removeParameterListener (id, this); cancelPendingUpdate(); }

void LiveProcessor::setUp()
{
    const int range = (int) get ("range"), ch = jmax (1, getMainBusNumOutputChannels());
    preparedRange = range; preparedAhead = get ("use") > 0.5f; preparedRate = getSampleRate(); preparedChannels = ch;
    tuner.prepare (preparedRate, ch, lowest[jlimit (0, 2, range)], preparedAhead ? lookAhead : 0);
    setLatencySamples (tuner.latency());
}
void LiveProcessor::handleAsyncUpdate()
{
    if (getSampleRate() <= 0 || preparedRange < 0 || (preparedRange == (int) get ("range") && preparedAhead == (get ("use") > 0.5f))) return;
    suspendProcessing (true);
    { const ScopedLock l (getCallbackLock()); setUp(); }
    suspendProcessing (false);
}
void LiveProcessor::prepareToPlay (double r, int) { setUp(); gain.reset (r, 0.02); gain.setCurrentAndTargetValue (Decibels::decibelsToGain (pOut->load())); }
bool LiveProcessor::isBusesLayoutSupported (const BusesLayout& l) const { const auto o = l.getMainOutputChannelSet(); return (o == AudioChannelSet::mono() || o == AudioChannelSet::stereo()) && l.getMainInputChannelSet() == o; }

std::array<bool, 12> LiveProcessor::allowedNotes() const
{
    std::array<bool, 12> a {}; const int s = (int) pScale->load(), key = (int) pKey->load();
    if (s >= customScale()) for (size_t i = 0; i < 12; ++i) a[i] = pNotes[i]->load() > 0.5f;
    else for (int step : scales()[(size_t) jmax (0, s)].steps) a[(size_t) ((step + key) % 12)] = true;
    return a;
}
void LiveProcessor::set (const char* id, float v) { auto* p = params.getParameter (id); p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
void LiveProcessor::toggleNote (int pc)
{
    auto a = allowedNotes(); a[(size_t) pc] = ! a[(size_t) pc];
    for (int i = 0; i < 12; ++i) if ((pNotes[(size_t) i]->load() > 0.5f) != a[(size_t) i]) set (("note" + String (i)).toRawUTF8(), a[(size_t) i] ? 1.f : 0.f);
    set ("scale", (float) customScale());
}

void LiveProcessor::processBlock (AudioBuffer<float>& b, MidiBuffer& midi)
{
    ScopedNoDenormals quick;
    const int ch = jmin (preparedChannels, b.getNumChannels());
    if (ch < preparedChannels || preparedRange < 0) return;
    TuneSettings s; s.notes = allowedNotes(); s.speedMs = pSpeed->load(); s.steady = pSteady->load() / 100;
    // Switched off, it still runs, so the delay never changes and there is no click.
    const bool off = pBypass->load() > 0.5f;
    s.strength = off ? 0 : pStrength->load() / 100; s.throat = off ? 0 : pThroat->load();
    // Notes from the piano roll take effect exactly where they fall in the block.
    int done = 0;
    const auto upTo = [&] (int end)
    {
        if (end <= done) return;
        float* at[2] { b.getWritePointer (0) + done, ch > 1 ? b.getWritePointer (1) + done : nullptr };
        tuner.process (at, end - done, s); done = end;
    };
    for (const auto e : midi)
    {
        upTo (jlimit (0, b.getNumSamples(), e.samplePosition)); const auto m = e.getMessage();
        if (m.isNoteOn()) tuner.guideOn (m.getNoteNumber()); else if (m.isNoteOff()) tuner.guideOff (m.getNoteNumber()); else if (m.isAllNotesOff() || m.isAllSoundOff()) for (int i = 0; i < 128; ++i) tuner.guideOff (i);
    }
    upTo (b.getNumSamples()); midi.clear();
    gain.setTargetValue (off ? 1.0f : Decibels::decibelsToGain (pOut->load())); gain.applyGain (b, b.getNumSamples());
}

void LiveProcessor::getStateInformation (MemoryBlock& m) { auto x = params.copyState().createXml(); x->setAttribute ("editorWidth", editorWidth); x->setAttribute ("usualOffset", tuner.usualOffset()); copyXmlToBinary (*x, m); }
void LiveProcessor::setStateInformation (const void* d, int n)
{
    const auto x = getXmlFromBinary (d, n);
    if (x == nullptr || ! x->hasTagName (params.state.getType())) return;
    editorWidth = jlimit (826, 2360, x->getIntAttribute ("editorWidth", 1180)); params.replaceState (ValueTree::fromXml (*x)); tuner.setUsualOffset ((float) x->getDoubleAttribute ("usualOffset", 0));
}
AudioProcessorEditor* LiveProcessor::createEditor() { return new LiveEditor (*this); }
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new azoth::LiveProcessor(); }
