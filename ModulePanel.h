#pragma once
#include "Widgets.h"
#include <vector>

namespace bvrco::ui
{
// Declarative description of one effect card. To add a GUI for a new effect, add one descriptor to
// moduleLayouts() — the panel is generated from it and every control is bound to a real parameter.
struct CtlDesc { const char* id; const char* label; };
struct ModuleLayout
{
    const char* title;
    const char* onId;                 // power toggle parameter
    std::vector<CtlDesc> choices;     // combo boxes (left column)
    std::vector<CtlDesc> toggles;     // switches (left column, under the combos)
    std::vector<CtlDesc> knobs;       // rotary controls (right area)
};

const std::vector<ModuleLayout>& moduleLayouts();

class ModulePanel final : public juce::Component, private juce::Timer
{
public:
    ModulePanel (APVTS& apvts, const ModuleLayout& layout);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    APVTS& apvts;
    juce::String title;
    std::unique_ptr<Toggle> power;
    std::vector<std::unique_ptr<Choice>> choices;
    std::vector<std::unique_ptr<Toggle>> toggles;
    std::vector<std::unique_ptr<Knob>> knobs;
    juce::RangedAudioParameter* onParam = nullptr;
    bool lastOn = false;
};
} // namespace bvrco::ui
