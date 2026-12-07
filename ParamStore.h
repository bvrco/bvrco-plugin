#pragma once
// ---------------------------------------------------------------------------
// ParamStore: single source of truth for every parameter of the plugin.
//
//  * ParamSpec describes a parameter once.
//  * The plugin layer turns the specs into JUCE AudioProcessorValueTreeState
//    parameters (host automation, state save/restore).
//  * The DSP layer reads values from ParamStore (audio thread only), which keeps
//    the whole DSP engine free of GUI dependencies and unit-testable headless.
// ---------------------------------------------------------------------------
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

namespace bvrco
{
enum class PType { Float, Choice, Bool };

struct ParamSpec
{
    juce::String id, name, unit, group;
    PType type = PType::Float;
    float min = 0.0f, max = 1.0f, def = 0.0f, centre = 0.0f, step = 0.0f;
    juce::StringArray choices;

    static ParamSpec Float (const juce::String& id, const juce::String& name, float mn, float mx, float def,
                            const juce::String& unit = {}, float centre = 0.0f, float step = 0.0f)
    {
        ParamSpec s; s.id = id; s.name = name; s.type = PType::Float; s.min = mn; s.max = mx; s.def = def;
        s.unit = unit; s.centre = centre; s.step = step; return s;
    }
    static ParamSpec Choice (const juce::String& id, const juce::String& name, const juce::StringArray& ch, int def = 0)
    {
        ParamSpec s; s.id = id; s.name = name; s.type = PType::Choice; s.choices = ch;
        s.min = 0.0f; s.max = (float) (ch.size() - 1); s.def = (float) def; s.step = 1.0f; return s;
    }
    static ParamSpec Bool (const juce::String& id, const juce::String& name, bool def = false)
    {
        ParamSpec s; s.id = id; s.name = name; s.type = PType::Bool; s.min = 0.0f; s.max = 1.0f;
        s.def = def ? 1.0f : 0.0f; s.step = 1.0f; return s;
    }

    juce::NormalisableRange<float> makeRange() const
    {
        if (type != PType::Float)
            return { min, max, 1.0f };
        juce::NormalisableRange<float> r (min, max, step);
        if (centre > min && centre < max)
            r.setSkewForCentre (centre);
        return r;
    }
};

class ParamStore
{
public:
    void build (std::vector<ParamSpec> s)
    {
        specs = std::move (s);
        values.assign (specs.size(), 0.0f);
        ranges.clear();
        index.clear();
        for (size_t i = 0; i < specs.size(); ++i)
        {
            jassert (index.find (specs[i].id.toStdString()) == index.end()); // duplicate id
            values[i] = specs[i].def;
            ranges.push_back (specs[i].makeRange());
            index[specs[i].id.toStdString()] = (int) i;
        }
    }

    int size() const noexcept { return (int) specs.size(); }
    int indexOf (const juce::String& id) const
    {
        auto it = index.find (id.toStdString());
        return it == index.end() ? -1 : it->second;
    }

    float get (int i) const noexcept        { return values[(size_t) i]; }
    void set (int i, float v) noexcept      { values[(size_t) i] = v; }
    bool setByName (const juce::String& id, float v)
    {
        const int i = indexOf (id);
        if (i < 0) return false;
        values[(size_t) i] = juce::jlimit (specs[(size_t) i].min, specs[(size_t) i].max, v);
        return true;
    }
    float getByName (const juce::String& id) const { const int i = indexOf (id); return i < 0 ? 0.0f : values[(size_t) i]; }

    const ParamSpec& spec (int i) const { return specs[(size_t) i]; }
    const juce::NormalisableRange<float>& range (int i) const { return ranges[(size_t) i]; }
    const std::vector<ParamSpec>& getSpecs() const { return specs; }

private:
    std::vector<ParamSpec> specs;
    std::vector<float> values;
    std::vector<juce::NormalisableRange<float>> ranges;
    std::unordered_map<std::string, int> index;
};

} // namespace bvrco
