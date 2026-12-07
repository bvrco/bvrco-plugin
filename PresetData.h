#pragma once
// Preset data model + XML (de)serialisation. GUI-free so it can be unit-tested.
#include <juce_core/juce_core.h>
#include <utility>
#include <vector>

namespace bvrco
{
struct PresetDef
{
    juce::String name, category;
    std::vector<std::pair<juce::String, float>> values;   // parameter id -> real (non-normalised) value
    bool factory = true;
};

namespace PresetIO
{
    inline const char* extension() { return ".bvrcopreset"; }

    inline std::unique_ptr<juce::XmlElement> toXml (const PresetDef& p)
    {
        auto x = std::make_unique<juce::XmlElement> ("BVRCOPreset");
        x->setAttribute ("version", 1);
        x->setAttribute ("name", p.name);
        x->setAttribute ("category", p.category);
        for (auto& kv : p.values)
        {
            auto* e = x->createNewChildElement ("P");
            e->setAttribute ("id", kv.first);
            e->setAttribute ("v", (double) kv.second);
        }
        return x;
    }

    inline bool fromXml (const juce::XmlElement& x, PresetDef& out)
    {
        if (! x.hasTagName ("BVRCOPreset")) return false;
        out = {};
        out.name = x.getStringAttribute ("name", "Untitled");
        out.category = x.getStringAttribute ("category", "User");
        out.factory = false;
        for (auto* e : x.getChildWithTagNameIterator ("P"))
            out.values.emplace_back (e->getStringAttribute ("id"), (float) e->getDoubleAttribute ("v"));
        return ! out.values.empty();
    }

    inline bool saveToFile (const PresetDef& p, const juce::File& f)
    {
        auto x = toXml (p);
        return f.replaceWithText (x->toString());
    }

    inline bool loadFromFile (const juce::File& f, PresetDef& out)
    {
        if (auto x = juce::XmlDocument::parse (f))
            return fromXml (*x, out);
        return false;
    }
} // namespace PresetIO
} // namespace bvrco
