#pragma once
#include "../Core/EffectModule.h"
#include "../Core/Divisions.h"

namespace bvrco
{
// GLITCH
// A continuously recording ring buffer feeds a slice looper. Six engines decide *what* is looped:
//   Stutter    - grab the last slice at each trigger and loop it for the trigger length
//   Repeat     - like Stutter, but every loop the slice shrinks/grows (accelerating repeat)
//   Retrigger  - repeats each slice N times, then re-grabs the newest slice (ratcheting stutter)
//   Beat Repeat- passes audio while capturing one slice forward from the trigger, then loops it
//   Random     - random slice length (down from the chosen division), random reverse
//   Microchops - tiny random chops taken from the recent past (ms-range granular-style chopping)
// Triggers happen on a tempo grid (sample-accurate vs. host PPQ) and on sequencer step edges, each
// with a probability and an on-length. Bitcrush + sample-rate reduction are a separate post stage.
// Loops use a loop-point crossfade (forward) or edge fades (reverse) so there are no clicks.
class GlitchModule final : public EffectModule
{
public:
    enum Mode { Stutter, Repeat, Retrigger, BeatRepeat, Random, Microchops };

    juce::String getId() const override   { return "gl"; }
    juce::String getName() const override { return "GLITCH"; }

    void declareParameters (std::vector<ParamSpec>& o) const override
    {
        o.push_back (ParamSpec::Bool ("gl_on", "Glitch On", false));
        o.push_back (ParamSpec::Float ("gl_mix", "Glitch Mix", 0.0f, 1.0f, 1.0f));
        o.push_back (ParamSpec::Choice ("gl_mode", "Glitch Mode",
                                        { "Stutter", "Repeat", "Retrigger", "Beat Repeat", "Random", "Microchops" }, 0));
        o.push_back (ParamSpec::Bool ("gl_sync", "Glitch Sync", true));
        o.push_back (ParamSpec::Choice ("gl_div", "Slice Length (sync)", Div::labels(), Div::kIdx16th));
        o.push_back (ParamSpec::Float ("gl_time", "Slice Length", 2.0f, 1000.0f, 120.0f, "ms", 80.0f));
        o.push_back (ParamSpec::Choice ("gl_grid", "Trigger Interval", { "1/2 beat", "1 beat", "2 beats", "1 bar", "2 bars" }, 1));
        o.push_back (ParamSpec::Float ("gl_prob", "Glitch Probability", 0.0f, 1.0f, 1.0f));
        o.push_back (ParamSpec::Float ("gl_length", "Glitch Length", 0.1f, 1.0f, 1.0f));
        o.push_back (ParamSpec::Float ("gl_reverse", "Reverse Chance", 0.0f, 1.0f, 0.0f));
        o.push_back (ParamSpec::Float ("gl_accel", "Repeat Accel", -0.4f, 0.4f, 0.15f));
        o.push_back (ParamSpec::Float ("gl_loops", "Retrigger Loops", 1.0f, 8.0f, 2.0f, "", 0.0f, 1.0f));
        o.push_back (ParamSpec::Float ("gl_bits", "Bit Depth", 2.0f, 16.0f, 16.0f, "bit", 0.0f, 1.0f));
        o.push_back (ParamSpec::Float ("gl_srr", "Sample Rate Reduction", 1.0f, 64.0f, 1.0f, "x", 6.0f));
        o.push_back (ParamSpec::Float ("gl_crush_mix", "Crush Mix", 0.0f, 1.0f, 1.0f));
    }

    void bind (const ParamStore& s) override
    {
        on.bind (s, "gl_on"); mix.bind (s, "gl_mix"); mode.bind (s, "gl_mode"); sync.bind (s, "gl_sync");
        div.bind (s, "gl_div"); timeMs.bind (s, "gl_time"); grid.bind (s, "gl_grid"); prob.bind (s, "gl_prob");
        length.bind (s, "gl_length"); revChance.bind (s, "gl_reverse"); accel.bind (s, "gl_accel");
        loops.bind (s, "gl_loops"); bits.bind (s, "gl_bits"); srr.bind (s, "gl_srr"); crushMix.bind (s, "gl_crush_mix");
    }

    void prepare (double sr, int nCh) override
    {
        sampleRate = sr; numCh = juce::jmin (nCh, kMaxCh);
        maxSlice = (int) (sr * 2.0);
        size = dsp::nextPow2 (maxSlice + (int) (sr * 0.1) + 64);
        mask = size - 1;
        ring.setSize (numCh, size);
        gainCoef = dsp::onePoleCoef (sr, 1.5);
        reset();
    }

    void reset() override
    {
        ring.clear();
        wp = 0; lastCell = std::numeric_limits<int64_t>::min(); prevOn = false;
        lp = {}; capturing = false; capLeft = 0; capLen = 0; cellRemain = 0; wantActive = false;
        loopGain = 0.0f; wetSm = 0.0f; crushSm = 0.0f; chopRng = 0x1234567u; salt = 0;
        for (auto& c : crush) c = {};
    }

    void process (juce::AudioBuffer<float>& buf, const BlockContext& ctx, const LaneView& lane) override
    {
        const int n = buf.getNumSamples();
        const int nCh = juce::jmin (numCh, buf.getNumChannels());
        const bool enabled = on.on();
        const int md = mode.choice();
        const float mixV = mix.get (ctx.mod), probV = prob.get (ctx.mod), crushMixV = crushMix.get (ctx.mod);
        const double gridBeats = 0.5 * (double) (1 << juce::jlimit (0, 4, grid.choice()));    // 0.5,1,2,4,8
        const double spb = ctx.samplesPerBeat();
        const int gridSamples = (int) (gridBeats * spb);
        const int onLen = juce::jmax (1, (int) ((double) length.raw() * (double) gridSamples));
        const int baseSlice = juce::jlimit (32, maxSlice, sync.on() ? (int) (Div::beats (div.choice()) * spb)
                                                                   : (int) ((double) timeMs.raw() * 0.001 * sampleRate));
        const float revC = revChance.raw(), accelV = accel.raw();
        const int loopsMax = juce::jmax (1, (int) (loops.raw() + 0.5f));
        const int bitsV = (int) (bits.raw() + 0.5f);
        const float srrV = srr.raw();
        const bool crushOn = (bitsV < 16 || srrV > 1.001f) && crushMixV > 0.0f;
        const float levels = std::exp2 ((float) bitsV - 1.0f);

        for (int i = 0; i < n; ++i)
        {
            wp = (wp + 1) & mask;
            for (int c = 0; c < nCh; ++c) ring.setSample (c, wp, buf.getSample (c, i));

            // ---- trigger logic ------------------------------------------------------------
            const bool gOn = enabled && lane.on[i] != 0;
            const auto cell = (int64_t) std::floor (ctx.ppqAt (i) / gridBeats);
            const bool newCell = cell != lastCell;
            const bool rising = gOn && ! prevOn;
            if (newCell) lastCell = cell;
            if (! gOn && prevOn) stopEffect();
            if (gOn && (newCell || rising))
                trigger ((uint64_t) cell * 2u + (rising && ! newCell ? 1u : 0u), md, probV, revC, baseSlice,
                         onLen, loopsMax, accelV);
            prevOn = gOn;
            if (! gOn) { wantActive = false; }

            if (cellRemain > 0 && --cellRemain == 0) stopEffect();

            // beat-repeat capture phase: audio passes through while one slice is recorded
            if (capturing && --capLeft <= 0)
            {
                capturing = false;
                lp.trigger (wp - capLen + 1, capLen, false, -1, size, (int) (sampleRate * 0.004));
                wantActive = true;
            }

            loopGain += gainCoef * ((wantActive ? 1.0f : 0.0f) - loopGain);
            wetSm += gainCoef * ((enabled ? mixV : 0.0f) - wetSm);
            const float wet = wetSm * lane.gate[i] * loopGain;
            const float cm = crushOn ? crushMixV * lane.gate[i] * (enabled ? 1.0f : 0.0f) : 0.0f;
            crushSm += gainCoef * (cm - crushSm);

            // ---- loop playback --------------------------------------------------------------
            bool wrapped = false;
            float lv[kMaxCh];
            if (lp.valid && (loopGain > 1.0e-4f))
            {
                wrapped = lp.read (ring, mask, nCh, lv);
            }
            else for (int c = 0; c < nCh; ++c) lv[c] = 0.0f;

            if (wrapped) onLoopWrap (md, accelV, loopsMax);

            for (int c = 0; c < nCh; ++c)
            {
                const float dry = buf.getSample (c, i);
                float y = dry + (lv[c] - dry) * wet;
                if (crushSm > 1.0e-4f)
                {
                    auto& cr = crush[c];
                    cr.ctr += 1.0f;
                    if (cr.ctr >= srrV) { cr.ctr -= srrV; cr.hold = bitsV < 16 ? std::round (y * levels) / levels : y; }
                    y += (cr.hold - y) * crushSm;
                }
                buf.setSample (c, i, y);
            }
        }
    }

private:
    // ---- slice looper ---------------------------------------------------------------------------
    struct Looper
    {
        bool valid = false, reversed = false;
        int start = 0, len = 0, pos = 0, fade = 0, F = 0, loopsDone = 0, loopsMax = -1, fadeIn = 0;

        void trigger (int s, int l, bool rev, int maxLoops, int ringSize, int fadeSamples)
        {
            (void) ringSize;
            start = s; len = juce::jmax (8, l); reversed = rev; pos = 0; loopsDone = 0; loopsMax = maxLoops;
            F = juce::jlimit (1, len / 3, fadeSamples);
            fadeIn = 0; fade = juce::jmin (48, len / 3); valid = true;
        }

        // returns true when the slice wrapped around (a loop completed)
        bool read (const juce::AudioBuffer<float>& ring, int mask, int nCh, float* out)
        {
            float g = fadeIn < fade ? (float) (++fadeIn) / (float) fade : 1.0f;
            for (int c = 0; c < nCh; ++c)
            {
                const float* r = ring.getReadPointer (c);
                float v;
                if (! reversed)
                {
                    v = r[(start + pos) & mask];
                    if (pos >= len - F)
                    {
                        const float w = (float) (pos - (len - F) + 1) / (float) F;
                        v = v * (1.0f - w) + r[(start + pos - len) & mask] * w;
                    }
                }
                else
                {
                    const int q = len - 1 - pos;
                    v = r[(start + q) & mask];
                    const int e = juce::jmin (pos, len - 1 - pos);
                    if (e < F) v *= (float) (e + 1) / (float) (F + 1);
                }
                out[c] = v * g;
            }
            if (++pos >= len) { pos = 0; ++loopsDone; return true; }
            return false;
        }
    };

    void stopEffect() { wantActive = false; capturing = false; cellRemain = 0; }

    void startSlice (int len, bool rev, int maxLoops)
    {
        lp.trigger (wp - len + 1, len, rev, maxLoops, size, (int) (sampleRate * 0.004));
        wantActive = true;
    }

    void trigger (uint64_t key, int md, float probV, float revC, int baseSlice, int onLen, int loopsMax, float accelV)
    {
        (void) accelV;
        if (probV < 0.999f && dsp::hash01 (key, 1) >= probV) { stopEffect(); return; }
        const bool rev = revC > 0.0f && dsp::hash01 (key, 2) < revC;
        cellRemain = onLen;
        curSlice = baseSlice; curRev = rev; salt = key;
        switch (md)
        {
            case Stutter: case Repeat:
                startSlice (baseSlice, rev, -1); break;
            case Retrigger:
                startSlice (baseSlice, rev, loopsMax); break;
            case BeatRepeat:
                capturing = true; capLen = capLeft = baseSlice; wantActive = false; break;
            case Random:
            {   // pick a random division no longer than the chosen slice
                const float r = dsp::hash01 (key, 3);
                const int pow2 = (int) (r * 4.0f);                // 1, 1/2, 1/4, 1/8 of the chosen slice
                curSlice = juce::jmax (32, baseSlice >> pow2);
                startSlice (curSlice, rev, -1); break;
            }
            case Microchops:
                chopLen = juce::jlimit (32, maxSlice / 8, juce::jmin (baseSlice, (int) (sampleRate * 0.05)));
                pickChop(); break;
            default: break;
        }
    }

    void pickChop()
    {
        chopRng = chopRng * 1664525u + 1013904223u;
        const int back = (int) ((chopRng >> 16) % 8u) * chopLen;       // random point in the recent past
        chopRng = chopRng * 1664525u + 1013904223u;
        const bool rev = ((chopRng >> 20) & 3u) == 0u;
        lp.trigger (wp - back - chopLen + 1, chopLen, rev, 1, size, (int) (sampleRate * 0.002));
        wantActive = true;
    }

    void onLoopWrap (int md, float accelV, int loopsMax)
    {
        switch (md)
        {
            case Repeat:
            {
                const int nl = juce::jlimit (32, curSlice, (int) ((float) lp.len * (1.0f - accelV)));
                lp.len = nl; lp.F = juce::jlimit (1, nl / 3, lp.F);
                break;
            }
            case Retrigger:
                if (lp.loopsDone >= lp.loopsMax) startSlice (curSlice, curRev, loopsMax);
                break;
            case Microchops:
                if (cellRemain > 0) pickChop();
                break;
            default: break;
        }
    }

    struct Crush { float hold = 0.0f, ctr = 0.0f; };

    ParamRef on, mix, mode, sync, div, timeMs, grid, prob, length, revChance, accel, loops, bits, srr, crushMix;
    juce::AudioBuffer<float> ring;
    Looper lp;
    Crush crush[kMaxCh];
    double sampleRate = 44100.0;
    int numCh = 2, maxSlice = 0, size = 0, mask = 0, wp = 0;
    int64_t lastCell = 0;
    int capLeft = 0, capLen = 0, cellRemain = 0, curSlice = 0, chopLen = 0;
    bool prevOn = false, capturing = false, wantActive = false, curRev = false;
    float loopGain = 0.0f, wetSm = 0.0f, crushSm = 0.0f, gainCoef = 0.01f;
    uint32_t chopRng = 1;
    uint64_t salt = 0;
};
} // namespace bvrco
