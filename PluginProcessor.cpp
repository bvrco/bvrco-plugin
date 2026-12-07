#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace bvrco
{
juce::AudioProcessorValueTreeState::ParameterLayout BvrcoProcessor::createLayout (const ParamStore& store)
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (auto& s : store.getSpecs())
    {
        const juce::ParameterID pid { s.id, 1 };
        switch (s.type)
        {
            case PType::Float:
                layout.add (std::make_unique<juce::AudioParameterFloat> (
                    pid, s.name, s.makeRange(), s.def,
                    juce::AudioParameterFloatAttributes().withLabel (s.unit)));
                break;
            case PType::Choice:
                layout.add (std::make_unique<juce::AudioParameterChoice> (pid, s.name, s.choices, (int) s.def));
                break;
            case PType::Bool:
                layout.add (std::make_unique<juce::AudioParameterBool> (pid, s.name, s.def > 0.5f));
                break;
        }
    }
    return layout;
}

BvrcoProcessor::BvrcoProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BVRCO_STATE", createLayout (engine.getParams())),
      presets (apvts, engine.getParams())
{
    auto& st = engine.getParams();
    rawValues.resize ((size_t) st.size());
    for (int i = 0; i < st.size(); ++i)
    {
        rawValues[(size_t) i] = apvts.getRawParameterValue (st.spec (i).id);
        jassert (rawValues[(size_t) i] != nullptr);
    }
}

bool BvrcoProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto& in = l.getMainInputChannelSet();
    const auto& out = l.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void BvrcoProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock, juce::jmax (1, getTotalNumOutputChannels()));
    setLatencySamples (engine.getLatencySamples());
}

void BvrcoProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    // host parameter values -> engine (lock-free atomics, no allocation)
    auto& st = engine.getParams();
    for (int i = 0; i < st.size(); ++i)
        st.set (i, rawValues[(size_t) i]->load (std::memory_order_relaxed));

    Transport tr;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) tr.bpm = *bpm;
            tr.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition()) { tr.ppq = *ppq; tr.hasPpq = true; }
        }

    engine.process (buffer, tr);
}

juce::AudioProcessorEditor* BvrcoProcessor::createEditor() { return new BvrcoEditor (*this); }

void BvrcoProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", currentPresetName, nullptr);
    state.setProperty ("stateVersion", 1, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void BvrcoProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto vt = juce::ValueTree::fromXml (*xml);
            currentPresetName = vt.getProperty ("presetName", "Init").toString();
            apvts.replaceState (vt);
        }
}
} // namespace bvrco

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new bvrco::BvrcoProcessor(); }
