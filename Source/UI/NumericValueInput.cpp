#include "NumericValueInput.h"
#include "SliderKeyboard.h"
#include "../Parameters/PluginParameters.h"

#include <cmath>
#include <memory>

namespace
{
bool normaliseSignedDecimalInput(const juce::String& text,
                                 const juce::String& displaySuffix,
                                 juce::String& normalised)
{
    const bool hasDisplaySuffix = displaySuffix.isNotEmpty() && text.endsWith(displaySuffix);
    const auto numericText = hasDisplaySuffix
        ? text.dropLastCharacters(displaySuffix.length())
        : text;

    int index = 0;
    if (numericText.startsWithChar('+') || numericText.startsWithChar('-'))
        ++index;

    int integerDigits = 0;
    int decimalPoint = -1;

    for (; index < numericText.length(); ++index)
    {
        const auto character = numericText[index];
        if (character >= '0' && character <= '9')
        {
            if (decimalPoint < 0)
                ++integerDigits;
            continue;
        }

        if (character == '.' && decimalPoint < 0 && integerDigits > 0)
        {
            decimalPoint = index;
            continue;
        }

        return false;
    }

    // Validate the entire text before dropping excess fractional digits, so a
    // malformed paste never becomes a different, apparently valid number.
    normalised = decimalPoint < 0
        ? numericText
        : numericText.substring(0, decimalPoint + 2);
    if (hasDisplaySuffix)
        normalised += displaySuffix;
    return normalised.length() <= 16;
}

bool normalisePercentageInput(const juce::String& text, juce::String& normalised)
{
    if (text.length() > 16)
        return false;

    const bool hasSuffix = text.endsWithChar('%');
    const auto numericText = hasSuffix ? text.dropLastCharacters(1) : text;

    int percentage = 0;
    for (int index = 0; index < numericText.length(); ++index)
    {
        const auto character = numericText[index];
        if (character < '0' || character > '9')
            return false;

        // Check each digit before the accumulator can overflow on a long paste.
        percentage = percentage * 10 + static_cast<int>(character - '0');
        if (percentage > 100)
            return false;
    }

    normalised = numericText + (hasSuffix ? "%" : "");
    return true;
}

bool parsePercentageInput(const juce::String& text, double& parsedValue)
{
    juce::String normalised;
    if (!normalisePercentageInput(text, normalised))
        return false;

    if (normalised.endsWithChar('%'))
        normalised = normalised.dropLastCharacters(1);

    if (normalised.isEmpty())
        return false;

    parsedValue = normalised.getDoubleValue();
    return std::isfinite(parsedValue) && parsedValue >= 0.0 && parsedValue <= 100.0;
}

bool normalisePanoramaInput(const juce::String& text, juce::String& normalised)
{
    if (text.length() > 16)
        return false;

    normalised = text.toUpperCase();
    if (normalised == "C")
        return true;

    const bool hasDirection = normalised.endsWithChar('L') || normalised.endsWithChar('R');
    const auto numericText = hasDirection ? normalised.dropLastCharacters(1) : normalised;
    const bool hasSign = numericText.startsWithChar('-') || numericText.startsWithChar('+');
    if (hasDirection && hasSign)
        return false;

    int magnitude = 0;
    for (int index = hasSign ? 1 : 0; index < numericText.length(); ++index)
    {
        const auto character = numericText[index];
        if (character < '0' || character > '9')
            return false;

        magnitude = magnitude * 10 + static_cast<int>(character - '0');
        if (magnitude > static_cast<int>(PluginParameters::samplePanMaximum))
            return false;
    }

    // Empty text, a sign or a direction alone can occur during an edit.
    return true;
}

bool parsePanoramaInput(const juce::String& text, double& parsedValue)
{
    juce::String normalised;
    if (!normalisePanoramaInput(text, normalised))
        return false;
    if (normalised == "C")
    {
        parsedValue = 0.0;
        return true;
    }

    const bool isLeft = normalised.endsWithChar('L');
    if (isLeft || normalised.endsWithChar('R'))
        normalised = normalised.dropLastCharacters(1);
    if (normalised.isEmpty() || normalised == "-" || normalised == "+")
        return false;

    parsedValue = normalised.getDoubleValue() * (isLeft ? -1.0 : 1.0);
    return true;
}

class NumericTextEditor final : public juce::TextEditor
{
public:
    NumericTextEditor(const juce::String& name,
                      NumericValueInput::Validation inputValidation,
                      const juce::String& suffix,
                      juce::Slider& controlledSlider)
        : juce::TextEditor(name),
          validation(inputValidation),
          displaySuffix(suffix),
          slider(controlledSlider) {}

    void insertTextAtCaret(const juce::String& insertion) override
    {
        const auto currentText = getText();
        const auto selection = getHighlightedRegion();
        const auto candidate = currentText.replaceSection(selection.getStart(),
                                                          selection.getLength(), insertion);
        juce::String normalised;
        if (validation == NumericValueInput::Validation::meterNumber
            || validation == NumericValueInput::Validation::tempo)
        {
            const auto digits = displaySuffix.isNotEmpty() && candidate.endsWith(displaySuffix)
                ? candidate.dropLastCharacters(displaySuffix.length()) : candidate;
            const int maximumDigits = validation == NumericValueInput::Validation::tempo ? 3 : 2;
            if (digits.length() <= maximumDigits && digits.containsOnly("0123456789"))
                juce::TextEditor::insertTextAtCaret(insertion);
            return;
        }
        const bool isValid = validation == NumericValueInput::Validation::percentage
            ? normalisePercentageInput(candidate, normalised)
            : (validation == NumericValueInput::Validation::panorama
                ? normalisePanoramaInput(candidate, normalised)
                : normaliseSignedDecimalInput(candidate, displaySuffix, normalised));
        if (!isValid || normalised == currentText)
            return;

        // Keep the original selection on rejection. For accepted edits, replace
        // the suffix through JUCE's normal insertion path to retain undo/redo.
        const int caret = juce::jmin(selection.getStart() + insertion.length(), normalised.length());
        setHighlightedRegion({ selection.getStart(), currentText.length() });
        juce::TextEditor::insertTextAtCaret(normalised.substring(selection.getStart()));
        setCaretPosition(caret);
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        const double valueBeforeNudge = slider.getValueFromText(getText());
        if (!SliderKeyboard::nudgeSliderFromArrow(slider, key, valueBeforeNudge))
            return juce::TextEditor::keyPressed(key);

        setText(slider.getTextFromValue(slider.getValue()), false);
        setHighlightedRegion({ 0, getText().length() });
        return true;
    }

private:
    const NumericValueInput::Validation validation;
    const juce::String displaySuffix;
    juce::Slider& slider;
};
}

namespace NumericInput
{
bool parseSignedDecimalInput(const juce::String& text,
                             const juce::String& displaySuffix,
                             double& parsedValue)
{
    juce::String normalised;
    if (!normaliseSignedDecimalInput(text, displaySuffix, normalised))
        return false;

    if (displaySuffix.isNotEmpty() && normalised.endsWith(displaySuffix))
        normalised = normalised.dropLastCharacters(displaySuffix.length());

    if (normalised.isEmpty() || normalised == "+" || normalised == "-"
        || normalised.endsWithChar('.'))
        return false;

    parsedValue = normalised.getDoubleValue();
    return std::isfinite(parsedValue);
}

void configureSignedDecimalValueInput(juce::Slider& slider, const juce::String& displaySuffix)
{
    // SliderAttachment replaces these functions, so configure them after binding.
    slider.setNumDecimalPlacesToDisplay(1);
    slider.textFromValueFunction = [displaySuffix] (double value)
    {
        if (std::abs(value) < 0.05)
            value = 0.0;

        return juce::String(value >= 0.0 ? "+" : "")
            + juce::String(value, 1) + displaySuffix;
    };
    auto* sliderPointer = &slider;
    slider.valueFromTextFunction = [sliderPointer, displaySuffix] (const juce::String& text)
    {
        double value = 0.0;
        return parseSignedDecimalInput(text, displaySuffix, value)
            ? value
            : sliderPointer->getValue();
    };
    slider.updateText();
}

void configurePercentageValueInput(juce::Slider& slider)
{
    slider.setNumDecimalPlacesToDisplay(0);
    slider.textFromValueFunction = [] (double value)
    {
        const double percentage = juce::jlimit(0.0, 1.0, value) * 100.0;
        return juce::String(percentage, 0) + "%";
    };
    auto* sliderPointer = &slider;
    slider.valueFromTextFunction = [sliderPointer] (const juce::String& text)
    {
        double percentage = 0.0;
        return parsePercentageInput(text, percentage)
            ? percentage / 100.0
            : sliderPointer->getValue();
    };
    slider.updateText();
}

void configurePanoramaValueInput(juce::Slider& slider)
{
    slider.setNumDecimalPlacesToDisplay(0);
    slider.textFromValueFunction = [] (double value)
    {
        const int position = juce::roundToInt(juce::jlimit(
            static_cast<double>(PluginParameters::samplePanMinimum),
            static_cast<double>(PluginParameters::samplePanMaximum), value));
        return position == 0 ? juce::String("C")
                             : juce::String(std::abs(position)) + (position < 0 ? "L" : "R");
    };
    auto* sliderPointer = &slider;
    slider.valueFromTextFunction = [sliderPointer] (const juce::String& text)
    {
        double position = 0.0;
        return parsePanoramaInput(text, position) ? position : sliderPointer->getValue();
    };
    slider.updateText();
}
}

NumericValueInput::NumericValueInput(juce::Slider& controlledSlider,
                                     const juce::String& name,
                                     Validation inputValidation,
                                     const juce::String& suffix)
    : juce::Label(name, {}),
      slider(controlledSlider),
      validation(inputValidation),
      displaySuffix(suffix)
{
    setEditable(true, true, false);
    setJustificationType(juce::Justification::centred);
    setFont(juce::Font(juce::FontOptions(15.0f)));
    setColour(juce::Label::textColourId, juce::Colours::black);
    setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
    setMouseCursor(juce::MouseCursor::UpDownLeftRightResizeCursor);
    setKeyboardType(juce::TextInputTarget::decimalKeyboard);
    slider.addListener(this);
    refreshValue();
}

NumericValueInput::~NumericValueInput()
{
    endDrag();
    slider.removeListener(this);
}

juce::TextEditor* NumericValueInput::createEditorComponent()
{
    auto editor = std::make_unique<NumericTextEditor>(getName(), validation, displaySuffix, slider);
    editor->setFont(getFont());
    editor->setJustification(juce::Justification::centred);
    editor->setColour(juce::TextEditor::textColourId, juce::Colours::black);
    editor->setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xffe6e6e6));
    editor->setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff808080));
    editor->setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::black);
    editor->setColour(juce::TextEditor::highlightColourId, juce::Colours::transparentBlack);
    editor->setColour(juce::TextEditor::highlightedTextColourId, juce::Colours::black);
    if (validation == Validation::meterNumber)
    {
        editor->setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff9d9d9d));
        editor->setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        editor->setBorder({});
        editor->setIndents(0, 0);
    }
    editor->setCaretVisible(false);
    // Label takes ownership of the editor returned by this JUCE factory hook.
    return editor.release();
}

bool NumericValueInput::keyPressed(const juce::KeyPress& key)
{
    return SliderKeyboard::nudgeSliderFromArrow(slider, key, slider.getValue())
        || juce::Label::keyPressed(key);
}

void NumericValueInput::mouseDown(const juce::MouseEvent& event)
{
    stopTimer();
    canDrag = event.mods.isLeftButtonDown() && isEnabled() && !isBeingEdited();
    if (canDrag && validation == Validation::meterNumber)
        setColour(juce::Label::backgroundColourId, juce::Colour(0xff9d9d9d));
    dragStartValue = slider.getValue();
    dragAxis = ValueDragAxis::undecided;
}

void NumericValueInput::mouseDrag(const juce::MouseEvent& event)
{
    if (!canDrag || !event.mods.isLeftButtonDown())
        return;

    if (!dragGesture.has_value())
    {
        const int horizontal = event.getDistanceFromDragStartX();
        const int vertical = event.getDistanceFromDragStartY();
        if (juce::jmax(std::abs(horizontal), std::abs(vertical)) < 3)
            return;

        dragAxis = std::abs(horizontal) > std::abs(vertical)
            ? ValueDragAxis::horizontal : ValueDragAxis::vertical;
        dragGesture.emplace(slider);
        if (manualGestureParameter != nullptr)
            manualGestureParameter->beginChangeGesture();
    }

    const int movement = dragAxis == ValueDragAxis::horizontal
        ? event.getDistanceFromDragStartX() : -event.getDistanceFromDragStartY();
    const double dragExtent = juce::jmax(1, slider.getMouseDragSensitivity());
    const double proportion = juce::jlimit(0.0, 1.0,
        slider.valueToProportionOfLength(dragStartValue)
            + movement / dragExtent);
    slider.setValue(slider.proportionOfLengthToValue(proportion), juce::sendNotificationSync);
}

void NumericValueInput::mouseUp(const juce::MouseEvent& event)
{
    if (validation == Validation::meterNumber)
        setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    const bool couldDrag = canDrag;
    canDrag = false;
    if (dragGesture.has_value())
    {
        endDrag();
        return;
    }

    if (onDoubleClick)
    {
        if (couldDrag && contains(event.getPosition()) && !event.mods.isPopupMenu()
            && (!event.mouseWasDraggedSinceMouseDown() || event.getDistanceFromDragStart() < 4))
        {
            if (event.getNumberOfClicks() >= 2)
                onDoubleClick();
            else
                startTimer(juce::MouseEvent::getDoubleClickTimeout());
        }
        return;
    }

    if (couldDrag && event.mouseWasDraggedSinceMouseDown()
        && event.getDistanceFromDragStart() < 4
        && contains(event.getPosition()) && !event.mods.isPopupMenu())
    {
        showEditor();
        return;
    }

    juce::Label::mouseUp(event);
}

void NumericValueInput::visibilityChanged()
{
    if (!isShowing())
    {
        stopTimer();
        endDrag();
    }
}

void NumericValueInput::timerCallback()
{
    stopTimer();
    if (isEnabled() && isShowing() && hasKeyboardFocus(false))
        showEditor();
}

void NumericValueInput::textEditorReturnKeyPressed(juce::TextEditor& editor)
{
    commitEdit(editor.getText());
}

void NumericValueInput::textEditorEscapeKeyPressed(juce::TextEditor&)
{
    discardEdit();
}

void NumericValueInput::textEditorFocusLost(juce::TextEditor& editor)
{
    commitEdit(editor.getText());
}

void NumericValueInput::commitEdit(const juce::String& text)
{
    const bool textChanged = text != getText();
    hideEditor(true);
    // Merely opening and closing a field must not overwrite new automation.
    if (textChanged)
    {
        const double value = slider.getNormalisableRange().snapToLegalValue(slider.getValueFromText(text));
        if (value != slider.getValue())
        {
            const juce::Slider::ScopedDragNotification gesture(slider);
            slider.setValue(value, juce::sendNotificationSync);
        }
    }
    refreshValue();
}

void NumericValueInput::discardEdit()
{
    endDrag();
    hideEditor(true);
    refreshValue();
}

void NumericValueInput::endDrag()
{
    canDrag = false;
    if (!dragGesture.has_value())
        return;

    if (manualGestureParameter != nullptr)
        manualGestureParameter->endChangeGesture();
    dragGesture.reset();
    dragAxis = ValueDragAxis::undecided;
}

void NumericValueInput::refreshDisplay()
{
    if (!isBeingEdited())
        refreshValue();
}

void NumericValueInput::sliderValueChanged(juce::Slider*)
{
    if (!isBeingEdited())
        refreshValue();
}

void NumericValueInput::refreshValue()
{
    setText(slider.getTextFromValue(slider.getValue()), juce::dontSendNotification);
}
