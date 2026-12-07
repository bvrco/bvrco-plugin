#include "Meters.h"
#include <cmath>

namespace bvrco::ui
{
LevelMeter::LevelMeter (std::function<float()> source) : read (std::move (source)) { startTimerHz (30); }

void LevelMeter::timerCallback()
{
    const float v = juce::jlimit (0.0f, 1.2f, read());
    shown = v > shown ? v : shown + 0.18f * (v - shown);   // instant attack, smooth release
    if (v >= hold) { hold = v; holdCount = 40; }
    else if (--holdCount < 0) hold = juce::jmax (0.0f, hold - 0.02f);
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::panel2);
    g.fillRoundedRectangle (r, 2.0f);
    // perceptual scale: -48 dB .. +1.6 dB
    auto toPos = [] (float lin) { return juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (juce::jmax (lin, 0.004f)) + 48.0f) / 49.6f); };
    const float h = r.getHeight() * toPos (shown);
    g.setColour (shown > 0.98f ? col::accentHi : col::accent);
    g.fillRoundedRectangle (r.getX(), r.getBottom() - h, r.getWidth(), h, 2.0f);
    g.setColour (col::text);
    g.fillRect (r.getX(), r.getBottom() - r.getHeight() * toPos (hold), r.getWidth(), 1.5f);
}

ScopeView::ScopeView (std::function<float (int)> s, std::function<int()> w, int size) : at (std::move (s)), wp (std::move (w)), n (size)
{
    startTimerHz (30);
}

void ScopeView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::panel2);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (col::line);
    g.drawHorizontalLine ((int) r.getCentreY(), r.getX() + 4.0f, r.getRight() - 4.0f);

    juce::Path p;
    const int w0 = wp();
    const float cy = r.getCentreY(), amp = r.getHeight() * 0.46f;
    for (int i = 0; i < n; ++i)
    {
        const float v = juce::jlimit (-1.0f, 1.0f, at ((w0 + i) % n));
        const float x = r.getX() + 4.0f + (r.getWidth() - 8.0f) * (float) i / (float) (n - 1);
        if (i == 0) p.startNewSubPath (x, cy - v * amp); else p.lineTo (x, cy - v * amp);
    }
    g.setColour (col::accent.withAlpha (0.25f));
    g.strokePath (p, juce::PathStrokeType (3.5f));
    g.setColour (col::accentHi);
    g.strokePath (p, juce::PathStrokeType (1.3f));
}
} // namespace bvrco::ui
