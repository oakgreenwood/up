#include "../../PluginEditor.h"
#include "../BinaryImageLoader.h"
#include "../CustomLookAndFeel.h"
#include "../InputRoutingGuide.h"
#if JUCE_MAC
#include "../TrackpadPlayView.h"
#endif

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
constexpr float touchpadCentreProportion = 0.45f;
constexpr float touchpadCentreInset = (1.0f - touchpadCentreProportion) * 0.5f;
constexpr double touchpadHitIntervalMs = 30.0;
}

void PluginEditorContent::setupLivePlayControls()
{
    configureSampleTab(shakeButton);
    configureSampleTab(trackMidiButton);
    trackMidiButton.setClickingTogglesState(true);
    trackMidiButton.setTooltip("On: send live hits through ULICHPERC MIDI and listen to the DAW input. Off: play live hits internally.");
    trackMidiButton.onClick = [this] { handleTrackMidiToggle(); };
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
    inputRoutingButton.onClick = [this] { showInputRoutingGuide(); };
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
}

void PluginEditorContent::handleTrackMidiToggle()
{
    processorRef.setVirtualMidiInput(trackMidiButton.getToggleState() ? 1 : 0);
    if (!isNonDirectionalLivePlayOpen())
        shakeButton.setToggleState(true, juce::dontSendNotification);
    updateShakeMode();
}

void PluginEditorContent::showInputRoutingGuide()
{
    const auto guide = getInputRoutingGuide(juce::PluginHostType{}, processorRef.wrapperType,
                                            processorRef.getName());
    const auto screenshot = guide.imageResource != nullptr
        ? PluginUI::BinaryImageLoader::load(guide.imageResource) : juce::Image{};
    onboardingModal.show(guide.title, guide.steps, screenshot);
}

void PluginEditorContent::tearDownLivePlay()
{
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
    if (visible && isShowing()) grabKeyboardFocus();
    resized();
    updateShakeMode();
    repaint();
}

void PluginEditorContent::ShakeMouseListener::mouseMove(const juce::MouseEvent& event)
{
    owner.handleShakeMouseMove(event);
}

void PluginEditorContent::ShakeMouseListener::mouseDown(const juce::MouseEvent& event)
{
    if (event.eventComponent == &owner.onboardingModal || owner.isUnsavedChangesPromptOpen())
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

void PluginEditorContent::ShakeMouseListener::mouseDrag(const juce::MouseEvent&)
{
    owner.shakeGesture.rebase();
}

void PluginEditorContent::ShakeMouseListener::mouseExit(const juce::MouseEvent& event)
{
    const auto position = event.getEventRelativeTo(&owner).position;
    if (!owner.getLocalBounds().toFloat().contains(position)
        || (owner.livePlayGroup >= 0 && owner.livePlaySurface != nullptr
            && !owner.livePlaySurface->getBounds().toFloat().contains(position)))
        owner.shakeGesture.rebase();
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
    if (isNonDirectionalLivePlayOpen() || isUnsavedChangesPromptOpen())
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

void PluginEditorContent::handleShakeFallbackTimer()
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
}

void PluginEditorContent::pollRecordedMidiInsertion()
{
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
}

void PluginEditorContent::paintTouchpadPitchZone(juce::Graphics& g)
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
}

void PluginEditorContent::updateNativeViewBounds()
{
#if JUCE_MAC
    if (trackpadPlayView != nullptr)
        trackpadPlayView->updateNativeBounds();
#endif
}
