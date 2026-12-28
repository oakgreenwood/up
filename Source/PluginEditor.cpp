#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters/PluginParameters.h"
#include "UI/BinaryImageLoader.h"
#include "UI/CustomLookAndFeel.h"
#include "UI/InputRoutingGuide.h"
#include "UI/NoisePanel.h"
#if JUCE_MAC
#include "UI/TrackpadPlayView.h"
#endif

#include <algorithm>
#include <cmath>
#include <utility>


namespace
{
constexpr int editorWidth = 1320;
constexpr int editorHeight = 670;
constexpr int defaultZoomPercent = 100;
constexpr std::array<int, 5> zoomPresets { 70, 85, 100, 115, 130 };
const juce::Colour editorBackground(0xffcdd0c3);
constexpr int editorPadding = 18;
constexpr int sectionGap = 30;
constexpr float touchpadCentreProportion = 0.45f;
constexpr float touchpadCentreInset = (1.0f - touchpadCentreProportion) * 0.5f;
constexpr double touchpadHitIntervalMs = 30.0;
constexpr int editorRefreshTimerId = 1;
constexpr int shakeFallbackTimerId = 2;
constexpr int triggerHighlightTimerId = 3;

juce::File editorZoomFile()
{
    auto folder = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    folder = folder.getChildFile("Application Support");
   #endif
    return folder.getChildFile("shroomnoise/ulichpercs/editor-zoom.txt");
}

int loadEditorZoom()
{
    auto stream = editorZoomFile().createInputStream();
    if (stream == nullptr || stream->getTotalLength() > 16)
        return defaultZoomPercent;

    const auto value = stream->readEntireStreamAsString().trim();
    for (const auto percent : zoomPresets)
        if (value == juce::String(percent))
            return percent;

    return defaultZoomPercent;
}

void saveEditorZoom(int percent)
{
    const auto file = editorZoomFile();
    if (file.getParentDirectory().createDirectory().failed())
        return;

    // Replace the whole preference so other host processes can read it
    // while a choice is being saved.
    juce::TemporaryFile temporary(file, juce::TemporaryFile::useHiddenFile);
    {
        juce::FileOutputStream stream(temporary.getFile());
        if (!stream.openedOk() || !stream.writeText(juce::String(percent), false, false, nullptr))
            return;

        stream.flush();
        if (stream.getStatus().failed())
            return;
    }
    temporary.overwriteTargetFileWithTemporary();
}

bool supportsAbletonMidiInsertion()
{
    const auto host = juce::PluginHostType();
    return AbletonMidiBridgeClient::isSupportedPlatform()
        && (host.type == juce::PluginHostType::AbletonLive11
            || host.type == juce::PluginHostType::AbletonLiveGeneric);
}

class SampleEffectsModalSurface final : public juce::Component
{
public:
    SampleEffectsModalSurface()
    {
        setName("Sample effects modal");
        setOpaque(true);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xffd9d9d9));
    }
};

class SampleEffectsCloseButton final : public juce::Button
{
public:
    SampleEffectsCloseButton()
        : juce::Button("Close sample effects")
    {
        setTooltip("Close sample effects");
        setWantsKeyboardFocus(true);
    }

    void paintButton(juce::Graphics& g, bool isMouseOver, bool isButtonDown) override
    {
        const auto colour = juce::Colours::black.withAlpha(isButtonDown ? 0.55f
                                                        : (isMouseOver ? 0.8f : 1.0f));
        const auto bounds = getLocalBounds().toFloat().reduced(5.0f);
        g.setColour(colour);
        g.drawLine(bounds.getTopLeft().getX(), bounds.getTopLeft().getY(),
                   bounds.getBottomRight().getX(), bounds.getBottomRight().getY(), 2.0f);
        g.drawLine(bounds.getTopRight().getX(), bounds.getTopRight().getY(),
                   bounds.getBottomLeft().getX(), bounds.getBottomLeft().getY(), 2.0f);
    }
};

void configureKnobLabel(juce::Label& label, const juce::String& text)
{
    label.setText(text, juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setColour(juce::Label::textColourId, juce::Colours::black);
    label.setFont(juce::Font(juce::FontOptions(15.0f)));
    label.setInterceptsMouseClicks(false, false);
}
}

bool ImageKnobSlider::keyPressed(const juce::KeyPress& key)
{
    if (SliderKeyboard::getArrowDirection(key) == 0)
        return juce::Slider::keyPressed(key);

    if (key.getModifiers().isShiftDown())
        return SliderKeyboard::nudgeSliderFromArrow(*this, key, getValue());

    const juce::Slider::ScopedDragNotification gesture(*this);
    return juce::Slider::keyPressed(key);
}

void ImageKnobSlider::mouseDown(const juce::MouseEvent& event)
{
    dragStartPosition = event.position;
    dragAxis = ValueDragAxis::undecided;
    juce::Slider::mouseDown(event);
}

void ImageKnobSlider::mouseDrag(const juce::MouseEvent& event)
{
    const float horizontal = event.position.x - dragStartPosition.x;
    const float vertical = event.position.y - dragStartPosition.y;
    if (dragAxis == ValueDragAxis::undecided)
    {
        if (juce::jmax(std::abs(horizontal), std::abs(vertical)) < 3.0f)
            return;
        dragAxis = std::abs(horizontal) > std::abs(vertical)
            ? ValueDragAxis::horizontal : ValueDragAxis::vertical;
    }

    if (dragAxis == ValueDragAxis::horizontal)
        juce::Slider::mouseDrag(event.withNewPosition(
            juce::Point<float> { event.position.x, dragStartPosition.y - horizontal }));
    else
        juce::Slider::mouseDrag(event);
}

void ImageKnobSlider::mouseUp(const juce::MouseEvent& event)
{
    juce::Slider::mouseUp(event);
    dragAxis = ValueDragAxis::undecided;
}

//==============================================================================
PluginEditorContent::PluginEditorContent (AudioPluginAudioProcessor& p)
    : processorRef (p),
      abletonMidiInsertSupported(supportsAbletonMidiInsertion()),
      inputControlMidi(p),
      equaliserEditor(p),
      sampleWaveformEditor(p)
{
    juce::ignoreUnused (processorRef);
    setSize(editorWidth, editorHeight);
    setWantsKeyboardFocus(true);

    customLNF = std::make_unique<CustomLookAndFeel>();

    addAndMakeVisible(rzhavSlider);
    rzhavSlider.setComponentID(PluginUI::rzhavSliderId);
    rzhavSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    rzhavSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    rzhavSlider.setLookAndFeel(customLNF.get());
    rzhavSlider.setDoubleClickReturnValue(true, 0.0);
    rzhavSlider.setMouseDragSensitivity(150);
    bindSliderToParameter(rzhavSlider, PluginParameters::rzhavchinaId, rzhavAttachment);

    addAndMakeVisible(rzhavLabel);
    configureKnobLabel(rzhavLabel, "Rzhavchina");

    addAndMakeVisible(sustainSlider);
    sustainSlider.setComponentID(PluginUI::sustainSliderId);
    sustainSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    sustainSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    sustainSlider.setLookAndFeel(customLNF.get());
    sustainSlider.setDoubleClickReturnValue(true, 0.0);
    sustainSlider.setMouseDragSensitivity(150);
    bindSliderToParameter(sustainSlider, PluginParameters::sustainShortenId, sustainAttachment);

    addAndMakeVisible(sustainLabel);
    configureKnobLabel(sustainLabel, "Pomyatost");

    addAndMakeVisible(transientFadeSlider);
    transientFadeSlider.setComponentID(PluginUI::transientFadeSliderId);
    transientFadeSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    transientFadeSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    transientFadeSlider.setLookAndFeel(customLNF.get());
    transientFadeSlider.setDoubleClickReturnValue(true, PluginParameters::transientFadeMsDefault);
    transientFadeSlider.setMouseDragSensitivity(150);
    bindSliderToParameter(transientFadeSlider, PluginParameters::transientFadeMsId, transientFadeAttachment);

    addAndMakeVisible(transientFadeLabel);
    configureKnobLabel(transientFadeLabel, "Transient Fade");

    addAndMakeVisible(ottSlider);
    ottSlider.setComponentID(PluginUI::ottSliderId);
    ottSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    ottSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    ottSlider.setLookAndFeel(customLNF.get());
    ottSlider.setDoubleClickReturnValue(true, PluginParameters::ottAmountDefault);
    ottSlider.setMouseDragSensitivity(150);
    bindSliderToParameter(ottSlider, PluginParameters::ottAmountId, ottAttachment);

    addAndMakeVisible(ottLabel);
    configureKnobLabel(ottLabel, "OTT");

    noisePanel = std::make_unique<NoisePanel>(processorRef, *customLNF, *this);
    noisePanel->onUpload = [this] { openNoiseFileChooser(); };
    addAndMakeVisible(*noisePanel);

    sampleEffectsModalSurface = std::make_unique<SampleEffectsModalSurface>();
    addAndMakeVisible(*sampleEffectsModalSurface);

    const auto configureSampleTab = [this] (juce::TextButton& button)
    {
        addAndMakeVisible(button);
        button.setColour(juce::TextButton::buttonColourId, juce::Colour(0xffeeeeee));
        button.setColour(juce::TextButton::buttonOnColourId, juce::Colours::black);
        button.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
        button.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    };
    configureSampleTab(effectsTabButton);
    configureSampleTab(sampleTabButton);
    configureSampleTab(shakeButton);
    configureSampleTab(trackMidiButton);
    trackMidiButton.setClickingTogglesState(true);
    trackMidiButton.setTooltip("On: send live hits through ULICHPERC MIDI and listen to the DAW input. Off: play live hits internally.");
    trackMidiButton.onClick = [this]
    {
        processorRef.setVirtualMidiInput(trackMidiButton.getToggleState() ? 1 : 0);
        if (!isNonDirectionalLivePlayOpen())
            shakeButton.setToggleState(true, juce::dontSendNotification);
        updateShakeMode();
    };
    addChildComponent(shakeLooseSlider);
    shakeLooseSlider.setName(shakeLooseValueInput.getName());
    shakeLooseSlider.setComponentID(PluginUI::shakeLooseSliderId);
    shakeLooseSlider.setTooltip("At 100%, fade to the end of the outgoing sample");
    shakeLooseSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    shakeLooseSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    shakeLooseSlider.setLookAndFeel(customLNF.get());
    shakeLooseSlider.setMouseDragSensitivity(150);
    shakeLooseSlider.valueFromTextFunction = [this] (const juce::String& text)
    {
        double value = 0.0;
        return NumericInput::parseSignedDecimalInput(text, shakeLooseSlider.getTextValueSuffix(), value)
            ? value : shakeLooseSlider.getValue();
    };
    addChildComponent(shakeLooseLabel);
    configureKnobLabel(shakeLooseLabel, "Loose");
    addChildComponent(shakeLooseValueInput);
    shakeLooseSlider.setRange(PercussionSynthesiser::minimumLoosePercent, PercussionSynthesiser::maximumLoosePercent, 1);
    shakeLooseSlider.setNumDecimalPlacesToDisplay(0);
    shakeLooseSlider.setTextValueSuffix("%");
    shakeLooseSlider.setDoubleClickReturnValue(true, PercussionSynthesiser::defaultLoosePercent);
    shakeLooseSlider.setValue(processorRef.getLoosePercent(), juce::dontSendNotification);
    shakeLooseValueInput.refreshDisplay();
    shakeLooseSlider.onValueChange = [this]
    {
        processorRef.setLoosePercent(static_cast<int>(shakeLooseSlider.getValue()));
    };

    configureSampleTab(inputControlButton);
    inputControlButton.setClickingTogglesState(true);
    inputControlButton.setTooltip("Trigger hits from a microphone or routed audio. Click Input routing for setup.");
    inputControlButton.onClick = [this]
    {
        updateShakeMode();
        repaint();
    };
    configureSampleTab(inputRoutingButton);
    inputRoutingButton.setTooltip("Show input routing for this host");
    addChildComponent(onboardingModal);
    inputRoutingButton.onClick = [this]
    {
        const auto guide = getInputRoutingGuide(juce::PluginHostType{}, processorRef.wrapperType,
                                                processorRef.getName());
        const auto screenshot = guide.imageResource != nullptr
            ? PluginUI::BinaryImageLoader::load(guide.imageResource) : juce::Image{};
        onboardingModal.show(guide.title, guide.steps, screenshot);
    };
    configureSampleTab(midiDragButton);
    configureSampleTab(midiInsertButton);
    midiInsertButton.setTooltip("Add this take to this plugin's track at its original recording start; "
                                "requires the included Ableton remote script");
    midiInsertButton.onClick = [this] { insertRecordedMidi(); };
    midiDragButton.setTooltip("Record shaking while the DAW is recording, then drag the latest take onto a MIDI track");
    midiDragButton.onDrag = [this] { startRecordedMidiDrag(); };
    shakeButton.setClickingTogglesState(true);
    shakeButton.setTooltip("Move the cursor anywhere inside the plugin; reverse direction to shake the selected sample");
    shakeButton.onClick = [this] { updateShakeMode(); };
    addMouseListener(&shakeMouseListener, true);
    effectsTabButton.onClick = [this]
    {
        effectsTabSelected = true;
        updateSampleEditorTabVisibility();
    };
    sampleTabButton.onClick = [this]
    {
        effectsTabSelected = false;
        updateSampleEditorTabVisibility();
    };

    addAndMakeVisible(sampleGainSlider);
    sampleGainSlider.setComponentID(PluginUI::sampleGainSliderId);
    sampleGainSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    sampleGainSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    sampleGainSlider.setLookAndFeel(customLNF.get());
    sampleGainSlider.setDoubleClickReturnValue(true, PluginParameters::sampleGainDbDefault);
    sampleGainSlider.setMouseDragSensitivity(150);
    bindSliderToParameter(sampleGainSlider, PluginParameters::sampleGainDbId, sampleGainAttachment, &sampleGainLabel);
    NumericInput::configureSignedDecimalValueInput(sampleGainSlider, " dB");
    sampleGainValueInput.discardEdit();
    addAndMakeVisible(sampleGainValueInput);

    addAndMakeVisible(sampleGainLabel);
    configureKnobLabel(sampleGainLabel, "Gain");

    addAndMakeVisible(samplePunchSlider);
    samplePunchSlider.setComponentID(PluginUI::samplePunchSliderId);
    samplePunchSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    samplePunchSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    samplePunchSlider.setLookAndFeel(customLNF.get());
    samplePunchSlider.setDoubleClickReturnValue(true, PluginParameters::samplePunchDefault);
    samplePunchSlider.setMouseDragSensitivity(150);
    bindSliderToParameter(samplePunchSlider, PluginParameters::samplePunchId, samplePunchAttachment, &samplePunchLabel);
    NumericInput::configurePercentageValueInput(samplePunchSlider);
    samplePunchValueInput.discardEdit();
    addAndMakeVisible(samplePunchValueInput);

    addAndMakeVisible(samplePunchLabel);
    configureKnobLabel(samplePunchLabel, "Punch");

    addAndMakeVisible(samplePitchSlider);
    samplePitchSlider.setComponentID(PluginUI::samplePitchSliderId);
    samplePitchSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    samplePitchSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    samplePitchSlider.setLookAndFeel(customLNF.get());
    samplePitchSlider.setDoubleClickReturnValue(true, PluginParameters::samplePitchSemitonesDefault);
    samplePitchSlider.setMouseDragSensitivity(150);
    bindSliderToParameter(samplePitchSlider, PluginParameters::samplePitchSemitonesId, samplePitchAttachment, &samplePitchLabel);
    NumericInput::configureSignedDecimalValueInput(samplePitchSlider, " st");
    samplePitchValueInput.discardEdit();
    addAndMakeVisible(samplePitchValueInput);

    addAndMakeVisible(samplePitchLabel);
    configureKnobLabel(samplePitchLabel, "Pitch");

    addAndMakeVisible(sampleFormantSlider);
    sampleFormantSlider.setComponentID(PluginUI::sampleFormantSliderId);
    sampleFormantSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    sampleFormantSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    sampleFormantSlider.setLookAndFeel(customLNF.get());
    sampleFormantSlider.setDoubleClickReturnValue(true, PluginParameters::sampleFormantSemitonesDefault);
    sampleFormantSlider.setMouseDragSensitivity(150);
    bindSliderToParameter(sampleFormantSlider, PluginParameters::sampleFormantSemitonesId, sampleFormantAttachment, &sampleFormantLabel);
    NumericInput::configureSignedDecimalValueInput(sampleFormantSlider, " st");
    sampleFormantValueInput.discardEdit();
    addAndMakeVisible(sampleFormantValueInput);

    addAndMakeVisible(sampleFormantLabel);
    configureKnobLabel(sampleFormantLabel, "Formant");

    addAndMakeVisible(sampleMonoSlider);
    sampleMonoSlider.setComponentID(PluginUI::sampleMonoSliderId);
    sampleMonoSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    sampleMonoSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    sampleMonoSlider.setLookAndFeel(customLNF.get());
    sampleMonoSlider.setDoubleClickReturnValue(true, PluginParameters::sampleMonoAmountDefault);
    sampleMonoSlider.setMouseDragSensitivity(150);
    bindSliderToParameter(sampleMonoSlider, PluginParameters::sampleMonoAmountId, sampleMonoAttachment, &sampleMonoLabel);
    NumericInput::configurePercentageValueInput(sampleMonoSlider);
    sampleMonoValueInput.discardEdit();
    addAndMakeVisible(sampleMonoValueInput);

    addAndMakeVisible(sampleMonoLabel);
    configureKnobLabel(sampleMonoLabel, "Mono");

    addAndMakeVisible(samplePanSlider);
    samplePanSlider.setComponentID(PluginUI::samplePanSliderId);
    samplePanSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    samplePanSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    samplePanSlider.setLookAndFeel(customLNF.get());
    samplePanSlider.setDoubleClickReturnValue(true, PluginParameters::samplePanDefault);
    samplePanSlider.setMouseDragSensitivity(150);
    bindSliderToParameter(samplePanSlider, PluginParameters::samplePanId, samplePanAttachment, &samplePanLabel);
    NumericInput::configurePanoramaValueInput(samplePanSlider);
    samplePanValueInput.discardEdit();
    addAndMakeVisible(samplePanValueInput);

    addAndMakeVisible(samplePanLabel);
    configureKnobLabel(samplePanLabel, "Panorama");

    addAndMakeVisible(equaliserEditor);
    equaliserEditor.onSelected = [this]
    {
        pendingApplyToAllParameter = nullptr;
        if (auto* parameter = processorRef.parameters.getParameter(PluginParameters::sampleEqFrequencyIds[0]))
            selectApplyToAllEffect(*parameter);
    };

    addAndMakeVisible(sampleWaveformEditor);
    addAndMakeVisible(sampleBeatSnapLabel);
    sampleBeatSnapLabel.setText("BEAT SNAP", juce::dontSendNotification);
    sampleBeatSnapLabel.setColour(juce::Label::textColourId, juce::Colour(0xff8e8b8b));
    sampleBeatSnapLabel.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    sampleBeatSnapLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(sampleBeatSnapTarget);
    sampleBeatSnapTarget.setName("Beat snap targets");
    sampleBeatSnapTarget.setTooltip("Choose OFF, transients, or musical-grid snap points");
    sampleBeatSnapTarget.setColour(juce::ComboBox::backgroundColourId, juce::Colours::transparentBlack);
    sampleBeatSnapTarget.setColour(juce::ComboBox::textColourId, juce::Colours::black);
    sampleBeatSnapTarget.setColour(juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    sampleBeatSnapTarget.setColour(juce::ComboBox::arrowColourId, juce::Colours::black);
    sampleBeatSnapTarget.addItem("OFF", 1);
    sampleBeatSnapTarget.addItem("TRANSIENTS", 2);
    sampleBeatSnapTarget.addItem("1/4", 3);
    sampleBeatSnapTarget.addItem("1/8", 4);
    sampleBeatSnapTarget.addItem("1/16", 5);
    sampleBeatSnapTarget.setSelectedId(2, juce::dontSendNotification);
    sampleBeatSnapTarget.onChange = [this]
    {
        updateSampleEditorTabVisibility();
    };
    addAndMakeVisible(sampleBeatSnapButton);
    sampleBeatSnapButton.setClickingTogglesState(true);
    sampleBeatSnapButton.setTooltip("Snap start and end to transient points");
    sampleBeatSnapButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xffeeeeee));
    sampleBeatSnapButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff8e8b8b));
    sampleBeatSnapButton.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
    sampleBeatSnapButton.setColour(juce::TextButton::textColourOnId, juce::Colours::black);
    sampleBeatSnapButton.onClick = [this] { updateSampleEditorTabVisibility(); };

    const auto configureSampleEnvelopeInput = [this] (juce::Slider& slider,
        NumericValueInput& valueInput, juce::Label& label, const char* parameterId,
        const char* caption,
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& attachment)
    {
        addChildComponent(slider);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setMouseDragSensitivity(150);
        bindSliderToParameter(slider, parameterId, attachment);
        NumericInput::configureSignedDecimalValueInput(slider, " ms");
        slider.textFromValueFunction = [] (double value)
        {
            return juce::String(value, 0) + " ms";
        };
        slider.updateText();
        valueInput.discardEdit();
        addAndMakeVisible(valueInput);
        addAndMakeVisible(label);
        configureKnobLabel(label, caption);
    };
    configureSampleEnvelopeInput(sampleAttackSlider, sampleAttackValueInput, sampleAttackLabel,
        PluginParameters::sampleAttackMsId, "ATTACK:", sampleAttackAttachment);
    configureSampleEnvelopeInput(sampleReleaseSlider, sampleReleaseValueInput, sampleReleaseLabel,
        PluginParameters::sampleReleaseMsId, "RELEASE:", sampleReleaseAttachment);
    const auto configureTrimInput = [this] (juce::Slider& slider, NumericValueInput& input,
                                            const char* parameterId)
    {
        addChildComponent(slider);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setMouseDragSensitivity(150);
        slider.setRange(0.0, 1.0, 1.0);
        NumericInput::configureSignedDecimalValueInput(slider, " ms");
        slider.textFromValueFunction = [] (double value)
        {
            return juce::String(value, 0) + " ms";
        };
        slider.updateText();
        addAndMakeVisible(input);
        input.setManualGestureParameter(processorRef.parameters.getParameter(parameterId));
        input.refreshDisplay();
        slider.onValueChange = [this, sliderPtr = &slider, parameterId]
        {
            commitSampleTrimInput(*sliderPtr, parameterId);
        };
    };
    configureTrimInput(sampleStartMsSlider, sampleStartValue, PluginParameters::sampleStartId);
    configureTrimInput(sampleEndMsSlider, sampleEndValue, PluginParameters::sampleEndId);
    addChildComponent(sampleLoopBpmSlider);
    sampleLoopBpmSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    sampleLoopBpmSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    sampleLoopBpmSlider.setMouseDragSensitivity(150);
    bindSliderToParameter(sampleLoopBpmSlider, PluginParameters::sampleLoopBpmId,
                          sampleLoopBpmAttachment);
    sampleLoopBpmSlider.textFromValueFunction = [this] (double value)
    {
        const double bpm = value >= 1.0 ? value : processorRef.getProjectBpm();
        return juce::String(bpm, std::abs(bpm - std::round(bpm)) < 0.05 ? 0 : 1) + " BPM";
    };
    sampleLoopBpmSlider.valueFromTextFunction = [this] (const juce::String& text)
    {
        double value = 0.0;
        return NumericInput::parseSignedDecimalInput(text, " BPM", value)
            ? value : sampleLoopBpmSlider.getValue();
    };
    sampleLoopBpmSlider.updateText();
    addAndMakeVisible(sampleLoopBpmValueInput);
    sampleLoopBpmValueInput.discardEdit();
    addAndMakeVisible(sampleLoopBpmLabel);
    sampleLoopBpmLabel.setText("BPM:", juce::dontSendNotification);
    sampleLoopBpmLabel.setColour(juce::Label::textColourId, juce::Colour(0xff8e8b8b));
    sampleLoopBpmLabel.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    addAndMakeVisible(sampleOriginalBpmLabel);
    sampleOriginalBpmLabel.setColour(juce::Label::textColourId, juce::Colour(0xff8e8b8b));
    sampleOriginalBpmLabel.setFont(juce::Font(juce::FontOptions(14.0f)));
    addAndMakeVisible(sampleTempoSyncButton);
    sampleTempoSyncButton.setClickingTogglesState(true);
    sampleTempoSyncButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xffeeeeee));
    sampleTempoSyncButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffeeeeee));
    sampleTempoSyncButton.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
    sampleTempoSyncButton.setColour(juce::TextButton::textColourOnId, juce::Colours::black);
    sampleTempoSyncButton.setTooltip("Follow project tempo when on; use the sample's original BPM when off");
    sampleTempoSyncButton.onClick = [this]
    {
        const double originalBpm = processorRef.getSampleGroupOriginalBpm(
            processorRef.getSelectedSampleGroupIndex());
        const bool sync = sampleTempoSyncButton.getToggleState();
        sampleTempoSyncButton.setAlpha(sync ? 1.0f : 0.6f);
        const juce::Slider::ScopedDragNotification gesture(sampleLoopBpmSlider);
        sampleLoopBpmSlider.setValue(sync ? 0.0 : originalBpm, juce::sendNotificationSync);
    };
    addAndMakeVisible(sampleLoopModeButton);
    sampleLoopModeButton.setClickingTogglesState(true);
    sampleLoopModeButton.setTooltip("Switch between Rubber Band pitch preservation and direct speed/pitch playback");
    sampleLoopModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processorRef.parameters, PluginParameters::sampleLoopTapeModeId, sampleLoopModeButton);
    sampleStartLabel.setText("START:", juce::dontSendNotification);
    sampleEndLabel.setText("END:", juce::dontSendNotification);
    for (auto* label : { &sampleStartLabel, &sampleAttackLabel, &sampleEndLabel, &sampleReleaseLabel })
    {
        addAndMakeVisible(*label);
        label->setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
        label->setColour(juce::Label::textColourId, juce::Colour(0xff8e8b8b));
        label->setJustificationType(juce::Justification::centredLeft);
    }
    for (juce::Label* value : { static_cast<juce::Label*>(&sampleStartValue),
                              static_cast<juce::Label*>(&sampleAttackValueInput),
                              static_cast<juce::Label*>(&sampleEndValue),
                              static_cast<juce::Label*>(&sampleReleaseValueInput) })
    {
        addAndMakeVisible(*value);
        value->setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
        value->setColour(juce::Label::textColourId, juce::Colours::black);
        value->setJustificationType(juce::Justification::centredLeft);
    }
    addAndMakeVisible(applyToAllButton);
    applyToAllButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xffeeeeee));
    applyToAllButton.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
    applyToAllButton.onClick = [this]
    {
        auto* parameter = getSelectedApplyToAllParameter();
        if (parameter == nullptr)
            return;

        const float fallbackValue = parameter->convertFrom0to1(parameter->getDefaultValue());
        const float currentValue = processorRef.getSampleSpecificParameterValue(
            parameter->paramID, fallbackValue);
        const juce::ScopedValueSetter<bool> guard(ignoreSampleSpecificEdits, true);
        if (processorRef.applySampleSpecificParameterToAll(parameter->paramID, currentValue))
            refreshSampleSpecificControls();
    };

    addAndMakeVisible(applyToAllEffectSelector);
    applyToAllEffectSelector.setName("Effect to apply to all samples");
    applyToAllEffectSelector.setTextWhenNothingSelected("SELECT EFFECT");
    applyToAllEffectSelector.setTooltip("Choose which sample-specific effect to apply to all samples.");
    applyToAllEffectSelector.setColour(juce::ComboBox::backgroundColourId, juce::Colours::transparentBlack);
    applyToAllEffectSelector.setColour(juce::ComboBox::textColourId, juce::Colours::black);
    applyToAllEffectSelector.setColour(juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    applyToAllEffectSelector.setColour(juce::ComboBox::arrowColourId, juce::Colours::black);
    applyToAllEffectSelector.onChange = [this]
    {
        pendingApplyToAllParameter = nullptr;
        refreshApplyToAllButton();
        grabKeyboardFocus();
    };

    displayedSampleMapRevision = processorRef.getSampleMapRevision();
    mappedSampleGroups = processorRef.getMappedSampleGroups();
    const auto& numberedSamples = processorRef.getNumberedSamples();
    sampleGrid.setSamples(numberedSamples);
    sampleGrid.updateMidiNotes(mappedSampleGroups);
    juce::StringArray sampleNames;
    for (const auto& sample : numberedSamples)
        sampleNames.add(sample.name);
    sampleReplacementPicker.setSamples(sampleNames);
    sampleReplacementPicker.onPreview = [this] (int source) { processorRef.previewSample(source); };
    sampleReplacementPicker.onPreviewPress = [this] (int source) { return processorRef.previewSample(source, true); };
    sampleReplacementPicker.onPreviewRelease = [this] (uint32_t hold) { processorRef.releaseSampleAudition(hold); };
    sampleReplacementPicker.onConfirm = [this] (int source)
    {
        if (processorRef.replaceSample(sampleReplacementSlot, source))
        {
            refreshSampleMidiMap();
            setSampleReplacementSlot(-1);
        }
    };
    sampleReplacementPicker.onClose = [this] { setSampleReplacementSlot(-1); };
    sampleGrid.onReplace = [this] (int slot) { setSampleReplacementSlot(slot); };
    addChildComponent(sampleReplacementPicker);
    sampleGrid.onEdit = [this] (int group)
    {
        if (livePlayGroup >= 0)
            return;

        shakeButton.setToggleState(false, juce::dontSendNotification);
        sampleEffectsGroup = group;
        selectSampleGroupForEditing(mappedSampleGroups[static_cast<size_t>(group)].sourceGroup);
        setSampleEffectsModalVisible(true);
    };
    sampleGrid.onLivePlay = [this] (int group)
    {
        selectSampleGroupForEditing(mappedSampleGroups[static_cast<size_t>(group)].sourceGroup);
        setLivePlayGroup(group);
    };
    sampleGrid.onAudition = [this] (int note) { return processorRef.auditionSample(note); };
    sampleGrid.onAuditionPress = [this] (int note) { return processorRef.startSampleAudition(note); };
    sampleGrid.onAuditionRelease = [this] (uint32_t hold) { processorRef.releaseSampleAudition(hold); };
    addAndMakeVisible(sampleGrid);
    addAndMakeVisible(grooveHeader);
    grooveHeader.update(GrooveView::normal, 0, processorRef.getMetronomeClickGeneration());
    grooveHeader.onBpmChange = [this](int bpm)
    {
        processorRef.grooves.setBpm(bpm, processorRef.grooveMeter.load());
        refreshGroove();
    };
    grooveHeader.onBpmSync = [this]
    {
        processorRef.grooves.syncBpmToProject();
        refreshGroove();
    };
    grooveHeader.onRecord = [this]
    {
        auto& session = processorRef.grooves;
        stopGroove();
        grooveBrowserOpen = false;
        if (session.mode() == GrooveView::normal)
            session.arm(processorRef.getProjectBpm(), processorRef.grooveMeter.load());
        else if (session.mode() == GrooveView::setup)
        {
            std::array<int, 128> slots;
            slots.fill(-1);
            for (const auto& group : mappedSampleGroups)
            {
                slots[size_t(group.midiNote)] = group.slot;
                if (group.isDirectional())
                    slots[size_t(group.downMidiNote)] = slots[size_t(group.accentMidiNote)] = group.slot;
            }
            session.startRecording(processorRef.groovePlayer, slots);
        }
        else
            session.stopRecording(processorRef.groovePlayer);
        updateMainPanelVisibility();
        refreshGroove();
        updateGrooveClock();
    };
    groovePanel.onTiming = [this](int bars, int top, int bottom)
    {
        processorRef.grooves.setTiming(bars, top, bottom);
        refreshGroove();
    };
    groovePanel.onRevert = [this]
    {
        processorRef.grooves.revert();
        processorRef.grooves.refreshRecording(processorRef.groovePlayer);
        refreshGroove();
    };
    addAndMakeVisible(groovePanel);
    addChildComponent(grooveBrowser);
    groovePanel.onBrowse = [this]
    {
        if (sampleReplacementSlot >= 0)
            setSampleReplacementSlot(-1);
        stopGroove();
        if (processorRef.grooves.mode() == GrooveView::recording)
            processorRef.grooves.stopRecording(processorRef.groovePlayer);
        refreshGroove();
        updateGrooveClock();
        grooveBrowserOpen = !grooveBrowserOpen;
        if (grooveBrowserOpen) refreshGrooveLibrary();
        updateMainPanelVisibility();
    };
    grooveBrowser.onClose = [this]
    {
        stopGroove();
        grooveBrowserOpen = false;
        updateMainPanelVisibility();
    };
    groovePanel.onNew = [this]
    {
        stopGroove();
        processorRef.grooves.create(processorRef.getProjectBpm(), processorRef.grooveMeter.load());
        grooveBrowserOpen = false;
        updateMainPanelVisibility();
        refreshGroove();
    };
    groovePanel.onSave = [this]
    {
        const auto result = processorRef.grooves.save(processorRef.getProjectBpm());
        if (result.failed())
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                   "Save groove", result.getErrorMessage());
        refreshGroove();
        if (grooveBrowserOpen) refreshGrooveLibrary();
    };
    groovePanel.onRename = [this](const juce::String& title)
    {
        processorRef.grooves.rename(title);
        displayedGrooveRevision = 0;
        refreshGroove();
    };
    groovePanel.onPlay = [this]
    {
        processorRef.grooves.drain();
        toggleGroove(processorRef.grooves.current(), true);
    };
    grooveBrowser.onSelect = [this](const juce::String& id)
    {
        for (const auto& pattern : libraryGrooves)
            if (pattern.id == id)
            {
                processorRef.grooves.select(pattern);
                grooveBrowser.onClose();
                refreshGroove();
                return;
            }
    };
    grooveBrowser.onPlay = [this](const juce::String& id)
    {
        for (const auto& pattern : libraryGrooves)
            if (pattern.id == id)
            {
                toggleGroove(pattern, false);
                return;
            }
    };
    refreshGroove();
    groovePanel.onDrag = [this] (juce::Component& source)
    {
        processorRef.grooves.drain();
        auto pattern = processorRef.grooves.current();
        if (pattern.followsProjectBpm)
            pattern.bpm = juce::jlimit(double(GroovePattern::minimumBpm), double(GroovePattern::maximumBpm),
                                       processorRef.getProjectBpm());
        const auto directory = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("ulichpercs-midi");
        const auto file = directory.getChildFile(juce::Uuid().toString()).getChildFile(
            juce::File::createLegalFileName(pattern.name) + ".mid");
        const auto result = pattern.writeFile(file, true);
        if (result.failed() || !juce::DragAndDropContainer::performExternalDragDropOfFiles(
                {file.getFullPathName()}, false, &source))
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Drag MIDI",
                result.failed() ? result.getErrorMessage() : juce::String("Could not start the MIDI file drag."));
    };

    livePlaySurface = std::make_unique<SampleEffectsModalSurface>();
    livePlaySurface->setName("Live play area");
    addChildComponent(*livePlaySurface);
    livePlayInstruction.setText("MOVE CURSOR TO SHAKE", juce::dontSendNotification);
    livePlayInstruction.setFont(juce::Font(juce::FontOptions(30.0f, juce::Font::bold)));
    livePlayInstruction.setJustificationType(juce::Justification::centred);
    livePlayInstruction.setInterceptsMouseClicks(false, false);
    addChildComponent(livePlayInstruction);
#if JUCE_MAC
    trackpadPlayView = std::make_unique<TrackpadPlayView>(
        [this] (int velocity, TrackpadPlayView::Touch touch, double pressedMs)
        { handleTouchpadHit(velocity, touch, pressedMs); });
    livePlaySurface->addChildComponent(*trackpadPlayView);
#endif
    shakeAreaStartButton.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    shakeAreaStartButton.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
    shakeAreaStartButton.setInterceptsMouseClicks(false, false);
    shakeAreaStartButton.setWantsKeyboardFocus(false);
    addChildComponent(shakeAreaStartButton);
    auto closeLivePlay = std::make_unique<SampleEffectsCloseButton>();
    closeLivePlay->setName("Close live play area");
    closeLivePlay->setTooltip("Close live play area");
    closeLivePlay->onClick = [this] { setLivePlayGroup(-1); };
    livePlayCloseButton = std::move(closeLivePlay);
    addChildComponent(*livePlayCloseButton);

    sampleEffectsCloseButton = std::make_unique<SampleEffectsCloseButton>();
    addAndMakeVisible(*sampleEffectsCloseButton);
    sampleEffectsCloseButton->onClick = [this]
    {
        setSampleEffectsModalVisible(false);
    };

    for (const auto& definition : PluginParameters::sampleSpecificParameters)
        if (auto* parameter = processorRef.parameters.getParameter(definition.id))
        {
            if (!definition.includeInApplyToAll)
                continue;
            sampleSpecificEditBindings.push_back(SampleSpecificEditBinding { parameter });
            if (definition.effectId == nullptr || parameter->paramID == definition.effectId)
            {
                applyToAllParameters.push_back(parameter);
                applyToAllEffectSelector.addItem(
                    definition.effectName != nullptr ? juce::String(definition.effectName) : parameter->getName(40),
                    static_cast<int>(applyToAllParameters.size()));
            }
            if (parameter->paramID == PluginParameters::sampleGainDbId)
                applyToAllEffectSelector.setSelectedId(
                    static_cast<int>(applyToAllParameters.size()), juce::dontSendNotification);
            parameter->addListener(this);
        }

    for (const auto& binding : sampleSpecificSliderBindings)
    {
        binding.slider->addMouseListener(this, false);
        if (binding.label != nullptr)
        {
            binding.label->setInterceptsMouseClicks(true, false);
            binding.label->addMouseListener(this, false);
        }
    }

    refreshSampleSpecificControls();
    refreshApplyToAllButton();
    resized();
    setSampleEffectsModalVisible(false);
    startTimer(editorRefreshTimerId, 1000 / 30);
    startTimer(triggerHighlightTimerId, 1000 / 60);
}

PluginEditorContent::~PluginEditorContent()
{
    stopGroove();
    stopTimer(editorRefreshTimerId);
    stopTimer(shakeFallbackTimerId);
    stopTimer(triggerHighlightTimerId);
    processorRef.cancelSampleAuditions();
    processorRef.setInputControlTarget(-1);
    inputControlMidi.setActive(false);
#if JUCE_MAC
    trackpadPlayView.reset();
#endif
    processorRef.setLivePlayNotes(-1);
    processorRef.setShakeVirtualMidiActive(false);
    removeMouseListener(&shakeMouseListener);
    shakeButton.onClick = {};
    trackMidiButton.onClick = {};
    shakeLooseSlider.onValueChange = {};
    inputRoutingButton.onClick = {};
    virtualMidi.release();
    midiDragButton.onDrag = {};
    midiInsertButton.onClick = {};
    noiseFileChooser.reset();
    equaliserEditor.endDrag();
    sampleWaveformEditor.endDrag();
    equaliserEditor.onSelected = {};
    sampleGrid.onEdit = {};
    sampleGrid.onReplace = {};
    sampleGrid.onLivePlay = {};
    sampleGrid.onAudition = {};
    sampleGrid.onAuditionPress = {};
    sampleGrid.onAuditionRelease = {};
    for (const auto& binding : sampleSpecificSliderBindings)
    {
        binding.slider->removeMouseListener(this);
        if (binding.label != nullptr)
            binding.label->removeMouseListener(this);
    }
    for (const auto& binding : sampleSpecificEditBindings)
        binding.parameter->removeListener(this);
    applyToAllEffectSelector.onChange = {};
    effectsTabButton.onClick = {};
    sampleTabButton.onClick = {};
    if (sampleEffectsCloseButton != nullptr)
        sampleEffectsCloseButton->onClick = {};

    // Clear L&F pointers before destroying the owned look and feel.
    rzhavSlider.setLookAndFeel(nullptr);
    sustainSlider.setLookAndFeel(nullptr);
    transientFadeSlider.setLookAndFeel(nullptr);
    ottSlider.setLookAndFeel(nullptr);
    shakeLooseSlider.setLookAndFeel(nullptr);
    noisePanel.reset();
    sampleGainSlider.setLookAndFeel(nullptr);
    samplePunchSlider.setLookAndFeel(nullptr);
    samplePitchSlider.setLookAndFeel(nullptr);
    sampleFormantSlider.setLookAndFeel(nullptr);
    sampleMonoSlider.setLookAndFeel(nullptr);
    samplePanSlider.setLookAndFeel(nullptr);
    customLNF.reset();
}

void PluginEditorContent::bindSliderToParameter(
    juce::Slider& slider,
    const juce::String& parameterId,
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& attachment,
    juce::Label* label)
{
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processorRef.parameters,
        parameterId,
        slider);

    if (!PluginParameters::isSampleSpecificParameterId(parameterId))
        return;

    sampleSpecificSliderBindings.push_back(SampleSpecificSliderBinding { &slider, parameterId, label });

    // Processor listeners mirror values even when this editor is closed.
}

void PluginEditorContent::refreshSampleSpecificControls()
{
    const juce::ScopedValueSetter<bool> guard(ignoreSampleSpecificEdits, true);
    equaliserEditor.selectionChanged();
    sampleWaveformEditor.selectionChanged();
    // An edit for the previous sample must never be committed to a new selection.
    sampleGainValueInput.discardEdit();
    samplePunchValueInput.discardEdit();
    samplePitchValueInput.discardEdit();
    sampleFormantValueInput.discardEdit();
    sampleMonoValueInput.discardEdit();
    samplePanValueInput.discardEdit();
    sampleAttackValueInput.discardEdit();
    sampleReleaseValueInput.discardEdit();
    sampleStartValue.discardEdit();
    sampleEndValue.discardEdit();
    sampleLoopBpmValueInput.discardEdit();
    displayedSampleGroupIndex = processorRef.getSelectedSampleGroupIndex();
    const double originalBpm = processorRef.getSampleGroupOriginalBpm(displayedSampleGroupIndex);
    sampleOriginalBpmLabel.setText(originalBpm > 0.0
        ? "ORIGINAL: " + juce::String(originalBpm, 0) + " BPM" : juce::String(),
        juce::dontSendNotification);
    updateSampleEditorTabVisibility();
    for (const auto& binding : sampleSpecificSliderBindings)
    {
        if (binding.slider == nullptr)
            continue;

        const float fallbackValue = getParameterDefaultValue(binding.parameterId);
        const float sampleValue = processorRef.getSampleSpecificParameterValue(binding.parameterId, fallbackValue);
        binding.slider->setValue(sampleValue, juce::sendNotificationSync);
    }
    const bool tempoSynced = sampleLoopBpmSlider.getValue() < 1.0;
    sampleTempoSyncButton.setToggleState(tempoSynced, juce::dontSendNotification);
    sampleTempoSyncButton.setAlpha(tempoSynced ? 1.0f : 0.6f);
    updateSampleTrimInputs();
    resized();
}

void PluginEditorContent::updateSampleTrimInputs()
{
    sampleWaveformEditor.selectionChanged();
    const double durationMs = sampleWaveformEditor.getDurationMs();
    const double sliderMaximum = juce::jmax(1.0, std::ceil(durationMs));
    const juce::ScopedValueSetter<bool> guard(ignoreSampleTrimInputChanges, true);
    for (auto* slider : { &sampleStartMsSlider, &sampleEndMsSlider })
        if (slider->getMaximum() != sliderMaximum)
            slider->setRange(0.0, sliderMaximum, 1.0);
    if (!sampleStartValue.editing())
    {
        sampleStartMsSlider.setValue(std::round(sampleWaveformEditor.getStartMs()),
                                     juce::dontSendNotification);
        sampleStartValue.refreshDisplay();
    }
    if (!sampleEndValue.editing())
    {
        sampleEndMsSlider.setValue(std::round(sampleWaveformEditor.getEndMs()),
                                   juce::dontSendNotification);
        sampleEndValue.refreshDisplay();
    }
}

void PluginEditorContent::commitSampleTrimInput(juce::Slider& slider,
                                                             const char* parameterId)
{
    if (ignoreSampleTrimInputChanges)
        return;

    auto* parameter = processorRef.parameters.getParameter(parameterId);
    const auto* waveform = processorRef.getSampleWaveform(processorRef.getSelectedSampleGroupIndex());
    const double durationMs = sampleWaveformEditor.getDurationMs();
    if (parameter == nullptr || waveform == nullptr || waveform->samples <= 0 || durationMs <= 0.0)
        return;

    sampleWaveformEditor.selectionChanged();
    const double gap = 1.0 / waveform->samples;
    const double position = slider.getValue() / durationMs;
    const bool isStart = &slider == &sampleStartMsSlider;
    const double value = isStart
        ? juce::jlimit(0.0, juce::jmax(0.0, sampleWaveformEditor.getEndMs() / durationMs - gap),
                       position)
        : juce::jlimit(juce::jmin(1.0, sampleWaveformEditor.getStartMs() / durationMs + gap),
                       1.0, position);
    const float current = processorRef.getSampleSpecificParameterValue(parameterId,
                                                                         isStart ? 0.0f : 1.0f);
    if (std::abs(value - current) > 1.0e-7)
    {
        const bool inputDragging = (isStart ? sampleStartValue : sampleEndValue).dragging();
        if (!inputDragging)
            parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(value)));
        if (!inputDragging)
            parameter->endChangeGesture();
    }
    sampleWaveformEditor.selectionChanged();
    if ((isStart ? sampleStartValue : sampleEndValue).editing())
        slider.setValue(std::round(isStart ? sampleWaveformEditor.getStartMs()
                                           : sampleWaveformEditor.getEndMs()),
                        juce::dontSendNotification);
    updateSampleTrimInputs();
}

void PluginEditorContent::parameterGestureChanged(int parameterIndex, bool gestureIsStarting)
{
    // Host callbacks may run on audio. Edit tracking and UI updates stay on the
    // message thread; ordinary automation/selection updates have no UI gesture.
    if (juce::Thread::getCurrentThreadId() != editorThreadId || ignoreSampleSpecificEdits)
        return;

    for (auto& binding : sampleSpecificEditBindings)
        if (binding.parameter->getParameterIndex() == parameterIndex)
        {
            binding.gestureInProgress = gestureIsStarting;
            binding.lastGestureValue = binding.parameter->getValue();
            return;
        }
}

void PluginEditorContent::parameterValueChanged(int parameterIndex, float newValue)
{
    if (juce::Thread::getCurrentThreadId() != editorThreadId || ignoreSampleSpecificEdits)
        return;

    if (!std::isfinite(newValue))
        return;

    for (auto& binding : sampleSpecificEditBindings)
        if (binding.parameter->getParameterIndex() == parameterIndex)
        {
            if (binding.gestureInProgress && binding.lastGestureValue != newValue)
            {
                binding.lastGestureValue = newValue;
                // JUCE may hold its parameter-listener lock here. Change the
                // ComboBox later, in the existing editor timer.
                pendingApplyToAllParameter = binding.parameter;
            }
            return;
        }
}

juce::RangedAudioParameter* PluginEditorContent::getSelectedApplyToAllParameter() const
{
    const int parameterIndex = applyToAllEffectSelector.getSelectedId() - 1;
    if (parameterIndex < 0 || parameterIndex >= static_cast<int>(applyToAllParameters.size()))
        return nullptr;

    return applyToAllParameters[(size_t) parameterIndex];
}

void PluginEditorContent::selectApplyToAllEffect(juce::RangedAudioParameter& parameter)
{
    const auto* definition = PluginParameters::findSampleSpecificParameter(parameter.paramID);
    const auto effectId = definition != nullptr && definition->effectId != nullptr
        ? juce::String(definition->effectId) : parameter.paramID;
    for (int parameterIndex = 0; parameterIndex < static_cast<int>(applyToAllParameters.size()); ++parameterIndex)
        if (applyToAllParameters[(size_t) parameterIndex]->paramID == effectId)
        {
            applyToAllEffectSelector.setSelectedId(parameterIndex + 1, juce::dontSendNotification);
            refreshApplyToAllButton();
            return;
        }
}

void PluginEditorContent::refreshApplyToAllButton()
{
    auto* parameter = getSelectedApplyToAllParameter();
    const bool canApply = parameter != nullptr && !processorRef.getSampleGroups().empty();
    applyToAllButton.setEnabled(canApply);
    applyToAllButton.setTooltip(canApply
        ? juce::String("Apply the selected sample's current ")
            + applyToAllEffectSelector.getText() + " settings to all samples."
        : "Select or edit a sample-specific effect to apply it to all samples.");
}

void PluginEditorContent::setSampleReplacementSlot(int slot)
{
    const bool wasOpen = sampleReplacementSlot >= 0;
    if (!wasOpen && slot < 0)
        return;

    processorRef.cancelSampleAuditions();
    sampleReplacementSlot = slot;
    const bool open = slot >= 0;
    sampleReplacementPicker.setVisible(open);
    updateMainPanelVisibility();
    if (open)
    {
        sampleReplacementPicker.resetSelection();
        refreshSamplePickerActivity();
        sampleReplacementPicker.toFront(true);
    }
    else if (sampleGrid.isShowing())
    {
        sampleGrid.grabKeyboardFocus();
    }
}

void PluginEditorContent::refreshSampleMidiMap()
{
    const auto revision = processorRef.getSampleMapRevision();
    if (revision == displayedSampleMapRevision)
        return;

    auto updated = processorRef.getMappedSampleGroups();
    const auto findUpdatedGroup = [&] (int index)
    {
        if (index < 0)
            return -1;
        const auto& previous = mappedSampleGroups[static_cast<size_t>(index)];
        const auto found = std::find_if(updated.begin(), updated.end(), [&] (const auto& group)
        {
            return group.slot == previous.slot && group.sourceGroup == previous.sourceGroup;
        });
        return found == updated.end() ? -1 : static_cast<int>(found - updated.begin());
    };
    const int updatedLivePlayGroup = findUpdatedGroup(livePlayGroup);
    const int updatedEffectsGroup = findUpdatedGroup(sampleEffectsGroup);
    if (livePlayGroup >= 0 && updatedLivePlayGroup < 0)
        setLivePlayGroup(-1);
    if (sampleEffectsModalOpen && updatedEffectsGroup < 0)
        setSampleEffectsModalVisible(false);

    livePlayGroup = updatedLivePlayGroup;
    sampleEffectsGroup = updatedEffectsGroup;
    mappedSampleGroups = std::move(updated);
    sampleGrid.updateMidiNotes(mappedSampleGroups);
    displayedSampleMapRevision = revision;
    groovePanel.display(processorRef.grooves.current(), mappedSampleGroups);
    if (grooveBrowserOpen)
        refreshGrooveLibrary();
}

void PluginEditorContent::refreshSamplePickerActivity()
{
    const int count = static_cast<int>(processorRef.getNumberedSamples().size());
    for (int i = 0; i < count; ++i)
        sampleReplacementPicker.setSamplePlaying(i, processorRef.isSampleTriggeredFromMidi(i));
}

void PluginEditorContent::updateMainPanelVisibility()
{
    const bool showMainPanels = !sampleEffectsModalOpen && livePlayGroup < 0;
    if (!showMainPanels)
        processorRef.cancelSampleAuditions();
    if (!showMainPanels || sampleReplacementSlot >= 0)
    {
        stopGroove();
        grooveBrowserOpen = false;
    }
    groovePanel.setVisible(showMainPanels);
    grooveBrowser.setVisible(showMainPanels && grooveBrowserOpen);
    sampleGrid.setVisible(showMainPanels && sampleReplacementSlot < 0 && !grooveBrowserOpen);
    if (noisePanel != nullptr)
        noisePanel->setVisible(showMainPanels);
}

bool PluginEditorContent::isNonDirectionalLivePlayOpen() const noexcept
{
    return livePlayGroup >= 0 && !mappedSampleGroups[static_cast<size_t>(livePlayGroup)].isDirectional();
}

bool PluginEditorContent::isInputControlOpen() const noexcept
{
    return isNonDirectionalLivePlayOpen() && inputControlButton.getToggleState();
}

bool PluginEditorContent::isTouchpadPlayOpen() const noexcept
{
    return isNonDirectionalLivePlayOpen() && !inputControlButton.getToggleState();
}

void PluginEditorContent::setLivePlayGroup(int group)
{
    const bool visible = group >= 0;
    if (visible && sampleEffectsModalOpen)
        setSampleEffectsModalVisible(false);
    livePlayGroup = group;
    shakeButton.setToggleState(false, juce::dontSendNotification);
    if (livePlaySurface != nullptr)
        livePlaySurface->setVisible(visible);
    if (livePlayCloseButton != nullptr)
        livePlayCloseButton->setVisible(visible);
    livePlayInstruction.setVisible(visible);
    if (visible)
    {
        trackMidiButton.toFront(false);
        shakeLooseSlider.toFront(false);
        shakeLooseLabel.toFront(false);
        shakeLooseValueInput.toFront(false);
        inputControlButton.toFront(false);
        inputRoutingButton.toFront(false);
    }
    updateMainPanelVisibility();
    resized();
    updateShakeMode();
    repaint();
}

void PluginEditorContent::setSampleEffectsModalVisible(bool shouldBeVisible)
{
    sampleEffectsModalOpen = shouldBeVisible;
    if (!shouldBeVisible)
    {
        sampleEffectsGroup = -1;
        shakeButton.setToggleState(false, juce::dontSendNotification);
    }

    if (sampleEffectsModalSurface != nullptr)
        sampleEffectsModalSurface->setVisible(shouldBeVisible);
    if (sampleEffectsCloseButton != nullptr)
        sampleEffectsCloseButton->setVisible(shouldBeVisible);

    updateSampleEditorTabVisibility();
    juce::Component* const globalComponents[] = {
        &rzhavSlider, &rzhavLabel, &sustainSlider, &sustainLabel,
        &transientFadeSlider, &transientFadeLabel, &ottSlider, &ottLabel
    };
    for (auto* component : globalComponents)
        component->setVisible(!shouldBeVisible);
    updateMainPanelVisibility();
    resized();
    repaint();
}

void PluginEditorContent::updateSampleEditorTabVisibility()
{
    updateShakeMode();
    const bool showEffects = sampleEffectsModalOpen && effectsTabSelected;
    const bool showSample = sampleEffectsModalOpen && !effectsTabSelected;
    if (!showEffects)
        equaliserEditor.endDrag();

    effectsTabButton.setVisible(sampleEffectsModalOpen);
    sampleTabButton.setVisible(sampleEffectsModalOpen);
    effectsTabButton.setToggleState(effectsTabSelected, juce::dontSendNotification);
    sampleTabButton.setToggleState(!effectsTabSelected, juce::dontSendNotification);

    juce::Component* const effectsComponents[] = {
        &samplePunchSlider, &samplePunchValueInput, &samplePunchLabel,
        &samplePitchSlider, &samplePitchValueInput, &samplePitchLabel,
        &sampleFormantSlider, &sampleFormantValueInput, &sampleFormantLabel,
        &sampleMonoSlider, &sampleMonoValueInput, &sampleMonoLabel,
        &equaliserEditor, &applyToAllButton, &applyToAllEffectSelector
    };
    for (auto* component : effectsComponents)
        component->setVisible(showEffects);

    juce::Component* const sampleComponents[] = {
        &sampleGainSlider, &sampleGainValueInput, &sampleGainLabel,
        &samplePanSlider, &samplePanValueInput, &samplePanLabel,
        &sampleWaveformEditor,
    };
    for (auto* component : sampleComponents)
        component->setVisible(showSample);
    const int selectedGroup = processorRef.getSelectedSampleGroupIndex();
    const bool warpMarked = processorRef.isSampleGroupWarpMarked(selectedGroup);
    const auto* metadata = processorRef.getSampleMetadata(selectedGroup);
    const bool loopMarked = metadata != nullptr && metadata->loop;
    const bool showLoopBeatSnap = showSample && warpMarked && loopMarked;
    sampleBeatSnapLabel.setVisible(showLoopBeatSnap);
    sampleBeatSnapTarget.setVisible(showLoopBeatSnap);
    sampleBeatSnapButton.setVisible(showSample && warpMarked && !loopMarked);
    using Target = SampleWaveformEditor::BeatSnapTarget;
    const auto target = !warpMarked ? Target::off
                      : !loopMarked ? (sampleBeatSnapButton.getToggleState() ? Target::transients : Target::off)
                      : sampleBeatSnapTarget.getSelectedId() == 1 ? Target::off
                      : sampleBeatSnapTarget.getSelectedId() == 3 ? Target::quarterNote
                      : sampleBeatSnapTarget.getSelectedId() == 4 ? Target::eighthNote
                      : sampleBeatSnapTarget.getSelectedId() == 5 ? Target::sixteenthNote
                      : Target::transients;
    sampleWaveformEditor.setBeatSnapTarget(target);
    const bool showSampleTimingInputs = showSample && !warpMarked;
    for (auto* component : { static_cast<juce::Component*>(&sampleStartValue),
                             static_cast<juce::Component*>(&sampleStartLabel),
                             static_cast<juce::Component*>(&sampleEndValue),
                             static_cast<juce::Component*>(&sampleEndLabel),
                             static_cast<juce::Component*>(&sampleAttackValueInput),
                             static_cast<juce::Component*>(&sampleAttackLabel),
                             static_cast<juce::Component*>(&sampleReleaseValueInput),
                             static_cast<juce::Component*>(&sampleReleaseLabel) })
        component->setVisible(showSampleTimingInputs);
    const bool showWarp = showSample
        && processorRef.isSampleGroupWarpEnabled(processorRef.getSelectedSampleGroupIndex());
    for (auto* component : { static_cast<juce::Component*>(&sampleLoopBpmLabel),
                             static_cast<juce::Component*>(&sampleLoopBpmValueInput),
                             static_cast<juce::Component*>(&sampleTempoSyncButton),
                             static_cast<juce::Component*>(&sampleLoopModeButton),
                             static_cast<juce::Component*>(&sampleOriginalBpmLabel) })
        component->setVisible(showWarp);
}

void PluginEditorContent::openNoiseFileChooser()
{
    // Use the same registered decoders as noise imports, including platform codecs.
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    noiseFileChooser = std::make_unique<juce::FileChooser>(
        "Upload noise", juce::File(), formats.getWildcardForAllFormats(), true, false, this);
    noiseFileChooser->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
            | juce::FileBrowserComponent::canSelectMultipleItems,
        [editor = juce::Component::SafePointer<PluginEditorContent>(this)]
        (const juce::FileChooser& chooser)
        {
            if (editor == nullptr)
                return;

            juce::StringArray paths;
            for (const auto& file : chooser.getResults())
                paths.add(file.getFullPathName());
            if (!paths.isEmpty())
                editor->filesDropped(paths, 0, 0);
        });
}

bool PluginEditorContent::isInterestedInFileDrag(const juce::StringArray& files)
{
    if (onboardingModal.isVisible())
        return false;

    for (const auto& path : files)
        if (BackgroundNoisePlayer::canImportFile(juce::File(path)))
            return true;
    return false;
}

void PluginEditorContent::fileDragEnter(const juce::StringArray& files, int, int)
{
    noiseFileDragActive = isInterestedInFileDrag(files);
    repaint();
}

void PluginEditorContent::fileDragExit(const juce::StringArray&)
{
    noiseFileDragActive = false;
    repaint();
}

void PluginEditorContent::filesDropped(const juce::StringArray& files, int, int)
{
    noiseFileDragActive = false;
    repaint();
    if (!isInterestedInFileDrag(files))
        return;

    noisePanel->endWaveformDrag();
    for (const auto& path : files)
        if (BackgroundNoisePlayer::canImportFile(juce::File(path)))
            processorRef.importNoiseFile(juce::File(path));
}

void PluginEditorContent::visibilityChanged()
{
    if (!isShowing())
    {
        stopGroove();
        processorRef.cancelSampleAuditions();
        setLivePlayGroup(-1);
        setSampleReplacementSlot(-1);
        sampleWaveformEditor.endDrag();
        if (noisePanel != nullptr)
            noisePanel->endWaveformDrag();
        noiseFileDragActive = false;
        repaint();
    }
}

void PluginEditorContent::paintOverChildren(juce::Graphics& g)
{
    if (isTouchpadPlayOpen() && livePlaySurface != nullptr)
    {
        const auto& groups = mappedSampleGroups;
        const auto& primary = groups[static_cast<size_t>(livePlayGroup)];
        const bool hasP2 = std::any_of(groups.begin(), groups.end(), [&] (const auto& candidate)
        {
            return candidate.slot == primary.slot && candidate.pitchIndex == 2
                && candidate.midiNote != primary.midiNote;
        });
        if (hasP2)
        {
            const juce::Rectangle<float> centre { touchpadCentreInset, touchpadCentreInset,
                                                  touchpadCentreProportion, touchpadCentreProportion };
            g.setColour(juce::Colour(0xff989191));
            g.drawRect(livePlaySurface->getBounds().toFloat().getProportion(centre), 1.0f);
        }
        return;
    }

    if (!noiseFileDragActive || noisePanel == nullptr || livePlayGroup >= 0)
        return;

    // Paint above every child without introducing another drag target.
    const auto bounds = noisePanel->getBounds();
    g.setColour(juce::Colour(0xffa5a4a4));
    g.fillRect(bounds);
    g.setColour(juce::Colours::black);
    g.setFont(juce::Font(juce::FontOptions(28.0f, juce::Font::bold)));
    g.drawText("Drop noise", bounds, juce::Justification::centred);
}

void PluginEditorContent::mouseDown(const juce::MouseEvent& event)
{
    if (!event.mods.isLeftButtonDown() || event.mods.isPopupMenu())
        return;

    // Dismiss from the editor background. Child controls keep their own clicks.
    if (event.eventComponent == this)
    {
        if (livePlayGroup >= 0 && livePlaySurface != nullptr
            && !isOverLooseControl(event.position)
            && !livePlaySurface->getBounds().toFloat().contains(event.position))
        {
            setLivePlayGroup(-1);
            return;
        }
        if (sampleEffectsModalOpen)
        {
            setSampleEffectsModalVisible(false);
            return;
        }
    }

    for (const auto& binding : sampleSpecificSliderBindings)
        if (event.eventComponent == binding.slider || event.eventComponent == binding.label)
            if (auto* parameter = processorRef.parameters.getParameter(binding.parameterId))
            {
                grabKeyboardFocus();
                // The click takes precedence over any edit queued before focus moved.
                pendingApplyToAllParameter = nullptr;
                selectApplyToAllEffect(*parameter);
                return;
            }
}

bool PluginEditorContent::keyPressed(const juce::KeyPress& key)
{
    if (grooveBrowserOpen)
    {
        if (key == juce::KeyPress::escapeKey)
        {
            grooveBrowser.onClose();
            return true;
        }
        return juce::Component::keyPressed(key);
    }
    if (sampleReplacementSlot >= 0)
        return sampleReplacementPicker.keyPressed(key);
    if (hasKeyboardFocus(false) && sampleGrid.keyPressed(key))
        return true;

    auto* parameter = getSelectedApplyToAllParameter();
    if (parameter == nullptr)
        return juce::Component::keyPressed(key);

    for (const auto& binding : sampleSpecificSliderBindings)
        if (binding.slider != nullptr && binding.parameterId == parameter->paramID)
            return SliderKeyboard::nudgeSliderFromArrow(*binding.slider, key, binding.slider->getValue())
                || juce::Component::keyPressed(key);

    return juce::Component::keyPressed(key);
}

float PluginEditorContent::getParameterDefaultValue(const juce::String& parameterId) const
{
    if (auto* parameter = processorRef.parameters.getParameter(parameterId))
        return parameter->convertFrom0to1(parameter->getDefaultValue());

    return 0.0f;
}

void PluginEditorContent::selectSampleGroupForEditing(int groupIndex)
{
    const juce::ScopedValueSetter<bool> guard(ignoreSampleSpecificEdits, true);
    if (groupIndex != processorRef.getSelectedSampleGroupIndex())
    {
        equaliserEditor.endDrag();
        sampleWaveformEditor.endDrag();
        processorRef.setSelectedSampleGroupIndex(groupIndex);
    }
    if (displayedSampleGroupIndex != processorRef.getSelectedSampleGroupIndex())
        refreshSampleSpecificControls();
}

void PluginEditorContent::resetShakeMidiInputCheck() noexcept
{
    shakeMidiInputChecks.fill({});
    shakeMidiInputWarningShown = false;
}

PluginEditorContent::InputControlMidiWorker::InputControlMidiWorker(AudioPluginAudioProcessor& p)
    : juce::Thread("ULICHPERC microphone MIDI"), processor(p)
{
}

PluginEditorContent::InputControlMidiWorker::~InputControlMidiWorker()
{
    // Join after waking the worker so its client releases the helper lease.
    stopThread(-1);
}

void PluginEditorContent::InputControlMidiWorker::setActive(bool shouldRun)
{
    if (active.load(std::memory_order_relaxed) != shouldRun)
    {
        active.store(shouldRun, std::memory_order_release);
        notify();
    }
    if (shouldRun && !isThreadRunning())
        startThread();
}

PluginEditorContent::InputControlMidiWorker::Notices
PluginEditorContent::InputControlMidiWorker::takeNotices()
{
    const auto target = processor.getInputControlMidiTarget();
    const juce::ScopedLock lock(noticeLock);
    const auto launch = std::exchange(launchTarget, {});
    const auto warning = std::exchange(warningTarget, {});
    return { target.note >= 0 && target == launch, target.note >= 0 && target == warning };
}

void PluginEditorContent::InputControlMidiWorker::run()
{
    constexpr int hitPollMs = 2;
    constexpr int connectionPollMs = 16;
    VirtualMidiClient client;
    AudioPluginAudioProcessor::InputControlMidiTarget previousTarget;
    double nextConnectionPollMs = 0.0;
    ShakeMidiInputCheck check;
    bool warned = false;

    while (!threadShouldExit())
    {
        const bool shouldRun = active.load(std::memory_order_acquire);
        const auto target = shouldRun ? processor.getInputControlMidiTarget()
                                      : AudioPluginAudioProcessor::InputControlMidiTarget {};
        if (!(target == previousTarget))
        {
            if (target.session != previousTarget.session)
            {
                client.release();
                nextConnectionPollMs = 0.0;
            }
            previousTarget = target;
            check = {};
            warned = false;
            const juce::ScopedLock lock(noticeLock);
            launchTarget = {};
            warningTarget = {};
        }

        if (target.note < 0)
        {
            processor.forEachInputControlVelocity(target, [] (int) {});
            wait(shouldRun ? connectionPollMs : -1);
            continue;
        }

        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        if (nowMs >= nextConnectionPollMs)
        {
            client.poll(1, true, false);
            nextConnectionPollMs = nowMs + connectionPollMs;
            // Process launch can call platform UI APIs. Leave it to the
            // editor so a worker join never waits on that message thread.
            if (client.takeHelperLaunchRequest())
            {
                const juce::ScopedLock lock(noticeLock);
                launchTarget = target;
            }
        }
        processor.forEachInputControlVelocity(target, [&] (int velocity)
        {
            if (!active.load(std::memory_order_acquire) || threadShouldExit()
                || !(target == processor.getInputControlMidiTarget()))
                return;
            if (!warned)
                check.watch(processor.getIncomingNoteOnGeneration(target.note), nowMs);
            client.trigger(target.note, velocity);
        });
        if (check.deadlineMs > 0.0 && check.timedOut(processor.getIncomingNoteOnGeneration(target.note), nowMs))
        {
            check = {};
            warned = true;
            const juce::ScopedLock lock(noticeLock);
            warningTarget = target;
        }
        wait(hitPollMs);
    }
}

void PluginEditorContent::watchShakeMidiInput(int note)
{
    if (!shakeMidiInputMonitoring || shakeMidiInputWarningShown || note < 0 || note > 127)
        return;
    auto& check = shakeMidiInputChecks[static_cast<size_t>(note)];
    check.watch(processorRef.getIncomingNoteOnGeneration(note), juce::Time::getMillisecondCounterHiRes());
}

void PluginEditorContent::checkShakeMidiInput()
{
    if (shakeMidiInputWarningShown)
        return;
    const auto now = juce::Time::getMillisecondCounterHiRes();
    for (size_t note = 0; note < shakeMidiInputChecks.size(); ++note)
    {
        auto& check = shakeMidiInputChecks[note];
        if (check.deadlineMs <= 0.0)
            continue;
        if (check.timedOut(processorRef.getIncomingNoteOnGeneration(static_cast<int>(note)), now))
        {
            showShakeMidiInputWarning();
            return;
        }
    }
}

void PluginEditorContent::showShakeMidiInputWarning()
{
    shakeMidiInputWarningShown = true;
    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
        "SHAKE MIDI input", "Enable ULICHPERC MIDI in your DAW settings.");
}

void PluginEditorContent::updateShakeMode(bool pollMidi)
{
    const auto take = processorRef.getRecordedMidiStatus();
    midiDragButton.setVisible(sampleEffectsModalOpen);
    midiDragButton.setEnabled(take.available);
    midiInsertButton.setVisible(sampleEffectsModalOpen && abletonMidiInsertSupported);
    midiInsertButton.setEnabled(take.available && !abletonMidiBridge.isPending());
    const int group = livePlayGroup >= 0 ? livePlayGroup : sampleEffectsGroup;
    const int input = processorRef.getVirtualMidiInput();
    const bool trackMidi = input > 0;
    const bool nonDirectional = isNonDirectionalLivePlayOpen();
    const bool inputControl = isInputControlOpen();
    const bool touchpad = nonDirectional && !inputControl;
    const auto& groups = mappedSampleGroups;
    const bool shakeEligible = (sampleEffectsModalOpen || livePlayGroup >= 0)
        && group >= 0 && groups[static_cast<size_t>(group)].isDirectional();
    processorRef.setInputControlTarget(inputControl && isShowing() ? groups[static_cast<size_t>(group)].midiNote : -1,
                                       trackMidi);
    shakeButton.setVisible(shakeEligible && sampleEffectsModalOpen);
    shakeLooseSlider.setVisible(shakeEligible);
    shakeLooseLabel.setVisible(shakeEligible);
    shakeLooseValueInput.setVisible(shakeEligible);
    if (shakeEligible)
    {
        const double previous = shakeLooseSlider.getValue();
        shakeLooseSlider.setValue(processorRef.getLoosePercent(), juce::dontSendNotification);
        if (shakeLooseSlider.getValue() != previous)
            shakeLooseValueInput.refreshDisplay();
    }
    trackMidiButton.setVisible(shakeEligible || nonDirectional);
    trackMidiButton.setButtonText(livePlayGroup >= 0 && !nonDirectional
        ? (trackMidi ? "TRACK MIDI: ON" : "TRACK MIDI: OFF") : "TRACK MIDI");
    trackMidiButton.setToggleState(trackMidi, juce::dontSendNotification);
    inputControlButton.setVisible(nonDirectional);
    inputRoutingButton.setVisible(inputControl);
    if (!inputControl)
        onboardingModal.setVisible(false);
#if JUCE_MAC
    if (trackpadPlayView != nullptr)
        trackpadPlayView->setVisible(touchpad);
#endif
    livePlayInstruction.setText(inputControl ? "PLAY INTO THE MIC"
        : touchpad ? "HIT TOUCHPAD TO PLAY" : "MOVE CURSOR TO SHAKE", juce::dontSendNotification);
    if (!shakeEligible)
        shakeButton.setToggleState(false, juce::dontSendNotification);
    const bool wantsShake = shakeEligible && isShowing() && shakeButton.getToggleState();
    if (wantsShake != shakeSessionActive || (wantsShake && group != liveMidiGroup))
        shakeGesture.reset();
    shakeSessionActive = wantsShake;
    sampleGrid.setShakeGroup(wantsShake ? group : -1);
    livePlayInstruction.setColour(juce::Label::textColourId,
        nonDirectional || wantsShake ? juce::Colours::black : juce::Colour(0xff716c6c));
    shakeAreaStartButton.setVisible(livePlayGroup >= 0 && !nonDirectional);
    shakeAreaStartButton.setButtonText(wantsShake ? "CLICK TO STOP" : "CLICK TO START");
    const bool listening = (wantsShake || ((touchpad || (inputControl && trackMidi)) && isShowing()))
        && !processorRef.isPlaybackBypassed();
    std::array<int, 3> nextLiveMidiNotes { -1, -1, -1 };
    if (listening)
    {
        const auto& primary = groups[static_cast<size_t>(group)];
        nextLiveMidiNotes = { primary.midiNote, primary.downMidiNote, primary.accentMidiNote };
        if (touchpad)
        {
            const auto alternate = std::find_if(groups.begin(), groups.end(), [&] (const auto& candidate)
            {
                return candidate.slot == primary.slot && candidate.pitchIndex == 2;
            });
            nextLiveMidiNotes[1] = alternate != groups.end() ? alternate->midiNote : primary.midiNote;
        }
    }
    if (listening != liveMidiListening || group != liveMidiGroup || input != liveMidiInput
        || inputControl != liveMidiUsesInputControl || nextLiveMidiNotes != liveMidiNotes)
    {
        virtualMidi.release();
        liveMidiListening = listening;
        liveMidiUsesInputControl = inputControl;
        nextTouchpadHitMs = 0.0;
        liveMidiGroup = group;
        liveMidiInput = input;
        shakeGesture.resetStrokeHistory();
        resetShakeMidiInputCheck();
        liveMidiNotes = nextLiveMidiNotes;
        processorRef.setLivePlayNotes(trackMidi ? -1 : liveMidiNotes[0], liveMidiNotes[1], liveMidiNotes[2]);
        processorRef.setShakeVirtualMidiActive(listening && trackMidi);
        if (listening && trackMidi)
            processorRef.requestShakeSequenceReset();
        observedShakeResetGeneration = processorRef.getShakeResetGeneration();
    }
    const bool monitorInput = listening && trackMidi;
    inputControlMidi.setActive(monitorInput && inputControl);
    // Gesture discovery stays on the editor timer. The mic worker owns its
    // connection and drains queued hits independently of the UI refresh.
    if (pollMidi)
        virtualMidi.poll(1, monitorInput && !inputControl);
    const bool ready = trackMidi && virtualMidi.isReady();

    if (ready != virtualMidiWasReady)
    {
        virtualMidiWasReady = ready;
        shakeGesture.resetStrokeHistory();
        if (ready)
            processorRef.requestShakeSequenceReset();
    }
    const auto generation = processorRef.getShakeResetGeneration();
    if (generation != observedShakeResetGeneration)
    {
        observedShakeResetGeneration = generation;
        shakeGesture.resetStrokeHistory();
    }
    if (monitorInput != shakeMidiInputMonitoring)
    {
        resetShakeMidiInputCheck();
        shakeMidiInputMonitoring = monitorInput;
    }
    if (pollMidi && monitorInput)
    {
        if (inputControl)
        {
            const auto notices = inputControlMidi.takeNotices();
            if (notices.launchHelper)
                VirtualMidi::helperFile().startAsProcess();
            if (notices.missingInput)
                showShakeMidiInputWarning();
        }
        else
            checkShakeMidiInput();
    }
    shakeButton.setTooltip(trackMidi ? VirtualMidi::portName()
        + ": enable this MIDI input in the DAW, route it to this track and enable monitoring. "
        + (virtualMidi.getError().isNotEmpty() ? virtualMidi.getError() + " " : juce::String())
        + "Move to shake the selected sample."
        : "Move to audition the selected sample internally. Enable TRACK MIDI to send notes through the DAW input.");
}

bool PluginEditorContent::triggerLiveHit(int velocity, size_t noteIndex)
{
    if (!liveMidiListening || noteIndex >= liveMidiNotes.size())
        return false;
    const int note = liveMidiNotes[noteIndex];
    if (note < 0)
        return false;
    if (liveMidiInput > 0)
    {
        watchShakeMidiInput(note);
        return virtualMidi.trigger(note, velocity);
    }
    return processorRef.triggerLivePlay(velocity, noteIndex);
}

void PluginEditorContent::handleTouchpadHit(int velocity, std::optional<juce::Point<float>> touch,
                                                      double pressedMs)
{
    if (!isTouchpadPlayOpen() || isCurrentlyBlockedByAnotherModalComponent())
        return;
    updateShakeMode();
    if (pressedMs < nextTouchpadHitMs)
        return;
    constexpr float centreMax = 1.0f - touchpadCentreInset;
    const bool edge = touch && (touch->x < touchpadCentreInset || touch->x > centreMax
                             || touch->y < touchpadCentreInset || touch->y > centreMax);
    const bool accepted = triggerLiveHit(velocity, edge ? 1 : 0);
    if (accepted)
        nextTouchpadHitMs = pressedMs + touchpadHitIntervalMs;
}

bool PluginEditorContent::isOverLooseControl(juce::Point<float> position) const noexcept
{
    return shakeLooseSlider.isVisible()
        && shakeLooseSlider.getBounds().getUnion(shakeLooseValueInput.getBounds())
            .getUnion(shakeLooseLabel.getBounds()).toFloat().contains(position);
}

void PluginEditorContent::handleShakeMouseMove(const juce::MouseEvent& event)
{
    if (isNonDirectionalLivePlayOpen())
        return;
    updateShakeMode();
    if (!liveMidiListening || event.mods.isAnyMouseButtonDown()
        || processorRef.isPlaybackBypassed())
        return;
    const auto position = event.getEventRelativeTo(this).position;
    if (!getLocalBounds().toFloat().contains(position)
        || isOverLooseControl(position)
        || (livePlayGroup >= 0 && (!livePlaySurface->getBounds().toFloat().contains(position)
            || event.eventComponent == &trackMidiButton)))
    {
        shakeGesture.rebase();
        return;
    }
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    const double previousDeadline = shakeGesture.getFallbackDeadlineMs();
    const int source = mappedSampleGroups[static_cast<size_t>(liveMidiGroup)].sourceGroup;
    shakeGesture.move(position, nowMs, static_cast<float>(getWidth()),
                      processorRef.getVelocityGroupRange(source, 3),
                      hasPreviousShakeDownStarted(),
                      [this] (const ShakeGesture::Hit& hit)
    {
        return acceptShakeHit(hit);
    });
    if (shakeGesture.getFallbackDeadlineMs() != previousDeadline)
        scheduleShakeFallback(nowMs);
}

void PluginEditorContent::scheduleShakeFallback(double nowMs)
{
    const double deadline = shakeGesture.getFallbackDeadlineMs();
    if (deadline > 0.0)
        startTimer(shakeFallbackTimerId, juce::jmax(1, static_cast<int>(std::ceil(deadline - nowMs))));
    else
        stopTimer(shakeFallbackTimerId);
}

bool PluginEditorContent::hasPreviousShakeDownStarted() const noexcept
{
    return processorRef.getDownPlaybackGeneration(liveMidiNotes[0]) != downPlaybackGenerationBeforeSend;
}

bool PluginEditorContent::acceptShakeHit(const ShakeGesture::Hit& hit)
{
    const auto noteIndex = static_cast<size_t>(hit.note);
    const bool sendsDown = hit.note != ShakeGesture::Note::up;
    const auto generation = sendsDown ? processorRef.getDownPlaybackGeneration(liveMidiNotes[0]) : 0u;
    if (!triggerLiveHit(hit.velocity, noteIndex))
        return false;

    if (sendsDown)
        downPlaybackGenerationBeforeSend = generation;
    return true;
}

void PluginEditorContent::startRecordedMidiDrag()
{
    const auto file = processorRef.createRecordedShakeMidiFile();
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles(
            juce::StringArray { file.getFullPathName() }, false, &midiDragButton);
}

void PluginEditorContent::insertRecordedMidi()
{
    if (!abletonMidiInsertSupported || abletonMidiBridge.isPending())
        return;
    double arrangementStart = -1.0;
    const auto file = processorRef.createRecordedShakeMidiFile(&arrangementStart);
    const auto result = abletonMidiBridge.insert(file, arrangementStart, processorRef.parameters);
    if (result.failed())
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                              "Add MIDI", result.getErrorMessage());
        return;
    }
    midiInsertFeedbackUntilMs = 0.0;
    midiInsertButton.setButtonText("ADDING...");
    updateShakeMode();
}

void PluginEditorContent::refreshGroove()
{
    const auto revision = processorRef.grooves.revision();
    if (revision == displayedGrooveRevision) return;
    displayedGrooveRevision = revision;
    const auto current = processorRef.grooves.current();
    grooveFollowsProjectBpm = current.followsProjectBpm;
    grooveHeader.setBpm(grooveFollowsProjectBpm ? processorRef.getProjectBpm() : current.bpm);
    grooveNumerator = juce::jlimit(1, 99, current.numerator);
    grooveDenominator = current.denominator;
    grooveBars = current.setupBars();
    groovePanel.setMode(processorRef.grooves.mode());
    groovePanel.display(current, mappedSampleGroups);
    if (auditioningCurrent && processorRef.groovePlayer.isRequested(auditionRequest))
        processorRef.groovePlayer.publish(&current, auditionRequest);
}

void PluginEditorContent::updateGrooveClock()
{
    const auto mode = processorRef.grooves.mode();
    double tick = 0;
    if (mode == GrooveView::recording)
    {
        const double beat = processorRef.grooves.recordingBeat();
        const double bar = grooveNumerator * 4.0 / grooveDenominator;
        const double length = grooveBars * bar;
        groovePanel.setPosition(beat < 0 ? -1 : std::fmod(beat, length) / length);
        tick = std::fmod(juce::jmax(0.0, (beat + bar) * grooveDenominator / 4.0), 2.0);
    }
    else
    {
        groovePanel.setPosition(-1);
    }
    if (grooveFollowsProjectBpm)
        grooveHeader.setBpm(processorRef.getProjectBpm());
    grooveHeader.update(mode, tick, processorRef.getMetronomeClickGeneration());
}

void PluginEditorContent::refreshGrooveLibrary()
{
    libraryGrooves = GrooveSession::library();
    std::vector<GrooveBrowser::Row> rows;
    for (const auto& groove : libraryGrooves)
        rows.push_back({groove.id, groove.name, groove.bpm, groove.meter(), GroovePreview(groove, mappedSampleGroups)});
    grooveBrowser.setRows(std::move(rows), processorRef.grooves.current().id);
}

void PluginEditorContent::stopGroove()
{
    if (!auditioningCurrent && auditionedGroove.isEmpty()) return;
    processorRef.groovePlayer.publish(nullptr);
    auditionRequest = 0;
    auditionedGroove.clear();
    auditioningCurrent = false;
    groovePanel.setPlaying(false);
    grooveBrowser.setPlaying({});
}

void PluginEditorContent::toggleGroove(const GroovePattern& pattern, bool current)
{
    const bool alreadyPlaying = current ? auditioningCurrent
                                        : !auditioningCurrent && auditionedGroove == pattern.id;
    stopGroove();
    if (alreadyPlaying || pattern.notes.empty()) return;
    if (current)
        auditionRequest = processorRef.groovePlayer.publish(&pattern);
    else
    {
        auto preview = pattern;
        preview.followsProjectBpm = false;
        auditionRequest = processorRef.groovePlayer.publish(&preview);
    }
    auditioningCurrent = current;
    auditionedGroove = pattern.id;
    groovePanel.setPlaying(current);
    grooveBrowser.setPlaying(current ? juce::String() : pattern.id);
}

void PluginEditorContent::timerCallback(int timerId)
{
    if (timerId == triggerHighlightTimerId)
    {
        if (sampleReplacementSlot >= 0)
            refreshSamplePickerActivity();
        for (int group = 0; group < static_cast<int>(mappedSampleGroups.size()); ++group)
        {
            const auto& pitch = mappedSampleGroups[static_cast<size_t>(group)];
            sampleGrid.setGroupPlaying(group, processorRef.isSamplePitchTriggered(pitch.slot, pitch.sourceGroup));
        }
        return;
    }
    if (timerId == shakeFallbackTimerId)
    {
        updateShakeMode();
        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        if (shakeSessionActive && liveMidiListening)
        {
            const int source = mappedSampleGroups[static_cast<size_t>(liveMidiGroup)].sourceGroup;
            shakeGesture.finishFallback(nowMs, static_cast<float>(getWidth()),
                                        processorRef.getVelocityGroupRange(source, 3), hasPreviousShakeDownStarted(),
                                        [this] (const ShakeGesture::Hit& hit)
            {
                return acceptShakeHit(hit);
            });
        }
        scheduleShakeFallback(nowMs);
        return;
    }
    refreshGroove();
    updateGrooveClock();
    if (processorRef.isPlaybackBypassed()
        || (auditionRequest && !processorRef.groovePlayer.isRequested(auditionRequest))) stopGroove();
    if (const auto result = abletonMidiBridge.poll())
    {
        midiInsertButton.setButtonText(result->wasOk() ? "ADDED" : "ADD MIDI");
        midiInsertFeedbackUntilMs = result->wasOk()
            ? juce::Time::getMillisecondCounterHiRes() + 2000.0 : 0.0;
        if (result->failed())
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                  "Add MIDI", result->getErrorMessage());
    }
    if (midiInsertFeedbackUntilMs > 0.0
        && juce::Time::getMillisecondCounterHiRes() >= midiInsertFeedbackUntilMs)
    {
        midiInsertFeedbackUntilMs = 0.0;
        midiInsertButton.setButtonText("ADD MIDI");
    }
    refreshSampleMidiMap();
    updateShakeMode(true);
    updateSampleTrimInputs();
    if (!sampleLoopBpmValueInput.editing()
        && sampleLoopBpmSlider.getValue() < 1.0)
        sampleLoopBpmValueInput.setText(sampleLoopBpmSlider.getTextFromValue(0.0),
                                         juce::dontSendNotification);
    const bool tempoSynced = sampleLoopBpmSlider.getValue() < 1.0;
    sampleTempoSyncButton.setToggleState(tempoSynced, juce::dontSendNotification);
    sampleTempoSyncButton.setAlpha(tempoSynced ? 1.0f : 0.6f);
    sampleLoopModeButton.setButtonText(sampleLoopModeButton.getToggleState()
        ? "SPEED + PITCH" : "PRESERVE PITCH");
    noisePanel->refreshSources();
    if (pendingApplyToAllParameter != nullptr)
    {
        auto* parameter = pendingApplyToAllParameter;
        pendingApplyToAllParameter = nullptr;
        selectApplyToAllEffect(*parameter);
    }

    if (displayedSampleGroupIndex != processorRef.getSelectedSampleGroupIndex())
    {
        refreshSampleSpecificControls();
    }

}

//==============================================================================
void PluginEditorContent::paint (juce::Graphics& g)
{
    g.fillAll(editorBackground);
}

void PluginEditorContent::resized()
{
    onboardingModal.setBounds(getLocalBounds());

    constexpr int knobSize = 47;
    constexpr int labelWidth = 96;
    constexpr int labelHeight = 22;
    constexpr int labelGap = 11;
    constexpr int valueInputHeight = 20;
    constexpr int valueInputWidth = 76;
    constexpr int valueLabelGap = 3;

    const auto placeKnobWithLabel = [=] (juce::Slider& slider,
                                         juce::Label& label,
                                         int labelLeft,
                                         int knobCentreY)
    {
        const int knobCentreX = labelLeft + labelWidth / 2;

        slider.setBounds(knobCentreX - knobSize / 2,
                         knobCentreY - knobSize / 2,
                         knobSize,
                         knobSize);

        label.setBounds(labelLeft,
                        knobCentreY + knobSize / 2 + labelGap,
                        labelWidth,
                        labelHeight);
    };

    const auto placeKnobWithValueAndLabel = [=] (juce::Slider& slider,
                                                  juce::Label& label,
                                                  NumericValueInput& input,
                                                  int labelLeft,
                                                  int knobCentreY)
    {
        placeKnobWithLabel(slider, label, labelLeft, knobCentreY);
        input.setBounds(labelLeft + (labelWidth - valueInputWidth) / 2,
                        label.getBottom() + valueLabelGap, valueInputWidth, valueInputHeight);
    };

    const auto contentBounds = getLocalBounds().reduced(editorPadding);
    grooveHeader.setBounds(contentBounds.getX(), contentBounds.getY(), contentBounds.getWidth(), 42);
    const int noisePanelWidth = juce::roundToInt(contentBounds.getWidth() * 0.3f);
    const int noisePanelHeight = juce::roundToInt(contentBounds.getHeight() * 0.6f);
    const juce::Rectangle<int> noiseBounds(contentBounds.getRight() - noisePanelWidth,
                                          contentBounds.getBottom() - noisePanelHeight,
                                          noisePanelWidth, noisePanelHeight);
    if (noisePanel != nullptr)
        noisePanel->setBounds(noiseBounds);

    const int gridWidth = juce::jmax(0, juce::jmin(
        juce::roundToInt(contentBounds.getWidth() * 0.4f),
        2 * (noiseBounds.getX() - sectionGap - contentBounds.getCentreX())));
    const int gridHeight = juce::roundToInt(contentBounds.getHeight() * 0.7f);
    sampleGrid.setBounds(contentBounds.getCentreX() - gridWidth / 2,
                         contentBounds.getBottom() - gridHeight, gridWidth, gridHeight);
    sampleReplacementPicker.setBounds(sampleGrid.getBounds());
    grooveBrowser.setBounds(sampleGrid.getBounds());
    const int leftWidth = juce::jmax(0, sampleGrid.getX() - sectionGap - contentBounds.getX());
    groovePanel.setBounds(contentBounds.getX(), sampleGrid.getY(), leftWidth, gridHeight / 3);
    const int knobCentreY = groovePanel.getBottom() + sectionGap + knobSize / 2;
    const auto placeGlobalKnob = [&] (juce::Slider& slider, juce::Label& label, int index)
    {
        const int left = contentBounds.getX() + leftWidth * index / 4;
        const int right = contentBounds.getX() + leftWidth * (index + 1) / 4;
        placeKnobWithLabel(slider, label, (left + right - labelWidth) / 2, knobCentreY);
        label.setBounds(left, label.getY(), right - left, labelHeight);
    };
    placeGlobalKnob(rzhavSlider, rzhavLabel, 0);
    placeGlobalKnob(sustainSlider, sustainLabel, 1);
    placeGlobalKnob(transientFadeSlider, transientFadeLabel, 2);
    placeGlobalKnob(ottSlider, ottLabel, 3);

    const int modalHeight = getHeight() * 7 / 10;
    const auto modalBounds = juce::Rectangle<int>(
        editorPadding,
        getHeight() - editorPadding - modalHeight,
        juce::jmax(0, getWidth() - editorPadding * 2),
        modalHeight);
    if (sampleEffectsModalSurface != nullptr)
        sampleEffectsModalSurface->setBounds(modalBounds);

    constexpr int tabWidth = 112;
    constexpr int tabGap = 8;
    constexpr int tabHeight = 30;
    const int tabsLeft = modalBounds.getCentreX() - (2 * tabWidth + tabGap) / 2;
    effectsTabButton.setBounds(tabsLeft, modalBounds.getY() + 14, tabWidth, tabHeight);
    sampleTabButton.setBounds(tabsLeft + tabWidth + tabGap,
                              modalBounds.getY() + 14, tabWidth, tabHeight);
    shakeButton.setBounds(modalBounds.getRight() - 100, modalBounds.getY() + 14, 86, tabHeight);
    trackMidiButton.setBounds(shakeButton.getX(), shakeButton.getBottom() + 6, 86, 26);
    const int shakeKnobCentreY = trackMidiButton.getBottom() + 34;
    placeKnobWithValueAndLabel(shakeLooseSlider, shakeLooseLabel, shakeLooseValueInput,
                               trackMidiButton.getBounds().getCentreX() - labelWidth / 2, shakeKnobCentreY);
    if (livePlaySurface != nullptr)
    {
        const auto area = sampleGrid.getBounds().getUnion(noiseBounds);
        livePlaySurface->setBounds(area);
        const bool nonDirectional = isNonDirectionalLivePlayOpen();
        const int textTop = area.getCentreY() - (nonDirectional ? 21 : 42);
        livePlayInstruction.setBounds(area.getX() + 18, textTop, area.getWidth() - 36, 42);
        shakeAreaStartButton.setBounds(area.getCentreX() - 100, textTop + 48, 200, 32);
        if (livePlayCloseButton != nullptr)
            livePlayCloseButton->setBounds(area.getRight() - 26, area.getY() - 32, 26, 26);
        if (nonDirectional)
        {
            const int controlsY = area.getBottom() - 68;
            trackMidiButton.setBounds(area.getCentreX() - 144, controlsY, 128, 30);
            inputControlButton.setBounds(area.getCentreX() - 8, controlsY, 152, 30);
            inputRoutingButton.setBounds(inputControlButton.getX(), inputControlButton.getBottom() + 4,
                                         inputControlButton.getWidth(), 24);
        }
        else if (livePlayGroup >= 0)
        {
            trackMidiButton.setBounds(area.getCentreX() - 90, area.getBottom() - 48, 180, 30);
            constexpr int knobHeightBelowCentre = knobSize / 2 + labelGap + labelHeight
                                                + valueLabelGap + valueInputHeight;
            const int knobCentreY = area.getY() - 12 - knobHeightBelowCentre;
            placeKnobWithValueAndLabel(shakeLooseSlider, shakeLooseLabel, shakeLooseValueInput,
                                       area.getCentreX() - labelWidth / 2, knobCentreY);
        }
#if JUCE_MAC
        if (trackpadPlayView != nullptr)
        {
            trackpadPlayView->setBounds(livePlaySurface->getLocalBounds());
            trackpadPlayView->setPassThroughBounds(
                trackMidiButton.getBounds().getUnion(inputControlButton.getBounds()) - area.getPosition());
        }
#endif
    }
    midiDragButton.setBounds(modalBounds.getRight() - 222, modalBounds.getY() + 14, 110, tabHeight);
    midiInsertButton.setBounds(modalBounds.getX() + 14, modalBounds.getY() + 14, 110, tabHeight);

    const int modalKnobCentreY = modalBounds.getY() + 82;
    constexpr int effectsKnobStep = 110;
    const int effectsKnobsLeft = modalBounds.getCentreX()
        - (labelWidth + 3 * effectsKnobStep) / 2;
    placeKnobWithValueAndLabel(samplePitchSlider, samplePitchLabel, samplePitchValueInput,
                               effectsKnobsLeft, modalKnobCentreY);
    placeKnobWithValueAndLabel(sampleFormantSlider, sampleFormantLabel, sampleFormantValueInput,
                               effectsKnobsLeft + effectsKnobStep, modalKnobCentreY);
    placeKnobWithValueAndLabel(sampleMonoSlider, sampleMonoLabel, sampleMonoValueInput,
                               effectsKnobsLeft + 2 * effectsKnobStep, modalKnobCentreY);
    placeKnobWithValueAndLabel(samplePunchSlider, samplePunchLabel, samplePunchValueInput,
                               effectsKnobsLeft + 3 * effectsKnobStep, modalKnobCentreY);

    constexpr int sampleKnobStep = 120;
    const int sampleKnobsLeft = modalBounds.getCentreX() - (labelWidth + sampleKnobStep) / 2;
    placeKnobWithValueAndLabel(sampleGainSlider, sampleGainLabel, sampleGainValueInput,
                               sampleKnobsLeft, modalKnobCentreY);
    placeKnobWithValueAndLabel(samplePanSlider, samplePanLabel, samplePanValueInput,
                               sampleKnobsLeft + sampleKnobStep, modalKnobCentreY);
    const int baseWaveformWidth = juce::jmax(1, modalBounds.getWidth() / 3);
    const bool wideWaveform = processorRef.isSampleGroupWarpMarked(
        processorRef.getSelectedSampleGroupIndex());
    const int waveformWidth = wideWaveform
        ? juce::roundToInt(baseWaveformWidth * 1.6f) : baseWaveformWidth;
    const int waveformHeight = juce::jmax(1, baseWaveformWidth / 3) + 32;
    constexpr int valuesWidth = 162;
    constexpr int valuesGap = 24;
    const int waveformLeft = modalBounds.getCentreX()
        - (wideWaveform ? waveformWidth : waveformWidth + valuesGap + valuesWidth) / 2;
    const int waveformTop = modalBounds.getY() + 171;
    sampleWaveformEditor.setBounds(waveformLeft, waveformTop, waveformWidth, waveformHeight);
    const int valuesLeft = waveformLeft + waveformWidth + valuesGap;
    const int valuesTop = waveformTop + 31 + (waveformHeight - 32 - 112) / 2;
    const auto placeSampleValue = [=] (juce::Label& label, juce::Label& value, int row)
    {
        label.setBounds(valuesLeft, valuesTop + row * 28, 76, 26);
        value.setBounds(valuesLeft + 76, valuesTop + row * 28, 86, 26);
    };
    placeSampleValue(sampleStartLabel, sampleStartValue, 0);
    placeSampleValue(sampleAttackLabel, sampleAttackValueInput, 1);
    placeSampleValue(sampleEndLabel, sampleEndValue, 2);
    placeSampleValue(sampleReleaseLabel, sampleReleaseValueInput, 3);
    const int loopControlsTop = waveformTop + waveformHeight + 13;
    sampleLoopBpmLabel.setBounds(waveformLeft, loopControlsTop, 52, 27);
    sampleLoopBpmValueInput.setBounds(waveformLeft + 48, loopControlsTop, 94, 27);
    sampleTempoSyncButton.setBounds(waveformLeft + 150, loopControlsTop, 134, 27);
    sampleLoopModeButton.setBounds(waveformLeft + 294, loopControlsTop, 160, 27);
    sampleOriginalBpmLabel.setBounds(waveformLeft, loopControlsTop + 31,
                                     wideWaveform ? juce::jmax(0, waveformWidth - 236) : 250, 24);
    sampleBeatSnapLabel.setBounds(waveformLeft + waveformWidth - 228,
                                  loopControlsTop + 31, 90, 24);
    sampleBeatSnapTarget.setBounds(waveformLeft + waveformWidth - 132,
                                   loopControlsTop + 31, 126, 24);
    sampleBeatSnapButton.setBounds(waveformLeft + waveformWidth - 116,
                                   loopControlsTop + 31, 110, 24);
    constexpr int applyToAllWidth = 150;
    constexpr int effectSelectorWidth = 116;
    constexpr int applyToAllGap = 8;
    const int applyToAllLeft = modalBounds.getCentreX()
        - (applyToAllWidth + applyToAllGap + effectSelectorWidth) / 2;
    applyToAllButton.setBounds(
        applyToAllLeft, modalBounds.getY() + 346, applyToAllWidth, 28);
    applyToAllEffectSelector.setBounds(
        applyToAllLeft + applyToAllWidth + applyToAllGap,
        modalBounds.getY() + 346, effectSelectorWidth, 28);
    constexpr int equaliserHeight = 170;
    constexpr int equaliserWidth = equaliserHeight * 5 / 2;
    equaliserEditor.setBounds(modalBounds.getCentreX() - equaliserWidth / 2,
                              modalBounds.getY() + 171, equaliserWidth, equaliserHeight);

    constexpr int closeButtonSize = 26;
    constexpr int closeButtonGap = 6;
    if (sampleEffectsCloseButton != nullptr)
        sampleEffectsCloseButton->setBounds(
            modalBounds.getRight() - closeButtonSize,
            modalBounds.getY() - closeButtonSize - closeButtonGap,
            closeButtonSize,
            closeButtonSize);


}

void PluginEditorContent::updateNativeViewBounds()
{
#if JUCE_MAC
    if (trackpadPlayView != nullptr)
        trackpadPlayView->updateNativeBounds();
#endif
}

AudioPluginAudioProcessorEditor::AudioPluginAudioProcessorEditor(AudioPluginAudioProcessor& processor)
    : juce::AudioProcessorEditor(&processor), content(processor), zoomPercent(loadEditorZoom())
{
    addAndMakeVisible(content);
    content.addMouseListener(this, false);
    setZoomPercent(zoomPercent);
}

AudioPluginAudioProcessorEditor::~AudioPluginAudioProcessorEditor()
{
    content.removeMouseListener(this);
}

void AudioPluginAudioProcessorEditor::setZoomPercent(int percent)
{
    zoomPercent = percent;
    setSize((editorWidth * percent + 50) / 100, (editorHeight * percent + 50) / 100);
}

void AudioPluginAudioProcessorEditor::resized()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    // Some hosts constrain the window. Fit the same logical canvas inside
    // the bounds they grant, using one scale for both axes.
    const float scale = juce::jmin(zoomPercent / 100.0f,
                                   getWidth() / float(editorWidth),
                                   getHeight() / float(editorHeight));
    const float x = (getWidth() - editorWidth * scale) * 0.5f;
    const float y = (getHeight() - editorHeight * scale) * 0.5f;
    content.setTransform(juce::AffineTransform::scale(scale).translated(x, y));
    content.updateNativeViewBounds();
}

void AudioPluginAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(editorBackground);
}

void AudioPluginAudioProcessorEditor::setScaleFactor(float scale)
{
    juce::AudioProcessorEditor::setScaleFactor(scale);
    content.updateNativeViewBounds();
}

void AudioPluginAudioProcessorEditor::visibilityChanged()
{
    content.visibilityChanged();
}

void AudioPluginAudioProcessorEditor::mouseDown(const juce::MouseEvent& event)
{
    if (!event.mods.isPopupMenu())
        return;

    juce::PopupMenu menu;
    for (const auto percent : zoomPresets)
        menu.addItem(percent, juce::String(percent) + "%", true, percent == zoomPercent);

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(content).withMousePosition(),
        [editor = juce::Component::SafePointer<AudioPluginAudioProcessorEditor>(this)] (int percent)
        {
            if (editor != nullptr && percent != 0)
            {
                saveEditorZoom(percent);
                editor->setZoomPercent(percent);
            }
        });
}
