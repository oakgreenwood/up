#pragma once

#include <cstddef>
#include <limits>

#include "../SampleMetadata.h"

class SustainTailShaper
{
public:
    void setMetadata(const SampleMetadata* newMetadata) noexcept;
    const SampleMetadata* getMetadata() const noexcept { return metadata; }

    void wrapLoop() noexcept;
    void prepareRegion(float amount, double linearFadeSeconds,
                       double startSec, double endSec,
                       double nextLoopStartSec, double nextLoopEndSec) noexcept;
    bool shouldShape(float amount) const noexcept;
    float getGain(double timeSec) noexcept;

    static float getMakeupGain(float amount, bool hasTransientData) noexcept;

private:
    double getDecayGain(double distance, double duration) const noexcept;

    const SampleMetadata* metadata = nullptr;
    std::size_t currentTransientIndex = 0;
    bool warpEnabled = false;
    double linearFadeSeconds = 0.0;
    double regionStartSec = 0.0;
    double regionEndSec = 0.0;
    double wrappedFirstTransientSec = std::numeric_limits<double>::infinity();
    double previousLoopTailSec = 0.0;
    float preparedAmount = -1.0f;
    double holdFraction = 1.0;
    double protectedSeconds = 0.0;
    double decaySlope = 0.2;
    double decayEnd = 1.0;
};
