#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_data_structures/juce_data_structures.h>
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

class GroovePlayer;
enum class GrooveView { normal, setup, recording };

struct GroovePattern
{
    static constexpr int minimumBpm = 20;
    static constexpr int maximumBpm = 999;

    struct Note { double start, end; int pitch, velocity, channel, slot; bool recorded = false; };
    juce::String id, name, libraryVersion;
    double bpm = 120.0, length = 0.0;
    bool followsProjectBpm = true;
    int numerator = 4, denominator = 4;
    int bars = 0; // Zero preserves the inferred length of older MIDI grooves.
    int setupBars() const;
    bool dirty = false;
    std::vector<Note> notes;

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
    GroovePattern current() const;
    uint64_t revision() const { return changes.load(); }
    void create(double bpm, int meter);
    void select(GroovePattern);
    void rename(const juce::String&);
    juce::Result save(double projectBpm);
    void writeState(juce::ValueTree&);
    void restore(const juce::ValueTree&, GroovePlayer&);
    bool drain();

    GrooveView mode() const noexcept { return view.load(); }
    void arm(double bpm, int meter);
    void setBpm(int bpm, int projectMeter);
    void syncBpmToProject();
    void setTiming(int bars, int numerator, int denominator);
    void startRecording(GroovePlayer&, const std::array<int, 128>& slots);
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
    int instrument(const GroovePattern::Note&) const;
    UndoPart& rememberPart(int slot);
    uint64_t captureSerial = 0, consumedSerial = 0;
    Event gap {};
    mutable std::mutex mutex;
    GroovePattern pattern;
    uint64_t consumedPass = 0;
    std::array<int, 128> punchedSlotByPitch {};
    std::array<int, 2048> held {};
    std::array<double, 2048> heldSince {};
    bool automaticName = false;
};
