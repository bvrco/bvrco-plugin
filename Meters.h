#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "LookAndFeel.h"

namespace bvrco::ui
{
// Vertical peak meter with smooth fall and a held peak marker.
class LevelMeter final : public juce::Component, private juce::Timer
{
public:
    explicit LevelMeter (std::function<float()> source);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    std::function<float()> read;
    float shown = 0.0f, hold = 0.0f;
    int holdCount = 0;
};

// Rolling output waveform (fed by Engine's lock-free scope ring).
class ScopeView final : public juce::Component, private juce::Timer
{
public:
    ScopeView (std::function<float (int)> sampleAt, std::function<int()> writePos, int size);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    std::function<float (int)> at;
    std::function<int()> wp;
    int n;
};
} // namespace bvrco::ui
