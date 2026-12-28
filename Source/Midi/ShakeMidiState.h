#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cmath>

// Single message-thread producer, single audio-thread consumer. No buffers or
// ownership cross this boundary. Overflow drops new hits, never note-offs.
class ShakeMidiState
{
public:
    static constexpr int maxTriggersPerBlock = 32;
    static constexpr int maxEvents = 128 + 3 * maxTriggersPerBlock;
    static_assert(maxEvents * (3 + sizeof(int32_t) + sizeof(uint16_t)) <= 2048);
    struct Event
    {
        juce::MidiMessage message;
        int position = 0;
        bool resetSequence = false;
        bool previewOriginal = false;
    };

    explicit ShakeMidiState(int midiChannel = 1) noexcept : channel(midiChannel) {}

    // Message thread only. A new session invalidates commands for the old target.
    void setTarget(int primaryNote, int alternateNote, int accentNote = -1) noexcept
    {
        const auto encode = [](int note) { return note >= 0 && note <= 127 ? static_cast<uint64_t>(note + 1) : 0; };
        const auto previous = target.load(std::memory_order_relaxed);
        // The three low bytes hold the notes plus one, or zero if disabled.
        const uint64_t generation = (previous >> 24) + 1;
        const auto primary = encode(primaryNote);
        const auto alternate = primary != 0 ? encode(alternateNote) : 0;
        const auto accent = primary != 0 ? encode(accentNote) : 0;
        target.store((generation << 24) | (accent << 16) | (alternate << 8) | primary,
                     std::memory_order_release);
    }

    bool trigger(int velocity, size_t noteIndex) noexcept
    {
        if (noteIndex >= 3)
            return false;
        const auto session = target.load(std::memory_order_acquire);
        const int note = static_cast<int>((session >> (8 * noteIndex)) & 0xff) - 1;
        return enqueue(session, note, velocity);
    }

    // Message thread only. An audition chooses its note directly.
    bool triggerNote(int note, int velocity, bool previewOriginal = false) noexcept
    {
        return enqueue(target.load(std::memory_order_acquire), note, velocity, previewOriginal);
    }

    // Message thread only. A new press replaces the previous requested hold.
    uint32_t startHeldNote(int note, int velocity, bool previewOriginal = false) noexcept
    {
        if (++nextHold == 0)
            ++nextHold;
        requestedHold.store(nextHold, std::memory_order_relaxed);
        if (enqueue(target.load(std::memory_order_acquire), note, velocity, previewOriginal, nextHold))
            return nextHold;
        releaseHeldNote(nextHold);
        return 0;
    }

    // A release must reach audio even if the hit queue is full.
    void releaseHeldNote(uint32_t hold) noexcept
    {
        if (requestedHold.load(std::memory_order_relaxed) == hold)
            requestedHold.store(0, std::memory_order_relaxed);
    }

    void cancelAuditions() noexcept
    {
        setTarget(-1, -1);
        requestedHold.store(0, std::memory_order_relaxed);
    }

    void resetForPlayback() noexcept
    {
        resetGeneration.fetch_add(1, std::memory_order_relaxed);
        // The producer may still be running. Invalidate its previous commands
        // with a generation rather than mutating its queue index or target.
        for (auto& frames : noteOffFrames)
            if (frames > 0)
                frames = 1;
        releaseActiveHold();
        discardQueued();
    }

    uint32_t getResetGeneration() const noexcept { return resetGeneration.load(std::memory_order_relaxed); }

    void prepare(double rate) noexcept
    {
        const double safeRate = std::isfinite(rate) && rate >= 1000.0 && rate <= 768000.0 ? rate : 44100.0;
        sampleRate = safeRate;
        gateFrames = juce::jmax(1, static_cast<int>(std::round(safeRate * 0.03)));
        resetForPlayback();
    }

    void beginBlock(int frames, bool allowQueuedTriggers, double nowMs, bool allowInputTriggers = false) noexcept
    {
        eventCount = 0;
        if (frames <= 0)
            return;

        const auto end = writeIndex.load(std::memory_order_acquire);
        const auto hold = requestedHold.load(std::memory_order_relaxed);
        if (!allowQueuedTriggers || hold != activeHold)
            releaseActiveHold();

        const bool keepGates = allowQueuedTriggers || allowInputTriggers;
        for (int note = 0; note < 128; ++note)
        {
            auto& remaining = noteOffFrames[static_cast<size_t>(note)];
            if (remaining <= 0)
                continue;
            if (!keepGates || remaining <= frames)
            {
                append(juce::MidiMessage::noteOff(channel, note), keepGates ? remaining - 1 : 0);
                remaining = 0;
            }
            else
                remaining -= frames;
        }

        auto read = readIndex.load(std::memory_order_relaxed);
        int consumed = 0;
        double firstTriggerMs = -1.0;
        while (read != end && consumed++ < maxTriggersPerBlock)
        {
            const auto command = queue[read];
            read = (read + 1) % queueSize;
            const auto session = target.load(std::memory_order_acquire);
            const auto commandHold = command.hold == hold ? hold : 0;
            if (!allowQueuedTriggers || command.session != session
                || command.reset != getResetGeneration()
                || (commandHold == 0 && nowMs - command.timeMs > 250.0))
                continue;
            const int note = command.note;
            if (firstTriggerMs < 0.0)
                firstTriggerMs = command.timeMs;
            // Start the first queued hit immediately and preserve relative
            // timing when several hits arrived between callbacks.
            const int position = static_cast<int>(std::round(juce::jlimit(0.0,
                static_cast<double>(frames - 1), (command.timeMs - firstTriggerMs) * sampleRate * 0.001)));
            addTrigger(frames, position, note, command.velocity, session != lastAcceptedSession,
                       command.previewOriginal, commandHold);
            lastAcceptedSession = session;
        }
        readIndex.store(read, std::memory_order_release);
    }

    // Audio input and queued gestures are mutually exclusive within a block.
    // The input caller shares the same maxTriggersPerBlock event budget.
    void addInputTrigger(int frames, int position, int note, int velocity) noexcept
    {
        addTrigger(frames, position, note, velocity, false);
    }

    int size() const noexcept { return eventCount; }
    const Event& get(int index) const noexcept { return events[static_cast<size_t>(index)]; }

    // For the pinned JUCE VST3/AU wrappers: both reserve >=2048 MIDI bytes
    // before rendering. <=224 three-byte events need <=2016 bytes. No swap or
    // resize is performed, so that capacity cannot be lost between callbacks.
    void writeOutput(juce::MidiBuffer& output, bool supportedWrapper) const
    {
        output.clear();
        if (supportedWrapper)
            for (int i = 0; i < eventCount; ++i)
                output.addEvent(events[static_cast<size_t>(i)].message, events[static_cast<size_t>(i)].position);
    }

private:
    struct Command
    {
        uint64_t session = 0;
        int velocity = 1;
        uint32_t reset = 0;
        double timeMs = 0.0;
        int note = 0;
        bool previewOriginal = false;
        uint32_t hold = 0;
    };
    static constexpr unsigned queueSize = 128;
    bool enqueue(uint64_t session, int note, int velocity, bool previewOriginal = false, uint32_t hold = 0) noexcept
    {
        if (note < 0 || note >= 128)
            return false;
        const auto write = writeIndex.load(std::memory_order_relaxed);
        const auto next = (write + 1) % queueSize;
        if (next == readIndex.load(std::memory_order_acquire))
            return false;
        queue[write] = { session, juce::jlimit(1, 127, velocity), getResetGeneration(),
                         juce::Time::getMillisecondCounterHiRes(), note, previewOriginal, hold };
        writeIndex.store(next, std::memory_order_release);
        return true;
    }

    void discardQueued() noexcept
    { readIndex.store(writeIndex.load(std::memory_order_acquire), std::memory_order_release); }

    void releaseActiveHold() noexcept
    {
        if (heldNote >= 0)
            noteOffFrames[static_cast<size_t>(heldNote)] = 1;
        heldNote = -1;
        activeHold = 0;
    }

    void addTrigger(int frames, int position, int note, int velocity, bool resetSequence,
                    bool previewOriginal = false, uint32_t hold = 0) noexcept
    {
        if (heldNote == note)
            releaseActiveHold();
        auto& remaining = noteOffFrames[static_cast<size_t>(note)];
        // Close an overlapping generated note before retriggering it.
        // A previously scheduled later note-off for this note is removed.
        for (int i = 0; i < eventCount;)
        {
            const auto& event = events[static_cast<size_t>(i)];
            if (event.message.isNoteOff() && event.position > position && event.message.getNoteNumber() == note)
            {
                for (int j = i + 1; j < eventCount; ++j)
                    events[static_cast<size_t>(j - 1)] = events[static_cast<size_t>(j)];
                --eventCount;
                remaining = 1;
            }
            else
                ++i;
        }
        if (remaining > 0)
            append(juce::MidiMessage::noteOff(channel, note), position);
        append(juce::MidiMessage::noteOn(channel, note, static_cast<juce::uint8>(velocity)),
               position, resetSequence, previewOriginal);
        if (hold != 0)
        {
            heldNote = note;
            activeHold = hold;
            remaining = 0;
        }
        else if (gateFrames <= frames - position)
        {
            append(juce::MidiMessage::noteOff(channel, note), position + gateFrames - 1);
            remaining = 0;
        }
        else
            remaining = gateFrames - (frames - position);
    }

    void append(juce::MidiMessage message, int position, bool resetSequence = false,
                bool previewOriginal = false) noexcept
    {
        jassert(eventCount < maxEvents);
        int index = eventCount++;
        while (index > 0 && events[static_cast<size_t>(index - 1)].position > position)
        {
            events[static_cast<size_t>(index)] = events[static_cast<size_t>(index - 1)];
            --index;
        }
        events[static_cast<size_t>(index)] = { message, position, resetSequence, previewOriginal };
    }

    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    static_assert(std::atomic<uint32_t>::is_always_lock_free);
    std::array<Command, queueSize> queue {};
    std::atomic<unsigned> readIndex { 0 }, writeIndex { 0 };
    std::atomic<uint64_t> target { 0 };
    uint64_t lastAcceptedSession = 0;
    std::atomic<uint32_t> resetGeneration { 0 };
    std::atomic<uint32_t> requestedHold { 0 };
    uint32_t nextHold = 0; // Message-thread token counter.
    uint32_t activeHold = 0; // Audio thread only while prepared.
    int heldNote = -1;
    std::array<int, 128> noteOffFrames {};
    std::array<Event, maxEvents> events;
    const int channel;
    int gateFrames = 1323;
    double sampleRate = 44100.0;
    int eventCount = 0;
};
