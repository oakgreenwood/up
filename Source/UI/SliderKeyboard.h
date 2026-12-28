#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace SliderKeyboard
{
int getArrowDirection(const juce::KeyPress& key);
bool nudgeSliderFromArrow(juce::Slider& slider, const juce::KeyPress& key, double valueBeforeNudge);
}

class KeyboardStepSlider final : public juce::Slider
{
public:
    bool keyPressed(const juce::KeyPress& key) override;
};
