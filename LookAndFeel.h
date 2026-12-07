#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace bvrco::ui
{
namespace col
{
    inline const juce::Colour bg       { 0xff0a0a0c };
    inline const juce::Colour panel    { 0xff131316 };
    inline const juce::Colour panel2   { 0xff1b1b20 };
    inline const juce::Colour line     { 0xff2b2b32 };
    inline const juce::Colour text     { 0xffe9e9ec };
    inline const juce::Colour dim      { 0xff80808b };
    inline const juce::Colour accent   { 0xffe5232b };
    inline const juce::Colour accentHi { 0xffff5057 };
    inline const juce::Colour amber    { 0xffffb347 };
}

inline juce::Font uiFont (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (height).withStyle (bold ? "Bold" : "Regular"));
}

class BvrcoLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    BvrcoLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float sliderPos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return uiFont (12.0f); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return uiFont (12.0f, true); }
    juce::Font getPopupMenuFont() override { return uiFont (13.0f); }
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
};
} // namespace bvrco::ui
