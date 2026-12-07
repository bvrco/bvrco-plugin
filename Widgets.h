#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "LookAndFeel.h"

namespace bvrco::ui
{
using APVTS = juce::AudioProcessorValueTreeState;

// Rotary knob + caption. While hovered/dragged the caption shows the parameter's value text.
class Knob final : public juce::Component
{
public:
    Knob (APVTS& apvts, const juce::String& paramId, const juce::String& caption)
        : captionText (caption), attachment (apvts, paramId, slider)
    {
        slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slider.setMouseDragSensitivity (180);
        slider.addMouseListener (this, false);
        addAndMakeVisible (slider);
        label.setJustificationType (juce::Justification::centred);
        label.setFont (uiFont (11.0f));
        label.setColour (juce::Label::textColourId, col::dim);
        label.setInterceptsMouseClicks (false, false);
        label.setText (captionText, juce::dontSendNotification);
        addAndMakeVisible (label);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromBottom (14));
        slider.setBounds (r);
    }

    void mouseEnter (const juce::MouseEvent&) override { showValue (true); }
    void mouseExit (const juce::MouseEvent&) override  { if (! slider.isMouseButtonDown()) showValue (false); }
    void mouseDrag (const juce::MouseEvent&) override  { showValue (true); }
    void mouseUp (const juce::MouseEvent&) override    { showValue (slider.isMouseOver()); }
    void mouseDoubleClick (const juce::MouseEvent&) override { showValue (true); }

    juce::Slider slider;

private:
    void showValue (bool v)
    {
        if (v)
        {
            label.setColour (juce::Label::textColourId, col::text);
            label.setText (slider.getTextFromValue (slider.getValue()), juce::dontSendNotification);
        }
        else
        {
            label.setColour (juce::Label::textColourId, col::dim);
            label.setText (captionText, juce::dontSendNotification);
        }
    }

    juce::String captionText;
    juce::Label label;
    APVTS::SliderAttachment attachment;
};

// ComboBox bound to a choice parameter, with a small caption above.
class Choice final : public juce::Component
{
public:
    Choice (APVTS& apvts, const juce::String& paramId, const juce::String& caption)
    {
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramId)))
            combo.addItemList (p->choices, 1);
        attachment = std::make_unique<APVTS::ComboBoxAttachment> (apvts, paramId, combo);
        label.setText (caption, juce::dontSendNotification);
        label.setFont (uiFont (10.5f));
        label.setColour (juce::Label::textColourId, col::dim);
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);
        addAndMakeVisible (combo);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromTop (13));
        combo.setBounds (r.removeFromTop (22));
    }
    juce::ComboBox combo;
private:
    juce::Label label;
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

class Toggle final : public juce::Component
{
public:
    Toggle (APVTS& apvts, const juce::String& paramId, const juce::String& caption)
        : attachment (apvts, paramId, button)
    {
        button.setButtonText (caption);
        addAndMakeVisible (button);
    }
    void resized() override { button.setBounds (getLocalBounds()); }
    juce::ToggleButton button;
private:
    APVTS::ButtonAttachment attachment;
};

// Horizontal / vertical slider with attachment (used by matrix + step modulator).
class Bar final : public juce::Component
{
public:
    Bar (APVTS& apvts, const juce::String& paramId, bool vertical)
        : attachment (apvts, paramId, slider)
    {
        slider.setSliderStyle (vertical ? juce::Slider::LinearVertical : juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        addAndMakeVisible (slider);
    }
    void resized() override { slider.setBounds (getLocalBounds()); }
    juce::Slider slider;
private:
    APVTS::SliderAttachment attachment;
};
} // namespace bvrco::ui
