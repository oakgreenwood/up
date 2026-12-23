#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters/PluginParameters.h"
#include "PercussionVoice.h"
#include "SampleLibrary/PercussionSampleLibrary.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

//==============================================================================
namespace
{
    constexpr double percussionOriginalBpm = 153.0;

    const juce::Identifier selectedSampleGroupIndexProperty { "selectedSampleGroupIndex" };
    const juce::Identifier selectedSampleGroupNoteIndexProperty { "selectedSampleGroupNoteIndex" };
    const juce::Identifier selectedSampleGroupPitchIndexProperty { "selectedSampleGroupPitchIndex" };
    const juce::Identifier looseTailPercentProperty { "looseTailPercent" };
    const juce::Identifier noiseSourceNameProperty { "noiseSourceName" };
    const juce::Identifier noiseImportedIndexProperty { "noiseImportedIndex" };
    const juce::Identifier noiseUsesImportedProperty { "noiseUsesImportedSource" };
    const juce::Identifier noiseTriggerNoteProperty { "noiseTriggerNoteIndex" };
    const juce::Identifier noiseTriggerPitchProperty { "noiseTriggerPitchIndex" };

    int findSampleGroupIndexForKey(const std::vector<PercussionSampleLibrary::SampleGroupInfo>& groups,
                                   int noteIndex,
                                   int pitchIndex) noexcept
    {
        for (int i = 0; i < static_cast<int>(groups.size()); ++i)
        {
            const auto& group = groups[(size_t) i];
            if (group.noteIndex == noteIndex && group.pitchIndex == pitchIndex)
                return i;
        }

        return -1;
    }
}

AudioPluginAudioProcessor::AudioPluginAudioProcessor()
    : AudioProcessor (BusesProperties().withInput("Input Control", juce::AudioChannelSet::mono(), false)
                                       .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, PluginParameters::stateType, PluginParameters::createParameterLayout())
{
    // Standalone opens the selected device input. AUv2 needs a matching
    // stream format on its input element even when the host leaves it unconnected.
    if (wrapperType == wrapperType_Standalone || wrapperType == wrapperType_AudioUnit)
        enableAllBuses();
    DBG("=== AudioPluginAudioProcessor constructor ===");
    for (auto& generation : incomingNoteOnGenerations)
        generation.store(0, std::memory_order_relaxed);

    rzhavParam = parameters.getRawParameterValue(PluginParameters::rzhavchinaId);
    ottAmountParam = parameters.getRawParameterValue(PluginParameters::ottAmountId);
    noiseSourceParam = parameters.getRawParameterValue(PluginParameters::noiseSourceId);
    noiseGainParam = parameters.getRawParameterValue(PluginParameters::noiseGainDbId);
    noiseModulationParam = parameters.getRawParameterValue(PluginParameters::noiseModulationId);
    noiseTriggerParam = parameters.getRawParameterValue(PluginParameters::noiseTriggerId);
    noiseReleaseParam = parameters.getRawParameterValue(PluginParameters::noiseReleaseMsId);
    noiseStartParam = parameters.getRawParameterValue(PluginParameters::noiseStartId);
    noiseEndParam = parameters.getRawParameterValue(PluginParameters::noiseEndId);
    sustainShortenParam = parameters.getRawParameterValue(PluginParameters::sustainShortenId);
    transientFadeParam = parameters.getRawParameterValue(PluginParameters::transientFadeMsId);

    sampler.clearVoices();
    addPercussionVoices();
    DBG("Added " << sampler.getNumVoices() << " sampler voices");

    PercussionSampleLibrary::loadEmbeddedSamples(sampler, percussionOriginalBpm, &sampleGroups);
    for (const auto& group : sampleGroups)
    {
        midiNoteActivity.enableSampleNote(group.midiNote);
        midiNoteActivity.enableSampleNote(group.downMidiNote);
        midiNoteActivity.enableSampleNote(group.accentMidiNote);
    }
    clampSelectedSampleGroupIndex();
    rebuildSampleSpecificCache();
    warpCachePrewarmer = std::make_unique<WarpCachePrewarmer>(
        sampler, sampleSpecificCache, warpEnabledAtomic, *hostTempo.getBpmAtomic());
    updateVoiceSharedState();
    for (const auto& parameter : PluginParameters::sampleSpecificParameters)
        parameters.addParameterListener(parameter.id, this);
    startTimerHz(60);
    DBG("=== Constructor done ===");
}

void AudioPluginAudioProcessor::addPercussionVoices()
{
    for (auto*& voice : playheadVoices)
    {
        auto* v = new PercussionVoice();
        v->setSustainParam(sustainShortenParam);
        v->setTransientFadeParam(transientFadeParam);
        v->setWarpEnabledParam(&warpEnabledAtomic);
        v->setHostBpmParam(hostTempo.getBpmAtomic());
        v->setHostBpmMovingParam(hostTempo.getMovingAtomic());
        v->setSampleSpecificCache(&sampleSpecificCache);
        v->setPlayheadSequenceCounter(&samplePlayheadSequenceCounter);
        sampler.addVoice(v);
        voice = v;
    }
}

void AudioPluginAudioProcessor::updateVoiceSharedState()
{
    for (int i = 0; i < sampler.getNumVoices(); ++i)
    {
        if (auto* v = dynamic_cast<PercussionVoice*>(sampler.getVoice(i)))
        {
            v->setSustainParam(sustainShortenParam);
            v->setTransientFadeParam(transientFadeParam);
            v->setWarpEnabledParam(&warpEnabledAtomic);
            v->setHostBpmParam(hostTempo.getBpmAtomic());
            v->setHostBpmMovingParam(hostTempo.getMovingAtomic());
            v->setSampleSpecificCache(&sampleSpecificCache);
            v->setFormantLatency(&activeFormantLatency);
            v->setPlayheadSequenceCounter(&samplePlayheadSequenceCounter);
            v->setSampleSpectrum(&sampleSpectrum);
            v->setNoiseSidechain(&noiseSidechain);
            v->setWarpCachePrewarmer(warpCachePrewarmer.get());
        }
    }
}

const std::vector<PercussionSampleLibrary::SampleGroupInfo>& AudioPluginAudioProcessor::getSampleGroups() const noexcept
{
    return sampleGroups;
}

bool AudioPluginAudioProcessor::isSampleGroupDirectional(int groupIndex) const noexcept
{
    return groupIndex >= 0 && groupIndex < static_cast<int>(sampleGroups.size())
        && sampleGroups[static_cast<size_t>(groupIndex)].hasDirectionalSamples;
}

void AudioPluginAudioProcessor::setLoosePercent(int amount)
{
    if (sampler.setLoosePercent(amount))
        updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
}

void AudioPluginAudioProcessor::setVirtualMidiInput(int input)
{
    virtualMidiInput.store(juce::jlimit(0, 1, input), std::memory_order_relaxed);
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
}

void AudioPluginAudioProcessor::setInputControlTarget(int note, bool trackMidi) noexcept
{
    // The low byte holds note + 1 (zero disables input). The route bit and
    // upper generation distinguish hits queued before a mode or target change.
    const auto route = note >= 0 && note < 128
        ? (static_cast<uint64_t>(note + 1) | (trackMidi ? inputControlTrackMidiBit : 0)) : 0;
    const auto previous = inputControlTarget.load(std::memory_order_relaxed);
    if ((previous & 0x1ff) != route)
        inputControlTarget.store((((previous >> 9) + 1) << 9) | route, std::memory_order_release);
}

AudioPluginAudioProcessor::InputControlMidiTarget AudioPluginAudioProcessor::getInputControlMidiTarget() const noexcept
{
    const auto target = inputControlTarget.load(std::memory_order_acquire);
    if ((target & inputControlTrackMidiBit) == 0 || getVirtualMidiInput() == 0 || isPlaybackBypassed())
        return {};

    return { target, inputControlResetGeneration.load(std::memory_order_relaxed), static_cast<int>(target & 0xff) - 1 };
}

const PercussionSound* AudioPluginAudioProcessor::getRepresentativeSampleSound(
    int groupIndex, SampleDirection direction) const noexcept
{
    if (groupIndex < 0 || groupIndex >= static_cast<int>(sampleGroups.size()))
        return nullptr;

    const int note = sampleGroups[(size_t) groupIndex].midiNote;
    const PercussionSound* representative = nullptr;
    int closestVelocity = 128;
    for (int i = 0; i < sampler.getNumSounds(); ++i)
        if (const auto* sound = dynamic_cast<const PercussionSound*>(sampler.getSound(i).get()))
            if (sound->getMidiRootNote() == note
                && (direction == SampleDirection::none || sound->getDirection() == direction))
            {
                // MIDI velocity 64 selects the central layer (the upper of
                // two middle layers). Prefer its first numbered variation.
                const int distance = juce::jmax(sound->getVelocityMin() - 64,
                                                64 - sound->getVelocityMax(), 0);
                if (representative == nullptr || distance < closestVelocity
                    || (distance == closestVelocity
                        && sound->getVariationIndex() < representative->getVariationIndex()))
                {
                    representative = sound;
                    closestVelocity = distance;
                }
            }

    return representative;
}

const PercussionSound::Waveform* AudioPluginAudioProcessor::getSampleWaveform(int groupIndex) const noexcept
{
    const auto* sound = getRepresentativeSampleSound(groupIndex);
    return sound != nullptr ? &sound->getWaveform() : nullptr;
}

const SampleMetadata* AudioPluginAudioProcessor::getSampleMetadata(int groupIndex) const noexcept
{
    const auto* sound = getRepresentativeSampleSound(groupIndex);
    return sound != nullptr ? sound->metadata.get() : nullptr;
}

float AudioPluginAudioProcessor::getSamplePlayheadProgress(
    int groupIndex, std::optional<SampleDirection> direction) const noexcept
{
    if (samplePlaybackBypassed.load(std::memory_order_relaxed)
        || groupIndex < 0 || groupIndex >= static_cast<int>(sampleGroups.size()))
        return -1.0f;

    const int selectedNote = sampleGroups[(size_t) groupIndex].midiNote;
    uint64_t latestSequence = 0;
    float latestProgress = -1.0f;
    for (const auto* voice : playheadVoices)
    {
        const auto snapshot = voice->getPlayheadSnapshot();
        if (snapshot.midiNote == selectedNote && (!direction || snapshot.direction == *direction)
            && snapshot.sequence >= latestSequence && snapshot.sequence != 0)
        {
            latestSequence = snapshot.sequence;
            latestProgress = snapshot.progress;
        }
    }
    return latestProgress;
}

bool AudioPluginAudioProcessor::isSampleGroupWarpEnabled(int groupIndex) const noexcept
{
    const auto* sound = getRepresentativeSampleSound(groupIndex);
    return sound != nullptr && sound->isWarpEnabled();
}

bool AudioPluginAudioProcessor::isSampleGroupWarpMarked(int groupIndex) const noexcept
{
    const auto* sound = getRepresentativeSampleSound(groupIndex);
    return sound != nullptr && sound->metadata != nullptr && sound->metadata->warp;
}

double AudioPluginAudioProcessor::getSampleGroupOriginalBpm(int groupIndex) const noexcept
{
    const auto* sound = getRepresentativeSampleSound(groupIndex);
    return sound != nullptr && sound->isWarpEnabled() ? sound->getOriginalBpm() : 0.0;
}

int AudioPluginAudioProcessor::getSelectedSampleGroupIndex() const noexcept
{
    return selectedSampleGroupIndex.load(std::memory_order_relaxed);
}

void AudioPluginAudioProcessor::setSelectedSampleGroupIndex(int groupIndex)
{
    if (sampleGroups.empty())
    {
        selectedSampleGroupIndex.store(-1, std::memory_order_relaxed);
        return;
    }

    selectedSampleGroupIndex.store(juce::jlimit(0,
                                                static_cast<int>(sampleGroups.size()) - 1,
                                                groupIndex),
                                   std::memory_order_relaxed);
    synchroniseSelectedSampleParameters();
}

float AudioPluginAudioProcessor::getMidiNoteActivityVelocity(int midiNote) const noexcept
{
    return midiNoteActivity.getVelocityForMidiNote(midiNote);
}

uint32_t AudioPluginAudioProcessor::getMidiNoteActivityGeneration(int midiNote) const noexcept
{
    return midiNoteActivity.getGenerationForMidiNote(midiNote);
}

int AudioPluginAudioProcessor::getLatestMidiNoteOnNote() const noexcept
{
    return midiNoteActivity.getLatestNoteOnMidiNote();
}

float AudioPluginAudioProcessor::getSampleSpecificParameterValue(const juce::String& parameterId,
                                                                 float fallbackValue) const
{
    const auto* definition = PluginParameters::findSampleSpecificParameter(parameterId);
    if (definition == nullptr)
        return fallbackValue;

    const int groupIndex = getSelectedSampleGroupIndex();
    if (groupIndex < 0 || groupIndex >= static_cast<int>(sampleGroups.size()))
        return fallbackValue;

    const auto& sampleGroup = sampleGroups[(size_t) groupIndex];

    // Atomics are authoritative, including automation received without an editor.
    return definition->readCache(sampleSpecificCache, sampleGroup.midiNote);
}

void AudioPluginAudioProcessor::setSampleSpecificParameterValue(const juce::String& parameterId,
                                                                float value)
{
    const auto* definition = PluginParameters::findSampleSpecificParameter(parameterId);
    if (definition == nullptr || !std::isfinite(value))
        return;

    const int groupIndex = getSelectedSampleGroupIndex();
    if (groupIndex < 0 || groupIndex >= static_cast<int>(sampleGroups.size()))
        return;

    const auto& sampleGroup = sampleGroups[(size_t) groupIndex];

    definition->writeCache(sampleSpecificCache, sampleGroup.midiNote, value);
    sampleSpecificParameters.setValue(parameterId, sampleGroup, groupIndex,
        definition->readCache(sampleSpecificCache, sampleGroup.midiNote));
}

bool AudioPluginAudioProcessor::applySampleSpecificParameterToAll(const juce::String& parameterId,
                                                                  float value)
{
    const auto* messageManager = juce::MessageManager::getInstanceWithoutCreating();
    jassert(messageManager != nullptr && messageManager->isThisTheMessageThread());
    if (messageManager == nullptr || !messageManager->isThisTheMessageThread())
        return false;

    const auto* definition = PluginParameters::findSampleSpecificParameter(parameterId);
    auto* parameter = parameters.getParameter(parameterId);
    if (definition == nullptr || !definition->includeInApplyToAll || parameter == nullptr
        || sampleGroups.empty() || !std::isfinite(value))
        return false;

    // Snapshot every member before publication: multi-parameter effects copy
    // the complete selected curve through the same registry as scalar effects.
    const auto belongsToSelectedEffect = [definition] (const auto& member) noexcept
    {
        if (std::strcmp(member.id, definition->id) == 0)
            return true;
        return definition->effectId != nullptr && member.effectId != nullptr
            && std::strcmp(member.effectId, definition->effectId) == 0;
    };
    std::array<float, PluginParameters::sampleSpecificParameters.size()> values {};
    for (size_t i = 0; i < PluginParameters::sampleSpecificParameters.size(); ++i)
    {
        const auto& member = PluginParameters::sampleSpecificParameters[i];
        if (!belongsToSelectedEffect(member))
            continue;
        if (auto* memberParameter = parameters.getParameter(member.id))
        {
            const float source = std::strcmp(member.id, definition->id) == 0 ? value
                : getSampleSpecificParameterValue(member.id,
                    memberParameter->convertFrom0to1(memberParameter->getDefaultValue()));
            values[i] = memberParameter->convertFrom0to1(memberParameter->convertTo0to1(source));
        }
    }
    for (size_t i = 0; i < PluginParameters::sampleSpecificParameters.size(); ++i)
    {
        const auto& member = PluginParameters::sampleSpecificParameters[i];
        if (!belongsToSelectedEffect(member))
            continue;
        for (int groupIndex = 0; groupIndex < static_cast<int>(sampleGroups.size()); ++groupIndex)
        {
            const auto& group = sampleGroups[(size_t) groupIndex];
            member.writeCache(sampleSpecificCache, group.midiNote, values[i]);
            sampleSpecificParameters.setValue(member.id, group, groupIndex,
                member.readCache(sampleSpecificCache, group.midiNote));
        }
        if (auto* memberParameter = parameters.getParameter(member.id))
        {
            const float normalisedValue = memberParameter->convertTo0to1(values[i]);
            if (memberParameter->getValue() != normalisedValue)
            {
                memberParameter->beginChangeGesture();
                memberParameter->setValueNotifyingHost(normalisedValue);
                memberParameter->endChangeGesture();
            }
        }
    }
    // The selected parameters may already match, but other groups changed.
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(true));
    return true;
}

void AudioPluginAudioProcessor::parameterChanged(const juce::String& parameterId, float value)
{
    // The host may call on audio: fixed lookups and atomic stores only. State-tree
    // updates happen in UI helpers or at save time, never in this callback.
    const int groupIndex = getSelectedSampleGroupIndex();
    if (groupIndex < 0 || groupIndex >= static_cast<int>(sampleGroups.size()) || !std::isfinite(value))
        return;

    if (const auto* definition = PluginParameters::findSampleSpecificParameter(parameterId))
        definition->writeCache(sampleSpecificCache, sampleGroups[(size_t) groupIndex].midiNote, value);
}

void AudioPluginAudioProcessor::synchroniseSelectedSampleParameters()
{
    for (const auto& definition : PluginParameters::sampleSpecificParameters)
        if (auto* parameter = parameters.getParameter(definition.id))
            parameter->setValueNotifyingHost(parameter->convertTo0to1(getSampleSpecificParameterValue(
                definition.id, parameter->convertFrom0to1(parameter->getDefaultValue()))));
}

void AudioPluginAudioProcessor::clampSelectedSampleGroupIndex() noexcept
{
    const int index = sampleGroups.empty() ? -1
        : juce::jlimit(0, (int) sampleGroups.size() - 1, getSelectedSampleGroupIndex());
    selectedSampleGroupIndex.store(index, std::memory_order_relaxed);
}

void AudioPluginAudioProcessor::rebuildSampleSpecificCache()
{
    sampleSpecificCache.reset();

    for (int groupIndex = 0; groupIndex < static_cast<int>(sampleGroups.size()); ++groupIndex)
    {
        const auto& sampleGroup = sampleGroups[(size_t) groupIndex];
        if (const auto* waveform = getSampleWaveform(groupIndex))
            if (std::isfinite(waveform->sampleRate) && waveform->sampleRate > 0.0)
            {
                const double duration = waveform->samples / waveform->sampleRate;
                if (std::isfinite(duration) && duration <= std::numeric_limits<float>::max())
                    sampleSpecificCache.setTrimReferenceDurationForMidiNote(
                        sampleGroup.midiNote, static_cast<float>(duration));
            }
        for (const auto& definition : PluginParameters::sampleSpecificParameters)
            if (auto* parameter = parameters.getParameter(definition.id))
                definition.writeCache(sampleSpecificCache, sampleGroup.midiNote,
                    sampleSpecificParameters.getValue(definition.id, sampleGroup, groupIndex,
                        parameter->convertFrom0to1(parameter->getDefaultValue())));
    }
}

void AudioPluginAudioProcessor::storeSampleSpecificCache()
{
    for (int i = 0; i < (int) sampleGroups.size(); ++i)
    {
        const auto& group = sampleGroups[(size_t) i];
        for (const auto& definition : PluginParameters::sampleSpecificParameters)
            sampleSpecificParameters.setValue(definition.id, group, i,
                definition.readCache(sampleSpecificCache, group.midiNote));
    }
}

AudioPluginAudioProcessor::~AudioPluginAudioProcessor()
{
    if (const auto* manager = juce::MessageManager::getInstanceWithoutCreating();
        manager != nullptr && !manager->isThisTheMessageThread())
    {
        // stopTimer alone can leave a message callback in flight during
        // background-thread destruction. Wait only during stopped teardown.
        const juce::MessageManagerLock lock;
        stopTimer();
    }
    else
        stopTimer();
    for (const auto& parameter : PluginParameters::sampleSpecificParameters)
        parameters.removeParameterListener(parameter.id, this);
    suspendProcessing(true);
    sampler.allNotesOff(1, false);
    sampler.clearLayerMappings();
    sampler.clearVoices();
    warpCachePrewarmer.reset(); // Join the worker before freeing immutable source sounds.
    sampler.clearSounds();
}

//==============================================================================

void AudioPluginAudioProcessor::refreshFormantBypassTarget() noexcept
{
    const auto revision = sampleSpecificCache.getFormantBypassRevision();
    if (revision == observedFormantBypassRevision)
        return;

    observedFormantBypassRevision = revision;
    formantRequired = std::any_of(sampleGroups.begin(), sampleGroups.end(), [this] (const auto& group)
    {
        return sampleSpecificCache.getFormantRatioForMidiNote(group.midiNote) != 1.0f;
    });
}

void AudioPluginAudioProcessor::reportFormantLatency()
{
    // The host can prepare on a different thread from the timer. Serialize
    // JUCE's latency setter without waiting for a host callback to finish.
    if (reportingFormantLatency.test_and_set(std::memory_order_acquire))
        return;

    setLatencySamples(activeFormantLatency.load(std::memory_order_relaxed));
    reportingFormantLatency.clear(std::memory_order_release);
}

void AudioPluginAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    hostRecording.store(false, std::memory_order_relaxed);
    shakeMidiTake.finish();
    preparedFormantLatency = FormantShifter::latencySamples + PsolaFormantShifter::latencyForSampleRate(sampleRate);
    refreshFormantBypassTarget();
    activeFormantLatency.store(formantRequired ? preparedFormantLatency : 0, std::memory_order_relaxed);
    reportFormantLatency();
    sampler.setCurrentPlaybackSampleRate(sampleRate);
    sampler.resetPlaybackSequence();
    shakeMidi.prepare(sampleRate);
    padAudition.prepare(sampleRate);
    inputTrigger.prepare(sampleRate);
#if JUCE_DEBUG
    inputControlTraceFrame = 0;
#endif
    inputControlResetGeneration.fetch_add(1, std::memory_order_relaxed);
    sampleSpectrum.sampleRate.store(static_cast<float>(SampleEqualiser::validSampleRate(sampleRate)),
                                    std::memory_order_relaxed);
    rzhavProcessor.prepare(sampleRate);
    backgroundNoise.prepare(sampleRate);
    noiseSidechain.prepare(sampleRate);
    ottProcessor.prepare(sampleRate, ottAmountParam != nullptr
        ? ottAmountParam->load(std::memory_order_relaxed) : PluginParameters::ottAmountDefault);
    midiNoteActivity.reset();
    updateVoiceSharedState();

    for (int i = 0; i < sampler.getNumVoices(); ++i)
        if (auto* v = dynamic_cast<PercussionVoice*>(sampler.getVoice(i)))
            v->prepareRealtimeWarpResources(sampleRate, samplesPerBlock);
}

void AudioPluginAudioProcessor::releaseResources()
{
    hostRecording.store(false, std::memory_order_relaxed);
    shakeMidiTake.finish();
    shakeMidi.resetForPlayback();
    padAudition.resetForPlayback();
    inputTrigger.reset();
    inputControlResetGeneration.fetch_add(1, std::memory_order_relaxed);
    samplePlaybackBypassed.store(true, std::memory_order_relaxed);
    rzhavProcessor.reset();
    ottProcessor.reset();
    backgroundNoise.reset();
    noiseSidechain.reset();
}

bool AudioPluginAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono() &&
        layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    const auto input = layouts.getMainInputChannelSet();
    return input.isDisabled() || input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo();
}

#if JUCE_DEBUG
void AudioPluginAudioProcessor::traceInputControl(InputControlTraceEvent::Kind kind, int position, int note,
                                                 int velocity, int channel, bool trackMidi, float peak) noexcept
{
    const auto write = inputControlTraceFifo.write(1);
    if (write.blockSize1 == 0)
    {
        inputControlTraceDropped.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    inputControlTrace[static_cast<size_t>(write.startIndex1)] = {
        kind, inputControlTraceFrame + static_cast<uint64_t>(position), getSampleRate(),
        peak, note, velocity, channel, trackMidi
    };
}
#endif

void AudioPluginAudioProcessor::collectInputTriggers(const juce::AudioBuffer<float>& input, int channels,
                                                     uint64_t target, double nowMs) noexcept
{
    if (target != observedInputControlTarget)
    {
        inputTrigger.reset();
        observedInputControlTarget = target;
    }
    const int note = static_cast<int>(target & 0xff) - 1;
    if (note < 0)
        return;

    const bool trackMidi = (target & inputControlTrackMidiBit) != 0;
    const auto reset = inputControlResetGeneration.load(std::memory_order_relaxed);
    const auto* const* samples = input.getArrayOfReadPointers();
    const int frames = input.getNumSamples();
    int hits = 0;
    for (int frame = 0; frame < frames; ++frame)
    {
        float level = 0.0f;
        for (int channel = 0; channel < channels; ++channel)
        {
            const float sample = samples[channel][frame];
            if (std::isfinite(sample))
                level = juce::jmax(level, std::abs(sample));
        }
        const int velocity = inputTrigger.process(level);
#if JUCE_DEBUG
        if (velocity != 0)
        {
            const bool suppressed = velocity == InputTrigger::suppressedRetrigger;
            const auto kind = suppressed ? InputControlTraceEvent::Kind::suppressedRetrigger
                                         : InputControlTraceEvent::Kind::onset;
            traceInputControl(kind, frame, note, suppressed ? 0 : velocity, 0, trackMidi, inputTrigger.getPeak());
        }
#endif
        if (velocity > 0 && hits < ShakeMidiState::maxTriggersPerBlock)
        {
            if (trackMidi)
            {
                const auto write = inputControlFifo.write(1);
                write.forEach([&] (int index)
                {
                    inputControlHits[static_cast<size_t>(index)] = { target, reset, velocity, nowMs };
                });
            }
            else
                shakeMidi.addInputTrigger(frames, frame, note, velocity);
            ++hits;
        }
    }
}

void AudioPluginAudioProcessor::processBlock(juce::AudioBuffer<float>& processBuffer,
                                             juce::MidiBuffer& midiMessages)
{
    auto buffer = getBusBuffer(processBuffer, false, 0);
    samplePlaybackBypassed.store(false, std::memory_order_relaxed);
    juce::ScopedNoDenormals noDenormals;
    refreshFormantBypassTarget();
    const int requestedLatency = formantRequired ? preparedFormantLatency : 0;
    if (requestedLatency != activeFormantLatency.load(std::memory_order_relaxed) && !sampler.hasActiveVoices())
        activeFormantLatency.store(requestedLatency, std::memory_order_relaxed);
    const double nowSec = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const auto tempo = hostTempo.update(getPlayHead(), nowSec);
    if (tempo.hostPositionAvailable)
        hostRecording.store(tempo.recording, std::memory_order_relaxed);
    const bool takeStarted = shakeMidiTake.beginBlock(tempo.hostPositionAvailable, tempo.playing,
        tempo.recording, buffer.getNumSamples(), getSampleRate(), tempo.bpm, nowSec * 1000.0,
        tempo.hostPpqAvailable, tempo.ppqPosition);
    const bool shakeReset = shakeSequenceResetRequested.exchange(false, std::memory_order_acquire);
    if (tempo.transportStarted || takeStarted || shakeReset)
    {
        sampler.resetPlaybackSequence();
        shakeMidi.resetForPlayback();
    }
    const auto inputTarget = inputControlTarget.load(std::memory_order_acquire);
    const int inputChannels = getMainBusNumInputChannels();
    const bool inputControl = (inputTarget & 0xff) != 0;
    const bool detectInput = inputControl && inputChannels > 0;
#if JUCE_DEBUG
    const int inputTraceNote = static_cast<int>(inputTarget & 0xff) - 1;
    const bool inputTraceTrackMidi = (inputTarget & inputControlTrackMidiBit) != 0;
#endif
    shakeMidi.beginBlock(buffer.getNumSamples(), !inputControl && !isShakeUsingVirtualMidi(),
                         nowSec * 1000.0, detectInput && (inputTarget & inputControlTrackMidiBit) == 0);
    padAudition.beginBlock(buffer.getNumSamples(), true, nowSec * 1000.0);
    // Input and output may alias. Scan input before clearing the output bus.
    collectInputTriggers(processBuffer, inputChannels, detectInput ? inputTarget : 0, nowSec * 1000.0);
    buffer.clear();

    const bool warpEnabledNow = true;
    if (warpCachePrewarmer != nullptr
        && warpCachePrewarmer->update(warpEnabledNow, tempo.transportRunning, tempo.hostBpmAvailable))
        hostTempo.resetMotion();

    const int selectedGroup = getSelectedSampleGroupIndex();
    const int spectrumNote = selectedGroup >= 0 && selectedGroup < static_cast<int>(sampleGroups.size())
        ? sampleGroups[(size_t) selectedGroup].midiNote : -1;
    sampleSpectrum.beginBlock(buffer.getNumSamples(), spectrumNote);

    const float rawTrigger = noiseTriggerParam->load(std::memory_order_relaxed);
    const int trigger = std::isfinite(rawTrigger) ? static_cast<int>(std::round(juce::jlimit(
        0.0f, static_cast<float>(noiseTriggerGroups.size()), rawTrigger))) : 0;
    const int triggerNote = trigger > 0 ? noiseTriggerGroups[static_cast<size_t>(trigger - 1)].midiNote : -1;
    noiseSidechain.setParameters(noiseModulationParam->load(std::memory_order_relaxed),
                                PluginParameters::noiseAttackMsDefault,
                                noiseReleaseParam->load(std::memory_order_relaxed),
                                PluginParameters::noiseRiseDbDefault);
    const float source = noiseSourceParam->load(std::memory_order_relaxed);
    const float noiseGain = noiseGainParam->load(std::memory_order_relaxed);
    // Observe gesture completion before reading its final parameter targets.
    // All chunks in this host block use the same gesture/trim snapshot.
    const auto noiseTrimGesture = backgroundNoise.getTrimGestureState();
    const float noiseStart = noiseStartParam->load(std::memory_order_relaxed);
    const float noiseEnd = noiseEndParam->load(std::memory_order_relaxed);
    const float rzhavAmount = rzhavParam->load(std::memory_order_relaxed);
    const float ottAmount = ottAmountParam->load(std::memory_order_relaxed);

    // Stream events exactly once. Passing the whole MIDI buffer to JUCE for
    // each chunk would also dispatch events belonging to subsequent chunks.
    auto midi = midiMessages.cbegin();
    const auto midiEnd = midiMessages.cend();
    int shakeEvent = 0;
    int auditionEvent = 0;
    int lastMidiRenderPosition = 0;
    bool firstMidiInterval = true;
    const auto incomingPosition = [&]() noexcept
    {
        const int position = juce::jlimit(0, buffer.getNumSamples(), (*midi).samplePosition);
        // Preserve JUCE's default 32-frame event coalescing, independently of
        // our scratch-buffer boundaries. The first rendered interval is exact.
        return position - lastMidiRenderPosition < (firstMidiInterval ? 1 : 32)
            ? lastMidiRenderPosition : position;
    };
    const auto hasMidi = [&]() noexcept
    {
        return midi != midiEnd || shakeEvent < shakeMidi.size() || auditionEvent < padAudition.size();
    };
    const auto nextGeneratedEvent = [&]() noexcept -> std::pair<const ShakeMidiState::Event*, bool>
    {
        const auto* shake = shakeEvent < shakeMidi.size() ? &shakeMidi.get(shakeEvent) : nullptr;
        const auto* audition = auditionEvent < padAudition.size() ? &padAudition.get(auditionEvent) : nullptr;
        if (audition != nullptr && (shake == nullptr || audition->position < shake->position))
            return { audition, true };
        return { shake, false };
    };
    const auto eventPosition = [&]() noexcept
    {
        const int incoming = midi != midiEnd ? incomingPosition() : buffer.getNumSamples();
        const auto* generated = nextGeneratedEvent().first;
        return generated != nullptr ? juce::jmin(incoming, generated->position) : incoming;
    };
    const auto dispatch = [&]
    {
        const auto [generated, isAudition] = nextGeneratedEvent();
        if (generated != nullptr && (midi == midiEnd || generated->position <= incomingPosition()))
        {
            if (isAudition)
            {
                ++auditionEvent;
                sampler.dispatchMidi(generated->message);
                return;
            }
            ++shakeEvent;
            const auto& event = *generated;
            if (event.resetSequence)
                sampler.resetPlaybackSequence();
            const auto& message = event.message;
#if JUCE_DEBUG
            if (inputControl && message.isNoteOn() && message.getNoteNumber() == inputTraceNote)
                traceInputControl(InputControlTraceEvent::Kind::localNoteOn, event.position,
                                  inputTraceNote, message.getVelocity(), message.getChannel(), inputTraceTrackMidi);
#endif
            midiNoteActivity.handleMidiMessage(message);
            sampler.dispatchMidi(message);
            shakeMidiTake.capture(message, event.position);
            return;
        }
        const int position = incomingPosition();
        const auto metadata = *midi++;
        // Synthesiser ignores SysEx. Reject it before constructing an owning
        // MidiMessage, so long messages cannot allocate on the audio thread.
        if (metadata.numBytes > 0 && metadata.numBytes <= 3)
        {
            const auto message = metadata.getMessage();
            if (message.isNoteOn())
            {
                const int note = message.getNoteNumber();
#if JUCE_DEBUG
                if (inputControl && midiNoteActivity.isSampleNote(note))
                    traceInputControl(InputControlTraceEvent::Kind::incomingNoteOn, position,
                                      note, message.getVelocity(), message.getChannel(), inputTraceTrackMidi);
#endif
                if (note >= 0 && note < 128)
                    incomingNoteOnGenerations[static_cast<size_t>(note)].fetch_add(1, std::memory_order_relaxed);
            }
            if (message.isNoteOn() && midiNoteActivity.isSampleNote(message.getNoteNumber())
                && sampler.getGroupRootNote(message.getNoteNumber()) != spectrumNote)
                shakeMidi.resetForPlayback();
            midiNoteActivity.handleMidiMessage(message);
            sampler.dispatchMidi(message);
            if (((message.isNoteOn() || message.isNoteOff())
                    && midiNoteActivity.isSampleNote(message.getNoteNumber()))
                || message.isAllNotesOff() || message.isAllSoundOff())
                shakeMidiTake.capture(message, position);
        }
    };

    for (int start = 0; start < buffer.getNumSamples();)
    {
        const int count = juce::jmin(NoiseSidechain::capacity, buffer.getNumSamples() - start);
        const int end = start + count;
        noiseSidechain.beginBlock(start, count, triggerNote);
        int rendered = start;
        while (hasMidi() && eventPosition() < end)
        {
            const int position = eventPosition();
            sampler.renderAudioRange(buffer, rendered, position - rendered);
            rendered = juce::jmax(rendered, position);
            if (position > lastMidiRenderPosition)
            {
                firstMidiInterval = false;
                lastMidiRenderPosition = position;
            }
            dispatch();
        }
        sampler.renderAudioRange(buffer, rendered, end - rendered);
        const auto* modulation = noiseSidechain.finishBlock();
        // A non-owning view uses JUCE's inline channel-pointer storage (<=2
        // channels). It never allocates/resizes sample storage on audio.
        juce::AudioBuffer<float> chunk(buffer.getArrayOfWritePointers(),
                                       juce::jmin(2, buffer.getNumChannels()), start, count);
        rzhavProcessor.process(chunk, rzhavAmount);
        ottProcessor.process(chunk, ottAmount);
        backgroundNoise.process(chunk, source, noiseGain, modulation, noiseStart, noiseEnd, noiseTrimGesture);
        start = end;
    }
    // Preserve state updates for zero-length blocks and end-of-block events.
    while (hasMidi())
        dispatch();
    sampleSpectrum.endBlock();
    shakeMidiTake.endBlock();
    shakeMidi.writeOutput(midiMessages, wrapperType == wrapperType_VST3 || wrapperType == wrapperType_AudioUnit);
#if JUCE_DEBUG
    inputControlTraceFrame += static_cast<uint64_t>(buffer.getNumSamples());
#endif
}

//==============================================================================

void AudioPluginAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& processBuffer,
                                                    juce::MidiBuffer& midiMessages)
{
    if (auto* playHead = getPlayHead())
        if (const auto position = playHead->getPosition())
            hostRecording.store(position->getIsRecording(), std::memory_order_relaxed);
    if (!samplePlaybackBypassed.exchange(true, std::memory_order_relaxed))
    {
        shakeMidiTake.finish();
        shakeMidi.resetForPlayback();
        padAudition.resetForPlayback();
        inputTrigger.reset();
        inputControlResetGeneration.fetch_add(1, std::memory_order_relaxed);
    }
    const auto nowMs = juce::Time::getMillisecondCounterHiRes();
    shakeMidi.beginBlock(processBuffer.getNumSamples(), false, nowMs);
    padAudition.beginBlock(processBuffer.getNumSamples(), false, nowMs);
    for (int i = 0; i < padAudition.size(); ++i)
        sampler.dispatchMidi(padAudition.get(i).message);
    for (int i = 0; i < shakeMidi.size(); ++i)
    {
        midiNoteActivity.handleMidiMessage(shakeMidi.get(i).message);
        sampler.dispatchMidi(shakeMidi.get(i).message);
    }
    shakeMidi.writeOutput(midiMessages, wrapperType == wrapperType_VST3 || wrapperType == wrapperType_AudioUnit);
    // The input bus supplies trigger audio only. Keep the output silent in bypass.
    getBusBuffer(processBuffer, false, 0).clear();
#if JUCE_DEBUG
    inputControlTraceFrame += static_cast<uint64_t>(processBuffer.getNumSamples());
#endif
    sampleSpectrum.beginBlock(0, -1);
    backgroundNoise.reset();
    noiseSidechain.reset();
}

bool AudioPluginAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* AudioPluginAudioProcessor::createEditor()
{
    return new AudioPluginAudioProcessorEditor(*this);
}

//==============================================================================
// Required virtuals

const juce::String AudioPluginAudioProcessor::getName() const { return JucePlugin_Name; }
bool AudioPluginAudioProcessor::acceptsMidi() const { return true; }
bool AudioPluginAudioProcessor::producesMidi() const { return true; }
bool AudioPluginAudioProcessor::isMidiEffect() const { return false; }
double AudioPluginAudioProcessor::getTailLengthSeconds() const
{
    const float noiseGain = noiseGainParam->load(std::memory_order_relaxed);
    if (std::isfinite(noiseGain) && noiseGain > PluginParameters::noiseGainDbSilence)
        return std::numeric_limits<double>::infinity();
    const double hostRate = getSampleRate();
    const double rate = std::isfinite(hostRate) && hostRate >= 1000.0 && hostRate <= 768000.0
        ? hostRate : 44100.0;
    const double formantTail = activeFormantLatency.load(std::memory_order_relaxed) > 0
        ? (double) (FormantShifter::tailSamples + PsolaFormantShifter::tailForSampleRate(rate)) / rate : 0.0;
    return formantTail + SampleEqualiser::tailSeconds + OttProcessor::tailSeconds;
}

int AudioPluginAudioProcessor::getNumPrograms() { return 1; }
int AudioPluginAudioProcessor::getCurrentProgram() { return 0; }
void AudioPluginAudioProcessor::setCurrentProgram(int index) { juce::ignoreUnused(index); }
const juce::String AudioPluginAudioProcessor::getProgramName(int index) { juce::ignoreUnused(index); return "Default"; }
void AudioPluginAudioProcessor::changeProgramName(int index, const juce::String& newName)
{
    juce::ignoreUnused(index, newName);
}

//==============================================================================

void AudioPluginAudioProcessor::importNoiseFile(const juce::File& file)
{
    // Called by the editor. The worker owns all file access and decoding.
    const int sourceIndex = backgroundNoise.importFile(file);
    if (sourceIndex < 0)
        return;
    const auto setValue = [this] (const char* id, float value)
    {
        auto* parameter = parameters.getParameter(id);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
        parameter->endChangeGesture();
    };
    setValue(PluginParameters::noiseStartId, 0.0f);
    setValue(PluginParameters::noiseEndId, 1.0f);
    setValue(PluginParameters::noiseSourceId, static_cast<float>(sourceIndex));
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
}

void AudioPluginAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    storeSampleSpecificCache();
    auto state = parameters.copyState();
    state.setProperty("virtualMidiInput", getVirtualMidiInput(), nullptr);
    state.setProperty(looseTailPercentProperty, getLoosePercent(), nullptr);
    const auto noiseNames = BackgroundNoisePlayer::getSourceNames();
    const auto noiseState = state.getChildWithProperty("id", PluginParameters::noiseSourceId);
    const int sourceIndex = juce::jlimit(0, noiseNames.size() - 1,
        static_cast<int>(noiseState.getProperty("value", 0)));
    state.setProperty(noiseUsesImportedProperty,
        sourceIndex >= BackgroundNoisePlayer::importedSourceIndex(), nullptr);
    state.setProperty(noiseImportedIndexProperty,
        sourceIndex - BackgroundNoisePlayer::importedSourceIndex(), nullptr);
    backgroundNoise.writeImportedState(state);
    state.setProperty(noiseSourceNameProperty,
                      noiseNames[sourceIndex], nullptr);
    const auto triggerState = state.getChildWithProperty("id", PluginParameters::noiseTriggerId);
    const int triggerIndex = static_cast<int>(triggerState.getProperty("value", 0)) - 1;
    const bool validTrigger = triggerIndex >= 0 && triggerIndex < static_cast<int>(noiseTriggerGroups.size());
    state.setProperty(noiseTriggerNoteProperty, validTrigger
        ? noiseTriggerGroups[static_cast<size_t>(triggerIndex)].noteIndex : -1, nullptr);
    state.setProperty(noiseTriggerPitchProperty, validTrigger
        ? noiseTriggerGroups[static_cast<size_t>(triggerIndex)].pitchIndex : -1, nullptr);
    const int selectedIndex = getSelectedSampleGroupIndex();
    state.setProperty(selectedSampleGroupIndexProperty, selectedIndex, nullptr);

    if (selectedIndex >= 0 && selectedIndex < static_cast<int>(sampleGroups.size()))
    {
        const auto& sampleGroup = sampleGroups[(size_t) selectedIndex];
        state.setProperty(selectedSampleGroupNoteIndexProperty, sampleGroup.noteIndex, nullptr);
        state.setProperty(selectedSampleGroupPitchIndexProperty, sampleGroup.pitchIndex, nullptr);
    }

    sampleSpecificParameters.writeToPluginState(state);

    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void AudioPluginAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
    {
        if (xml->hasTagName(parameters.state.getType()))
        {
            auto restoredState = juce::ValueTree::fromXml(*xml);
            if (!restoredState.getChildWithProperty("id", PluginParameters::abletonLinkId).isValid())
            {
                juce::ValueTree linkState("PARAM");
                linkState.setProperty("id", PluginParameters::abletonLinkId, nullptr);
                linkState.setProperty("value", 0, nullptr);
                restoredState.appendChild(linkState, nullptr);
            }
            // APVTS retains the current value for absent parameters. Old
            // projects must instead restore the new global effect as bypassed.
            if (!restoredState.getChildWithProperty("id", PluginParameters::ottAmountId).isValid())
            {
                juce::ValueTree ottState("PARAM");
                ottState.setProperty("id", PluginParameters::ottAmountId, nullptr);
                ottState.setProperty("value", PluginParameters::ottAmountDefault, nullptr);
                restoredState.appendChild(ottState, nullptr);
            }
            if (!restoredState.getChildWithProperty("id", PluginParameters::transientFadeMsId).isValid())
            {
                juce::ValueTree fadeState("PARAM");
                fadeState.setProperty("id", PluginParameters::transientFadeMsId, nullptr);
                fadeState.setProperty("value", PluginParameters::transientFadeMsDefault, nullptr);
                restoredState.appendChild(fadeState, nullptr);
            }
            // Old projects must load silent even into a previously used instance.
            const std::pair<const char*, float> noiseDefaults[] {
                { PluginParameters::noiseSourceId, 0.0f },
                { PluginParameters::noiseGainDbId, PluginParameters::noiseGainDbSilence },
                { PluginParameters::noiseModulationId, 0.0f },
                { PluginParameters::noiseTriggerId, 0.0f },
                { PluginParameters::noiseAttackMsId, PluginParameters::noiseAttackMsDefault },
                { PluginParameters::noiseReleaseMsId, PluginParameters::noiseReleaseMsDefault },
                { PluginParameters::noiseStartId, 0.0f },
                { PluginParameters::noiseEndId, 1.0f },
                { PluginParameters::noiseRiseDbId, PluginParameters::noiseRiseDbDefault }
            };
            for (const auto& [id, defaultValue] : noiseDefaults)
            {
                if (!restoredState.getChildWithProperty("id", id).isValid())
                {
                    juce::ValueTree noiseState("PARAM");
                    noiseState.setProperty("id", id, nullptr);
                    noiseState.setProperty("value", defaultValue, nullptr);
                    restoredState.appendChild(noiseState, nullptr);
                }
            }
            // Preserve source identity when files added in a later build reorder choices.
            if (restoredState.hasProperty(noiseSourceNameProperty))
            {
                const int noiseIndex = static_cast<bool>(restoredState.getProperty(noiseUsesImportedProperty, false))
                    ? BackgroundNoisePlayer::importedSourceIndex() + juce::jlimit(0,
                        BackgroundNoisePlayer::maximumCustomSources - 1,
                        static_cast<int>(restoredState.getProperty(noiseImportedIndexProperty, 0)))
                    : BackgroundNoisePlayer::getSourceNames().indexOf(
                        restoredState.getProperty(noiseSourceNameProperty).toString());
                auto sourceState = restoredState.getChildWithProperty("id", PluginParameters::noiseSourceId);
                sourceState.setProperty("value", juce::jmax(0, noiseIndex), nullptr);
                if (noiseIndex < 0)
                {
                    auto gainState = restoredState.getChildWithProperty("id", PluginParameters::noiseGainDbId);
                    gainState.setProperty("value", PluginParameters::noiseGainDbSilence, nullptr);
                }
            }
            if (restoredState.hasProperty(noiseTriggerNoteProperty))
            {
                const int note = static_cast<int>(restoredState.getProperty(noiseTriggerNoteProperty, -1));
                const int index = findSampleGroupIndexForKey(noiseTriggerGroups, note,
                    static_cast<int>(restoredState.getProperty(noiseTriggerPitchProperty, -1)));
                auto triggerState = restoredState.getChildWithProperty("id", PluginParameters::noiseTriggerId);
                triggerState.setProperty("value", index + 1, nullptr);
                if (note >= 0 && index < 0)
                {
                    auto depthState = restoredState.getChildWithProperty("id", PluginParameters::noiseModulationId);
                    depthState.setProperty("value", 0.0f, nullptr);
                }
            }
            backgroundNoise.restoreImportedState(restoredState);
            // The noise loader owns this large payload, not APVTS's live tree.
            restoredState.removeChild(restoredState.getChildWithName("ImportedNoise"), nullptr);
            restoredState.removeProperty("shakeAccentThreshold", nullptr);
            restoredState.removeProperty("shakeAccentThresholdPercent", nullptr);
            restoredState.removeProperty("shakeAccentThresholdPoints", nullptr);
            restoredState.removeProperty("shakeFirstHitTravelPx", nullptr);
            restoredState.removeProperty("shakeFallbackMs", nullptr);
            restoredState.removeProperty("shakeFallbackEnabled", nullptr);
            restoredState.removeProperty("shakeVelocityLinkEnabled", nullptr);
            restoredState.removeProperty("shakeAccentIntervalMs", nullptr);
            restoredState.removeProperty("shakeAccentsEnabled", nullptr);
            restoredState.removeProperty("shakeSpeedWindowMs", nullptr);
            restoredState.removeProperty("shakeVelocityRange", nullptr);
            restoredState.removeProperty("shakeWindowSensitivityPercent", nullptr);
            restoredState.removeProperty("shakeSensitivityPercent", nullptr);
            restoredState.removeProperty("shakePathLengthPercent", nullptr);
            restoredState.removeProperty("shakeDelayMs", nullptr);
            restoredState.removeProperty("shakeTimeMode", nullptr);
            restoredState.removeProperty("shakeStrokeTimeMs", nullptr);
            restoredState.removeProperty("shakeVelocityWindowMs", nullptr);
            restoredState.removeProperty("upFadeMs", nullptr);
            restoredState.removeProperty("downFadeMs", nullptr);
            if (!restoredState.hasProperty(looseTailPercentProperty) && restoredState.hasProperty("loosePercent"))
            {
                const int oldPercent = juce::jlimit(100, 230, static_cast<int>(restoredState.getProperty("loosePercent")));
                restoredState.setProperty(looseTailPercentProperty, juce::roundToInt((oldPercent - 100) * 100.0 / 130.0), nullptr);
            }
            restoredState.removeProperty("loosePercent", nullptr);
            parameters.replaceState(restoredState);
            // Older numbered virtual routes all map to the single input.
            virtualMidiInput.store(juce::jlimit(0, 1,
                static_cast<int>(restoredState.getProperty("virtualMidiInput", 0))), std::memory_order_relaxed);
            sampler.setLoosePercent(static_cast<int>(
                restoredState.getProperty(looseTailPercentProperty, PercussionSynthesiser::defaultLoosePercent)));

            int restoredSelectedIndex = findSampleGroupIndexForKey(
                sampleGroups,
                static_cast<int>(restoredState.getProperty(selectedSampleGroupNoteIndexProperty, -1)),
                static_cast<int>(restoredState.getProperty(selectedSampleGroupPitchIndexProperty, -1)));

            if (restoredSelectedIndex < 0)
                restoredSelectedIndex = static_cast<int>(restoredState.getProperty(
                    selectedSampleGroupIndexProperty,
                    getSelectedSampleGroupIndex()));

            selectedSampleGroupIndex.store(restoredSelectedIndex, std::memory_order_relaxed);
            clampSelectedSampleGroupIndex();

            sampleSpecificParameters.restoreFromPluginState(restoredState);
            rebuildSampleSpecificCache();
            synchroniseSelectedSampleParameters();

            if (warpCachePrewarmer != nullptr)
                warpCachePrewarmer->requestStartupPreparation();
        }
    }
}

//==============================================================================

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AudioPluginAudioProcessor();
}
