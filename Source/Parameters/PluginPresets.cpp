#include "../PluginProcessor.h"
#include "PluginParameters.h"
#include <algorithm>
#include <cmath>

namespace
{
constexpr auto presetPrefix = "Preset ";
constexpr auto presetExtension = ".ulichpreset";
constexpr auto presetType = "UlichpercPreset";

juce::File presetDirectory()
{
    return GrooveSession::directory().getSiblingFile("Presets");
}

bool validPresetName(const juce::String& name)
{
    if (name.isEmpty() || name.length() > 48 || name.endsWithChar('.')
        || name.equalsIgnoreCase("Init preset") || name.equalsIgnoreCase("Init")
        || name.containsAnyOf("<>:\"/\\|?*"))
        return false;
    for (const auto character : name)
        if (character < 32) return false;
    return true;
}

juce::File presetFile(const juce::String& name)
{
    return presetDirectory().getChildFile(presetPrefix + name + presetExtension);
}

juce::ValueTree readPreset(const juce::String& name)
{
    if (validPresetName(name))
        if (auto xml = juce::parseXML(presetFile(name)); xml != nullptr && xml->hasTagName(presetType))
            return juce::ValueTree::fromXml(*xml);
    return {};
}

uint64_t hashCombine(uint64_t current, uint64_t value)
{
    return (current ^ value) * 1099511628211ull;
}

// XML recall represents scalar properties as strings. Hash their serialized values
// and ignore the insertion order of properties and keyed children.
uint64_t fingerprint(const juce::ValueTree& tree)
{
    auto result = static_cast<uint64_t>(tree.getType().toString().hashCode64());
    std::vector<uint64_t> properties;
    for (int i = 0; i < tree.getNumProperties(); ++i)
    {
        const auto key = tree.getPropertyName(i);
        const auto& value = tree.getProperty(key);
        uint64_t valueHash = 0;
        if (const auto* bytes = value.getBinaryData())
        {
            const auto* data = static_cast<const unsigned char*>(bytes->getData());
            for (size_t offset = 0; offset < bytes->getSize(); ++offset)
                valueHash = hashCombine(valueHash, data[offset]);
        }
        else
            valueHash = static_cast<uint64_t>(value.toString().hashCode64());
        properties.push_back(hashCombine(static_cast<uint64_t>(key.toString().hashCode64()), valueHash));
    }
    std::sort(properties.begin(), properties.end());
    for (const auto property : properties) result = hashCombine(result, property);

    std::vector<uint64_t> children;
    for (const auto& child : tree) children.push_back(fingerprint(child));
    std::sort(children.begin(), children.end());
    for (const auto child : children) result = hashCombine(result, child);
    return result;
}
}

juce::StringArray AudioPluginAudioProcessor::getPresetNames()
{
    juce::StringArray names;
    for (const auto& file : presetDirectory().findChildFiles(juce::File::findFiles | juce::File::ignoreHiddenFiles,
                                                            false, "*.ulichpreset"))
    {
        const auto stem = file.getFileNameWithoutExtension();
        if (!stem.startsWith(presetPrefix)) continue;
        const auto name = stem.substring(juce::String(presetPrefix).length());
        if (validPresetName(name)) names.addIfNotAlreadyThere(name, true);
    }
    names.sortNatural();
    return names;
}

juce::String AudioPluginAudioProcessor::getPresetName() const
{
    const std::lock_guard lock(stateMutex);
    return presetName;
}

uint64_t AudioPluginAudioProcessor::presetStateFingerprint(juce::ValueTree state) const
{
    const auto normaliseParameter = [this] (juce::ValueTree entry)
    {
        if (const auto* parameter = parameters.getParameter(entry.getProperty("id").toString()))
        {
            const auto value = static_cast<float>(entry.getProperty("value", 0.0f));
            if (std::isfinite(value))
            {
                // APVTS can round a physical value when it passes through the host's
                // normalised parameter. Keep that drift out of the dirty comparison.
                const auto normalised = parameter->convertTo0to1(value);
                entry.setProperty("value", juce::roundToInt(100000.0 * normalised), nullptr);
            }
        }
    };
    state.removeProperty("selectedSampleGroupIndex", nullptr);
    state.removeProperty("selectedSampleGroupNoteIndex", nullptr);
    state.removeProperty("selectedSampleGroupPitchIndex", nullptr);
    for (int i = state.getNumChildren(); --i >= 0;)
    {
        const auto child = state.getChild(i);
        if (!child.hasType("PARAM")) continue;
        const auto id = child.getProperty("id").toString();
        if (id == PluginParameters::abletonLinkId || PluginParameters::findSampleSpecificParameter(id) != nullptr)
            state.removeChild(i, nullptr);
        else
            normaliseParameter(child);
    }
    for (const auto& group : state.getChildWithName("sampleSpecific"))
        for (const auto& entry : group)
            normaliseParameter(entry);
    return fingerprint(state);
}

bool AudioPluginAudioProcessor::hasUnsavedPresetChanges()
{
    const std::lock_guard lock(stateMutex);
    return presetStateFingerprint(createPluginState()) != savedPresetFingerprint;
}

juce::Result AudioPluginAudioProcessor::savePreset(const juce::String& enteredName, bool saveAs)
{
    {
        const std::lock_guard lock(stateMutex);
        const auto name = saveAs ? enteredName.trim() : presetName;
        if (!validPresetName(name))
            return juce::Result::fail("Enter a preset name of up to 48 characters. Use a unique name without file path characters.");

        const auto directoryResult = presetDirectory().createDirectory();
        if (directoryResult.failed()) return directoryResult;
        juce::InterProcessLock fileLock("shroomnoise-ulichpercs-presets");
        if (!fileLock.enter(250)) return juce::Result::fail("The preset library is busy. Please save again.");
        juce::ScopeGuard release { [&] { fileLock.exit(); } };
        const auto file = presetFile(name);
        if (saveAs && (file.exists() || getPresetNames().contains(name, true)))
            return juce::Result::fail("A preset with this name already exists. Enter a different name.");
        if (!saveAs && (!file.existsAsFile() || presetFileRevision.isEmpty()
                       || readPreset(name).getProperty("revision").toString() != presetFileRevision))
            return juce::Result::fail("This preset changed on disk. Use Save as to keep your edits in a new preset.");

        grooves.stopRecording(groovePlayer);
        auto state = createPluginState(true);
        const auto clean = presetStateFingerprint(state.createCopy());
        const auto revision = juce::Uuid().toString();
        juce::ValueTree preset(presetType);
        preset.setProperty("revision", revision, nullptr);
        preset.appendChild(state, nullptr);
        juce::TemporaryFile temporary(file, juce::TemporaryFile::useHiddenFile);
        if (!preset.createXml()->writeTo(temporary.getFile()) || !temporary.overwriteTargetFileWithTemporary())
            return juce::Result::fail("Could not write the preset to disk.");

        grooves.rememberCurrent();
        presetName = name;
        presetFileRevision = revision;
        savedPresetFingerprint = clean;
        presetRevision.fetch_add(1, std::memory_order_release);
    }
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
    return juce::Result::ok();
}

juce::Result AudioPluginAudioProcessor::loadPreset(const juce::String& name)
{
    {
        const std::lock_guard lock(stateMutex);
        if (name.isEmpty())
        {
            restorePluginState(initPresetState.createCopy());
            presetFileRevision.clear();
            savedPresetFingerprint = initPresetFingerprint;
        }
        else
        {
            const auto preset = readPreset(name);
            auto state = preset.getChildWithName(PluginParameters::stateType);
            const auto revision = preset.getProperty("revision").toString();
            if (!state.isValid() || revision.isEmpty())
                return juce::Result::fail("Could not read the selected preset.");

            restorePluginState(state.createCopy());
            presetFileRevision = revision;
            // The loader already owns this payload. Establish the clean baseline
            // without waiting for it to decode all the imported audio again.
            const auto imports = state.getChildWithName("ImportedNoise");
            savedPresetFingerprint = presetStateFingerprint(createPluginState(false, &imports));
        }
        presetName = name;
        presetRevision.fetch_add(1, std::memory_order_release);
    }
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
    return juce::Result::ok();
}
