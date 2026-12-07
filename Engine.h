#pragma once
#include "../Core/BlockContext.h"
#include "../Core/EffectModule.h"
#include "../Core/Modulation.h"
#include "../Core/Sequencer.h"
#include <atomic>
#include <memory>
#include <vector>

namespace bvrco
{
// The complete DSP engine. It owns the ParamStore, the modules, the sequencer and the modulation
// system. It has no dependency on the plugin wrapper or GUI, so it can be driven by unit tests.
//
// Signal flow:  in-gain -> [dry copy] -> Filter -> Glitch -> Reverse -> Tape Stop -> master mix
//               -> out-gain -> safety soft-clip.
// (The module order is the order of registration in Engine.cpp.)
class Engine
{
public:
    Engine();

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();
    void process (juce::AudioBuffer<float>& buffer, const Transport& transport);

    ParamStore& getParams() { return store; }
    const ParamStore& getParams() const { return store; }

    int getNumModules() const { return (int) modules.size(); }
    EffectModule& getModule (int i) { return *modules[(size_t) i]; }
    std::vector<juce::String> getLaneIds() const;
    int getLatencySamples() const;

    StepSequencer& getSequencer() { return seq; }
    ModulationEngine& getModulation() { return mod; }

    // lock-free meters / scope for the UI
    float getInPeak()  const { return inPeak.load (std::memory_order_relaxed); }
    float getOutPeak() const { return outPeak.load (std::memory_order_relaxed); }
    static constexpr int kScopeSize = 512;
    float getScopeSample (int i) const { return scope[(size_t) i].load (std::memory_order_relaxed); }
    int   getScopeWrite() const { return scopeWrite.load (std::memory_order_relaxed); }

private:
    ParamStore store;
    std::vector<std::unique_ptr<EffectModule>> modules;
    StepSequencer seq;
    ModulationEngine mod;

    ParamRef inGain, outGain, masterMix, safe;
    juce::AudioBuffer<float> dry;
    juce::SmoothedValue<float> inSm, outSm, mixSm;
    double sampleRate = 44100.0;
    int numCh = 2;
    double freePpq = 0.0;

    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f };
    std::array<std::atomic<float>, kScopeSize> scope {};
    std::atomic<int> scopeWrite { 0 };
    int scopeCounter = 0, scopeDecim = 64;
    float scopeAcc = 0.0f;
};
} // namespace bvrco
