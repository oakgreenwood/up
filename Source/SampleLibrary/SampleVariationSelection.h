#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>
#include <cstdint>
#include <limits>

namespace SampleVariationSelection
{
template <typename Variations>
int choose(const Variations& variations, int lastChoice, juce::Random& rng) noexcept
{
    const int count = static_cast<int>(variations.size());
    if (count <= 1)
        return count - 1;

    auto fewestPlays = std::numeric_limits<std::uint64_t>::max();
    for (int i = 0; i < count; ++i)
        if (i != lastChoice)
            fewestPlays = std::min(fewestPlays, variations[static_cast<size_t>(i)].playCount);

    // Weight by the gap from the least-played eligible variation so the bias
    // stays the same as the overall play counts grow.
    const auto weight = [&] (int index) noexcept
    {
        const auto plays = variations[static_cast<size_t>(index)].playCount;
        return 1.0 / (1.0 + static_cast<double>(plays - fewestPlays));
    };

    double totalWeight = 0.0;
    for (int i = 0; i < count; ++i)
        if (i != lastChoice)
            totalWeight += weight(i);

    double draw = rng.nextDouble() * totalWeight;
    int choice = -1;
    for (int i = 0; i < count; ++i)
    {
        if (i == lastChoice)
            continue;
        choice = i;
        draw -= weight(i);
        if (draw < 0.0)
            break;
    }
    return choice;
}

inline void remember(std::uint64_t& playCount, int& lastChoice, int choice) noexcept
{
    if (playCount < std::numeric_limits<std::uint64_t>::max())
        ++playCount;
    lastChoice = choice;
}
}
