#include "../../PluginEditor.h"
#include "../NoisePanel.h"
#include "../../Playback/BackgroundNoisePlayer.h"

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
    if (onboardingModal.isVisible() || isUnsavedChangesPromptOpen())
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

void PluginEditorContent::paintNoiseDropOverlay(juce::Graphics& g)
{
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
