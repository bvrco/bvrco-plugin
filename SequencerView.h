#pragma once
#include "../Engine/Engine.h"
#include "Widgets.h"

namespace bvrco::ui
{
// Graphical step sequencer. One row per effect module, up to 16 cells per row.
//   click            toggle the step on / off
//   drag up/down     set the step level (intensity)
//   alt/right-drag   set the step probability
//   double-click     reset the step (on, level 100 %, probability 100 %)
class SequencerView final : public juce::Component, private juce::Timer
{
public:
    SequencerView (APVTS& apvts, Engine& engine);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    struct Hit { int lane = -1, step = -1; };
    struct LaneUi
    {
        juce::String name;
        std::unique_ptr<Bar> gateLen;
        std::atomic<float>* on[16] {};
        std::atomic<float>* level[16] {};
        std::atomic<float>* prob[16] {};
        juce::RangedAudioParameter* pOn[16] {};
        juce::RangedAudioParameter* pLevel[16] {};
        juce::RangedAudioParameter* pProb[16] {};
    };

    juce::Rectangle<float> cellRect (int lane, int step) const;
    Hit cellAt (juce::Point<int>) const;
    static void setParam (juce::RangedAudioParameter* p, float real);
    int numSteps() const;
    void timerCallback() override;

    APVTS& apvts;
    Engine& engine;
    std::vector<std::unique_ptr<LaneUi>> lanes;
    std::unique_ptr<Toggle> enable;
    std::unique_ptr<Choice> steps, division;
    juce::Rectangle<int> gridArea;
    int laneH = 38, labelW = 74, lenW = 80;

    Hit active;
    bool editingProb = false, dragged = false;
    juce::Point<int> downPos;
    int shownStep = -1;
    juce::Label hint;
};
} // namespace bvrco::ui
