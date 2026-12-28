#include "SliderKeyboard.h"

namespace SliderKeyboard
{
int getArrowDirection(const juce::KeyPress& key)
{
    // Only Shift changes the step. Leave command/control/alt shortcuts alone
    // on every platform, including where JUCE aliases Command to Control.
    if (key.getModifiers().withoutFlags(juce::ModifierKeys::shiftModifier)
            .isAnyModifierKeyDown())
        return 0;

    const int code = key.getKeyCode();
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey)
        return 1;
    if (code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey)
        return -1;
    return 0;
}

bool nudgeSliderFromArrow(juce::Slider& slider,
                          const juce::KeyPress& key,
                          double valueBeforeNudge)
{
    const int direction = getArrowDirection(key);
    const double interval = slider.getInterval() > 0.0
        ? slider.getInterval() : slider.getRange().getLength() * 0.01;
    if (direction == 0 || interval <= 0.0)
        return false;

    const juce::Slider::ScopedDragNotification gesture(slider);
    const double multiplier = key.getModifiers().isShiftDown() ? 10.0 : 1.0;
    slider.setValue(valueBeforeNudge + direction * interval * multiplier,
                    juce::sendNotificationSync);
    return true;
}
}

bool KeyboardStepSlider::keyPressed(const juce::KeyPress& key)
{
    if (key.getModifiers().isShiftDown()
        && SliderKeyboard::nudgeSliderFromArrow(*this, key, getValue()))
        return true;

    return juce::Slider::keyPressed(key);
}
