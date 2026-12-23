#include "SustainTailShaper.h"

#include <algorithm>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>

void SustainTailShaper::setMetadata(const SampleMetadata* newMetadata) noexcept
{
    metadata = newMetadata;
    currentTransientIndex = 0;
    warpEnabled = metadata != nullptr && (metadata->warp || metadata->loop);
    wrappedFirstTransientSec = std::numeric_limits<double>::infinity();
    previousLoopTailSec = 0.0;
    preparedAmount = -1.0f;
}

void SustainTailShaper::wrapLoop() noexcept
{
    currentTransientIndex = 0;
    previousLoopTailSec = 0.0;

    if (metadata == nullptr || !std::isfinite(wrappedFirstTransientSec))
        return;

    const auto& transients = metadata->transients;
    const auto end = std::lower_bound(transients.begin(), transients.end(), regionEndSec);
    if (end != transients.begin() && *(end - 1) >= regionStartSec)
        previousLoopTailSec = regionEndSec - *(end - 1);
}

void SustainTailShaper::prepareRegion(float amount, double fadeSeconds,
                                      double startSec, double endSec,
                                      double nextLoopStartSec, double nextLoopEndSec) noexcept
{
    linearFadeSeconds = std::isfinite(fadeSeconds) ? juce::jmax(0.0, fadeSeconds) : 0.0;
    regionStartSec = startSec;
    regionEndSec = endSec;
    wrappedFirstTransientSec = std::numeric_limits<double>::infinity();

    if (metadata == nullptr || metadata->transients.empty())
        return;

    const double first = metadata->transients.front();
    if (warpEnabled && first >= nextLoopStartSec && first < nextLoopEndSec)
        wrappedFirstTransientSec = endSec + (first - nextLoopStartSec);

    if (amount == preparedAmount)
        return;
    preparedAmount = amount;
    if (!shouldShape(amount))
        return;

    const double aRaw = juce::jlimit(0.0, 1.0, static_cast<double>(amount));
    constexpr double lowerKnee = 0.5;
    constexpr double lowerResponseAtHalf = 0.30;
    constexpr double lowerCurve = 2.5;
    constexpr double upperCurve = 1.1;
    const double response = aRaw <= lowerKnee
        ? lowerResponseAtHalf * std::pow(aRaw / lowerKnee, lowerCurve)
        : lowerResponseAtHalf
            + (1.0 - lowerResponseAtHalf) * std::pow((aRaw - lowerKnee) / (1.0 - lowerKnee), upperCurve);

    holdFraction = std::pow(1.0 - response, 15.0);
    protectedSeconds = 0.012 * response;
    constexpr double minSlope = 0.2;
    const double maxSlope = metadata->transients.size() <= 1 ? 45.0 : 14.0;
    decaySlope = minSlope + (maxSlope - minSlope) * response;
    decayEnd = std::exp(-decaySlope);
}

bool SustainTailShaper::shouldShape(float amount) const noexcept
{
    return metadata != nullptr
        && !metadata->ignoreTransientShaper
        && !metadata->transients.empty()
        && amount > 0.0f;
}

float SustainTailShaper::getMakeupGain(float amount, bool hasTransientData) noexcept
{
    constexpr float maxSustainShortenMakeupDb = 3.0f;
    return hasTransientData && amount > 0.0f
        ? juce::Decibels::decibelsToGain(amount * maxSustainShortenMakeupDb) : 1.0f;
}

double SustainTailShaper::getDecayGain(double distance, double duration) const noexcept
{
    if (!std::isfinite(duration) || duration <= 0.0)
        return 1.0;

    const double hold = juce::jmax(holdFraction * duration, juce::jmin(duration, protectedSeconds));
    if (distance <= hold)
        return 1.0;
    if (distance >= duration)
        return 0.0;

    const double progress = (distance - hold) / juce::jmax(1e-9, duration - hold);
    const double gain = (std::exp(-decaySlope * progress) - decayEnd) / (1.0 - decayEnd);
    return juce::jlimit(0.0, 1.0, gain);
}

float SustainTailShaper::getGain(double timeSec) noexcept
{
    if (!shouldShape(preparedAmount) || !std::isfinite(timeSec))
        return 1.0f;

    const auto& transients = metadata->transients;
    const double first = transients.front();
    if (timeSec < first)
    {
        if (first >= regionEndSec)
            return 1.0f;
        const double duration = previousLoopTailSec + (first - regionStartSec);
        const double distanceToFirst = first - timeSec;
        const double fadeIn = getDecayGain(distanceToFirst, duration);
        // Continue the same pair of curves on the far side of a loop wrap.
        const double fadeOut = previousLoopTailSec > 0.0
            ? getDecayGain(duration - distanceToFirst, duration) : 0.0;
        return static_cast<float>(juce::jmax(fadeIn, fadeOut));
    }

    if (timeSec < transients[currentTransientIndex]
        || (currentTransientIndex + 1 < transients.size()
            && timeSec >= transients[currentTransientIndex + 1]))
    {
        const auto next = std::upper_bound(transients.begin(), transients.end(), timeSec);
        currentTransientIndex = next == transients.begin() ? 0
            : static_cast<std::size_t>(next - transients.begin() - 1);
    }

    const double current = transients[currentTransientIndex];
    const bool hasNext = currentTransientIndex + 1 < transients.size();
    const double next = hasNext ? transients[currentTransientIndex + 1] : metadata->lengthSec;
    const bool nextIsPlayed = hasNext && next < regionEndSec;

    if (!nextIsPlayed && current >= regionStartSec && current < regionEndSec
        && std::isfinite(wrappedFirstTransientSec))
    {
        const double duration = wrappedFirstTransientSec - current;
        return static_cast<float>(juce::jmax(getDecayGain(timeSec - current, duration),
            getDecayGain(wrappedFirstTransientSec - timeSec, duration)));
    }

    const double decay = getDecayGain(timeSec - current, next - current);
    if (!nextIsPlayed)
        return static_cast<float>(decay);

    const double distanceToNext = next - timeSec;
    if (warpEnabled)
    {
        const double fadeIn = linearFadeSeconds > 0.0 && distanceToNext < linearFadeSeconds
            ? juce::jlimit(0.0, 1.0, 1.0 - distanceToNext / linearFadeSeconds) : 0.0;
        return static_cast<float>(juce::jmax(decay, fadeIn));
    }

    const double fadeIn = getDecayGain(distanceToNext, next - juce::jmax(current, regionStartSec));
    return static_cast<float>(current < regionStartSec ? fadeIn : juce::jmax(decay, fadeIn));
}
