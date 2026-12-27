// The No More Waiting panel. Laid out at 1000 x 712 units like the approved draft 1 (2026-12-26, the gold "sections" look
// of Anamnesis 0.3.1) and scaled to the window by the Zoom menu (75% to 200%, proportions locked, saved with the project).
//
// Drawing is split in two so the panel stays light to draw (as in Anamnesis 0.3.1):
//   - the fixed artwork (frames, titles, labels, knob arcs, flow lines, boxes) is a child component drawn once into a stored
//     picture. It is drawn again only when the window opens, the zoom changes, or a switch changes what is dimmed or which
//     flow lines there are;
//   - 30 times a second only the live areas are redrawn: the sound inside the three delays with their real delay times, how
//     much is going round every path, the level lights and the movement lamps. A knob's value is redrawn when it changes.
//     Nothing is drawn while the window is closed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"

class NoMoreWaitingPanel : public juce::Component, private juce::Timer
{
public:
    explicit NoMoreWaitingPanel (NoMoreWaitingAudioProcessor&);
    ~NoMoreWaitingPanel() override;

    void paintOverChildren (juce::Graphics&) override;

    std::function<void (int)> onZoomChosen;
    NmwMenu& getZoomMenu() { return *zoomMenu; }
    // For the check program: the fixed artwork layer, the areas redrawn 30 times a second (panel units), the menus,
    // the knobs and their value texts' room.
    juce::Component& getBackdrop() { return backdrop; }
    static const std::vector<juce::Rectangle<int>>& liveAreas();
    std::vector<NmwMenu*> getMenus();
    struct KnobInfo { const char* id; float x, y, r; const char* label; bool bipolar; float labelY, room; int stage; };
    static const std::vector<KnobInfo>& knobInfo();
    static juce::Rectangle<int> valueArea (const KnobInfo&);              // redrawn only when the text changes
    static juce::Rectangle<int> presetLineArea() { return { 852, 648, 130, 14 }; }
    static int pathLights (float level);                                   // 0 .. 5: how many lights a path shows
    void refresh() { timerCallback(); }

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (NoMoreWaitingPanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        NoMoreWaitingPanel& owner;
    };

    void timerCallback() override;
    void option (const char* id, const juce::String& label, juce::Rectangle<int> r);
    NmwMenu& menuFor (const char* id, const juce::String& prefix, juce::StringArray shortNames, juce::Rectangle<int> r, bool compact = false);
    void paintBackdrop (juce::Graphics&);
    void setLive (const char* id, bool live);
    bool isLive (const char* id) const;
    juce::String valueText (const KnobInfo&) const;

    NoMoreWaitingAudioProcessor& proc;
    NmwLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::vector<std::unique_ptr<NmwKnob>> knobs;
    std::vector<std::unique_ptr<NmwSegments>> segments;
    std::vector<std::unique_ptr<NmwMenu>> menus;
    NmwMenu* zoomMenu = nullptr;
    NmwMenu* presetMenu = nullptr;

    // the live state shown (updated 30 times a second)
    nmw::Params shown;
    bool used[nmw::kNumMoveSources] = {};
    unsigned artworkState = ~0u;
    struct Value { juce::String text; bool live = true; };
    std::vector<Value> values;                       // the knobs' values as drawn
    int presetShown = -1;
};

class NoMoreWaitingAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit NoMoreWaitingAudioProcessorEditor (NoMoreWaitingAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    NoMoreWaitingPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);

private:
    NoMoreWaitingAudioProcessor& proc;
    NoMoreWaitingPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoMoreWaitingAudioProcessorEditor)
};
