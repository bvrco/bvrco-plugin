#include "Engine.h"
#include "../Modules/FilterModule.h"
#include "../Modules/GlitchModule.h"
#include "../Modules/ReverseModule.h"
#include "../Modules/TapeStopModule.h"

namespace bvrco
{
Engine::Engine()
{
    // ---- module registration: ONE line per effect. Order = processing order. -------------------
    modules.push_back (std::make_unique<FilterModule>());
    modules.push_back (std::make_unique<GlitchModule>());
    modules.push_back (std::make_unique<ReverseModule>());
    modules.push_back (std::make_unique<TapeStopModule>());
    // ---------------------------------------------------------------------------------------------

    std::vector<ParamSpec> specs;
    specs.push_back (ParamSpec::Float ("in_gain", "Input Gain", -24.0f, 24.0f, 0.0f, "dB"));
    specs.push_back (ParamSpec::Float ("out_gain", "Output Gain", -24.0f, 24.0f, 0.0f, "dB"));
    specs.push_back (ParamSpec::Float ("mix", "Master Mix", 0.0f, 1.0f, 1.0f));
    specs.push_back (ParamSpec::Bool ("safe", "Output Safety", true));

    for (auto& m : modules) m->declareParameters (specs);
    const auto lanes = getLaneIds();
    seq.declareParameters (specs, lanes);
    mod.declareParameters (specs);
    store.build (std::move (specs));

    inGain.bind (store, "in_gain"); outGain.bind (store, "out_gain");
    masterMix.bind (store, "mix");  safe.bind (store, "safe");
    for (auto& m : modules) m->bind (store);
    seq.bind (store, lanes);
    mod.bind (store);
}

std::vector<juce::String> Engine::getLaneIds() const
{
    std::vector<juce::String> ids;
    for (auto& m : modules) ids.push_back (m->getId());
    return ids;
}

int Engine::getLatencySamples() const
{
    int l = 0;
    for (auto& m : modules) l += m->getLatencySamples();
    return l;
}

void Engine::prepare (double sr, int maxBlock, int nCh)
{
    sampleRate = sr;
    numCh = juce::jlimit (1, kMaxCh, nCh);
    dry.setSize (numCh, juce::jmax (maxBlock, kChunk));
    for (auto& m : modules) m->prepare (sr, numCh);
    seq.prepare (sr);
    mod.prepare (sr);
    inSm.reset (sr, 0.02); outSm.reset (sr, 0.02); mixSm.reset (sr, 0.02);
    scopeDecim = juce::jmax (1, (int) (sr * 0.012 / 8));   // ~ 40 ms window shown by the UI scope
    reset();
}

void Engine::reset()
{
    for (auto& m : modules) m->reset();
    seq.reset();
    mod.reset();
    inSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inGain.raw()));
    outSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outGain.raw()));
    mixSm.setCurrentAndTargetValue (masterMix.raw());
    freePpq = 0.0;
    inPeak.store (0.0f); outPeak.store (0.0f);
    for (auto& s : scope) s.store (0.0f);
}

static inline float softCeil (float x) noexcept
{
    // transparent below 0.9, smooth knee above it, never exceeds 1.0
    const float a = std::abs (x);
    if (a <= 0.9f) return x;
    const float s = 0.9f + 0.1f * std::tanh ((a - 0.9f) * 10.0f);
    return x < 0.0f ? -s : s;
}

void Engine::process (juce::AudioBuffer<float>& buffer, const Transport& tr)
{
    juce::ScopedNoDenormals noDenormals;

    const int total = buffer.getNumSamples();
    const int nCh = juce::jmin (numCh, buffer.getNumChannels());
    if (total == 0 || nCh == 0) return;
    if (total > dry.getNumSamples())
    {   // host delivered more than the maximum block size it promised: process in pieces (no allocation)
        const int cap = dry.getNumSamples();
        float* p[kMaxCh];
        for (int start = 0; start < total; start += cap)
        {
            const int n = juce::jmin (cap, total - start);
            for (int c = 0; c < nCh; ++c) p[c] = buffer.getWritePointer (c) + start;
            juce::AudioBuffer<float> piece (p, nCh, n);
            Transport t2 = tr;
            if (tr.playing && tr.hasPpq) t2.ppq = tr.ppq + (double) start * tr.bpm / (60.0 * sampleRate);
            process (piece, t2);
        }
        return;
    }

    const double bpm = tr.bpm > 1.0 ? tr.bpm : 120.0;
    const double ppqPerSample = bpm / (60.0 * sampleRate);
    double ppq = (tr.playing && tr.hasPpq) ? tr.ppq : freePpq;

    // input gain + dry copy + input peak
    inSm.setTargetValue (juce::Decibels::decibelsToGain (inGain.raw()));
    outSm.setTargetValue (juce::Decibels::decibelsToGain (outGain.raw()));
    float ip = 0.0f;
    for (int i = 0; i < total; ++i)
    {
        const float g = inSm.getNextValue();
        for (int c = 0; c < nCh; ++c)
        {
            const float v = buffer.getSample (c, i) * g;
            buffer.setSample (c, i, v);
            dry.setSample (c, i, v);
            ip = std::max (ip, std::abs (v));
        }
    }
    inPeak.store (std::max (ip, inPeak.load() * 0.92f), std::memory_order_relaxed);

    float* ptrs[kMaxCh];
    for (int start = 0; start < total; start += kChunk)
    {
        const int n = juce::jmin (kChunk, total - start);
        for (int c = 0; c < nCh; ++c) ptrs[c] = buffer.getWritePointer (c) + start;
        juce::AudioBuffer<float> chunk (ptrs, nCh, n);

        BlockContext ctx;
        ctx.sampleRate = sampleRate; ctx.bpm = bpm; ctx.ppqStart = ppq; ctx.ppqPerSample = ppqPerSample;
        ctx.numSamples = n; ctx.playing = tr.playing; ctx.seqEnabled = seq.isEnabled();

        float pk = 0.0f;
        for (int c = 0; c < nCh; ++c) pk = std::max (pk, chunk.getMagnitude (c, 0, n));

        ctx.mod = mod.update (ctx, n, pk);
        seq.process (ctx, n);

        for (size_t m = 0; m < modules.size(); ++m)
            modules[m]->process (chunk, ctx, seq.lane ((int) m));

        ppq += ppqPerSample * n;
    }
    freePpq = ppq;   // the free clock continues from wherever the timeline is

    // master mix (modulatable), output gain, safety
    mixSm.setTargetValue (masterMix.get (nullptr));
    const bool safeOn = safe.on();
    float op = 0.0f;
    for (int i = 0; i < total; ++i)
    {
        const float mx = mixSm.getNextValue();
        const float og = outSm.getNextValue();
        float mono = 0.0f;
        for (int c = 0; c < nCh; ++c)
        {
            const float w = buffer.getSample (c, i);
            float y = mx >= 0.99999f ? w : dry.getSample (c, i) + (w - dry.getSample (c, i)) * mx;   // bit-exact at 100 %
            y *= og;
            if (safeOn) y = softCeil (y);
            if (! std::isfinite (y)) y = 0.0f;
            buffer.setSample (c, i, y);
            op = std::max (op, std::abs (y));
            mono += y;
        }
        scopeAcc = std::abs (mono) > std::abs (scopeAcc) ? mono / (float) nCh : scopeAcc;
        if (++scopeCounter >= scopeDecim)
        {
            scopeCounter = 0;
            const int w = scopeWrite.load (std::memory_order_relaxed);
            scope[(size_t) w].store (scopeAcc, std::memory_order_relaxed);
            scopeWrite.store ((w + 1) % kScopeSize, std::memory_order_relaxed);
            scopeAcc = 0.0f;
        }
    }
    outPeak.store (std::max (op, outPeak.load() * 0.92f), std::memory_order_relaxed);
}
} // namespace bvrco
