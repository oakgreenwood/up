#pragma once
#include "GrooveSession.h"
#include <algorithm>
#include <bitset>
#include <cmath>
#include <limits>
#include <utility>

// The non-render writer builds one exclusive slot. Audio owns its reader slot
// until the next exchange and never releases the vectors' storage.
class GroovePlayer
{
    struct Event { double beat; int pitch, velocity, slot; };
    struct Timeline
    {
        std::vector<Event> events;
        double length = 0, bpm = 120, countIn = 0, clickBeatLength = 1;
        bool followsProjectBpm = true;
        int beatsPerBar = 4;
        uint64_t request = 0, recordingEpoch = 0, capturedThrough = 0;
    };

public:
    uint64_t publish(const GroovePattern* pattern, uint64_t refreshRequest = 0,
                     uint64_t recordingEpoch = 0, uint64_t capturedThrough = 0,
                     const std::array<int, 128>* slotForPitch = nullptr)
    {
        const std::lock_guard lock(writerMutex);
        if (refreshRequest && !isRequested(refreshRequest)) return 0;
        auto& timeline = timelines[size_t(writer)];
        timeline.request = refreshRequest ? refreshRequest : ++newest;
        const auto request = timeline.request;
        timeline.events.clear();
        timeline.recordingEpoch = recordingEpoch;
        timeline.capturedThrough = capturedThrough;
        timeline.countIn = 0;
        if (pattern)
        {
            timeline.bpm = pattern->bpm;
            timeline.followsProjectBpm = pattern->followsProjectBpm;
            timeline.length = pattern->loopLength();
            timeline.beatsPerBar = pattern->numerator;
            timeline.clickBeatLength = 4.0 / pattern->denominator;
            if (recordingEpoch)
                timeline.countIn = timeline.beatsPerBar * timeline.clickBeatLength;
            for (const auto& note : pattern->notes)
            {
                if (note.start >= timeline.length) continue;
                const int slot = slotForPitch ? note.instrumentSlot(*slotForPitch) : -1;
                timeline.events.push_back({note.start, note.pitch, note.velocity, slot});
                timeline.events.push_back({juce::jmin(note.end, timeline.length), note.pitch, 0, slot});
            }
            std::stable_sort(timeline.events.begin(), timeline.events.end(), [](const Event& a, const Event& b)
            { return a.beat < b.beat || (a.beat == b.beat && a.velocity < b.velocity); });
        }
        const auto publication = (request << requestShift) | uint64_t(writer) | dirtyFlag
                               | (refreshRequest ? refreshFlag : 0);
        writer = int(pending.exchange(publication, std::memory_order_acq_rel) & indexMask);
        return request;
    }

    template<typename Stop>
    void beginBlock(double rate, double projectBpm, Stop stop)
    {
        const auto next = pending.load(std::memory_order_acquire);
        if ((next & dirtyFlag) && (!(next & refreshFlag) || !playing || blockStart <= loopStart || sounding.none()))
            adopt(next, stop, blockStart - loopStart);
        const auto bpm = timeline().followsProjectBpm ? projectBpm : timeline().bpm;
        step = juce::jlimit(double(GroovePattern::minimumBpm), double(GroovePattern::maximumBpm), bpm)
             / (60.0 * (rate >= 1000 && rate <= 768000 ? rate : 44100));
        dispatched = 0;
    }

    int nextPosition() const noexcept
    {
        if (!playing) return std::numeric_limits<int>::max();
        const auto& t = timeline();
        const double beat = cursor < t.events.size() ? t.events[cursor].beat : t.length;
        return positionForBeat(loopStart + beat);
    }

    bool inputFirstOnTie(int position) const noexcept
    {
        if (!recordingEpoch()) return false;
        const auto& t = timeline();
        // A loop boundary and its note-offs must run before the first hit of
        // the next pass. Within a pass, let live input punch out tied hits.
        return cursor < t.events.size() && t.events[cursor].velocity > 0
            && beatAt(position) < loopStart + t.length;
    }

    template<typename Click>
    void forEachMetronomeClick(int frames, Click click) noexcept
    {
        if (!recordingEpoch() || frames <= 0)
            return;

        const auto& t = timeline();
        for (int frame = positionForBeat(nextClickBeat); frame < frames; frame = positionForBeat(nextClickBeat))
        {
            click(frame, clickInBar == 0);
            nextClickBeat += t.clickBeatLength;
            if (++clickInBar == t.beatsPerBar)
                clickInBar = 0;
        }
    }

    template<typename Send, typename Stop>
    void dispatch(Send send, Stop stop)
    {
        const auto& t = timeline();
        if (cursor == t.events.size())
        {
            loopStart += t.length;
            cursor = 0;
            punched.fill(0);
            const auto next = pending.load(std::memory_order_acquire);
            if ((next & refreshFlag) && (next >> requestShift) == t.request) adopt(next, stop, 0);
        }
        else
        {
            const auto& event = t.events[cursor++];
            if (event.velocity == 0 || !juce::isPositiveAndBelow(event.slot, 128)
                || punched[size_t(event.slot)] <= t.capturedThrough)
            {
                sounding.set(size_t(event.pitch), event.velocity != 0);
                soundingSlots[size_t(event.pitch)] = event.slot;
                send(event.velocity > 0 ? juce::MidiMessage::noteOn(15, event.pitch, juce::uint8(event.velocity))
                                        : juce::MidiMessage::noteOff(15, event.pitch));
            }
        }
        if (++dispatched >= 2048)
        {
            reset();
            stop();
        }
    }

    template<typename Release>
    void punch(int slot, uint64_t serial, Release release)
    {
        if (!recordingEpoch() || !juce::isPositiveAndBelow(slot, 128)) return;
        auto& muted = punched[size_t(slot)];
        if (std::exchange(muted, serial) > timeline().capturedThrough || sounding.none()) return;

        for (size_t pitch = 0; pitch < soundingSlots.size(); ++pitch)
            if (sounding.test(pitch) && soundingSlots[pitch] == slot)
            {
                sounding.reset(pitch);
                release(int(pitch));
            }
    }
    void endBlock(int frames) noexcept
    {
        if (!playing || frames <= 0) return;
        blockStart += frames * step;
        const auto& t = timeline();
        if (t.recordingEpoch == 0)
        {
            const auto phase = std::fmod(blockStart, t.length) / t.length;
            // Publish the request and its fractional loop position together.
            auditionClock.store((t.request << 16) | uint64_t(phase * 65535.0), std::memory_order_relaxed);
        }
    }
    double auditionPosition(uint64_t request) const noexcept
    {
        const auto clock = auditionClock.load(std::memory_order_relaxed);
        return request && (clock >> 16) == request ? double(clock & 0xffff) / 65535.0 : -1.0;
    }
    void reset() noexcept
    {
        playing = false;
        stopped.store(timeline().request, std::memory_order_release);
    }
    bool isRequested(uint64_t request) const noexcept
    {
        return request != 0 && newest.load() == request && stopped.load() != request;
    }
    uint64_t recordingEpoch() const noexcept { return playing ? timeline().recordingEpoch : 0; }
    double beatAt(int frame) const noexcept
    {
        const double beat = blockStart + frame * step;
        // Keep a hit on an exact sample-aligned downbeat on the new pass.
        const double boundary = std::round(beat / length()) * length();
        return std::abs(beat - boundary) <= step * 1e-8 ? boundary : beat;
    }
    double length() const noexcept { return timeline().length; }
private:
    int positionForBeat(double beat) const noexcept
    {
        const double frame = std::ceil((beat - blockStart) / step - 1e-8);
        return frame >= std::numeric_limits<int>::max() ? std::numeric_limits<int>::max()
                                                       : int(juce::jmax(0.0, frame));
    }

    template<typename Stop>
    void adopt(uint64_t expected, Stop stop, double phase)
    {
        const int incoming = int(expected & indexMask);
        const auto previousRequest = timeline().request;
        // A new command may supersede a refresh between the load and adoption.
        // Leave it pending for the next block instead of changing clocks mid-block.
        if (!pending.compare_exchange_strong(expected, uint64_t(reader), std::memory_order_acq_rel)) return;
        reader = incoming;
        const auto& t = timeline();
        if (previousRequest != t.request)
        {
            stop();
            sounding.reset();
            phase = 0;
            loopStart = 0;
            blockStart = -t.countIn;
            nextClickBeat = blockStart;
            clickInBar = 0;
            punched.fill(0);
        }
        cursor = phase <= 0 ? 0 : size_t(std::lower_bound(t.events.begin(), t.events.end(), phase,
            [](const Event& event, double beat) { return event.beat < beat; }) - t.events.begin());
        playing = (t.recordingEpoch || !t.events.empty()) && t.request != stopped.load();
    }
    const Timeline& timeline() const noexcept { return timelines[size_t(reader)]; }
    static constexpr uint64_t indexMask = 3, dirtyFlag = 4, refreshFlag = 8;
    static constexpr int requestShift = 4;
    std::atomic<uint64_t> newest {0}, stopped {0};
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    std::mutex writerMutex;
    std::array<Timeline, 3> timelines;
    int writer = 0, reader = 1, dispatched = 0;
    std::atomic<uint64_t> pending {2}, auditionClock {0};
    bool playing = false;
    size_t cursor = 0;
    std::array<uint64_t, 128> punched {};
    std::bitset<128> sounding;
    std::array<int, 128> soundingSlots {};
    double blockStart = 0, loopStart = 0, step = 1;
    double nextClickBeat = 0;
    int clickInBar = 0;
};
