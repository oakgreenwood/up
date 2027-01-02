#include "../../PluginEditor.h"

#include <cmath>
#include <utility>

void PluginEditorContent::setupGrooves()
{
    addAndMakeVisible(grooveHeader);
    setupPresets();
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
    grooveHeader.onRecord = [this] { handleGrooveRecord(); };
    groovePanel.onTiming = [this](int bars, int top, int bottom)
    {
        processorRef.grooves.setTiming(bars, top, bottom, processorRef.getProjectBpm());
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
    groovePanel.onBrowse = [this] { toggleGrooveBrowser(); };
    grooveBrowser.onClose = [this]
    {
        stopGroove();
        grooveBrowserOpen = false;
        updateMainPanelVisibility();
    };
    groovePanel.onNew = [this]
    {
        confirmUnsavedGroove(false, [this]
        {
            stopGroove();
            processorRef.grooves.create(processorRef.getProjectBpm(), processorRef.grooveMeter.load());
            grooveBrowserOpen = false;
            updateMainPanelVisibility();
            refreshGroove();
        });
    };
    groovePanel.onSave = [this] { saveGroove(); };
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
                if (pattern.id != processorRef.grooves.current().id)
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
    groovePanel.onDrag = [this] (juce::Component& source) { dragGrooveMidi(source); };
}

void PluginEditorContent::handleGrooveRecord()
{
    auto& session = processorRef.grooves;
    stopGroove();
    grooveBrowserOpen = false;
    if (session.mode() == GrooveView::normal)
    {
        std::array<int, 128> slots;
        slots.fill(-1);
        for (const auto& group : mappedSampleGroups)
        {
            slots[size_t(group.midiNote)] = group.slot;
            if (group.isDirectional())
                slots[size_t(group.downMidiNote)] = slots[size_t(group.accentMidiNote)] = group.slot;
        }
        session.startRecording(processorRef.groovePlayer, processorRef.getProjectBpm(),
                               processorRef.grooveMeter.load(), slots);
    }
    else
        session.stopRecording(processorRef.groovePlayer);
    updateMainPanelVisibility();
    refreshGroove();
    updateGrooveClock();
    if (session.mode() == GrooveView::recording && isShowing())
        grabKeyboardFocus();
}

void PluginEditorContent::toggleGrooveBrowser()
{
    if (grooveBrowserOpen)
    {
        grooveBrowser.onClose();
        return;
    }

    if (processorRef.grooves.mode() == GrooveView::recording)
    {
        processorRef.grooves.stopRecording(processorRef.groovePlayer);
        refreshGroove();
        updateGrooveClock();
    }

    confirmUnsavedGroove(true, [this]
    {
        if (livePlayGroup >= 0)
            setLivePlayGroup(-1);
        if (sampleReplacementSlot >= 0)
            setSampleReplacementSlot(-1);
        stopGroove();
        grooveBrowserOpen = true;
        refreshGrooveLibrary();
        updateMainPanelVisibility();
    });
}

void PluginEditorContent::confirmUnsavedGroove(bool openingBrowser, std::function<void()> proceed)
{
    if (isUnsavedChangesPromptOpen() || presetNamePrompt != nullptr) return;

    auto& session = processorRef.grooves;
    session.drain();
    const auto revision = session.revision();
    const auto current = session.current();
    if (current.notes.empty() || !session.hasUnsavedWorkingPattern())
    {
        proceed();
        return;
    }

    const auto message = "Save changes to \"" + current.name + (openingBrowser
        ? "\" before browsing grooves? Selecting another pattern will replace the draft."
        : "\" before creating a new pattern?");
    showUnsavedChangesPrompt("Unsaved Pattern", message,
        [editor = juce::Component::SafePointer<PluginEditorContent>(this),
         onProceed = std::move(proceed), revision](bool save)
        {
            if (editor == nullptr || !editor->isShowing() || revision != editor->processorRef.grooves.revision()) return;

            if (!save || editor->saveGroove()) onProceed();
        });
}

bool PluginEditorContent::saveGroove()
{
    const auto result = processorRef.grooves.save(processorRef.getProjectBpm());
    if (result.failed())
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "Save groove", result.getErrorMessage());
    refreshGroove();
    if (grooveBrowserOpen) refreshGrooveLibrary();
    return result.wasOk();
}

void PluginEditorContent::dragGrooveMidi(juce::Component& source)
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
}

void PluginEditorContent::pollGroove()
{
    // A host can hide an ancestor without notifying the editor directly.
    if (!isShowing())
    {
        stopGrooveTransport();
        return;
    }

    // A host can receive the key release if focus leaves the plugin.
    if (grooveStopKeyHeld && !juce::KeyPress::isKeyCurrentlyDown(juce::KeyPress::spaceKey))
        grooveStopKeyHeld = false;
    refreshGroove();
    updateGrooveClock();
    if (processorRef.isPlaybackBypassed()
        || (auditionRequest && !processorRef.groovePlayer.isRequested(auditionRequest))) stopGroove();
}

void PluginEditorContent::refreshGroove()
{
    const auto revision = processorRef.grooves.revision();
    const int projectMeter = processorRef.grooveMeter.load();
    const bool grooveChanged = revision != displayedGrooveRevision;
    if (!grooveChanged && (displayedEmptyGrooveMeter == 0 || displayedEmptyGrooveMeter == projectMeter)) return;
    displayedGrooveRevision = revision;
    const auto current = processorRef.grooves.current();
    displayedEmptyGrooveMeter = current.isUnselected() ? projectMeter : 0;
    grooveFollowsProjectBpm = current.followsProjectBpm;
    grooveHeader.setBpm(grooveFollowsProjectBpm ? processorRef.getProjectBpm() : current.bpm);
    grooveNumerator = current.numerator;
    grooveDenominator = current.denominator;
    grooveLoopLength = current.loopLength();
    groovePanel.setMode(processorRef.grooves.mode());
    groovePanel.display(current, mappedSampleGroups, projectMeter);
    if (grooveChanged && auditioningCurrent && processorRef.groovePlayer.isRequested(auditionRequest))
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
        groovePanel.setPosition(beat < 0 ? -1 : std::fmod(beat, grooveLoopLength) / grooveLoopLength);
        tick = std::fmod(juce::jmax(0.0, (beat + bar) * grooveDenominator / 4.0), 2.0);
    }
    else
    {
        const auto phase = processorRef.groovePlayer.auditionPosition(auditionRequest);
        groovePanel.setPosition(auditioningCurrent ? phase : -1);
        grooveBrowser.setPosition(auditioningCurrent ? -1 : phase);
    }
    if (grooveFollowsProjectBpm)
        grooveHeader.setBpm(processorRef.getProjectBpm());
    grooveHeader.update(mode, tick, processorRef.getMetronomeClickGeneration());
}

void PluginEditorContent::refreshGrooveLibrary()
{
    libraryGrooves = processorRef.grooves.presetPatterns();
    std::sort(libraryGrooves.begin(), libraryGrooves.end(), [] (const auto& a, const auto& b)
    { return a.name.compareNatural(b.name) < 0; });
    std::vector<GrooveBrowser::Row> rows;
    for (const auto& groove : libraryGrooves)
        if (!groove.notes.empty())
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

void PluginEditorContent::stopGrooveTransport()
{
    stopGroove();
    auto& session = processorRef.grooves;
    if (session.mode() == GrooveView::recording)
        session.stopRecording(processorRef.groovePlayer);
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
    // In the current groove card, starting playback hides the Play button.
    if (isShowing() && (current || !hasKeyboardFocus(true)))
        grabKeyboardFocus();
}
