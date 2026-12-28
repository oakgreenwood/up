#include "NoisePanel.h"
#include "CustomLookAndFeel.h"
#include "../Parameters/PluginParameters.h"
#include "../PluginProcessor.h"

#include <utility>

namespace
{
constexpr int uploadNoiseItemId = -1; // UI action, outside the positive source IDs.
}

NoisePanel::NoisePanel(AudioPluginAudioProcessor& processor,
                       juce::LookAndFeel& lookAndFeel,
                       juce::Component& popupParent)
    : processorRef(processor),
      noiseWaveform(processor)
{
    setInterceptsMouseClicks(false, true);

    const auto configureNoiseCaption = [this] (juce::Label& label, const char* text)
    {
        addAndMakeVisible(label);
        label.setText(text, juce::dontSendNotification);
        label.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
        label.setColour(juce::Label::textColourId, PluginUI::noiseCaptionColour);
        label.setJustificationType(juce::Justification::centredLeft);
        label.setBorderSize(juce::BorderSize<int>(0));
    };
    configureNoiseCaption(noiseSourceLabel, "SOURCE");
    configureNoiseCaption(noiseTriggerLabel, "TRIGGER");
    configureNoiseCaption(noiseGainLabel, "VOLUME");
    configureNoiseCaption(noiseModulationLabel, "PUMP");
    configureNoiseCaption(noiseFollowLabel, "FOLLOW");
    noiseFollowLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(noiseWaveform);

    addAndMakeVisible(noiseSourceSelector);
    noiseSourceSelector.setName("Noise source");
    noiseSourceSelector.setComponentID(PluginUI::noiseSourceSelectorId);
    noiseSourceSelector.setLookAndFeel(&lookAndFeel);
    displayedNoiseRevision = processorRef.getNoiseImportRevision();
    setSourceItems(processorRef.getAvailableNoiseNames());
    noiseSourceSelector.setColour(juce::ComboBox::backgroundColourId, juce::Colours::transparentBlack);
    noiseSourceSelector.setColour(juce::ComboBox::textColourId, juce::Colours::black);
    noiseSourceSelector.setColour(juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    noiseSourceSelector.setColour(juce::ComboBox::arrowColourId, juce::Colours::black);
    // Entries can be sparse while imports load/fail. Use stable item IDs,
    // rather than ComboBoxAttachment's item-count-based normalization.
    noiseSourceAttachment = std::make_unique<juce::ParameterAttachment>(
        *processorRef.parameters.getParameter(PluginParameters::noiseSourceId),
        [this] (float value)
        {
            noiseSourceSelector.setSelectedId(juce::roundToInt(value) + 1, juce::dontSendNotification);
        });
    noiseSourceSelector.onChange = [this]
    {
        const int id = noiseSourceSelector.getSelectedId();
        if (id == uploadNoiseItemId)
        {
            // Keep the current source selected, including if the picker is cancelled.
            noiseSourceAttachment->sendInitialUpdate();
            if (onUpload)
                onUpload();
        }
        else if (id > 0)
            noiseSourceAttachment->setValueAsCompleteGesture(static_cast<float>(id - 1));
    };
    noiseSourceAttachment->sendInitialUpdate();

    addAndMakeVisible(noiseGainSlider);
    noiseGainSlider.setName("Noise gain");
    noiseGainSlider.setComponentID(PluginUI::noiseGainSliderId);
    noiseGainSlider.setLookAndFeel(&lookAndFeel);
    noiseGainSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    noiseGainSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    noiseGainSlider.setDoubleClickReturnValue(true, PluginParameters::noiseGainDbSilence);
    noiseGainSlider.setPopupDisplayEnabled(true, true, &popupParent);
    noiseGainSlider.setColour(juce::Slider::thumbColourId, juce::Colours::black);
    noiseGainSlider.setColour(juce::Slider::trackColourId, juce::Colours::black);
    noiseGainSlider.setColour(juce::Slider::backgroundColourId, juce::Colour(0xffdddddd));
    noiseGainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processorRef.parameters, PluginParameters::noiseGainDbId, noiseGainSlider);
    noiseGainSlider.setTextValueSuffix(" dB");

    addAndMakeVisible(noiseTriggerSelector);
    noiseTriggerSelector.setName("Noise trigger");
    noiseTriggerSelector.setComponentID(PluginUI::noiseTriggerSelectorId);
    noiseTriggerSelector.setLookAndFeel(&lookAndFeel);
    noiseTriggerSelector.setTooltip("Samples whose audio controls the noise envelope.");
    noiseTriggerSelector.addItemList(PluginParameters::getNoiseTriggerNames(), 1);
    noiseTriggerSelector.setColour(juce::ComboBox::backgroundColourId, juce::Colours::transparentBlack);
    noiseTriggerSelector.setColour(juce::ComboBox::textColourId, juce::Colours::black);
    noiseTriggerSelector.setColour(juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    noiseTriggerSelector.setColour(juce::ComboBox::arrowColourId, juce::Colours::black);
    noiseTriggerAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processorRef.parameters, PluginParameters::noiseTriggerId, noiseTriggerSelector);

    addAndMakeVisible(noiseModulationSlider);
    noiseModulationSlider.setName("Noise pump / follow");
    noiseModulationSlider.setComponentID(PluginUI::noiseModulationSliderId);
    noiseModulationSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    noiseModulationSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    noiseModulationSlider.setLookAndFeel(&lookAndFeel);
    noiseModulationSlider.setDoubleClickReturnValue(true, 0.0);
    noiseModulationSlider.setTooltip("Left: pump. Centre: unchanged. Right: lower background noise; trigger boost reaches maximum early.");
    noiseModulationAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processorRef.parameters, PluginParameters::noiseModulationId, noiseModulationSlider);

    addAndMakeVisible(noiseReleaseSlider);
    noiseReleaseSlider.setName("Noise release");
    noiseReleaseSlider.setComponentID(PluginUI::noiseReleaseSliderId);
    noiseReleaseSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    noiseReleaseSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    noiseReleaseSlider.setLookAndFeel(&lookAndFeel);
    noiseReleaseSlider.setDoubleClickReturnValue(true, PluginParameters::noiseReleaseMsDefault);
    noiseReleaseSlider.setPopupDisplayEnabled(true, true, &popupParent);
    noiseReleaseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processorRef.parameters, PluginParameters::noiseReleaseMsId, noiseReleaseSlider);
    noiseReleaseSlider.textFromValueFunction = [] (double value) { return juce::String(value, 0) + " ms"; };
    noiseReleaseSlider.updateText();
    configureNoiseCaption(noiseReleaseLabel, "RELEASE");
}

NoisePanel::~NoisePanel()
{
    noiseSourceSelector.onChange = {};
}

void NoisePanel::setSourceItems(juce::StringArray names)
{
    displayedNoiseNames = std::move(names);
    noiseSourceSelector.clear(juce::dontSendNotification);
    noiseSourceSelector.addItem("Upload file", uploadNoiseItemId);
    for (int i = 0; i < displayedNoiseNames.size(); ++i)
        if (displayedNoiseNames[i].isNotEmpty())
            noiseSourceSelector.addItem(displayedNoiseNames[i], i + 1);
}

void NoisePanel::refreshSources()
{
    const auto revision = processorRef.getNoiseImportRevision();
    if (revision == displayedNoiseRevision)
        return;

    displayedNoiseRevision = revision;
    auto names = processorRef.getAvailableNoiseNames();
    if (names != displayedNoiseNames)
    {
        setSourceItems(std::move(names));
        noiseSourceAttachment->sendInitialUpdate();
    }
}

void NoisePanel::endWaveformDrag()
{
    noiseWaveform.endDrag();
}

void NoisePanel::visibilityChanged()
{
    if (!isShowing())
        endWaveformDrag();
}

void NoisePanel::paint(juce::Graphics& g)
{
    g.setColour(juce::Colours::black);
    g.setFont(juce::Font(juce::FontOptions(28.0f, juce::Font::bold)));
    g.drawText("NOISE RYTHM", 0, 0, getWidth(), 42, juce::Justification::centredLeft);
    g.drawRect(getLocalBounds().withTrimmedTop(48).toFloat().reduced(1.0f), 2.0f);
}

void NoisePanel::resized()
{
    constexpr int noiseLeft = 18;
    const int noiseWidth = juce::jmax(0, getWidth() - noiseLeft * 2);
    noiseSourceLabel.setBounds(noiseLeft, 52, noiseWidth, 20);
    noiseSourceSelector.setBounds(noiseLeft, 72, noiseWidth, 24);
    noiseWaveform.setBounds(noiseLeft - 6, 98, noiseWidth + 12, 40);
    noiseTriggerLabel.setBounds(noiseLeft, 140, noiseWidth, 20);
    noiseTriggerSelector.setBounds(noiseLeft, 160, noiseWidth, 24);
    constexpr int noiseSliderGap = 18;
    const int noiseHalfWidth = (noiseWidth - noiseSliderGap) / 2;
    const int releaseLeft = noiseLeft + noiseHalfWidth + noiseSliderGap;
    noiseGainLabel.setBounds(noiseLeft, 186, noiseHalfWidth, 20);
    noiseGainSlider.setBounds(noiseLeft - 8, 206, noiseHalfWidth + 16, 24);
    noiseReleaseLabel.setBounds(releaseLeft, 186, noiseHalfWidth, 20);
    noiseReleaseSlider.setBounds(releaseLeft - 8, 206, noiseHalfWidth + 16, 24);
    noiseModulationLabel.setBounds(noiseLeft, 232, noiseWidth / 2, 20);
    noiseFollowLabel.setBounds(noiseLeft + noiseWidth / 2, 232, noiseWidth / 2, 20);
    noiseModulationSlider.setBounds(noiseLeft - 8, 252, noiseWidth + 16, 24);
}
