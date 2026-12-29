#pragma once
#include "Look.h"
#include "Processor.h"

namespace azoth
{
class Roll : public juce::Component, public juce::SettableTooltipClient, private juce::ScrollBar::Listener
{
public:
    enum class Tool { pitch, time, cut };
    Roll (Processor&, Pictures&, Look&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void refresh();                                       // model changed
    void tick();                                          // playhead
    void frameAll();
    void zoom (double factor, float aroundX = -1);
    void setTool (Tool t) { tool = t; repaint(); }

    std::vector<Note> notes;
    std::vector<size_t> chosen() const;                   // selected, or everything
    bool anySelected() const;
    void selectAll (bool);
    void snapChosen();
    void resetChosen();
    void joinChosen();
    struct Spot { int index, part; juce::Point<float> middle; float right; };
    Spot describe (juce::Point<float>) const;             // what is under a point
    std::function<void()> selectionChanged;
    std::function<void (juce::String)> hint;

private:
    void scrollBarMoved (juce::ScrollBar*, double) override;
    juce::Rectangle<int> area() const { return { keysW, rulerH, getWidth() - keysW - 16, getHeight() - rulerH - 16 }; }
    float xOf (double s) const { return (float) (keysW + (s - left) * perSecond); }
    double timeAt (float x) const { return left + (x - keysW) / perSecond; }
    float yOf (double m) const { return (float) (rulerH + (top - m) * perSemi); }
    double midiAt (float y) const { return top - (y - rulerH) / perSemi; }
    int hit (juce::Point<float>, int& part) const;        // part: -1 left edge, 0 body, 1 right edge
    void clampView();
    void moveEdge (std::vector<Note>&, size_t, bool end, double to) const;
    void drawKeys (juce::Graphics&);
    void drawNote (juce::Graphics&, const Note&, const PitchPlan&, const PitchTrack&);
    void paintPlayhead (juce::Graphics&);
    juce::Path blob (const Note&, const PitchTrack&) const;
    void menu (int);
    void cutAt (size_t, double outputSeconds);

    static constexpr int keysW = 54, rulerH = 22;
    Processor& proc; Pictures& pics; Look& look;
    juce::ScrollBar across { false }, down { true };
    double left = 0, perSecond = 160, top = 76, perSemi = 20;
    Tool tool = Tool::pitch;
    std::vector<Note> before; int grabbed = -1, grabbedPart = 0; bool moved = false, boxing = false, panning = false, scrubbing = false;
    double panLeft = 0, panTop = 0;
    juce::Rectangle<float> box; float lastHead = -1;
    std::unique_ptr<PitchPlan> plan; TakePtr take;
    int hover = -1;
};

class Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::ChangeListener, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;

    static constexpr int W = 1180, H = 740;
private:
    class DragOut; class Desk; class Crawl;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void open(); void load (const juce::File&); void saveAudio(); void saveNotes();
    void syncControls(); void showStatus();
    void slid (juce::Slider&, std::function<void (Note&, const Note&, float)>);
    void tell (const juce::String& title, const juce::String& text);
    void fileMenu(); void editMenu(); void helpMenu();

    Processor& proc;
    Look look; Pictures pics;
    std::unique_ptr<Desk> desk; std::unique_ptr<Crawl> crawl;
    std::unique_ptr<Roll> roll;
    juce::TextButton fileB { "File" }, editB { "Edit" }, helpB { "Help" }, correctB { "Correct" }, resetB { "As sung" };
    std::vector<std::unique_ptr<IconButton>> tools; std::unique_ptr<DragOut> dragOut;
    juce::ComboBox keyBox, scaleBox; juce::ToggleButton snap { "Snap while dragging" };
    juce::Slider centre, drift, vibrato, throat, loud;
    juce::TooltipWindow tips { nullptr, 600 };
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<Note> slideFrom;
    juce::String hintText, message; juce::uint32 messageUntil = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
}
