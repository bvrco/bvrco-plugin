#pragma once
#include "../Core/EffectModule.h"
#include "../Core/Divisions.h"

namespace bvrco
{
// REVERSE
// Real-time reverse using two overlapped read heads (50% offset, sin^2 windows that sum to 1).
// For a head at phase p inside a chunk of length L, the read delay is 2p+1 samples, which plays
// the previous chunk backwards at exactly -1x speed (the reverse chunk is therefore one chunk
// "late", which is inherent to any real-time reverse; latency reported to host is 0 because the
// effect is a creative time-warp, not a delay compensation target).
// Length: free (ms) or tempo-synced; in sync mode the head phase is derived from the host PPQ,
// so the effect follows tempo changes, loops and transport jumps.
// "Portion" limits reversal to the first part of each chunk (dry for the rest).
class ReverseModule final : public EffectModule
{
public:
    juce::String getId() const override   { return "rv"; }
    juce::String getName() const override { return "REVERSE"; }

    void declareParameters (std::vector<ParamSpec>& o) const override
    {
        o.push_back (ParamSpec::Bool ("rv_on", "Reverse On", false));
        o.push_back (ParamSpec::Float ("rv_mix", "Reverse Mix", 0.0f, 1.0f, 1.0f));
        o.push_back (ParamSpec::Bool ("rv_sync", "Reverse Sync", true));
        o.push_back (ParamSpec::Choice ("rv_div", "Reverse Length (sync)", Div::labels(), Div::kIdx8th));
        o.push_back (ParamSpec::Float ("rv_time", "Reverse Buffer", 20.0f, 2000.0f, 400.0f, "ms", 300.0f));
        o.push_back (ParamSpec::Float ("rv_part", "Reverse Portion", 0.05f, 1.0f, 1.0f));
    }

    void bind (const ParamStore& s) override
    {
        on.bind (s, "rv_on"); mix.bind (s, "rv_mix"); sync.bind (s, "rv_sync");
        div.bind (s, "rv_div"); timeMs.bind (s, "rv_time"); part.bind (s, "rv_part");
    }

    void prepare (double sr, int nCh) override
    {
        sampleRate = sr; numCh = juce::jmin (nCh, kMaxCh);
        maxLen = (int) (sr * 2.0);
        size = dsp::nextPow2 (2 * maxLen + 16);
        mask = size - 1;
        ring.setSize (numCh, size);
        coefPart = dsp::onePoleCoef (sr, 1.5);
        coefMix  = dsp::onePoleCoef (sr, 4.0);
        reset();
    }

    void reset() override
    {
        ring.clear();
        wp = 0;
        for (auto& h : head) { h.len = 0; h.pos = 0; h.lastCycle = std::numeric_limits<int64_t>::min(); }
        initialised = false;
        partSm = 1.0f; mixSm = 0.0f;
    }

    void process (juce::AudioBuffer<float>& buf, const BlockContext& ctx, const LaneView& lane) override
    {
        const int n = buf.getNumSamples();
        const int nCh = juce::jmin (numCh, buf.getNumChannels());
        const bool enabled = on.on();
        const bool isSync = sync.on();
        const float mixT = mix.get (ctx.mod);
        const float partT = part.get (ctx.mod);
        const double beats = Div::beats (div.choice());
        int targetLen = isSync ? (int) (beats * ctx.samplesPerBeat()) : (int) ((double) timeMs.raw() * 0.001 * sampleRate);
        targetLen = juce::jlimit (64, maxLen, targetLen);

        if (! initialised)
        {
            head[0].len = head[1].len = targetLen;
            head[0].pos = 0; head[1].pos = targetLen / 2;
            initialised = true;
        }

        for (int i = 0; i < n; ++i)
        {
            // write
            wp = (wp + 1) & mask;
            for (int c = 0; c < nCh; ++c) ring.setSample (c, wp, buf.getSample (c, i));

            // advance / derive head phases
            if (isSync)
            {
                const double cyc0 = ctx.ppqAt (i) / (double) std::max (1e-6, beats);
                for (int k = 0; k < 2; ++k)
                {
                    const double cyc = cyc0 + 0.5 * k;
                    const auto cycIdx = (int64_t) std::floor (cyc);
                    if (cycIdx != head[k].lastCycle) { head[k].lastCycle = cycIdx; head[k].len = targetLen; }
                    head[k].pos = juce::jlimit (0, head[k].len - 1, (int) ((cyc - (double) cycIdx) * (double) head[k].len));
                }
            }
            else
            {
                for (auto& h : head)
                {
                    if (++h.pos >= h.len) { h.pos = 0; h.len = targetLen; }
                }
            }

            // part gate (follows head 0 phase)
            const float frac0 = (float) head[0].pos / (float) std::max (1, head[0].len);
            partSm += coefPart * ((frac0 < partT ? 1.0f : 0.0f) - partSm);
            mixSm  += coefMix * ((enabled ? mixT : 0.0f) - mixSm);

            const float wet = mixSm * partSm * lane.gate[i];

            float w[2];
            int d[2];
            for (int k = 0; k < 2; ++k)
            {
                const float ph = (float) head[k].pos / (float) head[k].len;
                w[k] = 0.5f * (1.0f - std::cos (2.0f * (float) dsp::kPi * ph));
                d[k] = 2 * head[k].pos + 1;
            }

            for (int c = 0; c < nCh; ++c)
            {
                const float* r = ring.getReadPointer (c);
                const float rev = r[(wp - d[0]) & mask] * w[0] + r[(wp - d[1]) & mask] * w[1];
                const float dry = buf.getSample (c, i);
                buf.setSample (c, i, dry + (rev - dry) * wet);
            }
        }
    }

private:
    struct Head { int len = 0, pos = 0; int64_t lastCycle = 0; };
    ParamRef on, mix, sync, div, timeMs, part;
    juce::AudioBuffer<float> ring;
    Head head[2];
    double sampleRate = 44100.0;
    int numCh = 2, maxLen = 0, size = 0, mask = 0, wp = 0;
    bool initialised = false;
    float partSm = 1.0f, mixSm = 0.0f, coefPart = 0.01f, coefMix = 0.01f;
};
} // namespace bvrco
