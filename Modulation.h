#pragma once
#include "EffectModule.h"
#include "Divisions.h"
#include <atomic>
#include <vector>

namespace bvrco
{
// Modulation engine: 2 LFOs, envelope follower, random (S&H with glide), 8-step modulator,
// and a 6-slot matrix (source -> destination, bipolar depth). All sources can be
// tempo-synced. Output is a per-destination offset in *normalised* parameter units,
// refreshed once per control chunk (kChunk samples).
class ModulationEngine
{
public:
    static constexpr int kSlots = 6;
    static constexpr int kStepVals = 8;
    enum Source { None = 0, Lfo1, Lfo2, Env, Random, Step, kNumSources };

    static juce::StringArray sourceNames() { return { "None", "LFO 1", "LFO 2", "Envelope", "Random", "Step Mod" }; }

    void declareParameters (std::vector<ParamSpec>& out) const
    {
        for (int k = 1; k <= 2; ++k)
        {
            const juce::String p = "mod_lfo" + juce::String (k) + "_";
            out.push_back (ParamSpec::Choice (p + "shape", "LFO " + juce::String (k) + " Shape", dsp::lfoShapeNames(), 0));
            out.push_back (ParamSpec::Bool (p + "sync", "LFO " + juce::String (k) + " Sync", true));
            out.push_back (ParamSpec::Choice (p + "div", "LFO " + juce::String (k) + " Rate (sync)", Div::labels(), Div::kIdx4th));
            out.push_back (ParamSpec::Float (p + "rate", "LFO " + juce::String (k) + " Rate", 0.02f, 20.0f, 1.0f, "Hz", 1.5f));
            out.push_back (ParamSpec::Float (p + "phase", "LFO " + juce::String (k) + " Phase", 0.0f, 1.0f, 0.0f));
        }
        out.push_back (ParamSpec::Float ("mod_env_attack", "Env Attack", 0.5f, 200.0f, 5.0f, "ms", 20.0f));
        out.push_back (ParamSpec::Float ("mod_env_release", "Env Release", 5.0f, 1500.0f, 120.0f, "ms", 150.0f));
        out.push_back (ParamSpec::Float ("mod_env_gain", "Env Gain", 0.5f, 8.0f, 2.0f, "x", 2.0f));
        out.push_back (ParamSpec::Choice ("mod_rnd_div", "Random Rate", Div::labels(), Div::kIdx8th));
        out.push_back (ParamSpec::Float ("mod_rnd_glide", "Random Glide", 0.0f, 1.0f, 0.3f));
        out.push_back (ParamSpec::Choice ("mod_step_div", "Step Mod Rate", Div::labels(), Div::kIdx8th));
        for (int i = 1; i <= kStepVals; ++i)
            out.push_back (ParamSpec::Float ("mod_step_" + juce::String (i), "Step Mod " + juce::String (i), -1.0f, 1.0f, 0.0f));
        for (int s = 1; s <= kSlots; ++s)
        {
            const juce::String p = "mod_s" + juce::String (s) + "_";
            juce::StringArray dn;
            for (auto& d : modDestinations()) dn.add (d.label);
            out.push_back (ParamSpec::Choice (p + "src", "Mod " + juce::String (s) + " Source", sourceNames(), 0));
            out.push_back (ParamSpec::Choice (p + "dst", "Mod " + juce::String (s) + " Destination", dn, 0));
            out.push_back (ParamSpec::Float (p + "depth", "Mod " + juce::String (s) + " Depth", -1.0f, 1.0f, 0.0f));
        }
    }

    void bind (const ParamStore& st)
    {
        for (int k = 0; k < 2; ++k)
        {
            const juce::String p = "mod_lfo" + juce::String (k + 1) + "_";
            lfo[k].shape.bind (st, p + "shape"); lfo[k].sync.bind (st, p + "sync");
            lfo[k].div.bind (st, p + "div");     lfo[k].rate.bind (st, p + "rate");
            lfo[k].phaseP.bind (st, p + "phase");
        }
        envAttack.bind (st, "mod_env_attack"); envRelease.bind (st, "mod_env_release"); envGain.bind (st, "mod_env_gain");
        rndDiv.bind (st, "mod_rnd_div"); rndGlide.bind (st, "mod_rnd_glide");
        stepDiv.bind (st, "mod_step_div");
        for (int i = 0; i < kStepVals; ++i) stepVal[(size_t) i].bind (st, "mod_step_" + juce::String (i + 1));
        for (int s = 0; s < kSlots; ++s)
        {
            const juce::String p = "mod_s" + juce::String (s + 1) + "_";
            slot[(size_t) s].src.bind (st, p + "src");
            slot[(size_t) s].dst.bind (st, p + "dst");
            slot[(size_t) s].depth.bind (st, p + "depth");
        }
        offsets.assign (modDestinations().size(), 0.0f);
    }

    void prepare (double sr) { sampleRate = sr; reset(); }
    void reset()
    {
        for (auto& l : lfo) l.freePhase = 0.0;
        env = 0.0f; rndCur = 0.0f; rndTarget = 0.0f; lastRndCell = std::numeric_limits<int64_t>::min();
        std::fill (offsets.begin(), offsets.end(), 0.0f);
        for (auto& v : uiValue) v.store (0.0f);
    }

    // inputPeak = max |x| across channels over the chunk (pre-effects).
    const float* update (const BlockContext& ctx, int n, float inputPeak)
    {
        const double chunkSec = (double) n / sampleRate;
        float v[kNumSources] {};

        for (int k = 0; k < 2; ++k)
        {
            auto& l = lfo[k];
            const int shape = l.shape.choice();
            double phase;
            if (l.sync.on())
                phase = ctx.ppqStart / Div::beats (l.div.choice());
            else
            {
                l.freePhase += (double) l.rate.raw() * chunkSec;
                l.freePhase -= std::floor (l.freePhase);
                phase = l.freePhase;
            }
            phase += (double) l.phaseP.raw();
            const float sh = dsp::hash01 ((uint64_t) (int64_t) std::floor (phase) + 77u * (uint64_t) (k + 1)) * 2.0f - 1.0f;
            v[Lfo1 + k] = dsp::lfoShape (shape, phase, sh);
        }

        {   // envelope follower
            const float target = juce::jlimit (0.0f, 1.0f, inputPeak * envGain.raw());
            const double ms = target > env ? (double) envAttack.raw() : (double) envRelease.raw();
            const float a = 1.0f - (float) std::exp (-chunkSec / (0.001 * ms));
            env += a * (target - env);
            v[Env] = env;
        }
        {   // random S&H with glide
            const int64_t cell = (int64_t) std::floor (ctx.ppqStart / Div::beats (rndDiv.choice()));
            if (cell != lastRndCell)
            {
                lastRndCell = cell;
                rndTarget = dsp::hash01 ((uint64_t) cell, 991) * 2.0f - 1.0f;
            }
            const float glide = rndGlide.raw();
            const float a = glide <= 0.001f ? 1.0f : 1.0f - (float) std::exp (-chunkSec / (0.002 + 0.4 * (double) glide));
            rndCur += a * (rndTarget - rndCur);
            v[Random] = rndCur;
        }
        {   // step modulator
            const int64_t cell = (int64_t) std::floor (ctx.ppqStart / Div::beats (stepDiv.choice()));
            v[Step] = stepVal[(size_t) (((cell % kStepVals) + kStepVals) % kStepVals)].raw();
        }

        for (int i = 1; i < kNumSources; ++i) uiValue[(size_t) i].store (v[i], std::memory_order_relaxed);

        std::fill (offsets.begin(), offsets.end(), 0.0f);
        for (auto& s : slot)
        {
            const int src = s.src.choice(), dst = s.dst.choice();
            if (src <= 0 || dst <= 0 || dst >= (int) offsets.size()) continue;
            offsets[(size_t) dst] += v[src] * s.depth.raw();
        }
        return offsets.data();
    }

    float getSourceValueForUI (int src) const { return uiValue[(size_t) src].load (std::memory_order_relaxed); }

private:
    struct LfoP { ParamRef shape, sync, div, rate, phaseP; double freePhase = 0.0; };
    struct Slot { ParamRef src, dst, depth; };
    std::array<LfoP, 2> lfo;
    std::array<Slot, kSlots> slot;
    std::array<ParamRef, kStepVals> stepVal;
    ParamRef envAttack, envRelease, envGain, rndDiv, rndGlide, stepDiv;
    std::vector<float> offsets;
    std::array<std::atomic<float>, kNumSources> uiValue {};
    double sampleRate = 44100.0;
    float env = 0.0f, rndCur = 0.0f, rndTarget = 0.0f;
    int64_t lastRndCell = 0;
};
} // namespace bvrco
