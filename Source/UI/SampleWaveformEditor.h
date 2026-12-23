#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <utility>
#include <vector>
#include "../PercussionSound.h"

class AudioPluginAudioProcessor;

class SampleWaveformEditor final : public juce::Component,
                                   private juce::Timer
{
public:
    enum class BeatSnapTarget { off, transients, quarterNote, eighthNote, sixteenthNote };

    explicit SampleWaveformEditor(AudioPluginAudioProcessor&);
    ~SampleWaveformEditor() override;

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void visibilityChanged() override;
    void selectionChanged();
    void endDrag();
    void setBeatSnapTarget(BeatSnapTarget target);
    double getDurationMs() const noexcept;
    double getStartMs() const noexcept { return plots.front().start * getDurationMs(); }
    double getEndMs() const noexcept { return plots.front().end * getDurationMs(); }

private:
    struct WaveformPlot
    {
        const PercussionSound::Waveform* waveform = nullptr;
        SampleDirection direction = SampleDirection::none;
        float start = 0.0f;
        float end = 1.0f;
        float playhead = -1.0f;

        double durationMs() const noexcept;
    };

    void timerCallback() override;
    void refresh();
    juce::Rectangle<float> plotBounds(int index = 0) const;
    std::pair<float, float> envelopeHandlePositions(const WaveformPlot&,
                                                    juce::Rectangle<float>) const;
    void paintPlot(juce::Graphics&, const WaveformPlot&, juce::Rectangle<float>) const;
    double gridStepFrames() const noexcept;
    int nearestSnapFrame(double targetFrame, int otherFrame, bool movingStart) const noexcept;

    AudioPluginAudioProcessor& processor;
    juce::RangedAudioParameter* startParameter = nullptr;
    juce::RangedAudioParameter* endParameter = nullptr;
    juce::RangedAudioParameter* attackParameter = nullptr;
    juce::RangedAudioParameter* releaseParameter = nullptr;
    juce::RangedAudioParameter* draggedParameter = nullptr;
    // The first plot is the shared editing reference. Additional directions
    // show the same edits on their own source timelines.
    std::array<WaveformPlot, 3> plots {};
    int plotCount = 1;
    int displayedGroup = -1;
    float displayedAttackMs = 0.0f;
    float displayedReleaseMs = 60.0f;
    bool hideEnvelopeControls = false;
    BeatSnapTarget beatSnapTarget = BeatSnapTarget::transients;
    double originalBpm = 0.0;
    std::vector<int> transientFrames;
    float dragOffset = 0.0f;
};
