#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "PluginProcessor.h"
#include "UI/SampleEqualiserEditor.h"
#include "UI/SampleGroupSelector.h"
#include "UI/GroovePanel.h"
#include "UI/SampleWaveformEditor.h"
#include "UI/NumericValueInput.h"
#include "UI/SliderKeyboard.h"
#include "UI/OnboardingModal.h"
#include "UI/ShakeGesture.h"
#include "UI/AbletonMidiBridgeClient.h"
#include "Midi/VirtualMidiClient.h"

class CustomLookAndFeel;
class NoisePanel;
#if JUCE_MAC
class TrackpadPlayView;
#endif



class ImageKnobSlider final : public juce::Slider
{
public:
    ImageKnobSlider()
    {
        setMouseCursor(juce::MouseCursor::UpDownLeftRightResizeCursor);
    }

    bool keyPressed(const juce::KeyPress& key) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;

    bool hitTest(int x, int y) override
    {
        const auto bounds = getLocalBounds().toFloat();
        const auto centre = bounds.getCentre();
        const auto radius = 0.5f * juce::jmin(bounds.getWidth(), bounds.getHeight());
        return centre.getDistanceFrom({ static_cast<float>(x), static_cast<float>(y) }) <= radius;
    }

private:
    ValueDragAxis dragAxis = ValueDragAxis::undecided;
    juce::Point<float> dragStartPosition;
};

//==============================================================================
class PluginEditorContent final : public juce::Component,
                                  public juce::FileDragAndDropTarget,
                                  private juce::MultiTimer,
                                  private juce::AudioProcessorParameter::Listener
{
public:
    explicit PluginEditorContent (AudioPluginAudioProcessor&);
    ~PluginEditorContent() override;
    void updateNativeViewBounds();

    //==============================================================================
    void paint (juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    bool isInterestedInFileDrag(const juce::StringArray&) override;
    void fileDragEnter(const juce::StringArray&, int, int) override;
    void fileDragExit(const juce::StringArray&) override;
    void filesDropped(const juce::StringArray&, int, int) override;
    void visibilityChanged() override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;
    void mouseDown(const juce::MouseEvent& event) override;
    // juce::Slider bitDepthSlider;
    // juce::Slider sampleRateSlider;
    ImageKnobSlider rzhavSlider;
    ImageKnobSlider sustainSlider;
    ImageKnobSlider transientFadeSlider;
    ImageKnobSlider ottSlider;
    ImageKnobSlider sampleGainSlider;
    ImageKnobSlider samplePunchSlider;
    ImageKnobSlider samplePitchSlider;
    ImageKnobSlider sampleFormantSlider;
    ImageKnobSlider sampleMonoSlider;
    ImageKnobSlider samplePanSlider;
    KeyboardStepSlider sampleAttackSlider;
    KeyboardStepSlider sampleReleaseSlider;
    KeyboardStepSlider sampleStartMsSlider;
    KeyboardStepSlider sampleEndMsSlider;
    KeyboardStepSlider sampleLoopBpmSlider;
    NumericValueInput sampleGainValueInput {
        sampleGainSlider, "Gain value", NumericValueInput::Validation::signedDecimal, " dB"
    };
    NumericValueInput samplePunchValueInput {
        samplePunchSlider, "Punch value", NumericValueInput::Validation::percentage, "%"
    };
    NumericValueInput samplePitchValueInput {
        samplePitchSlider, "Pitch value", NumericValueInput::Validation::signedDecimal, " st"
    };
    NumericValueInput sampleFormantValueInput {
        sampleFormantSlider, "Formant value", NumericValueInput::Validation::signedDecimal, " st"
    };
    NumericValueInput sampleMonoValueInput {
        sampleMonoSlider, "Mono value", NumericValueInput::Validation::percentage, "%"
    };
    NumericValueInput samplePanValueInput {
        samplePanSlider, "Panorama value", NumericValueInput::Validation::panorama
    };
    NumericValueInput sampleAttackValueInput {
        sampleAttackSlider, "Sample attack value", NumericValueInput::Validation::signedDecimal, " ms"
    };
    NumericValueInput sampleReleaseValueInput {
        sampleReleaseSlider, "Sample release value", NumericValueInput::Validation::signedDecimal, " ms"
    };
    NumericValueInput sampleStartValue {
        sampleStartMsSlider, "Sample start value", NumericValueInput::Validation::signedDecimal, " ms"
    };
    NumericValueInput sampleEndValue {
        sampleEndMsSlider, "Sample end value", NumericValueInput::Validation::signedDecimal, " ms"
    };
    NumericValueInput sampleLoopBpmValueInput {
        sampleLoopBpmSlider, "Sample target BPM", NumericValueInput::Validation::signedDecimal, " BPM"
    };
    juce::Label sampleLoopBpmLabel;
    juce::Label sampleOriginalBpmLabel;
    juce::TextButton sampleTempoSyncButton { "TEMPO SYNC" };
    juce::TextButton sampleLoopModeButton { "PRESERVE PITCH" };
    juce::Label rzhavLabel;
    juce::Label sustainLabel;
    juce::Label transientFadeLabel;
    juce::Label ottLabel;
    juce::Label sampleGainLabel;
    juce::Label samplePunchLabel;
    juce::Label samplePitchLabel;
    juce::Label sampleFormantLabel;
    juce::Label sampleMonoLabel;
    juce::Label samplePanLabel;
    juce::Label sampleAttackLabel;
    juce::Label sampleReleaseLabel;
    juce::Label sampleStartLabel;
    juce::Label sampleEndLabel;
    juce::Label sampleBeatSnapLabel;
    juce::ComboBox sampleBeatSnapTarget;
    juce::TextButton sampleBeatSnapButton { "BEAT SNAP" };
    juce::TextButton applyToAllButton { "APPLY TO ALL" };
    juce::ComboBox applyToAllEffectSelector;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> rzhavAttachment;

    // std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> bitDepthAttachment;
    // std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sampleRateAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sustainAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> transientFadeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> ottAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sampleGainAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> samplePunchAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> samplePitchAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sampleFormantAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sampleMonoAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> samplePanAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sampleAttackAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sampleReleaseAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sampleLoopBpmAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> sampleLoopModeAttachment;

private:
    struct SampleSpecificSliderBinding
    {
        juce::Slider* slider = nullptr;
        juce::String parameterId;
        juce::Label* label = nullptr;
    };

    struct SampleSpecificEditBinding
    {
        juce::RangedAudioParameter* parameter = nullptr;
        bool gestureInProgress = false;
        float lastGestureValue = 0.0f;
    };

    void bindSliderToParameter(juce::Slider& slider,
                               const juce::String& parameterId,
                               std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& attachment,
                               juce::Label* label = nullptr);
    void refreshSampleSpecificControls();
    void updateSampleTrimInputs();
    void commitSampleTrimInput(juce::Slider&, const char* parameterId);
    juce::RangedAudioParameter* getSelectedApplyToAllParameter() const;
    void selectApplyToAllEffect(juce::RangedAudioParameter& parameter);
    void refreshApplyToAllButton();
    void setSampleEffectsModalVisible(bool shouldBeVisible);
    void updateSampleEditorTabVisibility();
    void updateShakeMode(bool pollMidi = false);
    void resetShakeMidiInputCheck() noexcept;
    void watchShakeMidiInput(int note);
    void checkShakeMidiInput();
    void showShakeMidiInputWarning();
    void handleShakeMouseMove(const juce::MouseEvent&);
    bool isOverLooseControl(juce::Point<float> position) const noexcept;
    void handleTouchpadHit(int velocity, std::optional<juce::Point<float>> touch, double pressedMs);
    bool triggerLiveHit(int velocity, size_t noteIndex);
    void startRecordedMidiDrag();
    void insertRecordedMidi();
    void openNoiseFileChooser();
    void parameterValueChanged(int parameterIndex, float newValue) override;
    void parameterGestureChanged(int parameterIndex, bool gestureIsStarting) override;
    float getParameterDefaultValue(const juce::String& parameterId) const;
    void timerCallback(int timerId) override;
    void scheduleShakeFallback(double nowMs);
    bool hasPreviousShakeDownStarted() const noexcept;
    bool acceptShakeHit(const ShakeGesture::Hit&);

    // This reference is provided as a quick way for your editor to
    // access the processor object that created it.
    AudioPluginAudioProcessor& processorRef;
    const bool abletonMidiInsertSupported;
    AbletonMidiBridgeClient abletonMidiBridge;
    juce::TextButton midiInsertButton { "ADD MIDI" };
    double midiInsertFeedbackUntilMs = 0.0;
    std::unique_ptr<juce::Component> sampleEffectsModalSurface;
    std::unique_ptr<juce::Button> sampleEffectsCloseButton;
    juce::TextButton effectsTabButton { "EFFECTS" };
    juce::TextButton sampleTabButton { "SAMPLE" };
    struct ShakeButton final : juce::TextButton
    {
        ShakeButton() : juce::TextButton("SHAKE") {}
        void mouseDown(const juce::MouseEvent& event) override
        {
            if (event.mods.isPopupMenu())
                return;
            juce::TextButton::mouseDown(event);
        }
    } shakeButton;
    juce::TextButton trackMidiButton { "TRACK MIDI" };
    ImageKnobSlider shakeLooseSlider;
    juce::Label shakeLooseLabel;
    NumericValueInput shakeLooseValueInput { shakeLooseSlider, "Loose",
                                              NumericValueInput::Validation::signedDecimal, "%" };
    juce::TextButton inputControlButton { "AUDIO TRIGGER" };
    juce::TextButton inputRoutingButton { "Input routing" };
    PluginUI::OnboardingModal onboardingModal;
    VirtualMidiClient virtualMidi;
    struct ShakeMidiInputCheck
    {
        void watch(uint32_t inputGeneration, double nowMs) noexcept
        {
            // A newer stroke must not postpone an unanswered check.
            if (deadlineMs <= 0.0 || inputGeneration != generation)
                *this = { inputGeneration, nowMs + 1000.0 };
        }

        bool timedOut(uint32_t inputGeneration, double nowMs) noexcept
        {
            if (inputGeneration != generation)
                deadlineMs = 0.0;
            return deadlineMs > 0.0 && nowMs >= deadlineMs;
        }

        uint32_t generation = 0;
        double deadlineMs = 0.0;
    };
    class InputControlMidiWorker final : private juce::Thread
    {
    public:
        explicit InputControlMidiWorker(AudioPluginAudioProcessor&);
        ~InputControlMidiWorker() override;
        void setActive(bool);
        struct Notices { bool launchHelper; bool missingInput; };
        Notices takeNotices();

    private:
        void run() override;

        AudioPluginAudioProcessor& processor;
        std::atomic<bool> active { false };
        juce::CriticalSection noticeLock;
        AudioPluginAudioProcessor::InputControlMidiTarget launchTarget, warningTarget;
    } inputControlMidi;
    struct MidiDragButton final : juce::TextButton
    {
        MidiDragButton() : juce::TextButton("DRAG MIDI") {}
        void mouseDown(const juce::MouseEvent& event) override
        {
            dragStarted = false;
            juce::TextButton::mouseDown(event);
        }
        void mouseDrag(const juce::MouseEvent& event) override
        {
            juce::TextButton::mouseDrag(event);
            if (!dragStarted && isEnabled() && event.getDistanceFromDragStart() >= 4 && onDrag)
            {
                dragStarted = true;
                onDrag();
            }
        }
        std::function<void()> onDrag;
        bool dragStarted = false;
    } midiDragButton;
    struct ShakeMouseListener final : juce::MouseListener
    {
        explicit ShakeMouseListener(PluginEditorContent& editor) : owner(editor) {}
        void mouseMove(const juce::MouseEvent& event) override { owner.handleShakeMouseMove(event); }
        void mouseDown(const juce::MouseEvent& event) override
        {
            if (event.eventComponent == &owner.onboardingModal)
                return;
            owner.shakeGesture.rebase();
            if (owner.livePlayGroup < 0 || owner.livePlaySurface == nullptr)
                return;
            const auto position = event.getEventRelativeTo(&owner).position;
            if (owner.isOverLooseControl(position))
                return;
            if (owner.livePlaySurface->getBounds().toFloat().contains(position)
                && event.mods.isLeftButtonDown()
                && !owner.trackMidiButton.getBounds().toFloat().contains(position)
                && !owner.isInputControlOpen()
                && (!owner.inputControlButton.isVisible()
                    || !owner.inputControlButton.getBounds().toFloat().contains(position)))
            {
                if (owner.isTouchpadPlayOpen())
                {
                    owner.handleTouchpadHit(100, std::nullopt, juce::Time::getMillisecondCounterHiRes());
                    return;
                }
                owner.shakeButton.setToggleState(!owner.shakeButton.getToggleState(),
                                                 juce::dontSendNotification);
                owner.updateShakeMode();
            }
        }
        void mouseDrag(const juce::MouseEvent&) override { owner.shakeGesture.rebase(); }
        void mouseExit(const juce::MouseEvent& event) override
        {
            const auto position = event.getEventRelativeTo(&owner).position;
            if (!owner.getLocalBounds().toFloat().contains(position)
                || (owner.livePlayGroup >= 0 && owner.livePlaySurface != nullptr
                    && !owner.livePlaySurface->getBounds().toFloat().contains(position)))
                owner.shakeGesture.rebase();
        }
        PluginEditorContent& owner;
    } shakeMouseListener { *this };
    ShakeGesture shakeGesture;
    uint32_t observedShakeResetGeneration = 0;
    uint32_t downPlaybackGenerationBeforeSend = 0;
    int liveMidiGroup = -1;
    int liveMidiInput = -1;
    std::array<int, 3> liveMidiNotes { -1, -1, -1 };
    bool shakeSessionActive = false;
    bool virtualMidiWasReady = false;
    bool liveMidiListening = false;
    bool liveMidiUsesInputControl = false;
    double nextTouchpadHitMs = 0.0;
    std::array<ShakeMidiInputCheck, 128> shakeMidiInputChecks {};
    bool shakeMidiInputMonitoring = false;
    bool shakeMidiInputWarningShown = false;
    GrooveHeader grooveHeader;
    GroovePanel groovePanel;
    GrooveBrowser grooveBrowser;
    bool grooveBrowserOpen = false;
    bool grooveFollowsProjectBpm = true;
    void refreshGroove();
    void updateGrooveClock();
    int grooveNumerator = 4, grooveDenominator = 4, grooveBars = 2;
    void refreshGrooveLibrary();
    void stopGroove();
    void toggleGroove(const GroovePattern&, bool current);
    std::vector<GroovePattern> libraryGrooves;
    juce::String auditionedGroove;
    bool auditioningCurrent = false;
    uint64_t auditionRequest = 0;
    uint64_t displayedGrooveRevision = 0;
    SampleGroupSelector sampleGrid;
    SampleReplacementPicker sampleReplacementPicker;
    std::vector<PercussionSampleLibrary::MappedSampleGroup> mappedSampleGroups;
    uint32_t displayedSampleMapRevision = 0;
    int sampleReplacementSlot = -1;
    int sampleEffectsGroup = -1;
    void setSampleReplacementSlot(int slot);
    void refreshSampleMidiMap();
    void refreshSamplePickerActivity();
    int livePlayGroup = -1;
    std::unique_ptr<juce::Component> livePlaySurface, livePlayCloseButton;
#if JUCE_MAC
    std::unique_ptr<TrackpadPlayView> trackpadPlayView;
#endif
    juce::Label livePlayInstruction;
    struct ShakeStartButton final : juce::TextButton
    {
        ShakeStartButton() : juce::TextButton("CLICK TO START") {}
        void paintButton(juce::Graphics& g, bool, bool) override
        {
            g.setColour(juce::Colours::black);
            g.setFont(juce::Font(juce::FontOptions(22.0f)));
            g.drawText(getButtonText(), getLocalBounds(), juce::Justification::centred);
        }
    } shakeAreaStartButton;
    void setLivePlayGroup(int group);
    bool isNonDirectionalLivePlayOpen() const noexcept;
    bool isInputControlOpen() const noexcept;
    bool isTouchpadPlayOpen() const noexcept;
    void updateMainPanelVisibility();
    void selectSampleGroupForEditing(int groupIndex);
    SampleEqualiserEditor equaliserEditor;
    SampleWaveformEditor sampleWaveformEditor;
    std::unique_ptr<CustomLookAndFeel> customLNF;
    std::unique_ptr<NoisePanel> noisePanel;
    std::unique_ptr<juce::FileChooser> noiseFileChooser;
    std::vector<SampleSpecificSliderBinding> sampleSpecificSliderBindings;
    std::vector<SampleSpecificEditBinding> sampleSpecificEditBindings;
    std::vector<juce::RangedAudioParameter*> applyToAllParameters;
    // Capture at editor construction: JUCE's message-thread query takes a mutex.
    const juce::Thread::ThreadID editorThreadId { juce::Thread::getCurrentThreadId() };
    juce::RangedAudioParameter* pendingApplyToAllParameter = nullptr;
    bool ignoreSampleSpecificEdits = false;
    bool ignoreSampleTrimInputChanges = false;
    bool sampleEffectsModalOpen = false;
    bool effectsTabSelected = true;
    bool noiseFileDragActive = false;
    int displayedSampleGroupIndex = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditorContent)
};

// The host owns this window size and its DPI transform. User zoom belongs
// to the single logical-size content component inside it.
class AudioPluginAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit AudioPluginAudioProcessorEditor(AudioPluginAudioProcessor&);
    ~AudioPluginAudioProcessorEditor() override;

private:
    void resized() override;
    void paint(juce::Graphics&) override;
    void setScaleFactor(float) override;
    void visibilityChanged() override;
    void mouseDown(const juce::MouseEvent&) override;
    void setZoomPercent(int);

    PluginEditorContent content;
    int zoomPercent;
};
