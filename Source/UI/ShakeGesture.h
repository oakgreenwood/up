#pragma once

#include <juce_graphics/juce_graphics.h>
#include <cmath>

// Message-thread motion detector. The first stroke defines the U direction.
// A pause lets the next stroke use either direction on the same axis.
class ShakeGesture
{
public:
    enum class Note : size_t { up, down, accent };

    struct Hit
    {
        int velocity;
        Note note;
    };

    void reset() noexcept
    {
        resetStrokeHistory();
        hasDirection = false;
        lastAccentMs = -1.0;
    }
    void rebase() noexcept
    {
        hasPosition = false;
        clearStroke();
        canRepeatDirection = true;
    }

    void resetStrokeHistory() noexcept
    {
        rebase();
        lastHitMs = -1.0;
        lastUpVelocity = 0;
        lastUpMeasuredVelocity = 0;
        previousDownAccentVelocity = 0;
        replaceNextDown = false;
    }

    double getFallbackDeadlineMs() const noexcept { return fallbackDeadlineMs; }

    template <typename SendHit>
    void move(juce::Point<float> position, double timeMs, float width,
              juce::Range<int> v3VelocityRange,
              bool previousDownStarted, SendHit&& sendHit)
    {
        if (!hasPosition || (!hasDirection && fallbackDeadlineMs == 0.0 && timeMs - lastMoveMs > 100.0))
        {
            rebase();
            lastPosition = position;
            lastMoveMs = lastMovementMs = timeMs;
            hasPosition = true;
            return;
        }

        const auto delta = position - lastPosition;
        const double elapsed = timeMs - lastMoveMs;
        lastPosition = position;
        lastMoveMs = timeMs;
        const float distance = delta.getDistanceFromOrigin();
        if (elapsed <= 0.0 || !std::isfinite(elapsed) || !std::isfinite(distance) || distance == 0.0f)
            return;

        const bool afterPause = timeMs - lastMovementMs >= 30.0;
        const double movementStartMs = afterPause ? timeMs : juce::jmax(lastHitMs, timeMs - elapsed);
        if (!canRepeatDirection && afterPause)
        {
            canRepeatDirection = true;
            if (fallbackDeadlineMs == 0.0)
                clearStroke();
        }
        lastMovementMs = timeMs;

        if (!hasDirection)
        {
            if (initialTravel.x * delta.x + initialTravel.y * delta.y < 0.0f)
                clearStroke();
            initialTravel += delta;
        }
        else
        {
            const float projected = delta.x * upDirection.x + delta.y * upDirection.y;
            const bool down = projected < 0.0f;
            if (std::abs(projected) <= 0.35f * distance || (!canRepeatDirection && down == lastStrokeDown))
            {
                clearStroke();
                return;
            }
            if (alongTravel != 0.0f && (alongTravel < 0.0f) != down)
                clearStroke();
            alongTravel += projected;
        }

        if (strokeStartMs < 0.0)
            strokeStartMs = movementStartMs;

        const float travel = getStrokeTravel();
        if (travel >= static_cast<float>(strokeTravelPx) && canTriggerAt(timeMs))
        {
            emitHit(timeMs, width, juce::jmax(1.0, timeMs - strokeStartMs),
                    false, v3VelocityRange, previousDownStarted, sendHit);
            return;
        }

        const float minimumFallbackTravel = juce::jmax(3.0f, 0.25f * static_cast<float>(strokeTravelPx));
        if (fallbackDeadlineMs == 0.0 && travel >= minimumFallbackTravel)
            fallbackDeadlineMs = strokeStartMs + strokeTimeoutMs;
        finishFallback(timeMs, width, v3VelocityRange, previousDownStarted, sendHit);
    }

    template <typename SendHit>
    void finishFallback(double timeMs, float width, juce::Range<int> v3VelocityRange,
                        bool previousDownStarted, SendHit&& sendHit)
    {
        if (fallbackDeadlineMs == 0.0 || timeMs < fallbackDeadlineMs)
            return;

        const double measurementMs = juce::jmax(lastMovementMs, fallbackDeadlineMs) - strokeStartMs;
        emitHit(timeMs, width, measurementMs,
                true, v3VelocityRange, previousDownStarted, sendHit);
    }

private:
    static constexpr int strokeTravelPx = 20;
    static constexpr int strokeTimeoutMs = 75;
    static constexpr int accentThresholdPoints = 23;

    void clearStroke() noexcept
    {
        initialTravel = {};
        alongTravel = 0.0f;
        strokeStartMs = -1.0;
        fallbackDeadlineMs = 0.0;
    }

    float getStrokeTravel() const noexcept
    {
        return hasDirection ? std::abs(alongTravel) : initialTravel.getDistanceFromOrigin();
    }

    bool canTriggerAt(double timeMs) const noexcept
    {
        return lastHitMs < 0.0 || timeMs - lastHitMs >= 12.0;
    }

    template <typename SendHit>
    void emitHit(double timeMs, float width, double measurementMs,
                 bool fallback, juce::Range<int> v3VelocityRange,
                 bool previousDownStarted, SendHit&& sendHit)
    {
        if (lastHitMs >= 0.0 && timeMs - lastHitMs >= 2000.0)
        {
            lastHitMs = -1.0;
            lastUpVelocity = 0;
            lastUpMeasuredVelocity = 0;
            previousDownAccentVelocity = 0;
            replaceNextDown = false;
        }

        const double speed = getStrokeTravel() * 1000.0 / measurementMs;
        if (!std::isfinite(speed))
        {
            clearStroke();
            return;
        }

        const bool downStroke = alongTravel < 0.0f;
        constexpr double maxVelocitySteps = 126.0;
        constexpr double lowSpeedMultiplier = 2.0;
        constexpr double fullSpeedMultiplier = 1.4;
        constexpr double transitionVelocityFraction = (70.0 - 1.0) / maxVelocitySteps;
        constexpr double transitionSpeed = lowSpeedMultiplier * transitionVelocityFraction * transitionVelocityFraction;
        const double editorWidth = juce::jmax(1.0f, width);
        const double referenceSpeed = 2.0 * editorWidth;
        const double normalizedSpeed = speed / referenceSpeed;
        const double blend = juce::jlimit(0.0, 1.0,
            (normalizedSpeed - transitionSpeed) / (fullSpeedMultiplier - transitionSpeed));
        const double speedMultiplier = lowSpeedMultiplier + blend * (fullSpeedMultiplier - lowSpeedMultiplier);
        const double velocitySteps = std::round(maxVelocitySteps * std::sqrt(normalizedSpeed / speedMultiplier));
        const int measuredVelocity = 1 + static_cast<int>(juce::jmin(maxVelocitySteps, velocitySteps));
        constexpr int maxVelocityChange = 20;
        constexpr int maxLinkedDownOffset = 5;
        const bool linkedDown = downStroke && lastUpVelocity > 0;
        int velocity = measuredVelocity;
        if (linkedDown)
            velocity = juce::jlimit(lastUpVelocity - maxLinkedDownOffset, lastUpVelocity + maxLinkedDownOffset, measuredVelocity);
        else if (lastHitMs >= 0.0)
            velocity = juce::jlimit(lastHitVelocity - maxVelocityChange, lastHitVelocity + maxVelocityChange, measuredVelocity);

        // Accent linking uses the measured U so the output limit cannot shift the comparison.
        const int downAccentVelocity = linkedDown
            ? juce::jlimit(lastUpMeasuredVelocity - maxLinkedDownOffset,
                           lastUpMeasuredVelocity + maxLinkedDownOffset, measuredVelocity)
            : measuredVelocity;
        constexpr double accentIntervalMs = 1200.0;
        const bool previousHitInV3 = lastHitMs >= 0.0 && v3VelocityRange.contains(lastHitVelocity);
        const bool accentCooldownReady = lastAccentMs < 0.0 || timeMs - lastAccentMs >= accentIntervalMs;
        const int accentDifferencePoints = measuredVelocity - previousDownAccentVelocity;
        const bool accentedUp = previousDownStarted && !previousHitInV3
            && !downStroke && !replaceNextDown && previousDownAccentVelocity > 0
            && accentCooldownReady && accentDifferencePoints >= accentThresholdPoints;
        Note note = Note::up;
        if (accentedUp)
            note = Note::accent;
        else if (downStroke && !replaceNextDown)
            note = Note::down;

        const Hit hit { velocity, note };
        if (!sendHit(hit))
        {
            rebase();
            return;
        }

        if (!hasDirection)
        {
            upDirection = initialTravel / initialTravel.getDistanceFromOrigin();
            hasDirection = true;
        }
        clearStroke();
        if (fallback)
            lastMovementMs = timeMs;
        lastStrokeDown = downStroke;
        canRepeatDirection = false;
        lastHitMs = timeMs;
        lastHitVelocity = velocity;
        if (!downStroke)
        {
            lastUpVelocity = velocity;
            lastUpMeasuredVelocity = measuredVelocity;
        }
        if (accentedUp)
        {
            lastAccentMs = timeMs;
            replaceNextDown = true;
        }
        else if (downStroke)
        {
            previousDownAccentVelocity = downAccentVelocity;
            replaceNextDown = false;
        }
    }

    juce::Point<float> lastPosition, upDirection, initialTravel;
    float alongTravel = 0.0f;
    double strokeStartMs = -1.0;
    double fallbackDeadlineMs = 0.0;
    double lastMoveMs = 0.0;
    double lastMovementMs = 0.0;
    double lastHitMs = -1.0;
    double lastAccentMs = -1.0;
    int previousDownAccentVelocity = 0;
    int lastHitVelocity = 0;
    int lastUpVelocity = 0;
    int lastUpMeasuredVelocity = 0;
    bool hasPosition = false;
    bool hasDirection = false;
    bool canRepeatDirection = true;
    bool lastStrokeDown = false;
    bool replaceNextDown = false;
};
