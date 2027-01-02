#include "../../PluginEditor.h"

namespace
{
void showPresetError(juce::Component& editor, const juce::String& title, const juce::Result& result)
{
    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, title,
                                           result.getErrorMessage(), {}, &editor);
}
}

void PluginEditorContent::setupPresets()
{
    grooveHeader.setPresetName(processorRef.getPresetName());
    grooveHeader.onPresetMenu = [this]
    {
        const auto names = AudioPluginAudioProcessor::getPresetNames();
        const auto revision = processorRef.getPresetRevision();
        grooveHeader.showPresetMenu(names, processorRef.getPresetName(),
            [editor = juce::Component::SafePointer<PluginEditorContent>(this), names, revision] (int item)
            {
                if (editor == nullptr || !editor->isShowing()
                    || revision != editor->processorRef.getPresetRevision()) return;
                if (item == 1) editor->promptForPresetName();
                else if (item == 2) editor->requestPresetSwitch({});
                else if (item - 3 < names.size()) editor->requestPresetSwitch(names[item - 3]);
            });
    };
    grooveHeader.onPresetStep = [this] (int direction)
    {
        const auto names = AudioPluginAudioProcessor::getPresetNames();
        if (names.isEmpty()) return;

        const auto current = processorRef.getPresetName();
        const int selected = names.indexOf(current);
        const int next = selected < 0 ? (direction > 0 ? 0 : names.size() - 1)
                                     : (selected + direction + names.size()) % names.size();
        if (names[next] != current) requestPresetSwitch(names[next]);
    };
}

void PluginEditorContent::refreshPresetHeader()
{
    const auto revision = processorRef.getPresetRevision();
    if (revision == displayedPresetRevision) return;
    displayedPresetRevision = revision;
    grooveHeader.setPresetName(processorRef.getPresetName());
    if (grooveBrowserOpen) refreshGrooveLibrary();
}

void PluginEditorContent::requestPresetSwitch(const juce::String& name)
{
    if (isUnsavedChangesPromptOpen() || presetNamePrompt != nullptr) return;
    const auto current = processorRef.getPresetName();
    if (name.isNotEmpty() && name == current) return;
    if (!processorRef.hasUnsavedPresetChanges())
    {
        loadPreset(name);
        return;
    }

    const auto title = current.isEmpty() ? juce::String("Init preset") : current;
    const auto revision = processorRef.getPresetRevision();
    showUnsavedChangesPrompt("Unsaved Preset", "Save changes to \"" + title + "\" before switching presets?",
        [editor = juce::Component::SafePointer<PluginEditorContent>(this), name, current, revision] (bool save)
        {
            if (editor == nullptr || !editor->isShowing() || revision != editor->processorRef.getPresetRevision()) return;

            if (!save)
                editor->loadPreset(name);
            else
            {
                if (current.isEmpty())
                {
                    editor->promptForPresetName(name);
                    return;
                }
                const auto saved = editor->processorRef.savePreset(current, false);
                editor->refreshPresetHeader();
                editor->refreshGroove();
                if (saved.wasOk()) editor->loadPreset(name);
                else showPresetError(*editor, "Save preset", saved);
            }
        });
}

void PluginEditorContent::promptForPresetName(std::optional<juce::String> switchTo)
{
    if (presetNamePrompt != nullptr) return;
    const auto revision = processorRef.getPresetRevision();
    presetNamePrompt = std::make_unique<juce::AlertWindow>("Save as", "Enter a name for the preset.",
                                                         juce::MessageBoxIconType::NoIcon, this);
    presetNamePrompt->addTextEditor("name", {}, "Preset name");
    presetNamePrompt->getTextEditor("name")->setInputRestrictions(48);
    presetNamePrompt->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    presetNamePrompt->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    presetNamePrompt->enterModalState(true, juce::ModalCallbackFunction::create(
        [editor = juce::Component::SafePointer<PluginEditorContent>(this),
         prompt = juce::Component::SafePointer<juce::AlertWindow>(presetNamePrompt.get()), switchTo, revision] (int result)
        {
            if (editor == nullptr || prompt == nullptr) return;
            const auto name = prompt->getTextEditorContents("name");
            editor->presetNamePrompt.reset();
            if (result != 1 || !editor->isShowing() || revision != editor->processorRef.getPresetRevision()) return;

            const auto saved = editor->processorRef.savePreset(name, true);
            editor->refreshPresetHeader();
            editor->refreshGroove();
            if (saved.failed())
            {
                showPresetError(*editor, "Save preset", saved);
                return;
            }
            if (switchTo.has_value()) editor->loadPreset(*switchTo);
        }));
    presetNamePrompt->getTextEditor("name")->grabKeyboardFocus();
}

void PluginEditorContent::loadPreset(const juce::String& name)
{
    const auto loaded = processorRef.loadPreset(name);
    if (loaded.failed())
    {
        showPresetError(*this, "Load preset", loaded);
        return;
    }

    stopGroove();
    grooveBrowserOpen = false;
    setLivePlayGroup(-1);
    setSampleReplacementSlot(-1);
    if (sampleEffectsModalOpen) setSampleEffectsModalVisible(false);
    processorRef.cancelSampleAuditions();
    groovePanel.setPlaying(false);
    grooveBrowser.setPlaying({});
    refreshPresetHeader();
    refreshSampleMidiMap();
    refreshSampleSpecificControls();
    refreshGroove();
    updateMainPanelVisibility();
}
