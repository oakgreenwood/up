#pragma once

#include "NoiseWaveformEditor.h"
#include "SliderKeyboard.h"

#include <cstdint>
#include <functional>
#include <memory>

class NoisePanel final : public juce::Component
{
public:
    NoisePanel(AudioPluginAudioProcessor&, juce::LookAndFeel&, juce::Component& popupParent);
    ~NoisePanel() override;

    void refreshSources();
    void endWaveformDrag();
    std::function<void()> onUpload;

private:
    void paint(juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void setSourceItems(juce::StringArray names);

    AudioPluginAudioProcessor& processorRef;
    juce::StringArray displayedNoiseNames;
    std::uint32_t displayedNoiseRevision = 0;
    juce::ComboBox noiseSourceSelector;
    juce::ComboBox noiseTriggerSelector;
    KeyboardStepSlider noiseGainSlider;
    KeyboardStepSlider noiseModulationSlider;
    KeyboardStepSlider noiseReleaseSlider;
    juce::Label noiseSourceLabel;
    juce::Label noiseTriggerLabel;
    juce::Label noiseGainLabel;
    juce::Label noiseModulationLabel;
    juce::Label noiseFollowLabel;
    juce::Label noiseReleaseLabel;
    NoiseWaveformEditor noiseWaveform;
    std::unique_ptr<juce::ParameterAttachment> noiseSourceAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> noiseTriggerAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> noiseGainAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> noiseModulationAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> noiseReleaseAttachment;
};
