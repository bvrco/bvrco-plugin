#include "LookAndFeel.h"

namespace bvrco::ui
{
BvrcoLookAndFeel::BvrcoLookAndFeel()
{
#if JUCE_WINDOWS
    setDefaultSansSerifTypefaceName ("Segoe UI");
#elif JUCE_MAC
    setDefaultSansSerifTypefaceName ("Helvetica Neue");
#endif
    setColour (juce::ResizableWindow::backgroundColourId, col::bg);
    setColour (juce::Label::textColourId, col::text);
    setColour (juce::ComboBox::textColourId, col::text);
    setColour (juce::ComboBox::backgroundColourId, col::panel2);
    setColour (juce::ComboBox::outlineColourId, col::line);
    setColour (juce::ComboBox::arrowColourId, col::dim);
    setColour (juce::PopupMenu::backgroundColourId, col::panel);
    setColour (juce::PopupMenu::textColourId, col::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accent);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::TextButton::buttonColourId, col::panel2);
    setColour (juce::TextButton::buttonOnColourId, col::accent);
    setColour (juce::TextButton::textColourOffId, col::dim);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::TextEditor::backgroundColourId, col::panel2);
    setColour (juce::TextEditor::textColourId, col::text);
    setColour (juce::TextEditor::outlineColourId, col::line);
    setColour (juce::TextEditor::focusedOutlineColourId, col::accent);
    setColour (juce::AlertWindow::backgroundColourId, col::panel);
    setColour (juce::AlertWindow::textColourId, col::text);
    setColour (juce::AlertWindow::outlineColourId, col::line);
}

void BvrcoLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const float cx = b.getCentreX(), cy = b.getCentreY();
    const float ang = a0 + pos * (a1 - a0);
    const bool en = s.isEnabled();
    const float arcR = r - 2.0f;

    g.setColour (col::panel2);
    g.fillEllipse (cx - r * 0.76f, cy - r * 0.76f, r * 1.52f, r * 1.52f);
    g.setColour (col::line);
    g.drawEllipse (cx - r * 0.76f, cy - r * 0.76f, r * 1.52f, r * 1.52f, 1.0f);

    juce::Path track;
    track.addCentredArc (cx, cy, arcR, arcR, 0.0f, a0, a1, true);
    g.setColour (col::line);
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // bipolar parameters fill from the centre
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float zeroAng = bipolar ? a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0) : a0;
    juce::Path val;
    val.addCentredArc (cx, cy, arcR, arcR, 0.0f, juce::jmin (zeroAng, ang), juce::jmax (zeroAng, ang), true);
    g.setColour (en ? (s.isMouseOverOrDragging() ? col::accentHi : col::accent) : col::dim);
    g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path p;
    p.addRoundedRectangle (-1.3f, -r * 0.70f, 2.6f, r * 0.38f, 1.0f);
    g.setColour (col::text);
    g.fillPath (p, juce::AffineTransform::rotation (ang).translated (cx, cy));
}

void BvrcoLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                                         juce::Slider::SliderStyle style, juce::Slider& s)
{
    const bool vertical = style == juce::Slider::LinearVertical || style == juce::Slider::LinearBarVertical;
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float zero = (float) s.valueToProportionOfLength (bipolar ? 0.0 : s.getMinimum());
    const juce::Colour fill = s.isEnabled() ? col::accent : col::dim;

    if (vertical)
    {
        const float cx = (float) x + (float) w * 0.5f;
        const float top = (float) y + 4.0f, bot = (float) (y + h) - 4.0f;
        const float zy = bot - zero * (bot - top);
        g.setColour (col::line);
        g.fillRoundedRectangle (cx - 2.0f, top, 4.0f, bot - top, 2.0f);
        g.setColour (fill);
        g.fillRoundedRectangle (cx - 2.0f, juce::jmin (zy, sliderPos), 4.0f, std::abs (zy - sliderPos), 2.0f);
        g.setColour (col::text);
        g.fillEllipse (cx - 5.0f, sliderPos - 5.0f, 10.0f, 10.0f);
    }
    else
    {
        const float cy = (float) y + (float) h * 0.5f;
        const float l = (float) x + 4.0f, r = (float) (x + w) - 4.0f;
        const float zx = l + zero * (r - l);
        g.setColour (col::line);
        g.fillRoundedRectangle (l, cy - 2.0f, r - l, 4.0f, 2.0f);
        g.setColour (fill);
        g.fillRoundedRectangle (juce::jmin (zx, sliderPos), cy - 2.0f, std::abs (sliderPos - zx), 4.0f, 2.0f);
        g.setColour (col::text);
        g.fillEllipse (sliderPos - 5.0f, cy - 5.0f, 10.0f, 10.0f);
    }
}

void BvrcoLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    const auto area = b.getLocalBounds().toFloat();
    const float ph = 14.0f, pw = 26.0f;
    const auto pill = juce::Rectangle<float> (area.getX() + 1.0f, area.getCentreY() - ph * 0.5f, pw, ph);
    const bool on = b.getToggleState();
    g.setColour (on ? col::accent : col::panel2);
    g.fillRoundedRectangle (pill, ph * 0.5f);
    g.setColour (on ? col::accentHi : col::line);
    g.drawRoundedRectangle (pill, ph * 0.5f, 1.0f);
    const float kx = on ? pill.getRight() - ph * 0.5f - 0.0f : pill.getX() + ph * 0.5f;
    g.setColour (on ? juce::Colours::white : col::dim);
    g.fillEllipse (kx - 4.5f, pill.getCentreY() - 4.5f, 9.0f, 9.0f);

    g.setColour (highlighted ? col::text : (on ? col::text : col::dim));
    g.setFont (uiFont (12.0f));
    g.drawText (b.getButtonText(), (int) (pill.getRight() + 6.0f), 0, b.getWidth() - (int) pw - 8, b.getHeight(),
                juce::Justification::centredLeft);
}

void BvrcoLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (col::panel2);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (box.hasKeyboardFocus (true) || box.isPopupActive() ? col::accent : col::line);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 3.5f, ay - 2.0f, ax + 3.5f, ay - 2.0f, ax, ay + 2.5f);
    g.setColour (col::dim);
    g.fillPath (arrow);
}

void BvrcoLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 22, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void BvrcoLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    juce::Colour c = b.getToggleState() ? col::accent : col::panel2;
    if (highlighted) c = c.brighter (0.12f);
    if (down) c = c.darker (0.15f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (b.getToggleState() ? col::accentHi : col::line);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
}
} // namespace bvrco::ui
