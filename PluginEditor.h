#pragma once
#include "PluginProcessor.h"
#include "../UI/Meters.h"
#include "../UI/ModulePanel.h"
#include "../UI/ModulationPanel.h"
#include "../UI/SequencerView.h"

namespace bvrco
{
class SettingsPanel;

class BvrcoEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BvrcoEditor (BvrcoProcessor&);
    ~BvrcoEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void showTab (int index);
    void openPresetMenu();
    void stepPreset (int delta);
    void rebuildPresetList();
    void applyPreset (const PresetDef&);
    void promptSavePreset();
    void importPreset();
    void exportPreset();

    BvrcoProcessor& proc;
    ui::BvrcoLookAndFeel lnf;

    // top bar
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, presetBtn, saveBtn { "SAVE" }, importBtn { "IMPORT" }, exportBtn { "EXPORT" };
    std::unique_ptr<ui::Knob> inKnob, outKnob, mixKnob;
    std::unique_ptr<ui::LevelMeter> inMeter, outMeter;
    std::unique_ptr<ui::ScopeView> scope;

    // tabs
    juce::TextButton tabFx { "FX" }, tabMod { "MODULATION" }, tabSettings { "SETTINGS" };
    juce::Component fxPage;
    std::vector<std::unique_ptr<ui::ModulePanel>> modulePanels;
    std::unique_ptr<ui::ModulationPanel> modPanel;
    std::unique_ptr<SettingsPanel> settings;
    std::unique_ptr<ui::SequencerView> sequencer;

    std::vector<PresetDef> allPresets;     // factory then user, in menu order
    int currentIndex = -1;
    juce::String shownName;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BvrcoEditor)
};
} // namespace bvrco
