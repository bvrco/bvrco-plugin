#pragma once
#include "../Engine/Engine.h"
#include "Widgets.h"

namespace bvrco::ui
{
// Sources (2 LFOs, envelope follower, random, 8-step modulator) + a 6-slot assignment matrix.
class ModulationPanel final : public juce::Component, private juce::Timer
{
public:
    ModulationPanel (APVTS& apvts, Engine& engine);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { repaint(); }
    void drawSourceBar (juce::Graphics&, juce::Rectangle<float>, float value, bool bipolar) const;

    struct Box { juce::String title; juce::Rectangle<int> area; int src = 0; };

    APVTS& apvts;
    Engine& engine;
    std::vector<Box> boxes;

    std::unique_ptr<Choice> lfoShape[2], lfoDiv[2];
    std::unique_ptr<Toggle> lfoSync[2];
    std::unique_ptr<Knob> lfoRate[2], lfoPhase[2];
    std::unique_ptr<Knob> envAtk, envRel, envGain, rndGlide;
    std::unique_ptr<Choice> rndDiv, stepDiv;
    std::unique_ptr<Bar> stepVal[8];

    struct Slot { std::unique_ptr<Choice> src, dst; std::unique_ptr<Bar> depth; };
    Slot slots[6];
    juce::Rectangle<int> matrixArea;
    juce::Label depthHint;
};
} // namespace bvrco::ui
