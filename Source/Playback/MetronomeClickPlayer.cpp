#include "MetronomeClickPlayer.h"
#include "SampleLibrary/SampleVariationSelection.h"

#include <MetronomeBinaryData.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <limits>
#include <memory>
#include <utility>

MetronomeClickPlayer::MetronomeClickPlayer()
{
    juce::WavAudioFormat format;
    for (int i = 0; i < MetronomeBinaryData::namedResourceListSize; ++i)
    {
        const auto stem = juce::String(MetronomeBinaryData::originalFilenames[i])
            .upToLastOccurrenceOf(".", false, false);
        const bool downbeat = stem.endsWithIgnoreCase("High");
        if (!downbeat && !stem.endsWithIgnoreCase("Base"))
            continue;
        auto& pool = downbeat ? high : base;

        int size = 0;
        const auto* data = MetronomeBinaryData::getNamedResource(MetronomeBinaryData::namedResourceList[i], size);
        if (data == nullptr || size <= 0)
            continue;

        auto stream = std::make_unique<juce::MemoryInputStream>(data, static_cast<size_t>(size), false);
        std::unique_ptr<juce::AudioFormatReader> reader(format.createReaderFor(stream.release(), true));
        if (reader == nullptr || reader->lengthInSamples <= 0
            || reader->lengthInSamples > std::numeric_limits<int>::max() || reader->numChannels == 0
            || !std::isfinite(reader->sampleRate) || reader->sampleRate < 1000.0 || reader->sampleRate > 768000.0)
            continue;

        Sample sample;
        sample.sampleRate = reader->sampleRate;
        sample.audio.setSize(reader->numChannels > 1 ? 2 : 1, static_cast<int>(reader->lengthInSamples));
        if (!reader->read(&sample.audio, 0, sample.audio.getNumSamples(), 0, true, true))
            continue;

        for (int channel = 0; channel < sample.audio.getNumChannels(); ++channel)
        {
            auto* samples = sample.audio.getWritePointer(channel);
            for (int frame = 0; frame < sample.audio.getNumSamples(); ++frame)
                samples[frame] = std::isfinite(samples[frame]) ? juce::jlimit(-1.0f, 1.0f, samples[frame]) : 0.0f;
        }
        pool.samples.push_back(std::move(sample));
    }
}

void MetronomeClickPlayer::prepare(double sampleRate) noexcept
{
    outputSampleRate = sampleRate;
    reset();
}

void MetronomeClickPlayer::reset() noexcept
{
    voices.fill({});
    nextVoice = 0;
}

void MetronomeClickPlayer::trigger(bool downbeat, int latencySamples) noexcept
{
    auto& pool = downbeat ? high : base;
    const int choice = SampleVariationSelection::choose(pool.samples, pool.lastChoice, rng);
    if (choice < 0)
        return;

    auto& sample = pool.samples[static_cast<size_t>(choice)];
    SampleVariationSelection::remember(sample.playCount, pool.lastChoice, choice);
    voices[nextVoice] = { &sample, 0.0, latencySamples };
    nextVoice = (nextVoice + 1) % voices.size();
}

bool MetronomeClickPlayer::mix(juce::AudioBuffer<float>& output, int start, int count) noexcept
{
    if (count <= 0 || output.getNumChannels() == 0)
        return false;

    constexpr float clickGain = 0.25f;
    auto* left = output.getWritePointer(0, start);
    auto* right = output.getNumChannels() > 1 ? output.getWritePointer(1, start) : nullptr;
    bool clickStarted = false;
    for (auto& voice : voices)
    {
        if (voice.sample == nullptr)
            continue;

        const int skip = juce::jmin(count, voice.delay);
        voice.delay -= skip;
        if (skip == count)
            continue;
        clickStarted |= voice.position == 0.0;
        const auto& audio = voice.sample->audio;
        const int frames = audio.getNumSamples();
        const auto* srcLeft = audio.getReadPointer(0);
        const auto* srcRight = audio.getNumChannels() > 1 ? audio.getReadPointer(1) : srcLeft;
        const double step = voice.sample->sampleRate / outputSampleRate;
        for (int i = skip; i < count && voice.position < frames; ++i)
        {
            const int frame = static_cast<int>(voice.position);
            const int next = juce::jmin(frame + 1, frames - 1);
            const float fraction = static_cast<float>(voice.position - frame);
            const float l = srcLeft[frame] + fraction * (srcLeft[next] - srcLeft[frame]);
            const float r = srcRight[frame] + fraction * (srcRight[next] - srcRight[frame]);
            left[i] += clickGain * (right != nullptr ? l : 0.5f * (l + r));
            if (right != nullptr)
                right[i] += clickGain * r;
            voice.position += step;
        }
        if (voice.position >= frames)
            voice.sample = nullptr;
    }
    return clickStarted;
}
