#include "SequencerView.h"

namespace bvrco::ui
{
SequencerView::SequencerView (APVTS& a, Engine& e) : apvts (a), engine (e)
{
    const auto ids = engine.getLaneIds();
    for (int i = 0; i < engine.getNumModules(); ++i)
    {
        auto l = std::make_unique<LaneUi>();
        l->name = engine.getModule (i).getName();
        const juce::String lane = ids[(size_t) i];
        l->gateLen = std::make_unique<Bar> (apvts, "seq_" + lane + "_len", false);
        addAndMakeVisible (*l->gateLen);
        for (int s = 0; s < 16; ++s)
        {
            const juce::String n (s + 1);
            l->on[s] = apvts.getRawParameterValue ("seq_" + lane + "_s" + n);
            l->level[s] = apvts.getRawParameterValue ("seq_" + lane + "_l" + n);
            l->prob[s] = apvts.getRawParameterValue ("seq_" + lane + "_p" + n);
            l->pOn[s] = apvts.getParameter ("seq_" + lane + "_s" + n);
            l->pLevel[s] = apvts.getParameter ("seq_" + lane + "_l" + n);
            l->pProb[s] = apvts.getParameter ("seq_" + lane + "_p" + n);
        }
        lanes.push_back (std::move (l));
    }
    enable = std::make_unique<Toggle> (apvts, "seq_enable", "Sequencer");
    steps = std::make_unique<Choice> (apvts, "seq_steps", "Steps");
    division = std::make_unique<Choice> (apvts, "seq_div", "Division");
    addAndMakeVisible (*enable); addAndMakeVisible (*steps); addAndMakeVisible (*division);

    hint.setText ("click: on/off   drag: level   alt-drag: probability   double-click: reset", juce::dontSendNotification);
    hint.setFont (uiFont (10.5f));
    hint.setColour (juce::Label::textColourId, col::dim);
    hint.setJustificationType (juce::Justification::centredRight);
    hint.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (hint);
    startTimerHz (30);
}

int SequencerView::numSteps() const { return engine.getSequencer().getNumSteps(); }

void SequencerView::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    auto head = r.removeFromTop (38);
    enable->setBounds (head.removeFromLeft (110).withTrimmedTop (12).withHeight (20));
    head.removeFromLeft (10);
    steps->setBounds (head.removeFromLeft (80));
    head.removeFromLeft (10);
    division->setBounds (head.removeFromLeft (100));
    hint.setBounds (head);
    r.removeFromTop (4);
    gridArea = r;
    int y = r.getY();
    for (auto& l : lanes)
    {
        l->gateLen->setBounds (r.getX() + labelW, y + 10, lenW - 8, laneH - 20);
        y += laneH;
    }
}

juce::Rectangle<float> SequencerView::cellRect (int lane, int step) const
{
    const float x0 = (float) (gridArea.getX() + labelW + lenW);
    const float w = (float) gridArea.getRight() - x0;
    const float cw = w / 16.0f;
    // the active step count spreads over the full width so 4 steps = 4 big cells
    const int n = numSteps();
    const float cwActive = w / (float) n;
    (void) cw;
    return { x0 + (float) step * cwActive + 2.0f, (float) (gridArea.getY() + lane * laneH) + 3.0f, cwActive - 4.0f, (float) laneH - 6.0f };
}

SequencerView::Hit SequencerView::cellAt (juce::Point<int> p) const
{
    const int n = numSteps();
    for (int l = 0; l < (int) lanes.size(); ++l)
        for (int s = 0; s < n; ++s)
            if (cellRect (l, s).contains (p.toFloat())) return { l, s };
    return {};
}

void SequencerView::setParam (juce::RangedAudioParameter* p, float real)
{
    p->setValueNotifyingHost (p->convertTo0to1 (real));
}

void SequencerView::mouseDown (const juce::MouseEvent& e)
{
    active = cellAt (e.getPosition());
    dragged = false;
    downPos = e.getPosition();
    editingProb = e.mods.isAltDown() || e.mods.isRightButtonDown();
    if (active.lane < 0) return;
    auto& l = *lanes[(size_t) active.lane];
    const int s = active.step;
    if (! editingProb)
    {
        l.pOn[s]->beginChangeGesture();
        setParam (l.pOn[s], l.on[s]->load() > 0.5f ? 0.0f : 1.0f);
        l.pOn[s]->endChangeGesture();
    }
}

void SequencerView::mouseDrag (const juce::MouseEvent& e)
{
    if (active.lane < 0) return;
    if (! dragged && std::abs (e.getPosition().y - downPos.y) < 4) return;
    dragged = true;
    auto& l = *lanes[(size_t) active.lane];
    const int s = active.step;
    const auto cell = cellRect (active.lane, s);
    const float v = juce::jlimit (0.0f, 1.0f, 1.0f - (float) (e.getPosition().y - cell.getY()) / cell.getHeight());
    if (editingProb)
    {
        l.pProb[s]->beginChangeGesture();
        setParam (l.pProb[s], juce::jmax (0.05f, v));
        l.pProb[s]->endChangeGesture();
    }
    else
    {
        l.pLevel[s]->beginChangeGesture();
        setParam (l.pLevel[s], juce::jmax (0.05f, v));
        l.pLevel[s]->endChangeGesture();
        if (l.on[s]->load() < 0.5f) setParam (l.pOn[s], 1.0f);    // dragging a level implies "on"
    }
}

void SequencerView::mouseUp (const juce::MouseEvent&) { active = {}; }

void SequencerView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto h = cellAt (e.getPosition());
    if (h.lane < 0) return;
    auto& l = *lanes[(size_t) h.lane];
    setParam (l.pOn[h.step], 1.0f);
    setParam (l.pLevel[h.step], 1.0f);
    setParam (l.pProb[h.step], 1.0f);
}

void SequencerView::timerCallback()
{
    const int s = engine.getSequencer().isEnabled() ? engine.getSequencer().getCurrentStep() : -1;
    shownStep = s;
    repaint (gridArea);
}

void SequencerView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::panel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (col::line);
    g.drawRoundedRectangle (r, 8.0f, 1.0f);

    const int n = numSteps();
    const bool seqOn = engine.getSequencer().isEnabled();
    for (int li = 0; li < (int) lanes.size(); ++li)
    {
        auto& l = *lanes[(size_t) li];
        const float y = (float) (gridArea.getY() + li * laneH);
        g.setColour (col::dim);
        g.setFont (uiFont (11.0f, true));
        g.drawText (l.name, gridArea.getX(), (int) y, labelW - 4, laneH, juce::Justification::centredLeft);
        g.setFont (uiFont (9.5f));
        g.drawText ("GATE", gridArea.getX() + labelW, (int) y + 2, lenW, 10, juce::Justification::centredLeft);

        for (int s = 0; s < n; ++s)
        {
            const auto c = cellRect (li, s);
            const bool on = l.on[s]->load() > 0.5f;
            const float lvl = l.level[s]->load();
            const float pr = l.prob[s]->load();
            const bool beat = (s % 4) == 0;

            g.setColour (beat ? col::panel2.brighter (0.05f) : col::panel2);
            g.fillRoundedRectangle (c, 4.0f);
            if (on && seqOn)
            {
                const float h = juce::jmax (3.0f, c.getHeight() * lvl);
                auto fill = c.withTop (c.getBottom() - h);
                g.setColour (col::accent.withAlpha (0.35f + 0.65f * pr));
                g.fillRoundedRectangle (fill, 4.0f);
                if (pr < 0.999f)
                {   // probability marker: amber tick at the top, length = probability
                    g.setColour (col::amber);
                    g.fillRect (c.getX() + 3.0f, c.getY() + 2.0f, (c.getWidth() - 6.0f) * pr, 2.0f);
                }
            }
            else if (on)
            {
                g.setColour (col::dim.withAlpha (0.35f));
                g.fillRoundedRectangle (c.withTop (c.getBottom() - juce::jmax (3.0f, c.getHeight() * lvl)), 4.0f);
            }
            g.setColour (s == shownStep ? col::text : col::line);
            g.drawRoundedRectangle (c, 4.0f, s == shownStep ? 1.6f : 1.0f);
        }
    }
}
} // namespace bvrco::ui
