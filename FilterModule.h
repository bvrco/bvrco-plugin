#pragma once
#include "../Core/EffectModule.h"
#include "../Core/Divisions.h"

namespace bvrco
{
// FILTER
// Types: Low Pass, High Pass, Band Pass, Notch (zero-delay-feedback state variable filter, 12 or
// 24 dB/oct), Comb (feedback comb tuned to the cutoff), Formant (3 band-pass formants morphing
// between A-E-I-O-U; cutoff shifts the formant frequencies).
// Built-in sweep LFO: free (Hz) or tempo-synced to the host PPQ, 6 shapes, depth in octaves.
// Cutoff / resonance are smoothed per sample, so automation and modulation never zipper.
class FilterModule final : public EffectModule
{
public:
    juce::String getId() const override   { return "fl"; }
    juce::String getName() const override { return "FILTER"; }

    void declareParameters (std::vector<ParamSpec>& o) const override
    {
        o.push_back (ParamSpec::Bool ("fl_on", "Filter On", false));
        o.push_back (ParamSpec::Float ("fl_mix", "Filter Mix", 0.0f, 1.0f, 1.0f));
        o.push_back (ParamSpec::Choice ("fl_type", "Filter Type", { "Low Pass", "High Pass", "Band Pass", "Notch", "Comb", "Formant" }, 0));
        o.push_back (ParamSpec::Choice ("fl_slope", "Filter Slope", { "12 dB", "24 dB" }, 0));
        o.push_back (ParamSpec::Float ("fl_cutoff", "Filter Cutoff", 20.0f, 20000.0f, 1200.0f, "Hz", 1000.0f));
        o.push_back (ParamSpec::Float ("fl_res", "Filter Resonance", 0.0f, 1.0f, 0.3f));
        o.push_back (ParamSpec::Float ("fl_drive", "Filter Drive", 0.0f, 1.0f, 0.0f));
        o.push_back (ParamSpec::Float ("fl_vowel", "Formant Vowel", 0.0f, 4.0f, 0.0f));
        o.push_back (ParamSpec::Choice ("fl_lfo_shape", "Sweep Shape", dsp::lfoShapeNames(), 0));
        o.push_back (ParamSpec::Bool ("fl_lfo_sync", "Sweep Sync", true));
        o.push_back (ParamSpec::Choice ("fl_lfo_div", "Sweep Rate (sync)", Div::labels(), Div::kIdx4th));
        o.push_back (ParamSpec::Float ("fl_lfo_rate", "Sweep Rate", 0.02f, 20.0f, 0.5f, "Hz", 1.5f));
        o.push_back (ParamSpec::Float ("fl_lfo_depth", "Sweep Depth", 0.0f, 1.0f, 0.0f));
    }

    void bind (const ParamStore& s) override
    {
        on.bind (s, "fl_on"); mix.bind (s, "fl_mix"); type.bind (s, "fl_type"); slope.bind (s, "fl_slope");
        cutoff.bind (s, "fl_cutoff"); res.bind (s, "fl_res"); drive.bind (s, "fl_drive"); vowel.bind (s, "fl_vowel");
        lShape.bind (s, "fl_lfo_shape"); lSync.bind (s, "fl_lfo_sync"); lDiv.bind (s, "fl_lfo_div");
        lRate.bind (s, "fl_lfo_rate"); lDepth.bind (s, "fl_lfo_depth");
    }

    void prepare (double sr, int nCh) override
    {
        sampleRate = sr; numCh = juce::jmin (nCh, kMaxCh);
        combSize = dsp::nextPow2 ((int) (sr / 20.0) + 8);
        combMask = combSize - 1;
        comb.setSize (numCh, combSize);
        cutSm.reset (sr, 0.012); resSm.reset (sr, 0.012); mixSm.reset (sr, 0.008); vowelSm.reset (sr, 0.03);
        lfoCoef = dsp::onePoleCoef (sr, 1.0);
        reset();
    }

    void reset() override
    {
        comb.clear(); combWp = 0;
        for (auto& c : ch) c = {};
        cutSm.setCurrentAndTargetValue (cutoff.store ? cutoff.raw() : 1200.0f);
        resSm.setCurrentAndTargetValue (0.3f);
        mixSm.setCurrentAndTargetValue (0.0f);
        vowelSm.setCurrentAndTargetValue (0.0f);
        lfoFree = 0.0; lfoSm = 0.0f; lfoSh = 0.0f; lastCycle = std::numeric_limits<int64_t>::min(); combDamp[0] = combDamp[1] = 0.0f;
        for (auto& d : combDamp) d = 0.0f;
        formantCounter = 0;
    }

    void process (juce::AudioBuffer<float>& buf, const BlockContext& ctx, const LaneView& lane) override
    {
        const int n = buf.getNumSamples();
        const int nCh = juce::jmin (numCh, buf.getNumChannels());
        const bool enabled = on.on();
        const int ty = type.choice();
        const bool s24 = slope.choice() == 1;

        cutSm.setTargetValue (juce::jlimit (20.0f, 20000.0f, cutoff.get (ctx.mod)));
        resSm.setTargetValue (juce::jlimit (0.0f, 1.0f, res.get (ctx.mod)));
        mixSm.setTargetValue (enabled ? mix.get (ctx.mod) : 0.0f);
        vowelSm.setTargetValue (vowel.raw());
        const float drv = drive.raw();
        const float driveGain = 1.0f + drv * 5.0f, driveComp = 1.0f / (1.0f + drv * 1.2f);
        const float depthOct = lDepth.raw() * 5.0f;
        const bool lfoSync = lSync.on();
        const double lfoBeats = Div::beats (lDiv.choice());
        const int shape = lShape.choice();
        const double lfoInc = (double) lRate.raw() / sampleRate;
        const float maxFc = (float) (0.45 * sampleRate);

        for (int i = 0; i < n; ++i)
        {
            // sweep LFO
            double ph;
            if (lfoSync) ph = ctx.ppqAt (i) / lfoBeats;
            else { lfoFree += lfoInc; lfoFree -= std::floor (lfoFree); ph = lfoFree; }
            const auto cyc = (int64_t) std::floor (ph);
            if (cyc != lastCycle) { lastCycle = cyc; lfoSh = dsp::hash01 ((uint64_t) cyc, 5) * 2.0f - 1.0f; }
            const float l = dsp::lfoShape (shape, ph, lfoSh);
            lfoSm += lfoCoef * (l - lfoSm);

            float fc = cutSm.getNextValue();
            if (depthOct > 0.0f) fc *= std::exp2 (depthOct * lfoSm);
            fc = juce::jlimit (20.0f, maxFc, fc);
            const float rs = resSm.getNextValue();
            const float mixA = mixSm.getNextValue() * lane.gate[i];
            const float vw = vowelSm.getNextValue();

            if (ty <= 3)
            {
                // Q: 0.55 .. ~20
                const float q = 0.55f * std::pow (36.0f, rs);
                float k = 1.0f / q;
                const float g = std::tan ((float) dsp::kPi * fc / (float) sampleRate);
                if (s24) k = std::sqrt (k) * 0.9f;
                const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
                for (int c = 0; c < nCh; ++c)
                {
                    const float dry = buf.getSample (c, i);
                    float x = drv > 0.0f ? std::tanh (dry * driveGain) * driveComp : dry;
                    x = svf (ch[c].s[0], x, a1, a2, a3, k, ty);
                    if (s24) x = svf (ch[c].s[1], x, a1, a2, a3, k, ty);
                    buf.setSample (c, i, dry + (x - dry) * mixA);
                }
            }
            else if (ty == 4)
            {   // feedback comb tuned to cutoff
                const float dly = juce::jlimit (2.0f, (float) (combSize - 4), (float) sampleRate / fc);
                const float fb = rs * 0.96f;
                const float rpos = (float) combWp - dly;
                const int i0 = (int) std::floor (rpos);
                const float fr = rpos - (float) i0;
                for (int c = 0; c < nCh; ++c)
                {
                    float* cb = comb.getWritePointer (c);
                    const float dry = buf.getSample (c, i);
                    float x = drv > 0.0f ? std::tanh (dry * driveGain) * driveComp : dry;
                    const float d = cb[i0 & combMask] * (1.0f - fr) + cb[(i0 + 1) & combMask] * fr;
                    combDamp[c & 1] += 0.55f * (d - combDamp[c & 1]);
                    const float y = x + fb * combDamp[c & 1];
                    cb[combWp & combMask] = std::tanh (y);
                    buf.setSample (c, i, dry + (y * (1.0f - 0.5f * fb) - dry) * mixA);
                }
                combWp = (combWp + 1) & combMask;
            }
            else
            {   // formant: update coefficients every 16 samples
                if ((formantCounter++ & 15) == 0) updateFormants (vw, fc, rs);
                for (int c = 0; c < nCh; ++c)
                {
                    const float dry = buf.getSample (c, i);
                    float x = drv > 0.0f ? std::tanh (dry * driveGain) * driveComp : dry;
                    float y = 0.0f;
                    for (int f = 0; f < 3; ++f)
                        y += fGain[f] * svf (ch[c].fs[f], x, fA1[f], fA2[f], fA3[f], fK[f], 2);
                    buf.setSample (c, i, dry + (y * 1.6f - dry) * mixA);
                }
            }
        }
    }

private:
    struct Chan { float s[2][2] {}; float fs[3][2] {}; };

    // Andrew Simper TPT SVF. type: 0 LP, 1 HP, 2 BP (unity peak), 3 Notch
    static inline float svf (float (&st)[2], float x, float a1, float a2, float a3, float k, int type) noexcept
    {
        const float v3 = x - st[1];
        const float v1 = a1 * st[0] + a2 * v3;
        const float v2 = st[1] + a2 * st[0] + a3 * v3;
        st[0] = 2.0f * v1 - st[0];
        st[1] = 2.0f * v2 - st[1];
        switch (type)
        {
            case 0:  return v2;
            case 1:  return x - k * v1 - v2;
            case 2:  return k * v1;
            default: return x - k * v1;
        }
    }

    void updateFormants (float vw, float fc, float rs)
    {
        static const float F[5][3] = { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 1700, 2700 },
                                       { 450, 800, 2830 },  { 325, 700, 2530 } };
        static const float G[3] = { 1.0f, 0.6f, 0.35f };
        const float v = juce::jlimit (0.0f, 3.9999f, vw);
        const int a = (int) v; const float fr = v - (float) a;
        const float shift = std::exp2 (juce::jlimit (-1.0f, 1.0f, std::log2 (fc / 1000.0f)));
        const float q = 4.0f + 14.0f * rs;
        for (int f = 0; f < 3; ++f)
        {
            const float hz = juce::jlimit (60.0f, (float) (0.45 * sampleRate), (F[a][f] + (F[a + 1][f] - F[a][f]) * fr) * shift);
            const float g = std::tan ((float) dsp::kPi * hz / (float) sampleRate);
            fK[f] = 1.0f / q;
            fA1[f] = 1.0f / (1.0f + g * (g + fK[f])); fA2[f] = g * fA1[f]; fA3[f] = g * fA2[f];
            fGain[f] = G[f];
        }
    }

    ParamRef on, mix, type, slope, cutoff, res, drive, vowel, lShape, lSync, lDiv, lRate, lDepth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutSm;
    juce::SmoothedValue<float> resSm, mixSm, vowelSm;
    Chan ch[kMaxCh];
    juce::AudioBuffer<float> comb;
    float combDamp[2] { 0, 0 };
    float fA1[3] {}, fA2[3] {}, fA3[3] {}, fK[3] { 0.2f, 0.2f, 0.2f }, fGain[3] { 1, 0.6f, 0.35f };
    double sampleRate = 44100.0, lfoFree = 0.0;
    int numCh = 2, combSize = 0, combMask = 0, combWp = 0, formantCounter = 0;
    int64_t lastCycle = 0;
    float lfoSm = 0.0f, lfoSh = 0.0f, lfoCoef = 0.01f;
};
} // namespace bvrco
