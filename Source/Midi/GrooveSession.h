#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_data_structures/juce_data_structures.h>
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

class GroovePlayer;
enum class GrooveView { normal, recording };

struct GroovePattern
{
    static constexpr int minimumBpm = 20;
    static constexpr int maximumBpm = 999;
    static constexpr int defaultBars = 4;

    struct Note
    {
        double start, end;
        int pitch, velocity, channel, slot;
        bool recorded = false;

        int instrumentSlot(const std::array<int, 128>& slotForPitch) const noexcept
        {
            return slot >= 0 ? slot : slotForPitch[size_t(pitch)];
        }
    };
    juce::String id, name, libraryVersion;
    double bpm = 120.0, length = 0.0;
    bool followsProjectBpm = true;
    int numerator = 4, denominator = 4;
    int bars = 0; // Zero preserves the inferred length of older MIDI grooves.
    bool dirty = false;
    std::vector<Note> notes;

    bool canConfigureTiming() const { return notes.empty(); }
    bool isUnselected() const { return name.isEmpty() && notes.empty(); }
    static GroovePattern emptyForMeter(int projectMeter);
    juce::String meter() const;
    double loopLength() const;
    juce::MidiFile midi(bool forDrag = false) const;
    juce::Result writeFile(const juce::File&, bool forDrag) const;
    static bool read(juce::InputStream&, GroovePattern&);
};

class GrooveSession
{
public:
    GrooveSession();
    static juce::File directory();
    static std::vector<GroovePattern> library();
    std::vector<GroovePattern> presetPatterns() const;
    GroovePattern current() const;
    bool hasUnsavedWorkingPattern() const;
    uint64_t revision() const { return changes.load(); }
    void create(double bpm, int meter);
    void select(GroovePattern);
    void rename(const juce::String&);
    juce::Result save(double projectBpm);
    void rememberCurrent();
    void writeState(juce::ValueTree&, bool includeWorkingInList);
    void restore(const juce::ValueTree&, const juce::ValueTree& list, GroovePlayer&);
    bool drain();

    GrooveView mode() const noexcept { return view.load(); }
    void setBpm(int bpm, int projectMeter);
    void syncBpmToProject();
    void setTiming(int bars, int numerator, int denominator, double projectBpm);
    void startRecording(GroovePlayer&, double projectBpm, int projectMeter, const std::array<int, 128>& slots);
    void stopRecording(GroovePlayer&);
    void refreshRecording(GroovePlayer&);
    void revert();
    double recordingBeat() const noexcept { return takeBeat.load(std::memory_order_relaxed); }

    // Single audio writer. The selected pattern and library are never touched here.
    void publishClock(const GroovePlayer&, int frames) noexcept;
    uint64_t capture(const juce::MidiMessage&, int position, int slot, const GroovePlayer&) noexcept;

private:
    struct Event
    {
        uint64_t epoch, pass;
        double beat, clockBeat;
        int pitch, velocity, channel, slot;
        uint64_t serial;
    };
    void switched();
    void createLocked(double bpm, int meter);
    GroovePattern snapshotLocked() const;
    bool enqueue(const Event&) noexcept;
    bool drainLocked();
    void consume(const Event&);
    static_assert(std::atomic<unsigned>::is_always_lock_free && std::atomic<uint64_t>::is_always_lock_free
                  && std::atomic<double>::is_always_lock_free);
    static constexpr unsigned capacity = 16384;
    std::array<Event, capacity> queue {};
    std::atomic<unsigned> readIndex {0}, writeIndex {0};
    std::atomic<uint64_t> selection {1}, changes {1};
    std::atomic<double> takeBeat {-1.0};
    std::atomic<GrooveView> view {GrooveView::normal};
    static_assert(std::atomic<GrooveView>::is_always_lock_free);
    bool gapPending = false;
    uint64_t recordingRequest = 0, publishedRevision = 0;
    std::array<int, 128> slotForPitch {};
    struct UndoPart
    {
        int slot;
        size_t currentNotes;
        std::vector<GroovePattern::Note> notes;
    };
    std::vector<UndoPart> undoParts;
    size_t firstUndoInPass = 0;
    UndoPart& rememberPart(int slot);
    uint64_t captureSerial = 0, consumedSerial = 0;
    Event gap {};
    mutable std::mutex mutex;
    GroovePattern pattern;
    std::vector<GroovePattern> patterns;
    uint64_t consumedPass = 0;
    std::array<bool, 128> punchedInstruments {};
    std::array<int, 2048> held {};
    std::array<double, 2048> heldSince {};
    bool automaticName = false;
};
