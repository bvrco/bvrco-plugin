#include "ModulationPanel.h"

namespace bvrco::ui
{
ModulationPanel::ModulationPanel (APVTS& a, Engine& e) : apvts (a), engine (e)
{
    auto add = [this] (auto& p) { addAndMakeVisible (*p); };

    for (int k = 0; k < 2; ++k)
    {
        const juce::String p = "mod_lfo" + juce::String (k + 1) + "_";
        lfoShape[k] = std::make_unique<Choice> (apvts, p + "shape", "Shape");
        lfoSync[k]  = std::make_unique<Toggle> (apvts, p + "sync", "BPM Sync");
        lfoDiv[k]   = std::make_unique<Choice> (apvts, p + "div", "Rate (sync)");
        lfoRate[k]  = std::make_unique<Knob> (apvts, p + "rate", "Rate Hz");
        lfoPhase[k] = std::make_unique<Knob> (apvts, p + "phase", "Phase");
        add (lfoShape[k]); add (lfoSync[k]); add (lfoDiv[k]); add (lfoRate[k]); add (lfoPhase[k]);
    }
    envAtk  = std::make_unique<Knob> (apvts, "mod_env_attack", "Attack");
    envRel  = std::make_unique<Knob> (apvts, "mod_env_release", "Release");
    envGain = std::make_unique<Knob> (apvts, "mod_env_gain", "Gain");
    rndDiv  = std::make_unique<Choice> (apvts, "mod_rnd_div", "Rate");
    rndGlide = std::make_unique<Knob> (apvts, "mod_rnd_glide", "Glide");
    stepDiv = std::make_unique<Choice> (apvts, "mod_step_div", "Rate");
    add (envAtk); add (envRel); add (envGain); add (rndDiv); add (rndGlide); add (stepDiv);
    for (int i = 0; i < 8; ++i)
    {
        stepVal[i] = std::make_unique<Bar> (apvts, "mod_step_" + juce::String (i + 1), true);
        add (stepVal[i]);
    }
    for (int s = 0; s < 6; ++s)
    {
        const juce::String p = "mod_s" + juce::String (s + 1) + "_";
        slots[s].src = std::make_unique<Choice> (apvts, p + "src", "Source");
        slots[s].dst = std::make_unique<Choice> (apvts, p + "dst", "Destination");
        slots[s].depth = std::make_unique<Bar> (apvts, p + "depth", false);
        add (slots[s].src); add (slots[s].dst); add (slots[s].depth);
    }
    boxes = { { "LFO 1", {}, ModulationEngine::Lfo1 }, { "LFO 2", {}, ModulationEngine::Lfo2 },
              { "ENVELOPE FOLLOWER", {}, ModulationEngine::Env }, { "RANDOM", {}, ModulationEngine::Random },
              { "STEP MOD", {}, ModulationEngine::Step } };
    startTimerHz (30);
}

void ModulationPanel::resized()
{
    auto r = getLocalBounds().reduced (0);
    auto top = r.removeFromTop (196);
    const int gap = 8;
    const int widths[5] = { 232, 232, 200, 150, 0 };
    int x = top.getX();
    for (int i = 0; i < 5; ++i)
    {
        const int w = i == 4 ? top.getRight() - x : widths[i];
        boxes[(size_t) i].area = { x, top.getY(), w, top.getHeight() };
        x += w + gap;
    }

    for (int k = 0; k < 2; ++k)
    {
        auto a = boxes[(size_t) k].area.reduced (10, 8);
        a.removeFromTop (22);
        auto row1 = a.removeFromTop (36);
        lfoShape[k]->setBounds (row1.removeFromLeft (100));
        row1.removeFromLeft (8);
        lfoSync[k]->setBounds (row1.withTrimmedTop (13).withHeight (22));
        auto row2 = a.removeFromTop (38);
        lfoDiv[k]->setBounds (row2.removeFromLeft (100));
        auto kn = a.removeFromTop (80);
        lfoRate[k]->setBounds (kn.removeFromLeft (66));
        lfoPhase[k]->setBounds (kn.removeFromLeft (66));
    }
    {
        auto a = boxes[2].area.reduced (10, 8);
        a.removeFromTop (22);
        envAtk->setBounds (a.removeFromLeft (60).withHeight (82));
        envRel->setBounds (a.removeFromLeft (60).withHeight (82));
        envGain->setBounds (a.removeFromLeft (60).withHeight (82));
    }
    {
        auto a = boxes[3].area.reduced (10, 8);
        a.removeFromTop (22);
        rndDiv->setBounds (a.removeFromTop (36).withWidth (100));
        rndGlide->setBounds (a.removeFromTop (84).withWidth (66));
    }
    {
        auto a = boxes[4].area.reduced (10, 8);
        a.removeFromTop (22);
        stepDiv->setBounds (a.removeFromTop (36).withWidth (100));
        a.removeFromTop (4);
        const int cw = juce::jmax (18, a.getWidth() / 8);
        for (int i = 0; i < 8; ++i)
            stepVal[i]->setBounds (a.getX() + i * cw, a.getY(), cw, a.getHeight() - 8);
    }

    r.removeFromTop (gap);
    matrixArea = r;
    auto m = r.reduced (12, 8);
    m.removeFromTop (22);
    const int rowH = 36;
    for (int s = 0; s < 6; ++s)
    {
        auto row = m.removeFromTop (rowH);
        slots[s].src->setBounds (row.removeFromLeft (150));
        row.removeFromLeft (14);
        slots[s].dst->setBounds (row.removeFromLeft (230));
        row.removeFromLeft (18);
        slots[s].depth->setBounds (row.removeFromLeft (juce::jmin (420, row.getWidth() - 10)).withTrimmedTop (14).withHeight (22));
    }
}

void ModulationPanel::drawSourceBar (juce::Graphics& g, juce::Rectangle<float> r, float v, bool bipolar) const
{
    g.setColour (col::panel2);
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (col::accent);
    if (bipolar)
    {
        const float c = r.getCentreX(), x = r.getX() + r.getWidth() * (0.5f + 0.5f * juce::jlimit (-1.0f, 1.0f, v));
        g.fillRect (juce::jmin (c, x), r.getY(), std::abs (x - c), r.getHeight());
        g.setColour (col::dim);
        g.fillRect (c - 0.5f, r.getY(), 1.0f, r.getHeight());
    }
    else
        g.fillRect (r.getX(), r.getY(), r.getWidth() * juce::jlimit (0.0f, 1.0f, v), r.getHeight());
}

void ModulationPanel::paint (juce::Graphics& g)
{
    auto drawCard = [&] (juce::Rectangle<int> area, const juce::String& title)
    {
        auto r = area.toFloat().reduced (0.5f);
        g.setColour (col::panel);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        g.setColour (col::dim);
        g.setFont (uiFont (11.0f, true));
        g.drawText (title, area.getX() + 12, area.getY() + 8, area.getWidth() - 24, 16, juce::Justification::centredLeft);
    };

    for (auto& b : boxes)
    {
        drawCard (b.area, b.title);
        const float v = engine.getModulation().getSourceValueForUI (b.src);
        drawSourceBar (g, { (float) b.area.getRight() - 78.0f, (float) b.area.getY() + 13.0f, 66.0f, 6.0f }, v, b.src != ModulationEngine::Env);
    }
    drawCard (matrixArea, "MODULATION MATRIX   (source  >  destination,  depth -100% .. +100%)");

    // live level of each assigned source next to the matrix rows
    const auto* st = &engine.getParams();
    (void) st;
    auto m = matrixArea.reduced (12, 8);
    m.removeFromTop (22);
    for (int s = 0; s < 6; ++s)
    {
        auto row = m.removeFromTop (36);
        const auto* srcParam = apvts.getRawParameterValue ("mod_s" + juce::String (s + 1) + "_src");
        const int src = (int) (srcParam->load() + 0.5f);
        if (src > 0)
            drawSourceBar (g, { (float) row.getRight() - 90.0f, (float) row.getCentreY() - 3.0f, 80.0f, 6.0f },
                           engine.getModulation().getSourceValueForUI (src), src != ModulationEngine::Env);
    }
}
} // namespace bvrco::ui
