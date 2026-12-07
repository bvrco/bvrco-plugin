#pragma once
#include "../Core/EffectModule.h"
#include "../Core/Divisions.h"

namespace bvrco
{
// TAPE STOP
// Varispeed playback head reading from a continuously recorded buffer. While engaged the head's
// speed follows rate = (1-t)^curve (progressive braking, pitch falls with speed). Optionally the
// head then runs backwards (reverse after stop). "Start" mode does the opposite (spin-up).
// On release the head spins back up while the wet signal crossfades to the live input.
//
// Engagement: when the step sequencer is enabled it is the lane's raw step state; otherwise it is
// the automatable "Hold" parameter (ts_hold), so the effect can be triggered from DAW automation.
class TapeStopModule final : public EffectModule
{
public:
    juce::String getId() const override   { return "ts"; }
    juce::String getName() const override { return "TAPE STOP"; }

    void declareParameters (std::vector<ParamSpec>& o) const override
    {
        o.push_back (ParamSpec::Bool ("ts_on", "Tape Stop On", false));
        o.push_back (ParamSpec::Float ("ts_mix", "Tape Stop Mix", 0.0f, 1.0f, 1.0f));
        o.push_back (ParamSpec::Choice ("ts_mode", "Tape Mode", { "Stop", "Stop + Reverse", "Spin Up" }, 0));
        o.push_back (ParamSpec::Bool ("ts_sync", "Tape Time Sync", false));
        o.push_back (ParamSpec::Choice ("ts_div", "Tape Time (sync)", Div::labels(), Div::kIdx4th));
        o.push_back (ParamSpec::Float ("ts_time", "Brake Time", 40.0f, 4000.0f, 700.0f, "ms", 500.0f));
        o.push_back (ParamSpec::Float ("ts_curve", "Brake Curve", 0.3f, 4.0f, 1.5f));
        o.push_back (ParamSpec::Float ("ts_recover", "Spin-Up Time", 10.0f, 2000.0f, 150.0f, "ms", 150.0f));
        o.push_back (ParamSpec::Float ("ts_revspeed", "Reverse Speed", 0.1f, 1.0f, 1.0f));
        o.push_back (ParamSpec::Float ("ts_wow", "Tape Wow", 0.0f, 1.0f, 0.0f));
        o.push_back (ParamSpec::Bool ("ts_hold", "Hold (no sequencer)", false));
    }

    void bind (const ParamStore& s) override
    {
        on.bind (s, "ts_on"); mix.bind (s, "ts_mix"); mode.bind (s, "ts_mode"); sync.bind (s, "ts_sync");
        div.bind (s, "ts_div"); timeMs.bind (s, "ts_time"); curve.bind (s, "ts_curve");
        recover.bind (s, "ts_recover"); revSpeed.bind (s, "ts_revspeed"); wow.bind (s, "ts_wow"); hold.bind (s, "ts_hold");
    }

    void prepare (double sr, int nCh) override
    {
        sampleRate = sr; numCh = juce::jmin (nCh, kMaxCh);
        size = dsp::nextPow2 ((int) (sr * 6.0));
        mask = size - 1;
        maxDelay = (double) (size - 8);
        ring.setSize (numCh, size);
        reset();
    }

    void reset() override
    {
        ring.clear();
        wpAbs = 0; state = Idle; delay = 0.0; rate = 1.0; t = 0.0; tr = 0.0; wetAmt = 0.0f; wowPhase = 0.0;
        prevEngaged = false; relPos = 0; relLen = 1; relStartRate = 1.0;
    }

    void process (juce::AudioBuffer<float>& buf, const BlockContext& ctx, const LaneView& lane) override
    {
        const int n = buf.getNumSamples();
        const int nCh = juce::jmin (numCh, buf.getNumChannels());
        const bool enabled = on.on();
        const int m = mode.choice();
        const float mixV = mix.get (ctx.mod);
        const float wowV = wow.get (ctx.mod);
        const float curveV = juce::jmax (0.05f, curve.raw());
        const double brakeSamples = juce::jmax (16.0, (sync.on() ? Div::beats (div.choice()) * ctx.samplesPerBeat()
                                                                   : (double) timeMs.raw() * 0.001 * sampleRate));
        const double dt = 1.0 / brakeSamples;
        const double dtRev = 1.0 / juce::jmax (16.0, brakeSamples * 0.5);
        const double revSp = (double) revSpeed.raw();
        const int recLen = (int) juce::jmax (16.0, (double) recover.raw() * 0.001 * sampleRate);
        const bool useSeq = ctx.seqEnabled;
        const bool holdV = hold.on();
        const double wowInc = 2.0 * dsp::kPi * 5.3 / sampleRate;

        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < nCh; ++c) ring.setSample (c, (int) (wpAbs & mask), buf.getSample (c, i));

            const bool engaged = enabled && (useSeq ? lane.on[i] != 0 : holdV);

            if (engaged && ! prevEngaged)
            {
                if (state == Releasing)
                {   // re-engage from current speed
                    t = (m == 2) ? std::pow (juce::jlimit (0.0, 1.0, rate), 1.0 / curveV)
                                 : 1.0 - std::pow (juce::jlimit (0.0, 1.0, rate), 1.0 / curveV);
                    tr = 0.0;
                }
                else
                {
                    t = 0.0; tr = 0.0;
                    delay = (m == 2) ? juce::jmin (maxDelay * 0.5, brakeSamples * 0.5) : 0.0;
                    rate = (m == 2) ? 0.0 : 1.0;
                }
                state = Active;
            }
            else if (! engaged && prevEngaged && state == Active)
            {
                state = Releasing; relPos = 0; relLen = recLen; relStartRate = rate;
            }
            prevEngaged = engaged;

            float outWet = 0.0f;
            if (state != Idle)
            {
                float target = 1.0f;
                if (state == Active)
                {
                    if (m == 2)
                    {   // spin up from standstill, then crossfade to live
                        t = juce::jmin (1.0, t + dt);
                        rate = std::pow (t, (double) curveV);
                        if (t >= 1.0) target = 0.0f;
                    }
                    else if (t < 1.0)
                    {
                        t = juce::jmin (1.0, t + dt);
                        rate = std::pow (1.0 - t, (double) curveV);
                    }
                    else if (m == 1)
                    {
                        tr = juce::jmin (1.0, tr + dtRev);
                        rate = -revSp * (double) dsp::smoothstep ((float) tr);
                    }
                    else
                        rate = 0.0;
                }
                else // Releasing
                {
                    const double k = juce::jmin (1.0, (double) ++relPos / (double) relLen);
                    rate = relStartRate + (1.0 - relStartRate) * k;
                    target = (float) (1.0 - k);
                    if (k >= 1.0) { state = Idle; delay = 0.0; rate = 1.0; wetAmt = 0.0f; }
                }

                if (state != Idle)
                {
                    wetAmt += (target > wetAmt ? 0.01f : 0.004f) * (target - wetAmt);
                    if (target >= 1.0f && wetAmt > 0.999f) wetAmt = 1.0f;

                    double r = rate;
                    if (wowV > 0.0f)
                    {
                        wowPhase += wowInc; if (wowPhase > 2.0 * dsp::kPi) wowPhase -= 2.0 * dsp::kPi;
                        r *= 1.0 + (double) wowV * 0.2 * (1.0 - std::abs (rate)) * std::sin (wowPhase);
                    }
                    delay = juce::jlimit (0.0, maxDelay, delay + 1.0 - r);

                    // amplitude follows speed so a stopped head does not hold a DC value
                    const float ampG = dsp::smoothstep ((float) std::abs (r) * 12.0f);
                    const double pos = (double) wpAbs - delay;
                    const auto i0 = (int64_t) std::floor (pos);
                    const float fr = (float) (pos - (double) i0);
                    for (int c = 0; c < nCh; ++c)
                    {
                        const float* rp = ring.getReadPointer (c);
                        auto at = [&] (int64_t k) { return rp[(int) (std::min (k, wpAbs) & mask)]; };
                        const float tape = dsp::hermite (at (i0 - 1), at (i0), at (i0 + 1), at (i0 + 2), fr) * ampG;
                        const float dry = buf.getSample (c, i);
                        const float a = mixV * wetAmt;
                        buf.setSample (c, i, dry + (tape - dry) * a);
                    }
                    outWet = 1.0f;
                }
            }
            if (outWet == 0.0f) wetAmt = 0.0f;
            ++wpAbs;
        }
    }

    bool isActive() const { return state != Idle; }

private:
    enum State { Idle, Active, Releasing };
    ParamRef on, mix, mode, sync, div, timeMs, curve, recover, revSpeed, wow, hold;
    juce::AudioBuffer<float> ring;
    double sampleRate = 44100.0, maxDelay = 0.0;
    int numCh = 2, size = 0, mask = 0;
    int64_t wpAbs = 0;
    State state = Idle;
    double delay = 0.0, rate = 1.0, t = 0.0, tr = 0.0, wowPhase = 0.0, relStartRate = 1.0;
    int relPos = 0, relLen = 1;
    float wetAmt = 0.0f;
    bool prevEngaged = false;
};
} // namespace bvrco
