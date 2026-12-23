#include "PercussionSound.h"
#include <rubberband/RubberBandStretcher.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>

namespace
{
    constexpr double warpBpmQuantum = 0.01;
    constexpr double warpPitchSemitoneQuantum = 0.01;
}

PercussionSound::PercussionSound(const juce::String& soundName,
                                   juce::AudioFormatReader& source,
                                   const juce::BigInteger& notes,
                                   int midiNoteForNormalPitch,
                                   double attackTimeSeconds,
                                   double releaseTimeSeconds,
                                   double maxSampleLengthSeconds,
                                   const juce::String& wavResourceNameForMetadata,
                                   const juce::String& wavOriginalFilenameForMetadata,
                                   double originalBpmIn)
    : name(soundName),
      sourceSampleRate(source.sampleRate),
      midiRootNote(midiNoteForNormalPitch),
      midiNotes(notes),
      attackTime(attackTimeSeconds),
      releaseTime(releaseTimeSeconds),
      originalBpm(originalBpmIn)
{
    if (sourceSampleRate <= 0.0)
        sourceSampleRate = 48000.0;

    auto numSamples = static_cast<int>(juce::jmin((juce::int64) (sourceSampleRate * maxSampleLengthSeconds),
                                                  source.lengthInSamples));

    data.setSize((int) source.numChannels, numSamples);
    source.read(&data, 0, numSamples, 0, true, true);

    waveform.samples = numSamples;
    waveform.sampleRate = sourceSampleRate;
    waveform.channels = juce::jmin(2, data.getNumChannels());
    if (numSamples > 0)
        for (int frame = 0; frame < numSamples; ++frame)
        {
            const auto bin = static_cast<size_t>(static_cast<std::int64_t>(frame)
                * Waveform::bins / numSamples);
            for (int channel = 0; channel < juce::jmin(2, data.getNumChannels()); ++channel)
            {
                const float value = data.getSample(channel, frame);
                if (!std::isfinite(value))
                    continue;
                auto& minimum = waveform.minimum[(size_t) channel][bin];
                auto& maximum = waveform.maximum[(size_t) channel][bin];
                minimum = juce::jmin(minimum, value);
                maximum = juce::jmax(maximum, value);
                waveform.peak = juce::jmax(waveform.peak, std::abs(value));
            }
        }

    lengthInSeconds = (double) numSamples / sourceSampleRate;
    attack = attackTimeSeconds;
    release = releaseTimeSeconds;

    // load transient metadata from BinaryData (if present)
    metadata = loadMetadataForResource(wavResourceNameForMetadata,
                                       wavOriginalFilenameForMetadata);
    if (metadata == nullptr)
        metadata = std::make_unique<SampleMetadata>();
    if (metadata->originalBpm > 0.0)
        originalBpm = metadata->originalBpm;

    if (metadata->sampleRate <= 0.0)
        metadata->sampleRate = 48000.0;

    if (std::abs(metadata->sampleRate - sourceSampleRate) > 1.0)
    {
        DBG("PercussionSound: metadata sampleRate (" << metadata->sampleRate
            << ") differs from audio sampleRate (" << sourceSampleRate
            << ") for " << wavResourceNameForMetadata
            << ". Warp processing will use audio sample rate.");
    }

    if (!metadata->hasTransients())
        metadata->transients.push_back(0.0);

    // Always trust measured audio duration over JSON.
    metadata->lengthSec = lengthInSeconds;
    for (const double timeSec : metadata->transients)
    {
        if (std::isfinite(timeSec) && timeSec > 0.0 && timeSec < lengthInSeconds)
        {
            defaultDirectionalFadeMs = timeSec * 1000.0;
            break;
        }
    }

    // Loop tempo controls apply whenever JSON marks a source as a loop.
    warpEnabled = metadata->warp || metadata->loop;

    // One-shots use markers to time the Follow fade. Loop and warp sounds
    // use markers as individual hits, independently of Punch settings.
    const bool oneShot = isOneShot();
    if (metadata->hasTransientJson)
        for (const double time : metadata->transients)
        {
            if (!std::isfinite(time) || time < 0.0 || time >= lengthInSeconds)
                continue;
            if (!oneShot)
                noiseTriggerPoints.push_back({ time, 0.0f });
            else if (time > 0.0)
                oneShotNoiseTransientFrames.push_back(time * sourceSampleRate);
        }
    std::sort(oneShotNoiseTransientFrames.begin(), oneShotNoiseTransientFrames.end());
    std::sort(noiseTriggerPoints.begin(), noiseTriggerPoints.end(),
        [](const auto& a, const auto& b) { return a.timeSeconds < b.timeSeconds; });
    noiseTriggerPoints.erase(std::unique(noiseTriggerPoints.begin(), noiseTriggerPoints.end(),
        [](const auto& a, const auto& b) { return a.timeSeconds == b.timeSeconds; }),
        noiseTriggerPoints.end());
    if (noiseTriggerPoints.empty())
        noiseTriggerPoints.push_back({ 0.0, 0.0f });

    for (size_t i = 0; i < noiseTriggerPoints.size(); ++i)
    {
        auto& point = noiseTriggerPoints[i];
        const double nextTime = i + 1 < noiseTriggerPoints.size()
            ? noiseTriggerPoints[i + 1].timeSeconds : lengthInSeconds;
        const double endTime = oneShot ? lengthInSeconds
            : std::min(nextTime, point.timeSeconds + 0.05);
        const int startFrame = static_cast<int>(juce::jlimit(0.0, static_cast<double>(numSamples),
            point.timeSeconds * sourceSampleRate));
        const int endFrame = static_cast<int>(juce::jlimit(static_cast<double>(startFrame),
            static_cast<double>(numSamples), std::ceil(endTime * sourceSampleRate)));
        for (int ch = 0; ch < juce::jmin(2, data.getNumChannels()); ++ch)
            for (int frame = startFrame; frame < endFrame; ++frame)
            {
                const float value = data.getSample(ch, frame);
                if (std::isfinite(value))
                    point.peak = std::max(point.peak, std::abs(value));
            }
    }

    DBG("PercussionSound: metadata prepared for " << wavResourceNameForMetadata
        << " (hasTransientJson=" << (metadata->hasTransientJson ? "true" : "false")
        << ", sampleRate=" << metadata->sampleRate
        << ", lengthSec=" << metadata->lengthSec
        << ", transients=" << metadata->transients.size()
        << ", loop=" << (metadata->loop ? "true" : "false")
        << ", ignoreTransientShaper=" << (metadata->ignoreTransientShaper ? "true" : "false")
        << ", warp=" << (metadata->warp ? "true" : "false") << ")");
}

int PercussionSound::getOneShotNoiseAttackIntervals(int startFrame, int endFrame,
                                                     double framesPerOutputFrame) const noexcept
{
    if (!std::isfinite(framesPerOutputFrame) || framesPerOutputFrame <= 0.0)
        return -1;

    const auto transient = std::lower_bound(oneShotNoiseTransientFrames.begin(),
                                            oneShotNoiseTransientFrames.end(), startFrame);
    if (transient == oneShotNoiseTransientFrames.end() || *transient >= endFrame)
        return -1;

    const double intervals = std::ceil((*transient - startFrame) / framesPerOutputFrame);
    return static_cast<int>(std::min(intervals, static_cast<double>(std::numeric_limits<int>::max())));
}

double PercussionSound::quantizeWarpBpm(double hostBpm) noexcept
{
    const double safeBpm = juce::jmax(1.0, hostBpm);
    return std::round(safeBpm / warpBpmQuantum) * warpBpmQuantum;
}

double PercussionSound::quantizeWarpPitchRatio(double pitchRatio) noexcept
{
    const double safePitchRatio = juce::jmax(1.0e-9, pitchRatio);
    const double semitones = 12.0 * std::log2(safePitchRatio);
    const double quantizedSemitones = std::round(semitones / warpPitchSemitoneQuantum)
                                    * warpPitchSemitoneQuantum;

    if (std::abs(quantizedSemitones) < warpPitchSemitoneQuantum * 0.5)
        return 1.0;

    return std::pow(2.0, quantizedSemitones / 12.0);
}

double PercussionSound::warpBaseBpmForTarget(double targetBpm) const noexcept
{
    juce::ignoreUnused(targetBpm);
    return juce::jmax(1.0, originalBpm);
}

double PercussionSound::warpTimeRatioForTarget(double targetBpm) const noexcept
{
    return warpBaseBpmForTarget(targetBpm) / juce::jmax(1.0, targetBpm);
}

void PercussionSound::setVelocityLayerInfo(int groupIndex,
                                            int groupCount,
                                            int minVelocity,
                                            int maxVelocity) noexcept
{
    velocityGroupCount = juce::jmax(1, groupCount);
    velocityGroupIndex = juce::jlimit(1, velocityGroupCount, groupIndex);
    velocityMin = juce::jlimit(1, 127, minVelocity);
    velocityMax = juce::jlimit(1, 127, maxVelocity);
    if (velocityMax < velocityMin)
        velocityMax = velocityMin;
}

std::unique_ptr<PercussionSound::WarpedCache> PercussionSound::renderWarpedCache(double hostBpm,
                                                                                 double pitchRatio,
                                                                                 const std::function<bool()>& shouldCancel) const
{
    if (metadata == nullptr || shouldCancel())
        return nullptr;

    const int srcChannels = juce::jlimit(1, 2, data.getNumChannels());
    const int srcSamples  = data.getNumSamples();

    if (srcSamples <= 0)
        return nullptr;

    auto cache = std::make_unique<WarpedCache>();
    cache->bpm = hostBpm;
    cache->pitchRatio = quantizeWarpPitchRatio(pitchRatio);
    // Warp cache must always use actual audio sample rate, not JSON metadata sampleRate.
    // JSON sampleRate can differ from the loaded WAV rate and would bias pitch.
    cache->sourceSampleRate = juce::jmax(1.0, sourceSampleRate);

    const double timeRatio = warpTimeRatioForTarget(hostBpm);
    cache->timeRatio = timeRatio;
    const double outputLength = std::round((double) srcSamples * timeRatio);
    if (!std::isfinite(outputLength) || outputLength < 1.0
        || outputLength > (double) std::numeric_limits<int>::max())
        return nullptr;
    const int targetOutputSamples = (int) outputLength;

    const auto opts =
        RubberBand::RubberBandStretcher::OptionProcessOffline
      | RubberBand::RubberBandStretcher::OptionThreadingNever
      | RubberBand::RubberBandStretcher::OptionTransientsCrisp
      | RubberBand::RubberBandStretcher::OptionDetectorPercussive
      | RubberBand::RubberBandStretcher::OptionWindowShort
      | RubberBand::RubberBandStretcher::OptionChannelsTogether;

    RubberBand::RubberBandStretcher stretcher(
        (size_t) cache->sourceSampleRate,
        (size_t) srcChannels,
        opts,
        timeRatio,
        cache->pitchRatio);

    // RubberBand's offline pitch shift stretches to timeRatio * pitchRatio,
    // then resamples back to timeRatio. Key-frame targets must live in that
    // pre-resample stretch domain or pitched loop transients drift in tempo.
    const double keyFrameTargetRatio = timeRatio * cache->pitchRatio;

    // Key-frame map from transient list (source frame -> pre-resample stretched frame)
    std::map<size_t, size_t> keyFrames;
    keyFrames[0] = 0;

    const double sr = cache->sourceSampleRate;
    for (double t : metadata->transients)
    {
        if (!std::isfinite(t) || t <= 0.0 || t >= (double) srcSamples / sr)
            continue;

        const size_t srcFrame = (size_t) std::floor(t * sr);
        const size_t dstFrame = (size_t) std::llround((double) srcFrame * keyFrameTargetRatio);
        if (srcFrame > 0 && srcFrame < (size_t) srcSamples)
            keyFrames[srcFrame] = dstFrame;
    }

    const size_t lastSrc = (size_t) srcSamples;
    keyFrames[lastSrc] = (size_t) std::llround((double) lastSrc * keyFrameTargetRatio);

    stretcher.setTimeRatio(timeRatio);
    stretcher.setPitchScale(cache->pitchRatio);
    stretcher.setExpectedInputDuration((size_t) srcSamples);
    stretcher.setKeyFrameMap(keyFrames);

    constexpr int chunkSize = 1024;
    stretcher.setMaxProcessSize(chunkSize);
    std::array<const float*, 2> inPtrs {};
    for (int offset = 0; offset < srcSamples; offset += chunkSize)
    {
        if (shouldCancel())
            return nullptr;
        const int count = juce::jmin(chunkSize, srcSamples - offset);
        inPtrs[0] = data.getReadPointer(0, offset);
        inPtrs[1] = (srcChannels > 1) ? data.getReadPointer(1, offset) : inPtrs[0];
        stretcher.study(inPtrs.data(), (size_t) count, offset + count == srcSamples);
    }
    for (int offset = 0; offset < srcSamples; offset += chunkSize)
    {
        if (shouldCancel())
            return nullptr;
        const int count = juce::jmin(chunkSize, srcSamples - offset);
        inPtrs[0] = data.getReadPointer(0, offset);
        inPtrs[1] = (srcChannels > 1) ? data.getReadPointer(1, offset) : inPtrs[0];
        stretcher.process(inPtrs.data(), (size_t) count, offset + count == srcSamples);
    }

    if (shouldCancel())
        return nullptr;

    const size_t pad = (size_t)(stretcher.getStartDelay() + stretcher.getLatency() + 128);
    size_t estimatedOut = (size_t) targetOutputSamples + pad;
    estimatedOut = juce::jmax<size_t>(estimatedOut, (size_t) srcSamples);
    if (estimatedOut > (size_t) std::numeric_limits<int>::max())
        return nullptr;

    cache->buffer.setSize(srcChannels, (int) estimatedOut, false, true, true);

    std::array<float*, 2> outPtrs {};
    size_t written = 0;
    int safety = 0;

    while (safety < 4096)
    {
        if (shouldCancel())
            return nullptr;
        const int availableFrames = stretcher.available();
        if (availableFrames <= 0)
            break;

        const size_t available = (size_t) availableFrames;
        const size_t needed = written + available;
        if (needed > (size_t) std::numeric_limits<int>::max())
            return nullptr;
        if ((size_t) cache->buffer.getNumSamples() < needed)
            cache->buffer.setSize(srcChannels, (int) needed, true, true, true);

        outPtrs[0] = cache->buffer.getWritePointer(0, (int) written);
        outPtrs[1] = (srcChannels > 1) ? cache->buffer.getWritePointer(1, (int) written)
                                       : outPtrs[0];

        const size_t got = stretcher.retrieve(outPtrs.data(), available);
        written += got;

        if (got == 0)
            break;

        ++safety;
    }

    if (written < (size_t) targetOutputSamples)
    {
        const int clearStart = (int) written;
        cache->buffer.clear(clearStart, targetOutputSamples - clearStart);
    }

    cache->buffer.setSize(srcChannels, targetOutputSamples, true, true, true);
    return cache;
}

bool PercussionSound::appliesToNote(int midiNoteNumber)
{
    return midiNotes[midiNoteNumber];
}

bool PercussionSound::appliesToChannel(int midiChannel)
{
    juce::ignoreUnused(midiChannel);
    return true; // applies to all channels
}
