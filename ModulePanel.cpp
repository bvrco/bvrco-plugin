#include "ModulePanel.h"

namespace bvrco::ui
{
const std::vector<ModuleLayout>& moduleLayouts()
{
    static const std::vector<ModuleLayout> layouts {
        { "FILTER", "fl_on",
          { { "fl_type", "Type" }, { "fl_slope", "Slope" }, { "fl_lfo_shape", "Sweep Shape" }, { "fl_lfo_div", "Sweep Rate" } },
          { { "fl_lfo_sync", "Sweep Sync" } },
          { { "fl_cutoff", "Cutoff" }, { "fl_res", "Reso" }, { "fl_drive", "Drive" }, { "fl_vowel", "Vowel" },
            { "fl_lfo_rate", "Sweep Hz" }, { "fl_lfo_depth", "Depth" }, { "fl_mix", "Mix" } } },

        { "GLITCH", "gl_on",
          { { "gl_mode", "Mode" }, { "gl_div", "Slice" }, { "gl_grid", "Trigger" } },
          { { "gl_sync", "Slice Sync" } },
          { { "gl_time", "Slice ms" }, { "gl_prob", "Prob" }, { "gl_length", "Length" }, { "gl_reverse", "Reverse" },
            { "gl_accel", "Accel" }, { "gl_loops", "Loops" }, { "gl_bits", "Bits" }, { "gl_srr", "SR Red" },
            { "gl_crush_mix", "Crush" }, { "gl_mix", "Mix" } } },

        { "REVERSE", "rv_on",
          { { "rv_div", "Length" } },
          { { "rv_sync", "Tempo Sync" } },
          { { "rv_time", "Buffer ms" }, { "rv_part", "Portion" }, { "rv_mix", "Mix" } } },

        { "TAPE STOP", "ts_on",
          { { "ts_mode", "Mode" }, { "ts_div", "Time (sync)" } },
          { { "ts_sync", "Tempo Sync" }, { "ts_hold", "Hold" } },
          { { "ts_time", "Brake ms" }, { "ts_curve", "Curve" }, { "ts_recover", "Spin-up" }, { "ts_revspeed", "Rev Speed" },
            { "ts_wow", "Wow" }, { "ts_mix", "Mix" } } },
    };
    return layouts;
}

ModulePanel::ModulePanel (APVTS& a, const ModuleLayout& l) : apvts (a), title (l.title)
{
    onParam = apvts.getParameter (l.onId);
    power = std::make_unique<Toggle> (apvts, l.onId, "");
    addAndMakeVisible (*power);
    for (auto& c : l.choices) { choices.push_back (std::make_unique<Choice> (apvts, c.id, c.label)); addAndMakeVisible (*choices.back()); }
    for (auto& t : l.toggles) { toggles.push_back (std::make_unique<Toggle> (apvts, t.id, t.label)); addAndMakeVisible (*toggles.back()); }
    for (auto& k : l.knobs)   { knobs.push_back (std::make_unique<Knob> (apvts, k.id, k.label)); addAndMakeVisible (*knobs.back()); }
    startTimerHz (15);
}

void ModulePanel::timerCallback()
{
    const bool on = onParam != nullptr && onParam->getValue() > 0.5f;
    if (on != lastOn) { lastOn = on; repaint(); }
}

void ModulePanel::paint (juce::Graphics& g)
{
    const bool on = onParam != nullptr && onParam->getValue() > 0.5f;
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::panel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (on ? col::accent.withAlpha (0.55f) : col::line);
    g.drawRoundedRectangle (r, 8.0f, 1.0f);
    g.setColour (on ? col::text : col::dim);
    g.setFont (uiFont (13.0f, true));
    g.drawText (title, 54, 8, 200, 20, juce::Justification::centredLeft);
    // faint accent rule under the title when active
    g.setColour (on ? col::accent : col::line);
    g.fillRect (14.0f, 32.0f, on ? 28.0f : 14.0f, 2.0f);
}

void ModulePanel::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    power->setBounds (r.getX(), r.getY(), 34, 20);
    r.removeFromTop (30);

    auto left = r.removeFromLeft (128);
    r.removeFromLeft (10);
    for (auto& c : choices) { c->setBounds (left.removeFromTop (36)); }
    left.removeFromTop (2);
    for (auto& t : toggles) { t->setBounds (left.removeFromTop (22)); }

    const int cw = 66, ch = 82;
    const int perRow = juce::jmax (1, r.getWidth() / cw);
    int i = 0;
    for (auto& k : knobs)
    {
        k->setBounds (r.getX() + (i % perRow) * cw, r.getY() + (i / perRow) * ch, cw, ch);
        ++i;
    }
}
} // namespace bvrco::ui
