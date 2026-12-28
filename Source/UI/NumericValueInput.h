#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include <optional>

namespace NumericInput
{
bool parseSignedDecimalInput(const juce::String& text,
                             const juce::String& displaySuffix,
                             double& parsedValue);

// Configure text conversion after constructing the slider attachment.
void configureSignedDecimalValueInput(juce::Slider& slider, const juce::String& displaySuffix);
void configurePercentageValueInput(juce::Slider& slider);
void configurePanoramaValueInput(juce::Slider& slider);
}

enum class ValueDragAxis { undecided, vertical, horizontal };

// A separate label keeps text editing independent of automated slider updates.
class NumericValueInput final : public juce::Label,
                                private juce::Slider::Listener,
                                private juce::Timer
{
public:
    enum class Validation
    {
        signedDecimal,
        percentage,
        panorama,
        meterNumber,
        tempo
    };

    NumericValueInput(juce::Slider& controlledSlider,
                      const juce::String& name,
                      Validation validation = Validation::signedDecimal,
                      const juce::String& displaySuffix = {});
    ~NumericValueInput() override;

    void discardEdit();
    void refreshDisplay();
    bool editing() const noexcept { return isBeingEdited(); }
    bool dragging() const noexcept { return dragGesture.has_value(); }
    std::function<void()> onDoubleClick;
    void setManualGestureParameter(juce::RangedAudioParameter* parameter) noexcept
    {
        manualGestureParameter = parameter;
    }
    bool keyPressed(const juce::KeyPress& key) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void visibilityChanged() override;

private:
    void timerCallback() override;
    juce::TextEditor* createEditorComponent() override;
    void textEditorReturnKeyPressed(juce::TextEditor& editor) override;
    void textEditorEscapeKeyPressed(juce::TextEditor& editor) override;
    void textEditorFocusLost(juce::TextEditor& editor) override;
    void sliderValueChanged(juce::Slider*) override;
    void commitEdit(const juce::String& text);
    void refreshValue();
    void endDrag();

    juce::Slider& slider;
    const Validation validation;
    const juce::String displaySuffix;
    juce::RangedAudioParameter* manualGestureParameter = nullptr;
    std::optional<juce::Slider::ScopedDragNotification> dragGesture;
    double dragStartValue = 0.0;
    ValueDragAxis dragAxis = ValueDragAxis::undecided;
    bool canDrag = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NumericValueInput)
};
