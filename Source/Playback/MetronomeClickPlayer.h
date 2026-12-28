#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cstdint>
#include <vector>

class MetronomeClickPlayer
{
public:
    MetronomeClickPlayer();
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void trigger(bool downbeat, int latencySamples) noexcept;
    // Returns true if a click begins in this range after its latency delay.
    bool mix(juce::AudioBuffer<float>& output, int start, int count) noexcept;

private:
    struct Sample
    {
        juce::AudioBuffer<float> audio;
        double sampleRate = 0.0;
        std::uint64_t playCount = 0;
    };

    struct Pool
    {
        std::vector<Sample> samples;
        int lastChoice = -1;
    };

    struct Voice
    {
        const Sample* sample = nullptr;
        double position = 0.0;
        int delay = 0;
    };

    Pool base, high;
    juce::Random rng;
    double outputSampleRate = 44100.0;
    // Covers the supplied click tails plus Formant latency even at the shortest
    // supported beat and lowest sample rate. Longer replacement WAVs can steal.
    std::array<Voice, 192> voices {};
    size_t nextVoice = 0;
};
