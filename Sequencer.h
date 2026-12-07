#pragma once
#include "EffectModule.h"
#include "Divisions.h"
#include <atomic>
#include <vector>

namespace bvrco
{
// Graphical step sequencer: one lane per module. Each step has On / Probability / Level;
// each lane has a gate length (fraction of the step the effect stays engaged).
// Steps: 1, 2, 4, 8, 16. Division is selectable. Locked to the host PPQ (or the internal
// free-running clock when the host is stopped).
class StepSequencer
{
public:
    static constexpr int kMaxSteps = 16;
    static inline const int kStepCounts[5] = { 1, 2, 4, 8, 16 };

    void declareParameters (std::vector<ParamSpec>& out, const std::vector<juce::String>& laneIds) const
    {
        out.push_back (ParamSpec::Bool ("seq_enable", "Sequencer Enable", true));
        out.push_back (ParamSpec::Choice ("seq_steps", "Seq Steps", { "1", "2", "4", "8", "16" }, 4));
        out.push_back (ParamSpec::Choice ("seq_div", "Seq Division", Div::labels(), Div::kIdx16th));
        out.push_back (ParamSpec::Float ("seq_smooth", "Seq Smoothing", 0.2f, 20.0f, 3.0f, "ms", 3.0f));
        for (auto& l : laneIds)
        {
            out.push_back (ParamSpec::Float ("seq_" + l + "_len", "Seq " + l + " Gate Length", 0.05f, 1.0f, 1.0f));
            for (int s = 0; s < kMaxSteps; ++s)
            {
                const juce::String n = juce::String (s + 1);
                out.push_back (ParamSpec::Bool ("seq_" + l + "_s" + n, l + " Step " + n, true));
                out.push_back (ParamSpec::Float ("seq_" + l + "_p" + n, l + " Prob " + n, 0.0f, 1.0f, 1.0f));
                out.push_back (ParamSpec::Float ("seq_" + l + "_l" + n, l + " Level " + n, 0.0f, 1.0f, 1.0f));
            }
        }
    }

    void bind (const ParamStore& store, const std::vector<juce::String>& laneIds)
    {
        enable.bind (store, "seq_enable");
        stepsP.bind (store, "seq_steps");
        divP.bind (store, "seq_div");
        smoothP.bind (store, "seq_smooth");
        lanes.clear();
        for (auto& l : laneIds)
        {
            Lane ln;
            ln.len.bind (store, "seq_" + l + "_len");
            for (int s = 0; s < kMaxSteps; ++s)
            {
                const juce::String n = juce::String (s + 1);
                ln.on[(size_t) s].bind (store, "seq_" + l + "_s" + n);
                ln.prob[(size_t) s].bind (store, "seq_" + l + "_p" + n);
                ln.level[(size_t) s].bind (store, "seq_" + l + "_l" + n);
            }
            lanes.push_back (std::move (ln));
        }
    }

    void prepare (double sr)
    {
        sampleRate = sr;
        for (auto& l : lanes)
        {
            l.gateBuf.assign ((size_t) kChunk, 1.0f);
            l.onBuf.assign ((size_t) kChunk, 1);
        }
        reset();
    }

    void reset()
    {
        lastStepAbs = std::numeric_limits<int64_t>::min();
        for (auto& l : lanes) { l.smoothed = 0.0f; l.laneOn = false; l.curLevel = 1.0f; }
        currentStep.store (0);
    }

    // Computes gate/on arrays for the n samples of the chunk.
    void process (const BlockContext& ctx, int n)
    {
        jassert (n <= kChunk);
        if (! enable.on())
        {
            for (auto& l : lanes)
            {
                std::fill (l.gateBuf.begin(), l.gateBuf.begin() + n, 1.0f);
                std::fill (l.onBuf.begin(), l.onBuf.begin() + n, (uint8_t) 1);
            }
            return;
        }

        const int nSteps = kStepCounts[juce::jlimit (0, 4, stepsP.choice())];
        const double stepBeats = Div::beats (divP.choice());
        const float coef = dsp::onePoleCoef (sampleRate, (double) smoothP.raw());

        for (auto& l : lanes) l.gateLen = l.len.raw();

        for (int i = 0; i < n; ++i)
        {
            const double sp = ctx.ppqAt (i) / stepBeats;
            const double fl = std::floor (sp);
            const auto abs = (int64_t) fl;
            const double frac = sp - fl;
            const int step = (int) (((abs % nSteps) + nSteps) % nSteps);

            if (abs != lastStepAbs)
            {
                lastStepAbs = abs;
                int laneIdx = 0;
                for (auto& l : lanes)
                {
                    const bool stepOn = l.on[(size_t) step].on();
                    const float prob = l.prob[(size_t) step].raw();
                    l.laneOn = stepOn && (prob >= 0.999f || dsp::hash01 ((uint64_t) abs, (uint64_t) laneIdx + 1) < prob);
                    l.curLevel = l.level[(size_t) step].raw();
                    ++laneIdx;
                }
                currentStep.store (step, std::memory_order_relaxed);
            }

            for (auto& l : lanes)
            {
                const bool on = l.laneOn && frac < (double) l.gateLen;
                const float target = on ? l.curLevel : 0.0f;
                l.smoothed += coef * (target - l.smoothed);
                l.gateBuf[(size_t) i] = l.smoothed;
                l.onBuf[(size_t) i] = on ? 1 : 0;
            }
        }
    }

    LaneView lane (int i) const { return { lanes[(size_t) i].gateBuf.data(), lanes[(size_t) i].onBuf.data() }; }
    bool isEnabled() const { return enable.on(); }
    int  getNumSteps() const { return kStepCounts[juce::jlimit (0, 4, stepsP.choice())]; }
    int  getCurrentStep() const { return currentStep.load (std::memory_order_relaxed); }

private:
    struct Lane
    {
        ParamRef len;
        std::array<ParamRef, kMaxSteps> on, prob, level;
        std::vector<float> gateBuf;
        std::vector<uint8_t> onBuf;
        float smoothed = 0.0f, curLevel = 1.0f, gateLen = 1.0f;
        bool laneOn = false;
    };

    ParamRef enable, stepsP, divP, smoothP;
    std::vector<Lane> lanes;
    double sampleRate = 44100.0;
    int64_t lastStepAbs = 0;
    std::atomic<int> currentStep { 0 };
};
} // namespace bvrco
