#pragma once
#include "../Look.h"
#include "LiveProcessor.h"
#include <deque>

namespace azoth
{
// The notes scroll past as they are sung.
class LiveRoll : public juce::Component
{
public:
    LiveRoll (LiveProcessor&, Pictures&, Look&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void tick();
    bool heardAnything() const { return heard; }
    TunePoint newest() const;
    float yOf (double m) const { return (float) ((top - m) * perSemi); }
    std::function<void (juce::String)> hint;
    bool hold = false;
private:
    static constexpr int keysW = 54;
    LiveProcessor& proc; Pictures& pics; Look& look;
    std::deque<TunePoint> past; std::array<bool, 12> shown {}; bool heard = false; double silent = 0, top = 76, aim = 76;
    static constexpr double perSemi = 32, seconds = 6;
};

class LiveEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LiveEditor (LiveProcessor&);
    ~LiveEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}
    static constexpr int W = 1180, H = 740;
private:
    class Desk; class Crawl;
    void timerCallback() override;
    void preset (float speed, float strength, float steady);
    void findKey();
    using SliderLink = juce::AudioProcessorValueTreeState::SliderAttachment; using BoxLink = juce::AudioProcessorValueTreeState::ComboBoxAttachment; using ButtonLink = juce::AudioProcessorValueTreeState::ButtonAttachment;

    LiveProcessor& proc; Look look; Pictures pics;
    std::unique_ptr<Desk> desk; std::unique_ptr<Crawl> crawl; std::unique_ptr<LiveRoll> roll;
    std::vector<std::unique_ptr<IconButton>> tools;
    juce::ComboBox keyBox, scaleBox; juce::TextButton findB { "Find key" }, bypassB { "Bypass" };
    juce::Slider speed, strength, steady, throat, loud;
    juce::TooltipWindow tips { nullptr, 600 };
    std::vector<std::unique_ptr<SliderLink>> sliderLinks; std::vector<std::unique_ptr<BoxLink>> boxLinks; std::unique_ptr<ButtonLink> bypassLink;
    juce::String hintText, message; juce::uint32 messageUntil = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiveEditor)
};
}
