#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>
#include <utility>

#include "PercussionSound.h"
#include "Effects/FormantShifter.h"
#include "Effects/SampleEqualiser.h"
#include "Effects/SampleSpectrum.h"
#include "Effects/NoiseSidechain.h"
#include "Effects/PsolaFormantShifter.h"
#include "Playback/NoteStartDeclicker.h"
#include "Playback/RealtimeWarpPlayer.h"
#include "Playback/SamplePlaybackRenderer.h"
#include "Playback/SustainTailShaper.h"
#include "Parameters/SampleSpecificRealtimeCache.h"
#include "Warp/WarpCachePrewarmer.h"

// Voice that plays PercussionSound and shortens sustain tails
// based on transient JSON metadata.
class PercussionVoice : public juce::SynthesiserVoice
{
public:
    PercussionVoice();

    // Connects the voice to the "sustainShorten" parameter (0..1)
    void setSustainParam(std::atomic<float>* p);
    void setTransientFadeParam(const std::atomic<float>* p) noexcept { transientFadeParam = p; }

    // Only play PercussionSound instances
    bool canPlaySound(juce::SynthesiserSound* sound) override;

    void startNote(int midiNoteNumber, float velocity,
                   juce::SynthesiserSound* sound,
                   int currentPitchWheelPosition) override;

    void stopNote(float velocity, bool allowTailOff) override;
    // JUCE can hard-stop the old note before startNote consumes this context.
    void setNextNoteContext(int slot, int noiseNote, bool fromMidi, bool accent, bool audition) noexcept
    {
        nextSlot = slot;
        nextNoiseNote = noiseNote;
        nextFromMidi = fromMidi;
        nextNoteAccent = accent;
        nextAudition = audition;
    }
    bool isAuditionVoice() const noexcept { return playingAudition; }
    bool isPlayingDirectionalSample(int slot, int sourceRoot, SampleDirection direction) const noexcept;
    void fadeOutForOppositeSample(double incomingTransientMs, double tailFraction, double samplesPerMs) noexcept;

    void pitchWheelMoved(int newPitchWheelValue) override;
    void controllerMoved(int controllerNumber, int newControllerValue) override;

    void renderNextBlock(juce::AudioBuffer<float>& outputBuffer,
                         int startSample,
                         int numSamples) override;
    void prepareRealtimeWarpResources(double playbackSampleRate, int samplesPerBlock);
    void setHostBpmParam(std::atomic<double>* p) { hostBpmParam = p; }
    void setWarpEnabledParam(std::atomic<bool>* p) { warpEnabledParam = p; }
    void setHostBpmMovingParam(std::atomic<bool>* p) { hostBpmMovingParam = p; }
    void setSampleSpecificCache(const SampleSpecificRealtimeCache* cache) noexcept { sampleSpecificCache = cache; }
    void setFormantLatency(const std::atomic<int>* latency) noexcept { formantLatency = latency; }
    void setWarpCachePrewarmer(WarpCachePrewarmer* cache) noexcept { warpCachePrewarmer = cache; }
    void setPlayheadSequenceCounter(std::atomic<uint64_t>* counter) noexcept { playheadSequenceCounter = counter; }
    struct PlayheadSnapshot
    {
        uint64_t sequence;
        int midiNote;
        SampleDirection direction;
        float progress;
    };
    PlayheadSnapshot getPlayheadSnapshot() const noexcept;
    bool isSamplePitchTriggered(int slot, int sourceRoot) const noexcept;
    bool isSourceTriggeredFromMidi(int firstSourceRoot, int lastSourceRoot) const noexcept;
    void clearTriggerActivity() noexcept { triggerActivity.store(0, std::memory_order_relaxed); }

    void setSampleSpectrum(SampleSpectrum* spectrum) noexcept { sampleSpectrum = spectrum; }
    void setNoiseSidechain(NoiseSidechain* detector) noexcept { noiseSidechain = detector; }

private:
    void updateEqualiser(bool immediate = false) noexcept;
    void renderSourceBlock(juce::AudioBuffer<float>&, int startSample, int numSamples);
    void finishSourcePlayback() noexcept;
    void beginPlayback(float velocity, bool accented);
    void clearActivePlayback();
    void publishPlayhead() noexcept;
    void resetWarpFlags();
    void maybeSwitchToReadyWarpCache(double effectiveSamplePitchRatio);
    void maybeSwitchWarpCacheToRealtime(double effectiveSamplePitchRatio);
    void maybeSwitchLengthPreservedPitchToRealtime(double effectiveSamplePitchRatio);
    bool tryUseWarpCache(double hostBpm,
                         double samplePitchRatio,
                         double sourceTimeSec,
                         bool requestIfMissing,
                         bool triggerDeclick);
    bool switchToWarpCache(WarpCachePrewarmer::Lease cache,
                           double sourceTimeSec,
                           double playbackSampleRate,
                           bool triggerDeclick);
    bool switchToOriginalPlaybackFromSourceTime(double sourceTimeSec,
                                                double playbackSampleRate,
                                                bool triggerDeclick);
    bool switchToRealtimeWarpFromOriginal(int startSourceSample,
                                          double sourceTimeSec,
                                          double timeRatio,
                                          double sourceSampleRate,
                                          double playbackSampleRate,
                                          int channels,
                                          double samplePitchRatio,
                                          bool triggerDeclick);
    double updateWarpLoopPitchDebounce(int numSamples);
    void resetWarpLoopPitchDebounce(double pitchRatio) noexcept;
    void updateSampleRendererPitchRatio() noexcept;
    std::pair<int, int> getTrimRegion(int sourceSamples,
                                      double framesPerOriginalSecond) const noexcept;
    std::pair<int, int> getTrimRegion(int sourceSamples, double framesPerOriginalSecond,
                                      float start, float endTrimSeconds) const noexcept;
    void updateActivePlaybackRegion() noexcept;
    void updateHeldLoopTrim() noexcept;
    float getSustainAmount() const noexcept;
    float getCurrentSamplePunchAmount() const noexcept;
    float getCurrentSampleGain() const noexcept;
    float getCurrentSampleMonoAmount() const noexcept;
    float getCurrentSamplePan() const noexcept;
    void applySamplePan(float& left, float& right, bool stereoOutput) noexcept;
    float getCurrentFormantRatio() const noexcept;
    double getCurrentSamplePitchRatio() const noexcept;
    double getCurrentHostBpm() const noexcept;
    bool isTargetTempoMoving() const noexcept;
    double getCurrentOriginalSourceTimeSec() const noexcept;
    bool shouldTimeWarpForCurrentHost() const noexcept;
    bool shouldPreserveLengthForPitch() const noexcept;
    bool shouldDebounceWarpLoopPitch() const noexcept;
    bool shouldUsePitchWarpCache(double samplePitchRatio) const noexcept;
    int getWarpLoopPitchDebounceSampleCount() const noexcept;

    PercussionSound* currentSound = nullptr;
    WarpCachePrewarmer::Lease activeWarpCache;
    const juce::AudioBuffer<float>* activeBuffer = nullptr;
    const SampleMetadata* metadata = nullptr;

    SamplePlaybackRenderer::State playbackState;
    SamplePlaybackRenderer sampleRenderer;
    RealtimeWarpPlayer realtimeWarpPlayer;
    SustainTailShaper sustainShaper;
    NoteStartDeclicker noteStartDeclicker;
    PsolaFormantShifter formantShifter;
    FormantShifter formantColouration;
    const std::atomic<int>* formantLatency = nullptr;
    bool formantDelayActive = false;
    SampleEqualiser equaliser;
    SampleSpectrum* sampleSpectrum = nullptr;
    NoiseSidechain* noiseSidechain = nullptr;
    NoiseTriggerTracker noiseTrigger;
    NoiseTriggerDelay noiseTriggerDelay;
    std::array<NoiseHit, FormantShifter::hopSize> noiseHits {};
    int formantDrainSamples = FormantShifter::tailSamples
                              + PsolaFormantShifter::tailForSampleRate(44100.0);
    juce::AudioBuffer<float> voiceScratch { 2, FormantShifter::hopSize };
    bool sourceFinished = false;
    bool equaliserTailReserved = false;
    int effectTailRemaining = 0;
    int chokeLatencySamples = 0;
    int chokeDelayRemaining = 0;
    int chokeFadeRemaining = 0;
    float chokeFadeScale = 1.0f;
    int directionalAttackRemaining = 0;
    float directionalAttackScale = 0.0f;

    // Key-release envelope, separate from the source-time edge fades.
    juce::ADSR adsr;

    // Pointer to APVTS parameter for sustain shortening
    std::atomic<float>* sustainAmountParam = nullptr;
    const std::atomic<float>* transientFadeParam = nullptr;
    float velocityGain = 1.0f;
    juce::SmoothedValue<float> sampleGain { 1.0f };
    juce::SmoothedValue<float> sampleMonoAmount { 0.0f };
    juce::SmoothedValue<float> samplePan { 0.0f };
    float lastPanPosition = 0.0f;
    double panNormalization = 1.0;
    
    std::atomic<double>* hostBpmParam = nullptr;
    std::atomic<bool>* warpEnabledParam = nullptr;
    std::atomic<bool>* hostBpmMovingParam = nullptr;
    const SampleSpecificRealtimeCache* sampleSpecificCache = nullptr;
    WarpCachePrewarmer* warpCachePrewarmer = nullptr;
    std::atomic<uint64_t>* playheadSequenceCounter = nullptr;
    // High 40 bits: note-on order. Next 8: MIDI note + 1. Low 16: trimmed-region progress.
    std::atomic<uint64_t> playheadSnapshot { 0 };
    std::atomic<unsigned> triggerActivity { 0 };
    uint64_t playheadSequence = 0;
    double notePitchRatio = 1.0;
    bool noteTapeMode = false;
    bool nextNoteAccent = false;
    bool nextFromMidi = false;
    bool nextAudition = false;
    bool playingAudition = false;
    int nextSlot = -1;
    int playingSlot = -1;
    int nextNoiseNote = -1;
    int playingNoiseNote = -1;
    double noteMinimumStartSeconds = 0.0;
    float noteTrimStart = 0.0f;
    float noteTrimEndSeconds = 0.0f;
    float nextLoopTrimStart = 0.0f;
    float nextLoopTrimEndSeconds = 0.0f;

    double appliedWarpLoopPitchRatio = 1.0;
    double pendingWarpLoopPitchRatio = 1.0;
    int warpLoopPitchDebounceSamplesRemaining = 0;

    bool isWarping = false;
    bool isRealtimeWarping = false;
};
