#include "PluginParameters.h"
#include "SampleSpecificRealtimeCache.h"
#include "Playback/BackgroundNoisePlayer.h"
#include "SampleLibrary/PercussionSampleLibrary.h"

namespace PluginParameters
{
    const std::array<SampleSpecificParameter, 20> sampleSpecificParameters {{
        { samplePunchId,
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getPunchAmountForMidiNote(note); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setPunchAmountForMidiNote(note, value); } },
        { samplePitchSemitonesId,
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getPitchSemitonesForMidiNote(note); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          {
              cache.setPitchSemitonesForMidiNote(note, juce::jlimit(
                  samplePitchSemitonesMinimum, samplePitchSemitonesMaximum, value));
          } },
        { sampleGainDbId,
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getGainDbForMidiNote(note); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setGainDbForMidiNote(note, value); } },
        { sampleFormantSemitonesId,
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getFormantSemitonesForMidiNote(note); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setFormantSemitonesForMidiNote(note, value); } },
        { sampleMonoAmountId,
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getMonoAmountForMidiNote(note); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setMonoAmountForMidiNote(note, value); } },
        { samplePanId,
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getPanForMidiNote(note); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setPanForMidiNote(note, value); } },
        { sampleStartId,
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getStartForMidiNote(note); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setStartForMidiNote(note, value); }, nullptr, nullptr, false },
        { sampleEndId,
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getEndForMidiNote(note); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setEndForMidiNote(note, value); }, nullptr, nullptr, false },
        { sampleAttackMsId,
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getAttackMsForMidiNote(note); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setAttackMsForMidiNote(note, value); }, nullptr, nullptr, false },
        { sampleReleaseMsId,
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getReleaseMsForMidiNote(note); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setReleaseMsForMidiNote(note, value); }, nullptr, nullptr, false },
        { sampleLoopBpmId,
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getLoopBpmForMidiNote(note); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setLoopBpmForMidiNote(note, value); }, nullptr, nullptr, false },
        { sampleLoopTapeModeId,
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getLoopTapeModeForMidiNote(note) ? 1.0f : 0.0f; },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setLoopTapeModeForMidiNote(note, value >= 0.5f); }, nullptr, nullptr, false },
        { sampleEqFrequencyIds[0],
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getEqFrequencyForMidiNote(note, 0); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setEqFrequencyForMidiNote(note, 0, value); }, sampleEqFrequencyIds[0], "EQ" },
        { sampleEqGainIds[0],
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getEqGainForMidiNote(note, 0); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setEqGainForMidiNote(note, 0, value); }, sampleEqFrequencyIds[0], "EQ" },
        { sampleEqFrequencyIds[1],
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getEqFrequencyForMidiNote(note, 1); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setEqFrequencyForMidiNote(note, 1, value); }, sampleEqFrequencyIds[0], "EQ" },
        { sampleEqGainIds[1],
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getEqGainForMidiNote(note, 1); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setEqGainForMidiNote(note, 1, value); }, sampleEqFrequencyIds[0], "EQ" },
        { sampleEqFrequencyIds[2],
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getEqFrequencyForMidiNote(note, 2); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setEqFrequencyForMidiNote(note, 2, value); }, sampleEqFrequencyIds[0], "EQ" },
        { sampleEqGainIds[2],
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getEqGainForMidiNote(note, 2); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setEqGainForMidiNote(note, 2, value); }, sampleEqFrequencyIds[0], "EQ" },
        { sampleEqFrequencyIds[3],
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getEqFrequencyForMidiNote(note, 3); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setEqFrequencyForMidiNote(note, 3, value); }, sampleEqFrequencyIds[0], "EQ" },
        { sampleEqGainIds[3],
          [] (const SampleSpecificRealtimeCache& cache, int note) noexcept
          { return cache.getEqGainForMidiNote(note, 3); },
          [] (SampleSpecificRealtimeCache& cache, int note, float value) noexcept
          { cache.setEqGainForMidiNote(note, 3, value); }, sampleEqFrequencyIds[0], "EQ" }
    }};

    const SampleSpecificParameter* findSampleSpecificParameter(const juce::String& parameterId) noexcept
    {
        for (const auto& parameter : sampleSpecificParameters)
            if (parameterId == parameter.id)
                return &parameter;

        return nullptr;
    }

    bool isSampleSpecificParameterId(const juce::String& parameterId) noexcept
    {
        return findSampleSpecificParameter(parameterId) != nullptr;
    }

    juce::StringArray getNoiseTriggerNames()
    {
        juce::StringArray names { "All samples" };
        for (const auto& group : PercussionSampleLibrary::getEmbeddedSampleGroups())
            names.add(juce::String(group.mappedNoteIndex));
        return names;
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        layout.add(std::make_unique<juce::AudioParameterFloat>(
                       rzhavchinaId,
                       "Rzhavchina",
                       juce::NormalisableRange<float>(0.0f, 1.0f),
                       0.0f),
                   std::make_unique<juce::AudioParameterFloat>(
                       sustainShortenId,
                       "Pomyatost",
                       juce::NormalisableRange<float>(0.0f, 1.0f),
                       0.0f),
                   std::make_unique<juce::AudioParameterBool>(
                       warpEnabledId,
                       "Tempo sync (legacy)",
                       true),
                   std::make_unique<juce::AudioParameterFloat>(
                       samplePunchId,
                       "Punch",
                       juce::NormalisableRange<float>(samplePunchMinimum,
                                                       samplePunchMaximum,
                                                       samplePunchInterval),
                       samplePunchDefault),
                   std::make_unique<juce::AudioParameterFloat>(
                       samplePitchSemitonesId,
                       "Pitch",
                       juce::NormalisableRange<float>(samplePitchSemitonesMinimum,
                                                       samplePitchSemitonesMaximum,
                                                       semitoneInterval),
                       samplePitchSemitonesDefault),
                   std::make_unique<juce::AudioParameterBool>(
                       samplePitchPreserveLengthId,
                       "Pitch keep length",
                       samplePitchPreserveLengthDefault),
                   std::make_unique<juce::AudioParameterFloat>(
                       sampleGainDbId,
                       "Gain",
                       juce::NormalisableRange<float>(sampleGainDbMinimum,
                                                       sampleGainDbMaximum,
                                                       sampleGainDbInterval),
                       sampleGainDbDefault,
                       juce::AudioParameterFloatAttributes().withLabel("dB")),
                   std::make_unique<juce::AudioParameterFloat>(
                       legacyLpcFormantSemitonesId,
                       "Unused (legacy)",
                       juce::NormalisableRange<float>(sampleFormantSemitonesMinimum,
                                                       sampleFormantSemitonesMaximum),
                       sampleFormantSemitonesDefault,
                       juce::AudioParameterFloatAttributes().withLabel("st")),
                   std::make_unique<juce::AudioParameterFloat>(
                       sampleFormantSemitonesId,
                       "Formant",
                       juce::NormalisableRange<float>(sampleFormantSemitonesMinimum,
                                                       sampleFormantSemitonesMaximum,
                                                       semitoneInterval),
                       sampleFormantSemitonesDefault,
                       juce::AudioParameterFloatAttributes().withLabel("st")),
                   std::make_unique<juce::AudioParameterFloat>(
                       sampleMonoAmountId,
                       "Mono",
                       juce::NormalisableRange<float>(sampleMonoAmountMinimum,
                                                       sampleMonoAmountMaximum,
                                                       sampleMonoAmountInterval),
                       sampleMonoAmountDefault),
                   std::make_unique<juce::AudioParameterFloat>(
                       samplePanId,
                       "Panorama",
                       juce::NormalisableRange<float>(samplePanMinimum,
                                                       samplePanMaximum,
                                                       samplePanInterval),
                       samplePanDefault),
                   std::make_unique<juce::AudioParameterFloat>(
                       ottAmountId,
                       "OTT",
                       juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
                       ottAmountDefault));

        constexpr const char* names[] { "EQ Low Shelf", "EQ Bell 1", "EQ Bell 2", "EQ High Shelf" };
        for (size_t i = 0; i < sampleEqFrequencyIds.size(); ++i)
        {
            juce::NormalisableRange<float> frequencyRange(20.0f, 20000.0f, 0.0f);
            frequencyRange.setSkewForCentre(1000.0f);
            layout.add(std::make_unique<juce::AudioParameterFloat>(
                sampleEqFrequencyIds[i], juce::String(names[i]) + " Frequency", frequencyRange,
                sampleEqDefaultFrequencies[i], juce::AudioParameterFloatAttributes().withLabel("Hz")));
            layout.add(std::make_unique<juce::AudioParameterFloat>(
                sampleEqGainIds[i], juce::String(names[i]) + " Gain",
                juce::NormalisableRange<float>(-15.0f, 15.0f, 0.1f), 0.0f,
                juce::AudioParameterFloatAttributes().withLabel("dB")));
        }
        // Append global noise controls so all existing host indices stay stable.
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            noiseSourceId, "Noise source", BackgroundNoisePlayer::getSourceNames(), 0));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            noiseGainDbId, "Noise gain",
            juce::NormalisableRange<float>(noiseGainDbSilence, noiseGainDbMaximum, 0.1f),
            noiseGainDbSilence,
            juce::AudioParameterFloatAttributes().withLabel("dB")
                .withStringFromValueFunction([] (float value, int)
                {
                    return value <= noiseGainDbSilence ? juce::String::fromUTF8("\xe2\x88\x92\xe2\x88\x9e")
                        : (value > 0.0f ? "+" : "") + juce::String(value, 1);
                })
                .withValueFromStringFunction([] (const juce::String& text)
                {
                    return text.contains(juce::String::charToString(0x221e)) || text.containsIgnoreCase("inf")
                        ? noiseGainDbSilence : text.getFloatValue();
                })));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            noiseModulationId, "Noise pump / follow",
            juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 0.0f));
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            noiseTriggerId, "Noise trigger", getNoiseTriggerNames(), 0));
        juce::NormalisableRange<float> timeRange(1.0f, 2000.0f, 1.0f);
        timeRange.setSkewForCentre(100.0f);
        // Inert legacy slots preserve host parameter indices and old state.
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            noiseAttackMsId, "Noise attack (legacy)", timeRange, noiseAttackMsDefault,
            juce::AudioParameterFloatAttributes().withLabel("ms")));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            noiseReleaseMsId, "Noise release", timeRange, noiseReleaseMsDefault,
            juce::AudioParameterFloatAttributes().withLabel("ms")));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            noiseStartId, "Noise start", juce::NormalisableRange<float>(0.0f, 1.0f), 0.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            noiseEndId, "Noise end", juce::NormalisableRange<float>(0.0f, 1.0f), 1.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            noiseRiseDbId, "Noise rise (legacy)",
            juce::NormalisableRange<float>(0.0f, noiseRiseDbMaximum, 0.1f), noiseRiseDbDefault,
            juce::AudioParameterFloatAttributes().withLabel("dB")));
        // New sample parameters follow every existing host slot.
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            sampleStartId, "Sample start", juce::NormalisableRange<float>(0.0f, 1.0f), 0.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            sampleEndId, "Sample end", juce::NormalisableRange<float>(0.0f, 1.0f), 1.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            sampleAttackMsId, "Sample attack",
            juce::NormalisableRange<float>(0.0f, sampleEnvelopeMsMaximum, 1.0f),
            sampleAttackMsDefault, juce::AudioParameterFloatAttributes().withLabel("ms")));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            sampleReleaseMsId, "Sample release",
            juce::NormalisableRange<float>(0.0f, sampleEnvelopeMsMaximum, 1.0f),
            sampleReleaseMsDefault, juce::AudioParameterFloatAttributes().withLabel("ms")));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            sampleLoopBpmId, "Sample target BPM",
            juce::NormalisableRange<float>(0.0f, 300.0f, 1.0f), 0.0f));
        layout.add(std::make_unique<juce::AudioParameterBool>(
            sampleLoopTapeModeId, "Sample speed and pitch", false));
        // Append the host-readable routing token without moving existing slots.
        // This is deliberately outside sampleSpecificParameters and DSP caches.
        layout.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID { abletonLinkId, 1 }, abletonLinkName,
            0, abletonLinkMaximum, 0));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { transientFadeMsId, 2 }, "Transient Fade",
            juce::NormalisableRange<float>(0.0f, transientFadeMsMaximum, 1.0f),
            transientFadeMsDefault, juce::AudioParameterFloatAttributes().withLabel("ms")));
        return layout;
    }
}
