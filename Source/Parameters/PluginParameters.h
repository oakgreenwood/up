#pragma once

#include <array>
#include <juce_audio_processors/juce_audio_processors.h>

class SampleSpecificRealtimeCache;

namespace PluginParameters
{
    inline constexpr const char* stateType = "params";

    // UI/host bridge only; never used by the audio renderer.
    inline constexpr const char* abletonLinkId = "abletonLink";
    inline constexpr const char* abletonLinkName = "ULICH Link";
    inline constexpr int abletonLinkMaximum = 1048575;

    inline constexpr const char* rzhavchinaId = "rzhavchina";
    inline constexpr const char* sustainShortenId = "sustainShorten";
    inline constexpr const char* transientFadeMsId = "transientFadeMs";
    inline constexpr float transientFadeMsDefault = 0.0f;
    inline constexpr float transientFadeMsMaximum = 100.0f;
    inline constexpr const char* warpEnabledId = "warpEnabled";
    inline constexpr const char* ottAmountId = "ottAmount";
    inline constexpr float ottAmountDefault = 0.0f;
    inline constexpr const char* noiseSourceId = "noiseSource";
    inline constexpr const char* noiseGainDbId = "noiseGainDb";
    // One finite sentinel step below the audible range represents -infinity.
    inline constexpr float noiseGainDbSilence = -60.1f;
    inline constexpr float noiseGainDbMinimum = -60.0f;
    inline constexpr float noiseGainDbMaximum = 10.0f;
    inline constexpr const char* noiseModulationId = "noiseModulation";
    inline constexpr const char* noiseTriggerId = "noiseTrigger";
    // Retained legacy host slots; DSP uses fixed Attack/Rise defaults.
    inline constexpr const char* noiseAttackMsId = "noiseAttackMs";
    inline constexpr const char* noiseReleaseMsId = "noiseReleaseMs";
    inline constexpr const char* noiseStartId = "noiseStart";
    inline constexpr const char* noiseEndId = "noiseEnd";
    inline constexpr const char* noiseRiseDbId = "noiseRiseDb";
    inline constexpr float noiseRiseDbMaximum = 12.0f;
    inline constexpr float noiseRiseDbDefault = 12.0f;
    inline constexpr float noiseAttackMsDefault = 5.0f;
    inline constexpr float noiseReleaseMsDefault = 150.0f;
    inline constexpr const char* sampleGainDbId = "sampleGainDb";
    inline constexpr float sampleGainDbMinimum = -20.0f;
    inline constexpr float sampleGainDbMaximum = 20.0f;
    inline constexpr float sampleGainDbInterval = 0.1f;
    inline constexpr float sampleGainDbDefault = 0.0f;

    // Preserve PSOLA automation/state identity when renaming Formant3 to Formant.
    inline constexpr const char* sampleFormantSemitonesId = "sampleFormant3Semitones";
    // Inert old LPC slot preserves subsequent host parameter indices.
    inline constexpr const char* legacyLpcFormantSemitonesId = "sampleFormantSemitones";
    inline constexpr float sampleFormantSemitonesMinimum = -12.0f;
    inline constexpr float sampleFormantSemitonesMaximum = 12.0f;
    inline constexpr float sampleFormantSemitonesDefault = 0.0f;

    inline constexpr const char* samplePunchId = "samplePunch";
    inline constexpr const char* samplePitchSemitonesId = "samplePitchSemitones";
    // Inert legacy host parameter: retain its ID and layout slot for old projects.
    inline constexpr const char* samplePitchPreserveLengthId = "samplePitchPreserveLength";
    inline constexpr bool samplePitchPreserveLengthDefault = false;

    inline constexpr float samplePunchMinimum = 0.0f;
    inline constexpr float samplePunchMaximum = 1.0f;
    inline constexpr float samplePunchInterval = 0.01f;
    inline constexpr float samplePunchDefault = 0.0f;

    inline constexpr const char* sampleMonoAmountId = "sampleMonoAmount";
    inline constexpr float sampleMonoAmountMinimum = 0.0f;
    inline constexpr float sampleMonoAmountMaximum = 1.0f;
    inline constexpr float sampleMonoAmountInterval = 0.01f;
    inline constexpr float sampleMonoAmountDefault = 0.0f;

    inline constexpr const char* samplePanId = "samplePan";
    inline constexpr float samplePanMinimum = -50.0f;
    inline constexpr float samplePanMaximum = 50.0f;
    inline constexpr float samplePanInterval = 1.0f;
    inline constexpr float samplePanDefault = 0.0f;

    inline constexpr const char* sampleStartId = "sampleStart";
    inline constexpr const char* sampleEndId = "sampleEnd";
    inline constexpr const char* sampleAttackMsId = "sampleAttackMs";
    inline constexpr const char* sampleReleaseMsId = "sampleReleaseMs";
    // Keep these IDs for saved projects. They apply to every warp-enabled sample;
    // zero BPM follows the host tempo.
    inline constexpr const char* sampleLoopBpmId = "sampleLoopBpm";
    inline constexpr const char* sampleLoopTapeModeId = "sampleLoopTapeMode";
    inline constexpr float sampleAttackMsDefault = 0.0f;
    inline constexpr float sampleReleaseMsDefault = 60.0f;
    inline constexpr float sampleEnvelopeMsMaximum = 2000.0f;

    inline constexpr float samplePitchSemitonesMinimum = -12.0f;
    inline constexpr float samplePitchSemitonesMaximum = 12.0f;
    inline constexpr float semitoneInterval = 0.1f;
    inline constexpr float samplePitchSemitonesDefault = 0.0f;

    inline constexpr std::array<const char*, 4> sampleEqFrequencyIds {
        "sampleEqLowFrequency", "sampleEqBell1Frequency", "sampleEqBell2Frequency", "sampleEqHighFrequency"
    };
    inline constexpr std::array<const char*, 4> sampleEqGainIds {
        "sampleEqLowGain", "sampleEqBell1Gain", "sampleEqBell2Gain", "sampleEqHighGain"
    };
    inline constexpr std::array<float, 4> sampleEqDefaultFrequencies { 100.0f, 500.0f, 2500.0f, 10000.0f };

    struct SampleSpecificParameter
    {
        const char* id;
        float (*readCache)(const SampleSpecificRealtimeCache&, int midiNote) noexcept;
        void (*writeCache)(SampleSpecificRealtimeCache&, int midiNote, float value) noexcept;
        // Shared ID/name groups several host parameters into one UI effect.
        const char* effectId = nullptr;
        const char* effectName = nullptr;
        bool includeInApplyToAll = true;
    };

    // Register each sample-specific effect once. These callbacks must be realtime-safe.
    // The registry drives automation, selection, persistence, and Apply to All.
    extern const std::array<SampleSpecificParameter, 20> sampleSpecificParameters;
    const SampleSpecificParameter* findSampleSpecificParameter(const juce::String& parameterId) noexcept;
    bool isSampleSpecificParameterId(const juce::String& parameterId) noexcept;

    juce::StringArray getNoiseTriggerNames();
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}
