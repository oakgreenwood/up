#pragma once

#include "PercussionSynthesiser.h"

#include <vector>

namespace PercussionSampleLibrary
{
    constexpr int firstMidiNote = 48;

    // Directional roots are at least two notes apart, so accents stay unique.
    constexpr int getAccentMidiNote(int root) noexcept { return firstMidiNote - 1 - (root - firstMidiNote) / 2; }

    struct SampleGroupInfo
    {
        int noteIndex = 0;
        int pitchIndex = 1;
        int mappedNoteIndex = 0;
        int midiNote = 0;
        bool hasDirectionalSamples = false;
        int downMidiNote = -1;
        int accentMidiNote = -1;
        juce::String name;
    };

    struct NumberedSample
    {
        int number;
        juce::Range<int> groups;
        juce::String name;
    };

    struct MappedSampleGroup
    {
        int slot;
        int sourceGroup;
        int pitchIndex;
        int midiNote;
        int downMidiNote;
        int accentMidiNote;

        bool isDirectional() const noexcept { return downMidiNote >= 0; }
    };

    // Constructor/message thread only; inventories names without decoding audio.
    std::vector<SampleGroupInfo> getEmbeddedSampleGroups();

    void loadEmbeddedSamples(PercussionSynthesiser& sampler,
                             double originalBpm,
                             std::vector<SampleGroupInfo>* loadedSampleGroups = nullptr);
}
