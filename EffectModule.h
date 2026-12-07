#pragma once
#include "BlockContext.h"
#include "ParamStore.h"
#include <cmath>

namespace bvrco
{
// ---------------------------------------------------------------------------
// Modulation destinations. A destination is any module parameter that the
// modulation matrix may move. Index 0 is "None".
// To make a new parameter modulatable, append one line here.
// ---------------------------------------------------------------------------
struct ModDest { const char* id; const char* label; };

inline const std::vector<ModDest>& modDestinations()
{
    static const std::vector<ModDest> d {
        { "",             "None" },
        { "fl_cutoff",    "Filter Cutoff" },
        { "fl_res",       "Filter Resonance" },
        { "fl_mix",       "Filter Mix" },
        { "gl_prob",      "Glitch Probability" },
        { "gl_mix",       "Glitch Mix" },
        { "gl_crush_mix", "Glitch Crush Mix" },
        { "rv_mix",       "Reverse Mix" },
        { "rv_part",      "Reverse Portion" },
        { "ts_mix",       "Tape Stop Mix" },
        { "ts_wow",       "Tape Wow" },
        { "mix",          "Master Mix" },
    };
    return d;
}

inline int modDestIndexOf (const juce::String& id)
{
    const auto& d = modDestinations();
    for (size_t i = 1; i < d.size(); ++i)
        if (id == d[i].id) return (int) i;
    return -1;
}

// Read-only handle to a parameter, with optional modulation offset applied in
// normalised space (so a +0.25 offset on a log-skewed cutoff moves it musically).
struct ParamRef
{
    const ParamStore* store = nullptr;
    int idx = -1;
    int modIdx = -1;

    void bind (const ParamStore& s, const juce::String& id)
    {
        store = &s;
        idx = s.indexOf (id);
        jassert (idx >= 0);
        modIdx = modDestIndexOf (id);
    }
    float raw() const noexcept { return store->get (idx); }
    bool  on()  const noexcept { return store->get (idx) > 0.5f; }
    int   choice() const noexcept { return (int) (store->get (idx) + 0.5f); }
    float get (const float* mod) const noexcept
    {
        float v = store->get (idx);
        if (modIdx > 0 && mod != nullptr && mod[modIdx] != 0.0f)
        {
            const auto& r = store->range (idx);
            v = r.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, r.convertTo0to1 (v) + mod[modIdx]));
        }
        return v;
    }
};

// ---------------------------------------------------------------------------
// Every effect is an EffectModule: own parameters, own DSP state, own sync.
// Adding a new effect = write a class implementing this + register it in
// Engine.cpp (one line) + (optionally) a UI panel. Nothing else changes.
// ---------------------------------------------------------------------------
class EffectModule
{
public:
    virtual ~EffectModule() = default;

    virtual juce::String getId() const = 0;     // short prefix used in parameter ids, e.g. "rv"
    virtual juce::String getName() const = 0;   // display name

    virtual void declareParameters (std::vector<ParamSpec>& out) const = 0;
    virtual void bind (const ParamStore& store) = 0;

    virtual void prepare (double sampleRate, int numChannels) = 0;
    virtual void reset() = 0;
    virtual void process (juce::AudioBuffer<float>& chunk, const BlockContext& ctx, const LaneView& lane) = 0;

    virtual int getLatencySamples() const { return 0; }
};

// --- small DSP helpers shared by the modules --------------------------------
namespace dsp
{
    constexpr double kPi = 3.14159265358979323846;

    inline int nextPow2 (int v) { int p = 1; while (p < v) p <<= 1; return p; }
    inline float smoothstep (float x) { x = juce::jlimit (0.0f, 1.0f, x); return x * x * (3.0f - 2.0f * x); }
    inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
    inline float onePoleCoef (double sr, double ms) { return (float) (1.0 - std::exp (-1.0 / (0.001 * ms * sr))); }

    // Deterministic hash -> [0,1). Used for probability decisions so renders are repeatable.
    inline float hash01 (uint64_t x, uint64_t salt = 0)
    {
        x += salt * 0x9E3779B97F4A7C15ULL + 0x632BE59BD9B4E019ULL;
        x ^= x >> 33; x *= 0xff51afd7ed558ccdULL;
        x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL;
        x ^= x >> 33;
        return (float) (x >> 40) * (1.0f / 16777216.0f);
    }

    // Catmull-Rom / Hermite 4-point interpolation.
    inline float hermite (float xm1, float x0, float x1, float x2, float t)
    {
        const float c = (x1 - xm1) * 0.5f;
        const float v = x0 - x1;
        const float w = c + v;
        const float a = w + v + (x2 - x0) * 0.5f;
        const float b = w + a;
        return ((a * t - b) * t + c) * t + x0;
    }

    // LFO shapes shared by modulation + filter sweep. phase in [0,1)
    inline float lfoShape (int shape, double phase, float sh)
    {
        const float p = (float) (phase - std::floor (phase));
        switch (shape)
        {
            case 0:  return std::sin (2.0f * (float) kPi * p);                 // sine
            case 1:  return 1.0f - 4.0f * std::abs (p - 0.5f);                 // triangle
            case 2:  return 2.0f * p - 1.0f;                                   // saw up
            case 3:  return 1.0f - 2.0f * p;                                   // saw down
            case 4:  return p < 0.5f ? 1.0f : -1.0f;                           // square
            default: return sh;                                                // sample & hold value
        }
    }
    inline juce::StringArray lfoShapeNames() { return { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H" }; }
} // namespace dsp
} // namespace bvrco
