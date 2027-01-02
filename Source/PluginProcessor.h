#pragma once

#include <atomic>
#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include "Effects/RzhavProcessor.h"
#include "Effects/OttProcessor.h"
#include "Effects/SampleSpectrum.h"
#include "Effects/NoiseSidechain.h"
#include "Playback/BackgroundNoisePlayer.h"
#include "Playback/MetronomeClickPlayer.h"
#include "Playback/InputTrigger.h"
#include "Midi/MidiNoteActivityState.h"
#include "Midi/ShakeMidiState.h"
#include "Midi/ShakeMidiTake.h"
#include "Midi/GroovePlayer.h"
#include "PercussionSynthesiser.h"
#include "Parameters/SampleSpecificParameterState.h"
#include "Parameters/SampleSpecificRealtimeCache.h"
#include "SampleLibrary/PercussionSampleLibrary.h"
#include "Tempo/HostTempoTracker.h"
#include "Tempo/HostRecordingCallbackReceiver.h"
#include "Warp/WarpCachePrewarmer.h"

class PercussionVoice;

//==============================================================================
class AudioPluginAudioProcessor final : public juce::AudioProcessor,
                                        public Ulichperc::HostRecordingCallbackReceiver,
                                        private juce::VST3ClientExtensions,
                                        private juce::AudioProcessorValueTreeState::Listener,
                                        private juce::Timer
{
public:
    static constexpr int midiNoteActivityCount = MidiNoteActivityState::getMidiNoteCount();

    //==============================================================================
    AudioPluginAudioProcessor();
    ~AudioPluginAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlockBypassed;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;
    juce::AudioProcessorValueTreeState parameters;
    std::atomic<float>* sustainShortenParam = nullptr;
    std::atomic<float>* transientFadeParam = nullptr;
    std::atomic<float>* rzhavParam = nullptr;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Preset files and snapshots are used only by the editor and host state callbacks.
    static juce::StringArray getPresetNames();
    juce::String getPresetName() const;
    uint64_t getPresetRevision() const noexcept { return presetRevision.load(std::memory_order_acquire); }
    bool hasUnsavedPresetChanges();
    juce::Result savePreset(const juce::String& name, bool saveAs);
    juce::Result loadPreset(const juce::String& name);

    const std::vector<PercussionSampleLibrary::SampleGroupInfo>& getSampleGroups() const noexcept;
    const std::vector<PercussionSampleLibrary::NumberedSample>& getNumberedSamples() const noexcept { return numberedSamples; }
    std::vector<PercussionSampleLibrary::MappedSampleGroup> getMappedSampleGroups() const;
    bool replaceSample(int slot, int source);
    uint32_t getSampleMapRevision() const noexcept { return sampleMapRevision.load(std::memory_order_acquire); }
    uint32_t previewSample(int source, bool held = false) noexcept;
    bool isSamplePitchTriggered(int slot, int sourceGroup) const noexcept;
    bool isSampleTriggeredFromMidi(int source) const noexcept;
    const PercussionSound* getRepresentativeSampleSound(
        int groupIndex, SampleDirection direction = SampleDirection::none) const noexcept;
    const PercussionSound::Waveform* getSampleWaveform(int groupIndex) const noexcept;
    // Message-thread view of immutable, processor-owned source metadata.
    const SampleMetadata* getSampleMetadata(int groupIndex) const noexcept;
    float getSamplePlayheadProgress(
        int groupIndex, std::optional<SampleDirection> direction = std::nullopt) const noexcept;
    bool isSampleGroupWarpEnabled(int groupIndex) const noexcept;
    bool isSampleGroupWarpMarked(int groupIndex) const noexcept;
    double getSampleGroupOriginalBpm(int groupIndex) const noexcept;
    double getProjectBpm() const noexcept { return hostTempo.getBpm(); }
    uint32_t getMetronomeClickGeneration() const noexcept
    { return metronomeClickGeneration.load(std::memory_order_relaxed); }
    int getSelectedSampleGroupIndex() const noexcept;
    // Message-thread selection; synchronizes the host-visible parameters.
    void setSelectedSampleGroupIndex(int groupIndex);
    float getMidiNoteActivityVelocity(int midiNote) const noexcept;
    uint32_t getMidiNoteActivityGeneration(int midiNote) const noexcept;
    int getLatestMidiNoteOnNote() const noexcept;
    uint32_t getIncomingNoteOnGeneration(int note) const noexcept
    {
        return note >= 0 && note < 128
            ? incomingNoteOnGenerations[static_cast<size_t>(note)].load(std::memory_order_relaxed) : 0;
    }
    uint32_t getDownPlaybackGeneration(int midiNote) const noexcept { return sampler.getDownPlaybackGeneration(midiNote); }
    juce::Range<int> getVelocityGroupRange(int sourceGroup, int layer) const noexcept;
    // Message-thread-only live-play control.
    void setLivePlayNotes(int primaryNote, int alternateNote = -1, int accentNote = -1) noexcept
    { shakeMidi.setTarget(primaryNote, alternateNote, accentNote); }
    void setInputControlTarget(int note, bool trackMidi = false) noexcept;
    struct InputControlMidiTarget
    {
        uint64_t session = 0;
        uint32_t reset = 0;
        int note = -1;

        bool operator==(const InputControlMidiTarget& other) const noexcept
        { return session == other.session && reset == other.reset; }
    };
    InputControlMidiTarget getInputControlMidiTarget() const noexcept;
    // The MIDI worker is the only consumer. A disabled target drains stale hits.
    template <typename Callback>
    void forEachInputControlVelocity(const InputControlMidiTarget& target, Callback&& callback)
    {
        const auto nowMs = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < ShakeMidiState::maxTriggersPerBlock; ++i)
        {
            int index, count, wrappedIndex, wrappedCount;
            inputControlFifo.prepareToRead(1, index, count, wrappedIndex, wrappedCount);
            // A fresh session can reach the queue while the worker is polling
            // the previous connection. Leave those entries for its next pass.
            if (count == 0 || !(target == getInputControlMidiTarget()))
                break;

            const auto hit = inputControlHits[static_cast<size_t>(index)];
            inputControlFifo.finishedRead(1);
            if (target.note >= 0 && hit.target == target.session && hit.reset == target.reset
                && nowMs - hit.timeMs <= 250.0)
                callback(hit.velocity);
        }
    }
    bool triggerLivePlay(int velocity, size_t noteIndex) noexcept { return shakeMidi.trigger(velocity, noteIndex); }
    bool auditionSample(int note) noexcept
    { return !isPlaybackBypassed() && padAudition.triggerNote(note, 100); }
    uint32_t startSampleAudition(int note) noexcept
    { return isPlaybackBypassed() ? 0 : padAudition.startHeldNote(note, 100); }
    void releaseSampleAudition(uint32_t hold) noexcept { padAudition.releaseHeldNote(hold); }
    void cancelSampleAuditions() noexcept { padAudition.cancelAuditions(); }
    uint32_t getShakeResetGeneration() const noexcept { return shakeMidi.getResetGeneration(); }
    int getLoosePercent() const noexcept { return sampler.getLoosePercent(); }
    void setLoosePercent(int amount);
    // TRACK MIDI: 0 = internal SHAKE, 1 = ULICHPERC MIDI / returned DAW input.
    int getVirtualMidiInput() const noexcept { return virtualMidiInput.load(std::memory_order_relaxed); }
    void setVirtualMidiInput(int input);
    bool isHostRecording() const noexcept { return hostRecording.load(std::memory_order_relaxed); }
    bool isShakeUsingVirtualMidi() const noexcept
    { return shakeVirtualMidiActive.load(std::memory_order_acquire) || getVirtualMidiInput() > 0; }
    void setShakeVirtualMidiActive(bool active) noexcept
    { shakeVirtualMidiActive.store(active, std::memory_order_release); }
    void setHostRecordingCallbackAvailable(bool available) noexcept override
    {
        hostRecordingCallback.store(available ? Ulichperc::HostRecordingCallbackAvailability::available
                                             : Ulichperc::HostRecordingCallbackAvailability::unavailable,
                                    std::memory_order_relaxed);
    }
    bool needsManualShakeMode() const noexcept
    {
        return hostRecordingCallback.load(std::memory_order_relaxed)
            == Ulichperc::HostRecordingCallbackAvailability::unavailable;
    }
    void requestShakeSequenceReset() noexcept { shakeSequenceResetRequested.store(true, std::memory_order_release); }
    bool isPlaybackBypassed() const noexcept { return samplePlaybackBypassed.load(std::memory_order_relaxed); }
    GrooveSession grooves;
    GroovePlayer groovePlayer;
    std::atomic<int> grooveMeter {(4 << 8) | 4};
    bool hasRecordedShakeMidi() const noexcept { return shakeMidiTake.hasTake(); }
    ShakeMidiTake::Status getRecordedMidiStatus() const noexcept { return shakeMidiTake.getStatus(); }
    // Message thread only; writes a snapshot of the current take's published notes.
    juce::File createRecordedShakeMidiFile(double* arrangementStart = nullptr) const
    { return shakeMidiTake.createMidiFile(arrangementStart); }

    SampleSpectrum& getSampleSpectrum() noexcept { return sampleSpectrum; }
    bool copyNoiseWaveform(int sourceIndex, BackgroundNoisePlayer::Waveform& waveform) const
    { return backgroundNoise.copyWaveform(sourceIndex, waveform); }
    float getNoisePlayheadPosition(int sourceIndex) const noexcept
    { return backgroundNoise.getPlayheadPosition(sourceIndex); }
    void importNoiseFile(const juce::File&);
    juce::StringArray getAvailableNoiseNames() const { return backgroundNoise.getAvailableSourceNames(); }
    juce::String takeNoiseImportError() { return backgroundNoise.takeImportError(); }
    uint32_t getNoiseImportRevision() const noexcept { return backgroundNoise.getImportedRevision(); }
    uint32_t getNoiseSourceRevision(int sourceIndex) const noexcept
    { return backgroundNoise.getSourceRevision(sourceIndex); }
    void setNoiseTrimActive(bool active) noexcept { backgroundNoise.setTrimActive(active); }

    float getSampleSpecificParameterValue(const juce::String& parameterId, float fallbackValue) const;
    void setSampleSpecificParameterValue(const juce::String& parameterId, float value);
    // Message thread only; copies one effect without changing the selected group.
    bool applySampleSpecificParameterToAll(const juce::String& parameterId, float value);

private:
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return this; }
    bool getPluginHasMainInput() const override { return false; }
    void collectInputTriggers(const juce::AudioBuffer<float>&, int channels, uint64_t target, double nowMs) noexcept;
    void addPercussionVoices();
    void updateVoiceSharedState();
    void refreshFormantBypassTarget() noexcept;
    void reportFormantLatency();
    void timerCallback() override;
    uint64_t reportedGrooveRevision = 0;
    void clampSelectedSampleGroupIndex() noexcept;
    void parameterChanged(const juce::String& parameterId, float value) override;
    void synchroniseSelectedSampleParameters();
    void storeSampleSpecificCache();
    void rebuildSampleSpecificCache();
    using SampleAssignments = std::array<int, 128>;
    void collectNumberedSamples();
    bool applySampleAssignments(const SampleAssignments&);
    void writeSampleAssignments(juce::ValueTree&) const;
    void restoreSampleAssignments(const juce::ValueTree&);
    juce::ValueTree createPluginState(bool includeWorkingGrooveInList = false,
                                      const juce::ValueTree* restoredImports = nullptr);
    void restorePluginState(juce::ValueTree);
    uint64_t presetStateFingerprint(juce::ValueTree) const;

    mutable std::recursive_mutex stateMutex;
    juce::ValueTree initPresetState;
    juce::String presetName, presetFileRevision;
    uint64_t initPresetFingerprint = 0, savedPresetFingerprint = 0;
    std::atomic<uint64_t> presetRevision { 0 };

    //==============================================================================
    std::atomic<bool> warpEnabledAtomic { true };
    HostTempoTracker hostTempo;
    RzhavProcessor rzhavProcessor;
    OttProcessor ottProcessor;
    std::atomic<float>* ottAmountParam = nullptr;
    BackgroundNoisePlayer backgroundNoise;
    MetronomeClickPlayer metronome;
    std::atomic<uint32_t> metronomeClickGeneration { 0 };
    std::atomic<float>* noiseSourceParam = nullptr;
    std::atomic<float>* noiseGainParam = nullptr;
    std::atomic<float>* noiseModulationParam = nullptr;
    std::atomic<float>* noiseTriggerParam = nullptr;
    std::atomic<float>* noiseReleaseParam = nullptr;
    std::atomic<float>* noiseStartParam = nullptr;
    std::atomic<float>* noiseEndParam = nullptr;
    const std::vector<PercussionSampleLibrary::SampleGroupInfo> noiseTriggerGroups {
        PercussionSampleLibrary::getEmbeddedSampleGroups()
    };
    NoiseSidechain noiseSidechain;
    SampleSpectrum sampleSpectrum;
    std::atomic<uint64_t> samplePlayheadSequenceCounter { 0 };
    std::atomic<bool> samplePlaybackBypassed { false };
    PercussionSynthesiser sampler;
    // Voices are owned by the sampler and remain fixed until processor teardown.
    std::array<PercussionVoice*, 8> playheadVoices {};
    MidiNoteActivityState midiNoteActivity;
    static_assert(std::atomic<uint32_t>::is_always_lock_free);
    std::array<std::atomic<uint32_t>, 128> incomingNoteOnGenerations;
    ShakeMidiState shakeMidi;
    ShakeMidiState padAudition { 16 };
    ShakeMidiTake shakeMidiTake;
    InputTrigger inputTrigger;
    uint64_t observedInputControlTarget = 0;
    static constexpr uint64_t inputControlTrackMidiBit = 0x100;
    struct InputControlHit { uint64_t target; uint32_t reset; int velocity; double timeMs; };
    std::array<InputControlHit, ShakeMidiState::maxTriggersPerBlock + 1> inputControlHits {};
    juce::AbstractFifo inputControlFifo { static_cast<int>(inputControlHits.size()) };
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    std::atomic<uint64_t> inputControlTarget { 0 };
    std::atomic<uint32_t> inputControlResetGeneration { 0 };
    static_assert(std::atomic<bool>::is_always_lock_free);
    static_assert(std::atomic<int>::is_always_lock_free);
    std::atomic<int> virtualMidiInput { 0 };
    std::atomic<bool> hostRecording { false };
    std::atomic<bool> shakeVirtualMidiActive { false };
    static_assert(std::atomic<Ulichperc::HostRecordingCallbackAvailability>::is_always_lock_free);
    std::atomic<Ulichperc::HostRecordingCallbackAvailability> hostRecordingCallback {
        Ulichperc::HostRecordingCallbackAvailability::unknown
    };
    std::atomic<bool> shakeSequenceResetRequested { false };
    std::vector<PercussionSampleLibrary::SampleGroupInfo> sampleGroups;
    std::vector<PercussionSampleLibrary::NumberedSample> numberedSamples;
    // Only editor and host state threads use this lock and the editable map.
    mutable std::mutex sampleAssignmentMutex;
    SampleAssignments sampleAssignments {};
    std::vector<PercussionSampleLibrary::MappedSampleGroup> mappedSampleGroups;
    std::atomic<uint32_t> sampleMapRevision { 0 };
    std::atomic<int> selectedSampleGroupIndex { -1 };
    SampleSpecificParameterState sampleSpecificParameters;
    SampleSpecificRealtimeCache sampleSpecificCache;
    int preparedFormantLatency = 0;
    uint32_t observedFormantBypassRevision = 0;
    bool formantRequired = false;
    std::atomic<int> activeFormantLatency { 0 };
    std::atomic_flag reportingFormantLatency = ATOMIC_FLAG_INIT;
    std::unique_ptr<WarpCachePrewarmer> warpCachePrewarmer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioPluginAudioProcessor)
};
