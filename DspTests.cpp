// Headless test-suite for the bvrco DSP engine. No framework: each test returns via CHECK.
#include "Engine/Engine.h"
#include "Presets/FactoryPresets.h"
#include <cstdio>
#include <random>
#include <set>

using namespace bvrco;

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("  FAIL  %s:%d  %s  -- ", __FILE__, __LINE__, #cond); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

struct Rig
{
    Engine e;
    double sr;
    int nCh;
    Rig (double sampleRate = 48000.0, int channels = 2, int maxBlock = 512) : sr (sampleRate), nCh (channels)
    {
        e.prepare (sr, maxBlock, nCh);
    }
    void set (const char* id, float v) { const bool ok = e.getParams().setByName (id, v); if (! ok) std::printf ("unknown param %s\n", id); }
    void seqOff() { set ("seq_enable", 0.0f); }

    // process a generated signal in blocks, returns mono (ch0) output
    template <typename Gen>
    std::vector<float> run (int numSamples, Gen gen, int block = 512, double bpm = 120.0, bool playing = false, double ppq0 = 0.0)
    {
        std::vector<float> out ((size_t) numSamples);
        juce::AudioBuffer<float> b (nCh, block);
        Transport t; t.bpm = bpm; t.playing = playing; t.hasPpq = playing;
        int done = 0;
        while (done < numSamples)
        {
            const int n = std::min (block, numSamples - done);
            b.setSize (nCh, n, false, false, true);
            for (int i = 0; i < n; ++i) for (int c = 0; c < nCh; ++c) b.setSample (c, i, gen (done + i, c));
            t.ppq = ppq0 + (double) done * bpm / (60.0 * sr);
            e.process (b, t);
            for (int i = 0; i < n; ++i) out[(size_t) (done + i)] = b.getSample (0, i);
            done += n;
        }
        return out;
    }
};

static double rms (const std::vector<float>& v, size_t a, size_t b)
{
    double s = 0; for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
    return std::sqrt (s / (double) (b - a));
}
static double zeroCrossFreq (const std::vector<float>& v, size_t a, size_t b, double sr)
{
    int z = 0; for (size_t i = a + 1; i < b; ++i) if ((v[i - 1] < 0) != (v[i] < 0)) ++z;
    return 0.5 * z * sr / (double) (b - a);
}
static double goertzel (const std::vector<float>& v, size_t a, size_t b, double f, double sr)
{
    const double w = 2.0 * 3.14159265358979 * f / sr, c = 2.0 * std::cos (w);
    double s0 = 0, s1 = 0, s2 = 0;
    for (size_t i = a; i < b; ++i) { s0 = v[i] + c * s1 - s2; s2 = s1; s1 = s0; }
    return (s1 * s1 + s2 * s2 - c * s1 * s2) / (double) (b - a);
}
static double dominantFreq (const std::vector<float>& v, size_t a, size_t b, double sr, double lo, double hi)
{
    double best = lo, bp = -1;
    for (double f = lo; f <= hi; f += 2.0) { const double p = goertzel (v, a, b, f, sr); if (p > bp) { bp = p; best = f; } }
    return best;
}
static auto sine (double f, double sr, float amp = 0.5f) { return [=] (int n, int) { return amp * (float) std::sin (2.0 * 3.14159265358979 * f * n / sr); }; }

// ---------------------------------------------------------------------------------------------------
static void testParams()
{
    std::printf ("[params]\n");
    Engine e;
    std::set<std::string> ids;
    for (auto& s : e.getParams().getSpecs()) ids.insert (s.id.toStdString());
    CHECK (ids.size() == e.getParams().getSpecs().size(), "duplicate parameter ids");
    for (auto& d : modDestinations()) if (d.id[0]) CHECK (e.getParams().indexOf (d.id) >= 0, "mod destination %s does not exist", d.id);
    std::printf ("  %d parameters, %d modules\n", e.getParams().size(), e.getNumModules());
}

static void testFilter()
{
    std::printf ("[filter]\n");
    const double sr = 48000;
    auto level = [&] (int type, double hz, double cutoff, float res = 0.0f, int slope = 0)
    {
        Rig r (sr); r.seqOff();
        r.set ("fl_on", 1); r.set ("fl_mix", 1); r.set ("fl_type", (float) type); r.set ("fl_cutoff", (float) cutoff);
        r.set ("fl_res", res); r.set ("fl_slope", (float) slope); r.set ("fl_lfo_depth", 0); r.set ("safe", 0);
        auto o = r.run ((int) sr, sine (hz, sr, 0.5f));
        return rms (o, (size_t) sr / 2, (size_t) sr) / (0.5 / std::sqrt (2.0));
    };
    CHECK (level (0, 100, 500) > 0.9,  "LP passes 100 Hz   (%.3f)", level (0, 100, 500));
    CHECK (level (0, 5000, 500) < 0.03, "LP kills 5 kHz    (%.3f)", level (0, 5000, 500));
    CHECK (level (0, 5000, 500, 0.0f, 1) < level (0, 5000, 500) * 0.2, "24 dB steeper than 12 dB");
    CHECK (level (1, 5000, 500) > 0.9, "HP passes 5 kHz");
    CHECK (level (1, 100, 2000) < 0.05, "HP kills 100 Hz    (%.3f)", level (1, 100, 2000));
    CHECK (level (2, 1000, 1000) > 0.9, "BP unity at centre (%.3f)", level (2, 1000, 1000));
    CHECK (level (2, 100, 1000, 0.5f) < 0.3, "BP rejects 100 Hz");
    CHECK (level (3, 1000, 1000) < 0.05, "Notch removes centre (%.3f)", level (3, 1000, 1000));
    CHECK (level (3, 100, 4000) > 0.9, "Notch passes far tones");
    CHECK (level (0, 1000, 1000, 1.0f) > 3.0, "resonance boosts the cutoff (%.2f)", level (0, 1000, 1000, 1.0f));

    // comb + formant: audible change, finite
    for (int ty : { 4, 5 })
    {
        Rig r (sr); r.seqOff(); r.set ("fl_on", 1); r.set ("fl_type", (float) ty); r.set ("fl_res", 0.6f); r.set ("fl_vowel", 1.5f);
        std::mt19937 g (1); std::uniform_real_distribution<float> d (-0.5f, 0.5f);
        std::vector<float> in ((size_t) sr);
        for (auto& x : in) x = d (g);
        auto o = r.run ((int) sr, [&] (int n, int) { return in[(size_t) n]; });
        double diff = 0; bool fin = true;
        for (size_t i = 0; i < o.size(); ++i) { diff += std::abs (o[i] - in[i]); fin &= std::isfinite (o[i]); }
        CHECK (fin && diff / (double) o.size() > 0.02, "type %d modifies the signal", ty);
    }

    // synced sweep LFO moves the filter: output energy of white noise varies over the cycle
    {
        Rig r (sr); r.seqOff(); r.set ("fl_on", 1); r.set ("fl_cutoff", 800); r.set ("fl_lfo_depth", 1.0f);
        r.set ("fl_lfo_sync", 1); r.set ("fl_lfo_div", (float) Div::kIdx4th);
        std::mt19937 g (2); std::uniform_real_distribution<float> d (-0.5f, 0.5f);
        auto o = r.run ((int) sr * 2, [&] (int, int) { return d (g); }, 512, 120.0, true);
        double lo = 1e9, hi = 0;
        for (size_t s = 0; s + 2400 < o.size(); s += 2400) { const double v = rms (o, s, s + 2400); lo = std::min (lo, v); hi = std::max (hi, v); }
        CHECK (hi > lo * 3.0, "LFO sweep changes level by >3x (%.3f..%.3f)", lo, hi);
    }
}

static void testTapeStop()
{
    std::printf ("[tape stop]\n");
    const double sr = 48000;
    for (int mode : { 0, 1 })
    {
        Rig r (sr); r.seqOff();
        r.set ("ts_on", 1); r.set ("ts_mode", (float) mode); r.set ("ts_time", 600); r.set ("ts_curve", 1.0f); r.set ("ts_recover", 150);
        std::vector<float> all;
        auto feed = sine (1000, sr, 0.5f);
        int pos = 0;
        auto chunkRun = [&] (int n, bool hold)
        {
            r.set ("ts_hold", hold ? 1.0f : 0.0f);
            auto o = r.run (n, [&] (int i, int c) { return feed (pos + i, c); });
            pos += n; all.insert (all.end(), o.begin(), o.end());
        };
        // run in 512 blocks so the hold flag takes effect at block boundaries
        for (int i = 0; i < 20; ++i) chunkRun (512, false);              // ~0.21 s clean
        const size_t stopAt = all.size();
        for (int i = 0; i < 100; ++i) chunkRun (512, true);              // ~1.07 s held
        const size_t releaseAt = all.size();
        for (int i = 0; i < 60; ++i) chunkRun (512, false);              // ~0.64 s release

        const double f0 = zeroCrossFreq (all, stopAt - 4800, stopAt, sr);
        const double fMid = zeroCrossFreq (all, stopAt + 9600, stopAt + 14400, sr);
        CHECK (std::abs (f0 - 1000) < 40, "mode %d: pitch before stop = %.0f Hz", mode, f0);
        CHECK (fMid < f0 * 0.75, "mode %d: pitch falls while braking (%.0f -> %.0f Hz)", mode, f0, fMid);
        if (mode == 0)
            CHECK (rms (all, stopAt + 40000, releaseAt) < 0.01, "mode 0: silent when fully stopped (%.4f)", rms (all, stopAt + 40000, releaseAt));
        else
            CHECK (rms (all, stopAt + 40000, releaseAt) > 0.05, "mode 1: audio plays backwards after the stop (%.4f)", rms (all, stopAt + 40000, releaseAt));
        const double fEnd = zeroCrossFreq (all, all.size() - 4800, all.size(), sr);
        CHECK (std::abs (fEnd - 1000) < 40, "mode %d: back to live pitch after release (%.0f Hz)", mode, fEnd);
        CHECK (rms (all, all.size() - 4800, all.size()) > 0.3, "mode %d: level restored", mode);
        bool fin = true; for (auto v : all) fin &= std::isfinite (v);
        CHECK (fin, "finite");
    }
}

static void testReverse()
{
    std::printf ("[reverse]\n");
    const double sr = 48000;
    Rig r (sr); r.seqOff();
    r.set ("rv_on", 1); r.set ("rv_mix", 1); r.set ("rv_sync", 0); r.set ("rv_time", 100); r.set ("rv_part", 1);
    std::mt19937 g (3); std::uniform_real_distribution<float> d (-0.5f, 0.5f);
    const int N = (int) sr * 2;
    std::vector<float> in ((size_t) N);
    for (auto& x : in) x = d (g);
    auto out = r.run (N, [&] (int n, int) { return in[(size_t) n]; });

    // exact reference of the documented algorithm (two heads, 2p+1 delay, sin^2 windows)
    const int L = 4800;
    double maxErr = 0;
    for (int t = 20000; t < N; ++t)
    {
        double ref = 0;
        for (int k = 0; k < 2; ++k)
        {
            const int init = k == 0 ? 0 : L / 2;
            const int p = (init + t + 1) % L;
            const double w = 0.5 * (1.0 - std::cos (2.0 * 3.14159265358979 * p / L));
            const int idx = t + 1 - (2 * p + 1);        // write index is t+1 (wp pre-increments)
            ref += w * (idx - 1 >= 0 ? in[(size_t) (idx - 1)] : 0.0f);
        }
        maxErr = std::max (maxErr, std::abs (ref - out[(size_t) t]));
    }
    CHECK (maxErr < 1.0e-3, "matches reference implementation (max err %.2e)", maxErr);

    // tone survives with the same pitch, energy within 3 dB
    Rig r2 (sr); r2.seqOff(); r2.set ("rv_on", 1); r2.set ("rv_sync", 1); r2.set ("rv_div", (float) Div::kIdx8th);
    auto o2 = r2.run ((int) sr * 2, sine (440, sr, 0.5f), 512, 120.0, true);
    const double f = dominantFreq (o2, 48000, 96000, sr, 300, 600);
    CHECK (std::abs (f - 440) < 6, "dominant frequency preserved (%.1f Hz)", f);
    const double e = rms (o2, 48000, 96000) / (0.5 / std::sqrt (2.0));
    CHECK (e > 0.5 && e < 1.2, "energy sane (%.2f)", e);
}

static void testGlitch()
{
    std::printf ("[glitch]\n");
    const double sr = 48000;
    std::mt19937 g (4); std::uniform_real_distribution<float> d (-0.5f, 0.5f);
    const int N = (int) sr * 2;
    std::vector<float> in ((size_t) N);
    for (auto& x : in) x = d (g);
    auto gen = [&] (int n, int) { return in[(size_t) n]; };

    // Stutter: after the trigger at beat 1 (sample 24000) output repeats with the slice period
    {
        Rig r (sr); r.seqOff();
        r.set ("gl_on", 1); r.set ("gl_mode", 0); r.set ("gl_sync", 0); r.set ("gl_time", 50); r.set ("gl_grid", 1);
        auto o = r.run (N, gen, 512, 120.0, true);
        const int L = 2400;
        double num = 0, da = 0, db = 0, differs = 0;
        for (int t = 24000 + 3 * L; t < 48000 - L; ++t)
        {
            num += (double) o[(size_t) t] * o[(size_t) (t - L)];
            da += (double) o[(size_t) t] * o[(size_t) t]; db += (double) o[(size_t) (t - L)] * o[(size_t) (t - L)];
            differs += std::abs (o[(size_t) t] - in[(size_t) t]);
        }
        const double corr = num / std::sqrt (da * db);
        CHECK (corr > 0.85, "stutter output is periodic (corr %.3f)", corr);
        CHECK (differs / (24000.0 - 4 * L) > 0.1, "stutter replaces the live signal");
    }
    // Random-chance reverse, probability 0 => untouched
    {
        Rig r (sr); r.seqOff();
        r.set ("gl_on", 1); r.set ("gl_prob", 0); r.set ("gl_mode", 3);
        auto o = r.run (N, gen, 512, 120.0, true);
        double diff = 0; for (size_t i = 24000; i < o.size(); ++i) diff += std::abs (o[i] - in[i]);
        CHECK (diff / (double) (o.size() - 24000) < 1e-4, "probability 0 = transparent (%.2e)", diff / (double) o.size());
    }
    // Bitcrush: quantises to the requested number of levels
    {
        Rig r (sr); r.seqOff();
        r.set ("gl_on", 1); r.set ("gl_prob", 0); r.set ("gl_bits", 3); r.set ("gl_crush_mix", 1); r.set ("safe", 0);
        auto o = r.run ((int) sr, sine (220, sr, 0.9f));
        std::set<int> levels;
        for (size_t i = 24000; i < o.size(); ++i) levels.insert ((int) std::lround (o[i] * 4.0f));   // 2^(3-1) = 4 levels per unit
        CHECK (levels.size() <= 9, "3-bit crush yields <= 9 distinct levels (got %zu)", levels.size());
        bool onGrid = true; for (size_t i = 24000; i < o.size(); ++i) onGrid &= std::abs (o[i] * 4.0f - std::round (o[i] * 4.0f)) < 1e-3f;
        CHECK (onGrid, "samples sit exactly on the quantiser grid");
    }
    // SRR: sample & hold with factor 8 => runs of 8 identical samples
    {
        Rig r (sr); r.seqOff();
        r.set ("gl_on", 1); r.set ("gl_prob", 0); r.set ("gl_srr", 8); r.set ("gl_crush_mix", 1);
        auto o = r.run ((int) sr, sine (220, sr, 0.5f));
        int same = 0, tot = 0;
        for (size_t i = 24001; i < o.size(); ++i) { ++tot; if (std::abs (o[i] - o[i - 1]) < 1e-6f) ++same; }
        CHECK ((double) same / tot > 0.8, "sample-rate reduction holds samples (%.2f)", (double) same / tot);
    }
    // every mode runs, stays finite and changes the audio
    for (int md = 0; md < 6; ++md)
    {
        Rig r (sr); r.seqOff();
        r.set ("gl_on", 1); r.set ("gl_mode", (float) md); r.set ("gl_reverse", 0.5f); r.set ("gl_grid", 0); r.set ("gl_length", 0.8f);
        auto o = r.run (N, gen, 333, 140.0, true);
        double diff = 0; bool fin = true;
        for (size_t i = 0; i < o.size(); ++i) { diff += std::abs (o[i] - in[i]); fin &= std::isfinite (o[i]); }
        CHECK (fin && diff / (double) N > 0.02, "mode %d active and finite (avg diff %.3f)", md, diff / (double) N);
    }
}

static void testSequencer()
{
    std::printf ("[sequencer]\n");
    std::vector<ParamSpec> specs;
    StepSequencer seq;
    seq.declareParameters (specs, { "fl", "gl" });
    ParamStore st; st.build (specs);
    seq.bind (st, { "fl", "gl" });
    const double sr = 48000, bpm = 120;
    seq.prepare (sr);
    st.setByName ("seq_steps", 2);                 // 4 steps
    st.setByName ("seq_div", (float) Div::kIdx4th); // 1 beat each => 24000 samples
    st.setByName ("seq_smooth", 0.2f);
    st.setByName ("seq_fl_s2", 0); st.setByName ("seq_fl_s4", 0);

    auto run = [&] (double ppq0, int total)
    {
        std::vector<uint8_t> on; on.reserve ((size_t) total);
        for (int s = 0; s < total; s += kChunk)
        {
            BlockContext c; c.sampleRate = sr; c.bpm = bpm; c.ppqStart = ppq0 + s * bpm / (60 * sr); c.ppqPerSample = bpm / (60 * sr);
            const int n = std::min (kChunk, total - s);
            seq.process (c, n);
            auto l = seq.lane (0);
            for (int i = 0; i < n; ++i) on.push_back (l.on[i]);
        }
        return on;
    };
    auto on = run (0.0, 24000 * 8);
    bool ok = true;
    for (size_t i = 0; i < on.size(); ++i) { const int step = (int) ((i / 24000) % 4); ok &= (on[i] == (step % 2 == 0 ? 1 : 0)); }
    CHECK (ok, "pattern 1010 locked sample-accurately to PPQ");

    // transport jump: start at beat 1 -> first step must be step 2 (off)
    auto on2 = run (1.0, 24000);
    CHECK (on2[100] == 0 && on2[24000 - 1] == 0, "follows host position jumps");

    // gate length 50%
    st.setByName ("seq_fl_len", 0.5f);
    auto on3 = run (0.0, 24000);
    CHECK (on3[1000] == 1 && on3[13000] == 0, "gate length shortens the step");
    st.setByName ("seq_fl_len", 1.0f);

    // probability 50%
    for (int s = 1; s <= 16; ++s) { st.setByName (("seq_gl_p" + juce::String (s)).toRawUTF8(), 0.5f); }
    st.setByName ("seq_steps", 4); st.setByName ("seq_div", (float) Div::kIdx16th);   // 16 steps of 1/16 (0.25 beat = 6000)
    seq.reset();
    int hits = 0, cells = 400;
    for (int c = 0; c < cells; ++c)
    {
        BlockContext ctx; ctx.sampleRate = sr; ctx.bpm = bpm; ctx.ppqStart = c * 0.25 + 0.01; ctx.ppqPerSample = bpm / (60 * sr);
        seq.process (ctx, 1);
        hits += seq.lane (1).on[0];
    }
    CHECK (hits > 150 && hits < 250, "50%% probability fires about half the time (%d/%d)", hits, cells);

    // determinism: same position -> same decision
    seq.reset();
    BlockContext a; a.sampleRate = sr; a.bpm = bpm; a.ppqStart = 37.01; a.ppqPerSample = bpm / (60 * sr);
    seq.process (a, 1); const int r1 = seq.lane (1).on[0];
    seq.reset(); seq.process (a, 1);
    CHECK (seq.lane (1).on[0] == r1, "probability is repeatable for offline rendering");
}

static void testModulation()
{
    std::printf ("[modulation]\n");
    const double sr = 48000;
    std::mt19937 g (9); std::uniform_real_distribution<float> d (-0.5f, 0.5f);
    auto noise = [&] (int, int) { return d (g); };
    auto cutoffSpread = [&] (float depth)
    {
        Rig r (sr); r.seqOff();
        r.set ("fl_on", 1); r.set ("fl_cutoff", 600); r.set ("fl_res", 0.1f);
        r.set ("mod_lfo1_sync", 1); r.set ("mod_lfo1_div", (float) Div::kIdx4th);
        r.set ("mod_s1_src", 1); r.set ("mod_s1_dst", (float) modDestIndexOf ("fl_cutoff")); r.set ("mod_s1_depth", depth);
        auto o = r.run ((int) sr * 2, noise, 512, 120.0, true);
        double lo = 1e9, hi = 0;
        for (size_t s = 4800; s + 1200 < o.size(); s += 1200) { const double v = rms (o, s, s + 1200); lo = std::min (lo, v); hi = std::max (hi, v); }
        return hi / lo;
    };
    const double flat = cutoffSpread (0.0f), moved = cutoffSpread (0.8f);
    CHECK (moved > flat * 1.5, "LFO->cutoff modulates the filter (%.2f vs %.2f)", moved, flat);

    // envelope follower drives something: louder input -> different filter result
    Rig r (sr); r.seqOff();
    r.set ("fl_on", 1); r.set ("fl_cutoff", 300); r.set ("mod_s1_src", 3); r.set ("mod_s1_dst", (float) modDestIndexOf ("fl_cutoff")); r.set ("mod_s1_depth", 1.0f);
    auto quiet = r.run (24000, sine (2000, sr, 0.02f));
    auto loud  = r.run (24000, sine (2000, sr, 0.9f));
    const double gq = rms (quiet, 12000, 24000) / (0.02 / 1.414), gl = rms (loud, 12000, 24000) / (0.9 / 1.414);
    CHECK (gl > gq * 3, "envelope follower opens the filter on loud input (gain %.3f -> %.3f)", gq, gl);
}

static void testRobustness()
{
    std::printf ("[robustness]\n");
    std::mt19937 rng (12345);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    int configs = 0;
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        for (int nCh : { 1, 2 })
            for (int block : { 1, 7, 64, 513 })
            {
                if (block == 1 && sr > 50000) continue;      // keep runtime reasonable
                Rig r (sr, nCh, 512);
                auto& st = r.e.getParams();
                for (int i = 0; i < st.size(); ++i)
                {
                    const auto& s = st.spec (i);
                    if (s.id.startsWith ("seq_") && s.id.contains ("_s") && ! s.id.startsWith ("seq_smooth")) { st.set (i, u (rng) < 0.7f ? 1.0f : 0.0f); continue; }
                    st.set (i, st.range (i).convertFrom0to1 (u (rng)));
                    if (s.type != PType::Float) st.set (i, std::round (st.get (i)));
                }
                for (auto id : { "fl_on", "gl_on", "rv_on", "ts_on", "seq_enable", "safe" }) r.set (id, 1);
                r.set ("ts_hold", u (rng) < 0.5f ? 1.0f : 0.0f);
                const int N = (int) (sr * (block == 1 ? 0.1 : 1.0));
                std::mt19937 ng (7);
                std::uniform_real_distribution<float> nd (-0.9f, 0.9f);
                auto o = r.run (N, [&] (int n, int c) { return 0.6f * nd (ng) + 0.3f * (float) std::sin (n * 0.05 + c); },
                                block, 60.0 + 160.0 * u (rng), u (rng) < 0.5f, 100.0 * u (rng));
                bool fin = true, bounded = true; double e = 0;
                for (auto v : o) { fin &= std::isfinite (v); bounded &= std::abs (v) <= 1.0001f; e += std::abs (v); }
                CHECK (fin && bounded, "sr %.0f ch %d block %d: finite=%d bounded=%d", sr, nCh, block, (int) fin, (int) bounded);
                ++configs;
            }
    std::printf ("  %d random configurations\n", configs);
}


static void applyPreset (ParamStore& st, const PresetDef& p)
{
    for (int i = 0; i < st.size(); ++i) st.set (i, st.spec (i).def);
    for (auto& kv : p.values) st.setByName (kv.first, kv.second);
}

static void testPresets()
{
    std::printf ("[presets]\n");
    const auto& all = factoryPresets();
    CHECK (all.size() >= 50, "at least 50 factory presets (%zu)", all.size());
    std::set<std::string> names;
    auto cats = presetCategories();
    std::mt19937 g (21); std::uniform_real_distribution<float> d (-0.6f, 0.6f);
    int silent = 0;
    for (auto& p : all)
    {
        CHECK (names.insert (p.name.toStdString()).second, "unique name: %s", p.name.toRawUTF8());
        CHECK (cats.contains (p.category), "known category: %s / %s", p.name.toRawUTF8(), p.category.toRawUTF8());

        Rig r (48000.0, 2);
        auto& st = r.e.getParams();
        bool idsOk = true, rangeOk = true;
        for (auto& kv : p.values)
        {
            const int i = st.indexOf (kv.first);
            if (i < 0) { idsOk = false; std::printf ("    unknown id '%s' in preset '%s'\n", kv.first.toRawUTF8(), p.name.toRawUTF8()); continue; }
            const auto& sp = st.spec (i);
            if (kv.second < sp.min - 1e-4f || kv.second > sp.max + 1e-4f)
            { rangeOk = false; std::printf ("    out of range %s=%.3f in '%s'\n", kv.first.toRawUTF8(), kv.second, p.name.toRawUTF8()); }
        }
        CHECK (idsOk && rangeOk, "preset '%s' uses valid ids and ranges", p.name.toRawUTF8());
        applyPreset (st, p);
        r.e.reset();
        const int N = 48000 * 4;
        std::vector<float> in ((size_t) N);
        for (int i = 0; i < N; ++i) in[(size_t) i] = 0.5f * (float) std::sin (i * 0.03) + 0.2f * d (g);
        auto o = r.run (N, [&] (int n, int) { return in[(size_t) n]; }, 512, 128.0, true);
        bool fin = true; double e = 0, diff = 0;
        for (size_t i = 0; i < o.size(); ++i) { fin &= std::isfinite (o[i]) && std::abs (o[i]) <= 1.0001f; e += std::abs (o[i]); diff += std::abs (o[i] - in[i]); }
        CHECK (fin, "preset '%s' finite and bounded", p.name.toRawUTF8());
        CHECK (e / N > 1e-3, "preset '%s' is not silent (%.4f)", p.name.toRawUTF8(), e / N);
        if (p.name != "Init" && diff / N < 1e-3) { ++silent; std::printf ("    preset '%s' leaves audio untouched (diff %.5f)\n", p.name.toRawUTF8(), diff / N); }
    }
    CHECK (silent == 0, "every non-Init preset audibly changes the signal (%d do not)", silent);

    // XML round-trip
    const auto& p0 = all[10];
    auto x = PresetIO::toXml (p0);
    PresetDef back;
    CHECK (PresetIO::fromXml (*juce::XmlDocument::parse (x->toString()), back) && back.values.size() == p0.values.size() && back.name == p0.name, "preset XML round-trip");
    std::printf ("  %zu presets\n", all.size());
}

int main()
{
    testPresets();
    testParams();
    testFilter();
    testTapeStop();
    testReverse();
    testGlitch();
    testSequencer();
    testModulation();
    testRobustness();
    std::printf ("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
