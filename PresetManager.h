#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Core/ParamStore.h"
#include "../Presets/FactoryPresets.h"

namespace bvrco
{
// Applies / captures presets through the host-visible parameters (so every preset change is
// automatable-aware and notifies the host). Message-thread only.
class PresetManager
{
public:
    PresetManager (juce::AudioProcessorValueTreeState& a, const ParamStore& s) : apvts (a), store (s) {}

    const std::vector<PresetDef>& factory() const { return factoryPresets(); }

    static juce::File userFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("bvrco").getChildFile ("bvrco FX").getChildFile ("Presets");
    }

    std::vector<PresetDef> loadUserPresets() const
    {
        std::vector<PresetDef> out;
        auto dir = userFolder();
        if (! dir.isDirectory()) return out;
        for (auto& f : dir.findChildFiles (juce::File::findFiles, false, "*" + juce::String (PresetIO::extension())))
        {
            PresetDef p;
            if (PresetIO::loadFromFile (f, p)) { p.factory = false; out.push_back (std::move (p)); }
        }
        std::sort (out.begin(), out.end(), [] (const PresetDef& a, const PresetDef& b) { return a.name.compareIgnoreCase (b.name) < 0; });
        return out;
    }

    // Reset every parameter to its default, then apply the preset values.
    void apply (const PresetDef& p)
    {
        for (auto& s : store.getSpecs())
            setReal (s.id, s.def);
        for (auto& kv : p.values)
            setReal (kv.first, kv.second);
    }

    PresetDef capture (const juce::String& name, const juce::String& category) const
    {
        PresetDef p; p.name = name; p.category = category; p.factory = false;
        for (auto& s : store.getSpecs())
            if (auto* raw = apvts.getRawParameterValue (s.id))
            {
                const float v = raw->load();
                if (std::abs (v - s.def) > 1.0e-5f) p.values.emplace_back (s.id, v);
            }
        return p;
    }

    bool saveUser (const juce::String& name, const juce::String& category = "User") const
    {
        auto dir = userFolder();
        if (! dir.createDirectory().wasOk()) return false;
        const auto file = dir.getChildFile (juce::File::createLegalFileName (name) + PresetIO::extension());
        return PresetIO::saveToFile (capture (name, category), file);
    }

    bool deleteUser (const juce::String& name) const
    {
        return userFolder().getChildFile (juce::File::createLegalFileName (name) + PresetIO::extension()).deleteFile();
    }

    bool exportTo (const juce::File& dest, const juce::String& name) const
    {
        return PresetIO::saveToFile (capture (name, "User"), dest.withFileExtension (PresetIO::extension()));
    }

    // Imports a preset file into the user folder and returns it (name made unique if needed).
    bool importFrom (const juce::File& src, PresetDef& imported) const
    {
        if (! PresetIO::loadFromFile (src, imported)) return false;
        imported.factory = false;
        auto dir = userFolder();
        if (! dir.createDirectory().wasOk()) return false;
        auto target = dir.getChildFile (juce::File::createLegalFileName (imported.name) + PresetIO::extension());
        for (int i = 2; target.existsAsFile(); ++i)
            target = dir.getChildFile (juce::File::createLegalFileName (imported.name + " " + juce::String (i)) + PresetIO::extension());
        return PresetIO::saveToFile (imported, target);
    }

private:
    void setReal (const juce::String& id, float v)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    }

    juce::AudioProcessorValueTreeState& apvts;
    const ParamStore& store;
};
} // namespace bvrco
