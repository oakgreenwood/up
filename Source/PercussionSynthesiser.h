#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

#include "PercussionSound.h"
#include "SampleLibrary/SampleNameParser.h"

class PercussionSynthesiser : public juce::Synthesiser
{
public:
    enum class NoteInput { midi, local, padAudition, replacementPreview };
    struct MidiRoute
    {
        int slot = -1;
        int sourceRoot = -1;
        int primaryNote = -1;
        int noiseNote = -1;
        SampleDirection direction = SampleDirection::none;
        bool accent = false;
    };
    using MidiMap = std::array<MidiRoute, 128>;
    void publishMidiMap(const MidiMap&) noexcept; // Serialized off-audio writer.
    bool adoptMidiMap() noexcept; // Audio thread, once per block.
    MidiRoute getMidiRoute(int note) const noexcept;

    // Audio-thread range rendering lets the processor bound its sidechain
    // storage without copying MIDI or replaying future events at chunk edges.
    void renderAudioRange(juce::AudioBuffer<float>& output, int start, int count);
    void stopGrooveVoices();
    void dispatchMidi(const juce::MidiMessage& message, NoteInput input);
    // Voice storage is fixed while rendering. Call from audio or stopped preparation.
    bool hasActiveVoices() const noexcept;

    static constexpr int minimumLoosePercent = 0;
    static constexpr int defaultLoosePercent = minimumLoosePercent;
    static constexpr int maximumLoosePercent = 100;
    int getLoosePercent() const noexcept { return loosePercent.load(std::memory_order_relaxed); }
    bool setLoosePercent(int amount) noexcept;

    uint32_t getDownPlaybackGeneration(int rootNote) const noexcept;
    // The layer ranges are fixed after sample loading.
    juce::Range<int> getVelocityGroupRange(int rootNote, int groupIndex) const noexcept;

    void clearLayerMappings();
    // Audio-thread state; lifecycle callers must have rendering stopped.
    void resetPlaybackSequence() noexcept;

    void registerLayeredSound(PercussionSound* sound,
                              int midiNote,
                              int velocityGroupIndex,
                              int variationIndex,
                              SampleDirection direction = SampleDirection::none);

    void finalizeLayerMappings();

    void noteOn(int midiChannel,
                int midiNoteNumber,
                float velocity) override;
    void noteOff(int midiChannel, int midiNoteNumber, float velocity, bool allowTailOff) override;

private:
    void startPercussionNote(int midiChannel, int midiNoteNumber, float velocity, NoteInput input);
    void releasePercussionNote(int midiChannel, int midiNoteNumber, float velocity,
                               bool allowTailOff, bool audition);
    juce::SynthesiserVoice* findVoiceToSteal(juce::SynthesiserSound* soundToPlay,
                                            int midiChannel, int midiNoteNumber) const override;

    struct RegisteredSound
    {
        PercussionSound* sound = nullptr;
        int velocityGroupIndex = 1;
        int variationIndex = 1;
        SampleDirection direction = SampleDirection::none;
    };

    struct Variation
    {
        int number;
        std::vector<PercussionSound*> sounds;
        std::uint64_t playCount = 0;
    };

    struct VariationPool
    {
        std::vector<Variation> variations;
        int lastChoice = -1;
    };

    struct VariationChoice
    {
        VariationPool* pool = nullptr;
        int index = -1;
    };

    struct VelocityGroup
    {
        int index = 1;
        int minVelocity = 1;
        int maxVelocity = 127;
        std::array<VariationPool, 3> pools;
    };

    struct NoteLayers
    {
        std::vector<VelocityGroup> groups;
        bool hasDirectionalSamples = false;
    };

    static std::pair<int, int> computeVelocityRange(int groupIndex, int groupCount) noexcept;
    static int velocityToMidi(float velocity) noexcept;
    static int chooseGroupForVelocity(const NoteLayers& layers, int midiVelocity) noexcept;
    static VariationPool* findNearestPool(NoteLayers& layers,
                                         int preferredGroupIdx,
                                         SampleDirection direction) noexcept;
    VariationChoice chooseVariation(NoteLayers& layers,
                                    int preferredGroupIdx,
                                    SampleDirection direction) noexcept;
    void rememberPlayedGroup(int midiNote, SampleDirection direction, double timeMs) noexcept;

    std::unordered_map<int, std::vector<RegisteredSound>> registeredByMidiNote;
    std::unordered_map<int, NoteLayers> noteLayers;
    static_assert(std::atomic<int>::is_always_lock_free);
    static_assert(std::atomic<uint32_t>::is_always_lock_free);
    struct DownPlaybackState { std::atomic<uint32_t> generation { 0 }; };
    std::array<DownPlaybackState, 128> downPlayback {};
    std::atomic<int> loosePercent { defaultLoosePercent };
    int lastPlayedMidiNote = -1;
    SampleDirection nextDirection = SampleDirection::up;
    uint64_t idleFrames = 0;
    uint64_t sequenceTimeoutFrames = 176400; // Four seconds at 44.1 kHz, updated on reset.
    double lastPlayedTimeMs = 0.0;
    juce::Random rng;
    // Each side owns one slot. Exchange transfers ownership of the third slot.
    std::array<MidiMap, 3> midiMaps {};
    static constexpr unsigned pendingMapFlag = 4;
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::atomic<unsigned> pendingMidiMap { 1 };
    unsigned audioMidiMap = 0;
    unsigned writerMidiMap = 2;
};
