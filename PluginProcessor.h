#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Engine/Engine.h"
#include "PresetManager.h"

namespace bvrco
{
class BvrcoProcessor final : public juce::AudioProcessor
{
public:
    BvrcoProcessor();
    ~BvrcoProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    Engine& getEngine() { return engine; }
    juce::AudioProcessorValueTreeState& getApvts() { return apvts; }
    PresetManager& getPresets() { return presets; }

    juce::String currentPresetName { "Init" };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout (const ParamStore&);

    Engine engine;
    juce::AudioProcessorValueTreeState apvts;
    std::vector<std::atomic<float>*> rawValues;   // one per ParamStore index, resolved once
    PresetManager presets;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BvrcoProcessor)
};
} // namespace bvrco
