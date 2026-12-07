#include "FactoryPresets.h"
#include "../Core/EffectModule.h"

namespace bvrco
{
namespace
{
// Division indices (see Divisions.h): 0 1/64, 1 1/32, 2 1/16T, 3 1/16, 4 1/8T, 5 1/8, 6 1/4T, 7 1/4, 8 1/2, 9 1 bar, 10 2 bars
enum { D64, D32, D16T, D16, D8T, D8, D4T, D4, D2, D1, D2B };
enum Src { LFO1 = 1, LFO2, ENV, RND, STP };

// Pattern characters: 'X' = on (full level), 'x' = on (60 % level), '.' = off, '?' = on with 50 % probability.
struct B
{
    PresetDef d;
    B (const char* name, const char* cat) { d.name = name; d.category = cat; d.factory = true; }

    B& v (const char* id, float val) { d.values.emplace_back (id, val); return *this; }
    B& on (const char* m) { return v ((juce::String (m) + "_on").toRawUTF8(), 1.0f); }

    B& steps (int n)
    {
        const int idx = n == 1 ? 0 : n == 2 ? 1 : n == 4 ? 2 : n == 8 ? 3 : 4;
        return v ("seq_steps", (float) idx);
    }
    B& seqDiv (int idx) { return v ("seq_div", (float) idx); }
    B& seqOff() { return v ("seq_enable", 0.0f); }

    B& pat (const char* lane, const char* p, float gateLen = 1.0f)
    {
        const juce::String l (lane), s (p);
        steps (s.length());
        v (("seq_" + l + "_len").toRawUTF8(), gateLen);
        for (int i = 0; i < s.length(); ++i)
        {
            const juce::String n (i + 1);
            const juce::juce_wchar c = s[i];
            const bool isOn = c != '.';
            v (("seq_" + l + "_s" + n).toRawUTF8(), isOn ? 1.0f : 0.0f);
            v (("seq_" + l + "_l" + n).toRawUTF8(), c == 'x' ? 0.6f : 1.0f);
            v (("seq_" + l + "_p" + n).toRawUTF8(), c == '?' ? 0.5f : 1.0f);
        }
        return *this;
    }

    B& mod (int slot, int src, const char* dst, float depth)
    {
        const juce::String p = "mod_s" + juce::String (slot) + "_";
        v ((p + "src").toRawUTF8(), (float) src);
        v ((p + "dst").toRawUTF8(), (float) modDestIndexOf (dst));
        v ((p + "depth").toRawUTF8(), depth);
        return *this;
    }

    // filter shorthand: type 0 LP,1 HP,2 BP,3 Notch,4 Comb,5 Formant
    B& filter (int type, float cutoff, float res, float mix = 1.0f)
    {
        return on ("fl").v ("fl_type", (float) type).v ("fl_cutoff", cutoff).v ("fl_res", res).v ("fl_mix", mix);
    }
    B& sweep (int shape, int div, float depth)
    {
        return v ("fl_lfo_shape", (float) shape).v ("fl_lfo_sync", 1).v ("fl_lfo_div", (float) div).v ("fl_lfo_depth", depth);
    }
    // glitch shorthand: mode 0 stutter,1 repeat,2 retrigger,3 beat repeat,4 random,5 microchops
    B& glitch (int mode, int sliceDiv, int grid, float prob = 1.0f, float length = 0.5f, float mix = 1.0f)
    {
        return on ("gl").v ("gl_mode", (float) mode).v ("gl_sync", 1).v ("gl_div", (float) sliceDiv).v ("gl_grid", (float) grid)
                        .v ("gl_prob", prob).v ("gl_length", length).v ("gl_mix", mix);
    }
    B& reverse (int div, float mix = 1.0f, float part = 1.0f)
    {
        return on ("rv").v ("rv_sync", 1).v ("rv_div", (float) div).v ("rv_mix", mix).v ("rv_part", part);
    }
    // tape shorthand: mode 0 stop, 1 stop+reverse, 2 spin up
    B& tape (int mode, float timeMs, float curve = 1.5f, float recoverMs = 150.0f)
    {
        return on ("ts").v ("ts_mode", (float) mode).v ("ts_sync", 0).v ("ts_time", timeMs).v ("ts_curve", curve).v ("ts_recover", recoverMs);
    }
    B& tapeSync (int mode, int div, float curve = 1.5f, float recoverMs = 150.0f)
    {
        return on ("ts").v ("ts_mode", (float) mode).v ("ts_sync", 1).v ("ts_div", (float) div).v ("ts_curve", curve).v ("ts_recover", recoverMs);
    }
    B& crush (float bits, float srr, float mix = 1.0f)
    {
        return on ("gl").v ("gl_bits", bits).v ("gl_srr", srr).v ("gl_crush_mix", mix);
    }
};

std::vector<PresetDef> build()
{
    std::vector<B> p;
    auto add = [&] (B b) { p.push_back (std::move (b)); };

    // ---------------------------------------------------------------- BASICS
    add (B ("Init", "Basics"));
    add (B ("Gated Lowpass 1/16", "Basics").filter (0, 700.0f, 0.35f).seqDiv (D16).pat ("fl", "XxXxXxXxXxXxXxXx", 0.7f));
    add (B ("Tempo Stutter 1/8", "Basics").glitch (0, D8, 3, 1.0f, 0.5f).pat ("gl", "X...X...X...X...").seqDiv (D16));
    add (B ("Half-Bar Reverse", "Basics").reverse (D2).pat ("rv", "..XX").seqDiv (D4));
    add (B ("Quick Tape Brake", "Basics").tape (0, 600.0f, 1.6f).pat ("ts", "...X", 0.5f).seqDiv (D4));
    add (B ("Clean Bitcrush 8-bit", "Basics").crush (8.0f, 2.0f, 1.0f).v ("gl_prob", 0.0f));

    // ---------------------------------------------------------------- VOICES
    add (B ("Vocal Stutter Chop", "Voices").glitch (0, D16, 1, 0.75f, 0.5f).v ("gl_reverse", 0.15f)
                 .pat ("gl", "X..?X..?X.?.X...").seqDiv (D16));
    add (B ("Phone Voice", "Voices").filter (2, 1500.0f, 0.45f).v ("fl_drive", 0.3f).crush (10.0f, 3.0f, 0.6f).v ("gl_prob", 0.0f));
    add (B ("Vowel Talker", "Voices").filter (5, 1000.0f, 0.5f).v ("fl_vowel", 1.0f).sweep (1, D1, 0.5f)
                 .v ("fl_lfo_depth", 0.6f).mod (1, STP, "fl_cutoff", 0.35f)
                 .v ("mod_step_div", (float) D4).v ("mod_step_1", -0.8f).v ("mod_step_2", 0.4f).v ("mod_step_3", 0.9f).v ("mod_step_4", -0.2f)
                 .v ("mod_step_5", 0.6f).v ("mod_step_6", -0.5f).v ("mod_step_7", 0.1f).v ("mod_step_8", 0.8f).seqOff());
    add (B ("Reverse Tail Swell", "Voices").reverse (D4, 0.85f).pat ("rv", "...X", 1.0f).seqDiv (D4));
    add (B ("Vox Microchops", "Voices").glitch (5, D32, 0, 0.9f, 0.45f, 0.9f).pat ("gl", "XX.XX.X.XX.X.XX.").seqDiv (D16));
    add (B ("Word Repeater", "Voices").glitch (2, D16, 2, 1.0f, 0.6f).v ("gl_loops", 3.0f).pat ("gl", "X.......X.......").seqDiv (D8));
    add (B ("Breathing Filter", "Voices").filter (0, 900.0f, 0.3f).sweep (0, D2, 0.35f).seqOff());
    add (B ("Radio Static Voice", "Voices").filter (2, 2200.0f, 0.55f).v ("fl_drive", 0.45f).crush (11.0f, 4.0f, 0.5f)
                 .v ("gl_prob", 0.0f).mod (1, ENV, "fl_cutoff", -0.2f).seqOff());

    // ---------------------------------------------------------------- DRUMS
    add (B ("Drum Roll Retrigger", "Drums").glitch (2, D32, 0, 1.0f, 0.6f).v ("gl_loops", 4.0f)
                 .pat ("gl", "......X.......X.").seqDiv (D16));
    add (B ("Snare Ratchet", "Drums").glitch (2, D16, 0, 1.0f, 0.4f).v ("gl_loops", 2.0f).pat ("gl", "....X.......X...").seqDiv (D16));
    add (B ("Beat Repeat 1/16", "Drums").glitch (3, D16, 1, 0.8f, 0.5f).pat ("gl", "X?.?X?.?").seqDiv (D8));
    add (B ("Hat Gate Rhythm", "Drums").filter (1, 6500.0f, 0.2f).pat ("fl", "xXxXxXxXxXxXxXxX", 0.35f).seqDiv (D16));
    add (B ("Kick Duck Filter", "Drums").filter (0, 400.0f, 0.4f).mod (1, ENV, "fl_cutoff", 0.6f).v ("mod_env_gain", 4.0f).seqOff());
    add (B ("Crushed Break", "Drums").crush (6.0f, 6.0f, 0.8f).v ("gl_prob", 0.0f).filter (1, 120.0f, 0.1f));
    add (B ("Random Slice Machine", "Drums").glitch (4, D16, 0, 0.85f, 0.7f).v ("gl_reverse", 0.3f).pat ("gl", "XXXXXXXXXXXXXXXX").seqDiv (D16));
    add (B ("Reverse Fill", "Drums").reverse (D8, 1.0f, 1.0f).pat ("rv", "............XXXX").seqDiv (D16));
    add (B ("Tape Stop Turnaround", "Drums").tape (0, 420.0f, 2.0f, 80.0f).pat ("ts", "...............X", 1.0f).seqDiv (D16));

    // ---------------------------------------------------------------- 808 & BASS
    add (B ("808 Sub Gate", "808 & Bass").filter (0, 160.0f, 0.2f).pat ("fl", "XXx.XX.xX.x.XX..", 0.8f).seqDiv (D16));
    add (B ("808 Pitch Brake", "808 & Bass").tape (0, 500.0f, 2.5f, 120.0f).pat ("ts", "...............X", 1.0f).seqDiv (D16));
    add (B ("Bass Wobble 1/8", "808 & Bass").filter (0, 280.0f, 0.65f).v ("fl_slope", 1.0f).sweep (0, D8, 0.65f).v ("fl_drive", 0.25f).seqOff());
    add (B ("Bass Wobble Triplet", "808 & Bass").filter (0, 240.0f, 0.7f).sweep (1, D8T, 0.7f).seqOff());
    add (B ("Reese Comb", "808 & Bass").filter (4, 90.0f, 0.55f, 0.6f).sweep (0, D2, 0.2f).v ("fl_drive", 0.2f).seqOff());
    add (B ("Sub Stutter", "808 & Bass").glitch (0, D16, 1, 0.9f, 0.45f).filter (0, 220.0f, 0.2f).pat ("gl", "X..X..X.X..X..X.").seqDiv (D16));
    add (B ("Bass Slow Release", "808 & Bass").tape (0, 900.0f, 1.2f, 250.0f).pat ("ts", "...X", 0.7f).seqDiv (D4));
    add (B ("Dirty Bass Crush", "808 & Bass").crush (7.0f, 3.0f, 0.65f).v ("gl_prob", 0.0f).filter (0, 600.0f, 0.4f).v ("fl_drive", 0.5f));

    // ---------------------------------------------------------------- SYNTHS
    add (B ("Trance Gate", "Synths").filter (0, 6000.0f, 0.1f).pat ("fl", "XxXxXxXxXxXxXxXx", 0.55f).seqDiv (D16));
    add (B ("Pluck Sweeper", "Synths").filter (2, 1400.0f, 0.6f).sweep (2, D2, 0.7f).seqOff());
    add (B ("Arp Reverse Dream", "Synths").reverse (D8, 0.6f).pat ("rv", "x.x.X.x.").seqDiv (D8));
    add (B ("Pad Slow Notch", "Synths").filter (3, 1200.0f, 0.7f).sweep (0, D2B, 0.8f).seqOff());
    add (B ("Lead Echo Stutter", "Synths").glitch (1, D8, 2, 0.8f, 0.6f, 0.7f).v ("gl_accel", 0.1f).pat ("gl", "X.......").seqDiv (D4));
    add (B ("Chord Comb Rise", "Synths").filter (4, 400.0f, 0.65f, 0.7f).sweep (3, D1, 0.5f).seqOff());
    add (B ("Saw Formant Choir", "Synths").filter (5, 1000.0f, 0.45f).v ("fl_vowel", 2.5f).sweep (1, D2B, 0.4f).seqOff());
    add (B ("Random Filter Walk", "Synths").filter (0, 1800.0f, 0.5f).mod (1, RND, "fl_cutoff", 0.5f).v ("mod_rnd_div", (float) D8).v ("mod_rnd_glide", 0.5f).seqOff());

    // ---------------------------------------------------------------- TRANSITIONS
    add (B ("Riser Highpass 2 Bars", "Transitions").filter (1, 200.0f, 0.5f).sweep (2, D2B, 1.0f).seqOff());
    add (B ("Downlifter Lowpass", "Transitions").filter (0, 9000.0f, 0.45f).sweep (3, D2B, 1.0f).seqOff());
    add (B ("Tape Stop End Of Bar", "Transitions").tapeSync (0, D4, 1.8f, 120.0f).pat ("ts", "...X", 1.0f).seqDiv (D4));
    add (B ("Spin Up Drop", "Transitions").tapeSync (2, D4, 1.4f, 100.0f).pat ("ts", "X...", 0.9f).seqDiv (D4));
    add (B ("Stop Then Reverse", "Transitions").tapeSync (1, D2, 1.6f, 200.0f).pat ("ts", "...X", 1.0f).seqDiv (D4));
    add (B ("Stutter Build", "Transitions").glitch (1, D8, 1, 1.0f, 0.9f).v ("gl_accel", 0.3f).pat ("gl", "X...X...XXXXXXXX").seqDiv (D16));
    add (B ("Reverse Whoosh", "Transitions").reverse (D1, 1.0f).pat ("rv", "X").seqDiv (D1));
    add (B ("Filter Slam", "Transitions").filter (0, 250.0f, 0.55f).sweep (2, D1, 0.9f).seqOff());
    add (B ("Crush Build", "Transitions").crush (4.0f, 12.0f, 0.9f).v ("gl_prob", 0.0f).mod (1, LFO1, "gl_crush_mix", 0.5f)
                 .v ("mod_lfo1_shape", 2.0f).v ("mod_lfo1_div", (float) D2B));
    add (B ("Half-Time Brake Fill", "Transitions").tape (0, 700.0f, 1.3f, 150.0f).glitch (3, D16, 1, 0.7f, 0.5f).pat ("ts", "......X.", 0.9f).seqDiv (D8));

    // ---------------------------------------------------------------- EXPERIMENTAL
    add (B ("Glitch Storm", "Experimental").glitch (4, D16, 0, 0.9f, 0.8f).v ("gl_reverse", 0.5f).crush (9.0f, 3.0f, 0.6f)
                 .filter (2, 2500.0f, 0.4f, 0.5f).mod (1, RND, "fl_cutoff", 0.5f).seqDiv (D16));
    add (B ("Backwards Comb Cloud", "Experimental").reverse (D4, 0.7f).filter (4, 300.0f, 0.75f, 0.6f).sweep (0, D1, 0.4f).seqOff());
    add (B ("Stepped Mayhem", "Experimental").glitch (5, D32, 0, 1.0f, 0.5f).reverse (D16, 0.6f).filter (5, 900.0f, 0.5f)
                 .pat ("gl", "X?X.?XX.X?.X?.XX").pat ("rv", "..X?..X?..X?..XX").pat ("fl", "xXxXxXxX?x?X.xXx").seqDiv (D16));
    add (B ("Sample Rate Meltdown", "Experimental").crush (5.0f, 24.0f, 0.85f).v ("gl_prob", 0.0f).mod (1, LFO1, "gl_crush_mix", 0.6f)
                 .v ("mod_lfo1_shape", 5.0f).v ("mod_lfo1_div", (float) D8));
    add (B ("Tape Wow Ghost", "Experimental").tape (0, 1500.0f, 0.8f, 300.0f).v ("ts_wow", 0.9f).reverse (D2, 0.4f)
                 .pat ("ts", "X...X...", 0.8f).seqDiv (D4));
    add (B ("Formant Sweep Chaos", "Experimental").filter (5, 1000.0f, 0.85f).sweep (5, D16, 0.9f).v ("fl_vowel", 3.2f).v ("fl_drive", 0.4f).seqOff());
    add (B ("Triple Engine Rhythm", "Experimental").glitch (0, D16, 1, 0.8f, 0.4f).reverse (D8, 0.8f).filter (3, 1800.0f, 0.65f)
                 .pat ("gl", "X..X..X.").pat ("rv", "..X...X.").pat ("fl", "xX.XxX.X").seqDiv (D8));
    add (B ("Slow Motion Smear", "Experimental").tape (0, 1800.0f, 0.6f, 500.0f).v ("ts_wow", 0.6f).filter (4, 200.0f, 0.5f, 0.35f)
                 .pat ("ts", "X.......", 0.6f).seqDiv (D4));

    std::vector<PresetDef> out;
    for (auto& b : p) out.push_back (std::move (b.d));
    return out;
}
} // namespace

const std::vector<PresetDef>& factoryPresets()
{
    static const std::vector<PresetDef> presets = build();
    return presets;
}

juce::StringArray presetCategories()
{
    return { "Basics", "Voices", "Drums", "808 & Bass", "Synths", "Transitions", "Experimental" };
}
} // namespace bvrco
