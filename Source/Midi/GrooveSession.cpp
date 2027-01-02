#include "GrooveSession.h"
#include "GroovePlayer.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace
{
constexpr double ticks = 960;
constexpr size_t noteLimit = 32768;

bool validId(const juce::String& id)
{
    return id.isNotEmpty() && id == juce::File::createLegalFileName(id)
        && !id.containsAnyOf("/\\:") && id != "." && id != "..";
}

juce::File libraryFile(const juce::String& id)
{
    const bool factory = id.startsWith("Factory/");
    const auto stem = factory ? id.substring(8) : id;
    if (!validId(stem)) return {};
    auto folder = GrooveSession::directory();
    if (factory) folder = folder.getChildFile("Factory");
    return folder.getChildFile(stem + ".mid");
}

bool readFile(const juce::File& file, GroovePattern& pattern)
{
    if (file.getSize() > 8 * 1024 * 1024)
        return false;
    auto stream = file.createInputStream();
    if (!stream || !GroovePattern::read(*stream, pattern))
        return false;
    pattern.id = file.getFileNameWithoutExtension();
    if (pattern.name.isEmpty()) pattern.name = pattern.id;
    return true;
}

juce::String nextName(const std::vector<GroovePattern>& entries)
{
    int largest = 0;
    for (const auto& entry : entries)
    {
        const auto suffix = entry.name.substring(12).trim();
        if (entry.name.startsWithIgnoreCase("new pattern ") && suffix.isNotEmpty()
            && suffix.length() <= 9 && suffix.containsOnly("0123456789"))
            largest = juce::jmax(largest, suffix.getIntValue());
    }
    return "New pattern " + juce::String(largest + 1);
}

bool isPresetPattern(const juce::String& id)
{
    return id.startsWith("Preset/") && validId(id.substring(7));
}

void rememberPattern(std::vector<GroovePattern>& entries, GroovePattern pattern)
{
    if (pattern.id.isEmpty() || pattern.name.isEmpty()) return;
    const auto found = std::find_if(entries.begin(), entries.end(), [&] (const auto& entry)
    { return entry.id == pattern.id; });
    if (found == entries.end()) entries.push_back(std::move(pattern));
    else *found = std::move(pattern);
}

juce::ValueTree writeEmbeddedPattern(const GroovePattern& pattern, const juce::Identifier& type)
{
    juce::ValueTree entry(type);
    entry.setProperty("id", pattern.id, nullptr);
    entry.setProperty("name", pattern.name, nullptr);
    entry.setProperty("libraryVersion", pattern.libraryVersion, nullptr);
    entry.setProperty("bpm", pattern.bpm, nullptr);
    entry.setProperty("followsProjectBpm", pattern.followsProjectBpm, nullptr);
    entry.setProperty("length", pattern.length, nullptr);
    entry.setProperty("numerator", pattern.numerator, nullptr);
    entry.setProperty("denominator", pattern.denominator, nullptr);
    entry.setProperty("bars", pattern.bars, nullptr);
    entry.setProperty("dirty", pattern.dirty, nullptr);
    if (!pattern.notes.empty())
    {
        juce::MemoryOutputStream notes;
        for (const auto& note : pattern.notes)
        {
            notes.writeDouble(note.start);
            notes.writeDouble(note.end);
            notes.writeInt(note.pitch);
            notes.writeInt(note.velocity);
            notes.writeInt(note.channel);
            notes.writeInt(note.slot);
        }
        entry.setProperty("notes", notes.getMemoryBlock(), nullptr);
    }
    return entry;
}

GroovePattern readEmbeddedPattern(const juce::ValueTree& entry)
{
    GroovePattern pattern;
    pattern.name = entry.getProperty("name").toString();
    const auto id = entry.getProperty("id").toString();
    if (isPresetPattern(id) || libraryFile(id) != juce::File()) pattern.id = id;
    pattern.libraryVersion = entry.getProperty("libraryVersion").toString();
    const auto bpm = static_cast<double>(entry.getProperty("bpm", 120.0));
    if (std::isfinite(bpm))
        pattern.bpm = juce::jlimit(double(GroovePattern::minimumBpm), double(GroovePattern::maximumBpm), bpm);
    pattern.followsProjectBpm = static_cast<bool>(entry.getProperty("followsProjectBpm", true));
    constexpr double maximumBeat = 68000.0;
    const auto length = static_cast<double>(entry.getProperty("length", 0.0));
    if (std::isfinite(length)) pattern.length = juce::jlimit(0.0, maximumBeat, length);
    pattern.numerator = juce::jlimit(1, 255, static_cast<int>(entry.getProperty("numerator", 4)));
    const auto denominator = static_cast<int>(entry.getProperty("denominator", 4));
    if (denominator >= 1 && denominator <= 64 && juce::isPowerOfTwo(denominator))
        pattern.denominator = denominator;
    const auto bars = static_cast<int>(entry.getProperty("bars", 0));
    if (bars == 2 || bars == 4 || bars == 8) pattern.bars = bars;
    pattern.dirty = static_cast<bool>(entry.getProperty("dirty", false));

    const auto data = entry.getProperty("notes");
    if (const auto* notes = data.getBinaryData())
    {
        constexpr size_t bytesPerNote = 32; // Two little-endian doubles and four int32 fields.
        if (notes->getSize() % bytesPerNote != 0 || notes->getSize() / bytesPerNote > noteLimit)
            return {};
        juce::MemoryInputStream stream(*notes, false);
        pattern.notes.reserve(notes->getSize() / bytesPerNote);
        while (!stream.isExhausted())
        {
            const GroovePattern::Note note { stream.readDouble(), stream.readDouble(), stream.readInt(),
                                            stream.readInt(), stream.readInt(), stream.readInt() };
            if (!std::isfinite(note.start) || !std::isfinite(note.end) || note.start < 0
                || note.end < note.start || note.end > maximumBeat || note.pitch < 0 || note.pitch >= 128
                || note.velocity < 1 || note.velocity > 127 || note.channel < 1 || note.channel > 16
                || note.slot < -1 || note.slot >= 128)
                return {};
            pattern.notes.push_back(note);
        }
    }
    return pattern;
}
}

juce::String GroovePattern::meter() const
{
    return juce::String(numerator) + "/" + juce::String(denominator);
}

GroovePattern GroovePattern::emptyForMeter(int projectMeter)
{
    GroovePattern empty;
    empty.bars = defaultBars;
    empty.numerator = juce::jlimit(1, 99, projectMeter >> 8);
    const int denominator = projectMeter & 255;
    if (denominator > 0 && denominator <= 64 && juce::isPowerOfTwo(denominator))
        empty.denominator = denominator;
    return empty;
}

double GroovePattern::loopLength() const
{
    const double bar = numerator * 4.0 / denominator;
    if (bars > 0) return bars * bar;
    double end = length;
    for (const auto& note : notes) end = juce::jmax(end, note.end);
    return juce::jmax(1.0, std::ceil(end / bar - 1.0e-9)) * bar;
}

juce::MidiFile GroovePattern::midi(bool forDrag) const
{
    juce::MidiFile file;
    file.setTicksPerQuarterNote(int(ticks));
    juce::MidiMessageSequence header;
    header.addEvent(juce::MidiMessage::textMetaEvent(3, name));
    if (!forDrag && bars)
        header.addEvent(juce::MidiMessage::textMetaEvent(1, "ulichpercs bars " + juce::String(bars)));
    if (!forDrag && libraryVersion.isNotEmpty())
        header.addEvent(juce::MidiMessage::textMetaEvent(1, "ulichpercs revision " + libraryVersion));
    if (!forDrag && !followsProjectBpm)
        header.addEvent(juce::MidiMessage::textMetaEvent(1, "ulichpercs fixed tempo"));
    header.addEvent(juce::MidiMessage::tempoMetaEvent(juce::jmin(0xffffff, juce::roundToInt(60000000.0 / bpm))));
    header.addEvent(juce::MidiMessage::timeSignatureMetaEvent(numerator, denominator));
    const auto loopEnd = loopLength();
    const auto end = juce::MidiMessage::endOfTrack().withTimeStamp(std::round(loopEnd * ticks));
    if (!forDrag)
    {
        header.addEvent(end);
        file.addTrack(header);
    }
    std::map<int, juce::MidiMessageSequence> tracks;
    for (const auto& n : notes)
    {
        if (forDrag && n.start >= loopEnd) continue;
        auto& track = forDrag ? header : tracks[n.slot];
        const bool inLoop = n.start < loopEnd;
        const double endTick = std::round(loopEnd * ticks);
        const double start = inLoop ? juce::jmin(endTick - 1, std::round(n.start * ticks))
                                    : std::round(n.start * ticks);
        track.addEvent(juce::MidiMessage::noteOn(n.channel, n.pitch, juce::uint8(n.velocity)).withTimeStamp(start));
        track.addEvent(juce::MidiMessage::noteOff(n.channel, n.pitch).withTimeStamp(
            juce::jmax(start + 1, std::round((forDrag ? juce::jmin(n.end, loopEnd) : n.end) * ticks))));
    }
    if (forDrag)
    {
        header.addEvent(end);
        file.addTrack(header);
    }
    for (auto& entry : tracks)
    {
        entry.second.addEvent(juce::MidiMessage::textMetaEvent(3, "Pad " + juce::String(entry.first + 1)));
        entry.second.updateMatchedPairs();
        file.addTrack(entry.second);
    }
    return file;
}

juce::Result GroovePattern::writeFile(const juce::File& file, bool forDrag) const
{
    if (notes.empty()) return juce::Result::fail("Add at least one note before saving a groove.");
    const auto made = file.getParentDirectory().createDirectory();
    if (made.failed()) return made;
    juce::TemporaryFile temporary(file, juce::TemporaryFile::useHiddenFile);
    {
        juce::FileOutputStream stream(temporary.getFile());
        if (!stream.openedOk() || !midi(forDrag).writeTo(stream, forDrag ? 0 : 1))
            return juce::Result::fail("Could not write " + file.getFullPathName());
        stream.flush();
        if (stream.getStatus().failed()) return stream.getStatus();
    }
    if (!temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail("Could not replace " + file.getFullPathName());
    return juce::Result::ok();
}

bool GroovePattern::read(juce::InputStream& stream, GroovePattern& p)
{
    juce::MidiFile file;
    if (!file.readFrom(stream) || file.getTimeFormat() <= 0 || file.getNumTracks() == 0)
        return false;
    const auto ppq = double(file.getTimeFormat());
    p.length = file.getLastTimestamp() / ppq;
    if (!std::isfinite(p.length) || p.length > 66560) return false;
    for (int t = 0; t < file.getNumTracks(); ++t)
    {
        const auto& track = *file.getTrack(t);
        int slot = -1;
        for (auto* event : track)
        {
            const auto& m = event->message;
            if (m.getTimeStamp() != 0) break;
            if (t == 0 && m.getMetaEventType() == 1)
            {
                const auto text = m.getTextFromTextMetaEvent();
                if (text.startsWith("ulichpercs bars "))
                {
                    const int count = text.fromFirstOccurrenceOf("ulichpercs bars ", false, false).getIntValue();
                    if (count == 2 || count == 4 || count == 8) p.bars = count;
                }
                if (text.startsWith("ulichpercs revision ")) p.libraryVersion = text.fromFirstOccurrenceOf("ulichpercs revision ", false, false);
                if (text == "ulichpercs fixed tempo") p.followsProjectBpm = false;
            }
            if (m.isTrackNameEvent())
            {
                const auto title = m.getTextFromTextMetaEvent();
                if (t == 0) p.name = title;
                else if (title.startsWith("Pad ")) slot = juce::jlimit(-1, 127, title.substring(4).getIntValue() - 1);
            }
            if (m.isTempoMetaEvent() && m.getMetaEventLength() == 3 && m.getTempoSecondsPerQuarterNote() > 0)
                p.bpm = juce::jlimit(double(minimumBpm), double(maximumBpm),
                                     60.0 / m.getTempoSecondsPerQuarterNote());
            if (m.isTimeSignatureMetaEvent() && m.getMetaEventLength() >= 2 && m.getMetaEventData()[1] <= 6)
            {
                m.getTimeSignatureInfo(p.numerator, p.denominator);
                p.numerator = juce::jlimit(1, 255, p.numerator);
            }
        }
        for (auto* event : track)
        {
            const auto& m = event->message;
            if (!m.isNoteOn()) continue;
            if (!juce::isPositiveAndBelow(m.getNoteNumber(), 128) || m.getVelocity() > 127) return false;
            if (p.notes.size() >= noteLimit) return false;
            const double start = m.getTimeStamp() / ppq;
            const double end = event->noteOffObject ? event->noteOffObject->message.getTimeStamp() / ppq : start + 0.125;
            p.notes.push_back({start, juce::jmax(start + 1/ticks, end), m.getNoteNumber(),
                               m.getVelocity(), m.getChannel(), slot});
        }
    }
    return true;
}

juce::File GrooveSession::directory()
{
    auto root = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    root = root.getChildFile("Application Support");
   #endif
    return root.getChildFile("shroomnoise/ulichpercs/Grooves");
}

GrooveSession::GrooveSession()
{
    directory().getChildFile("Factory").createDirectory();
    held.fill(-1);
    punchedInstruments.fill(false);
}

std::vector<GroovePattern> GrooveSession::library()
{
    std::vector<GroovePattern> result;
    const auto root = directory();
    for (const auto& folder : { root, root.getChildFile("Factory") })
        for (const auto& file : folder.findChildFiles(juce::File::findFiles | juce::File::ignoreHiddenFiles, false, "*.mid"))
        {
            GroovePattern entry;
            if (readFile(file, entry))
            {
                if (folder != root) entry.id = "Factory/" + entry.id;
                result.push_back(std::move(entry));
            }
        }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b)
    { return a.name.compareNatural(b.name) < 0; });
    return result;
}

GroovePattern GrooveSession::current() const
{
    const std::lock_guard lock(mutex);
    return snapshotLocked();
}

std::vector<GroovePattern> GrooveSession::presetPatterns() const
{
    const std::lock_guard lock(mutex);
    return patterns;
}

bool GrooveSession::hasUnsavedWorkingPattern() const
{
    const std::lock_guard lock(mutex);
    if (!pattern.dirty) return false;
    const auto saved = std::find_if(patterns.begin(), patterns.end(), [this] (const auto& entry)
    { return entry.id == pattern.id; });
    return saved == patterns.end()
        || !writeEmbeddedPattern(snapshotLocked(), "Pattern").isEquivalentTo(writeEmbeddedPattern(*saved, "Pattern"));
}

GroovePattern GrooveSession::snapshotLocked() const
{
    auto copy = pattern;
    const double now = takeBeat.load(std::memory_order_acquire);
    for (size_t i = 0; i < held.size(); ++i)
        if (held[i] >= 0)
        {
            auto& note = copy.notes[size_t(held[i])];
            note.end = juce::jmin(pattern.loopLength(), note.start + juce::jmax(1/ticks, now - heldSince[i]));
        }
    return copy;
}

void GrooveSession::switched()
{
    selection.fetch_add(1);
    consumedPass = 0;
    held.fill(-1);
    undoParts.clear();
    firstUndoInPass = 0;
    recordingRequest = 0;
    ++changes;
}

void GrooveSession::create(double bpm, int meter)
{
    const std::lock_guard lock(mutex);
    createLocked(bpm, meter);
}

void GrooveSession::createLocked(double bpm, int meter)
{
    pattern = GroovePattern::emptyForMeter(meter);
    pattern.id = "Preset/" + juce::Uuid().toString();
    auto entries = library();
    entries.insert(entries.end(), patterns.begin(), patterns.end());
    pattern.name = nextName(entries);
    pattern.bpm = juce::roundToInt(juce::jlimit(double(GroovePattern::minimumBpm),
                                               double(GroovePattern::maximumBpm), bpm));
    pattern.dirty = true;
    switched();
    automaticName = true;
}

void GrooveSession::select(GroovePattern selected)
{
    const std::lock_guard lock(mutex);
    automaticName = false;
    pattern = std::move(selected);
    rememberPattern(patterns, pattern);
    switched();
}

void GrooveSession::rename(const juce::String& title)
{
    const std::lock_guard lock(mutex);
    const auto trimmed = title.trim().substring(0, 128);
    if (trimmed.isEmpty() || pattern.name.isEmpty() || trimmed == pattern.name) return;
    pattern.name = trimmed;
    pattern.dirty = true;
    automaticName = false;
    ++changes;
}

juce::Result GrooveSession::save(double projectBpm)
{
    const std::lock_guard lock(mutex);
    drainLocked();
    juce::InterProcessLock fileLock("shroomnoise-ulichpercs-grooves");
    if (!fileLock.enter(250)) return juce::Result::fail("The groove library is busy. Please save again.");
    juce::ScopeGuard release { [&] { fileLock.exit(); } };
    auto name = pattern.name;
    if (automaticName)
    {
        const auto entries = library();
        if (std::any_of(entries.begin(), entries.end(), [&](const auto& p) { return p.name.equalsIgnoreCase(name); }))
            name = nextName(entries);
    }
    auto saved = snapshotLocked();
    if (saved.followsProjectBpm)
        saved.bpm = juce::jlimit(double(GroovePattern::minimumBpm), double(GroovePattern::maximumBpm), projectBpm);
    saved.name = name;
    if (saved.id.isEmpty() || isPresetPattern(saved.id) || saved.id.startsWith("Factory/"))
        saved.id = juce::Uuid().toString();
    else
    {
        GroovePattern previous;
        if (readFile(libraryFile(saved.id), previous) && previous.libraryVersion != saved.libraryVersion)
        {
            saved.id = juce::Uuid().toString();
            saved.name += " (copy)";
        }
    }
    saved.libraryVersion = juce::Uuid().toString();
    const auto file = directory().getChildFile(saved.id + ".mid");
    auto result = saved.writeFile(file, false);
    if (result.failed()) return result;
    if (isPresetPattern(pattern.id))
        patterns.erase(std::remove_if(patterns.begin(), patterns.end(), [this] (const auto& entry)
        { return entry.id == pattern.id; }), patterns.end());
    pattern.id = saved.id;
    pattern.name = saved.name;
    pattern.libraryVersion = saved.libraryVersion;
    pattern.bpm = saved.bpm;
    pattern.dirty = automaticName = false;
    rememberPattern(patterns, pattern);
    ++changes;
    return juce::Result::ok();
}

void GrooveSession::rememberCurrent()
{
    const std::lock_guard lock(mutex);
    if (!pattern.notes.empty()) rememberPattern(patterns, pattern);
}

void GrooveSession::writeState(juce::ValueTree& state, bool includeWorkingInList)
{
    const std::lock_guard lock(mutex);
    drainLocked();
    const auto working = snapshotLocked();
    if (working.name.isNotEmpty())
    {
        auto saved = writeEmbeddedPattern(working, "Groove");
        saved.setProperty("automaticName", automaticName, nullptr);
        state.appendChild(saved, nullptr);
    }

    juce::ValueTree list("GrooveList");
    const bool saveWorking = includeWorkingInList && !working.notes.empty() && working.name.isNotEmpty();
    bool workingInList = false;
    for (const auto& entry : patterns)
    {
        const bool isWorking = saveWorking && entry.id == working.id;
        list.appendChild(writeEmbeddedPattern(isWorking ? working : entry, "Pattern"), nullptr);
        workingInList |= isWorking;
    }
    if (saveWorking && !workingInList)
        list.appendChild(writeEmbeddedPattern(working, "Pattern"), nullptr);
    if (list.getNumChildren() != 0) state.appendChild(list, nullptr);
}

void GrooveSession::restore(const juce::ValueTree& saved, const juce::ValueTree& list, GroovePlayer& player)
{
    GroovePattern restored;
    const auto id = saved.getProperty("id").toString();
    const auto draft = saved.getProperty("draft");
    if (saved.hasProperty("bpm"))
        restored = readEmbeddedPattern(saved);
    else if (auto* bytes = draft.getBinaryData())
    {
        juce::MemoryInputStream stream(*bytes, false);
        if (GroovePattern::read(stream, restored))
        {
            restored.dirty = true;
            if (libraryFile(id) != juce::File()) restored.id = id;
        }
        else restored = {};
    }
    else if (libraryFile(id) != juce::File())
    {
        if (!readFile(libraryFile(id), restored))
        {
            restored = {};
            restored.name = saved.getProperty("name").toString();
        }
        restored.id = id;
    }
    if (restored.id.isEmpty() && restored.name.isNotEmpty())
        restored.id = "Preset/" + juce::Uuid().toString();

    std::vector<GroovePattern> restoredPatterns;
    for (const auto& entry : list)
        if (entry.hasType("Pattern")) rememberPattern(restoredPatterns, readEmbeddedPattern(entry));
    if (!saved.hasProperty("bpm")) rememberPattern(restoredPatterns, restored);
    const std::lock_guard lock(mutex);
    player.publish(nullptr);
    view.store(GrooveView::normal);
    pattern = std::move(restored);
    patterns = std::move(restoredPatterns);
    switched();
    automaticName = pattern.dirty && bool(saved.getProperty("automaticName"));
}

void GrooveSession::setBpm(int bpm, int projectMeter)
{
    const std::lock_guard lock(mutex);
    if (view.load() == GrooveView::recording) return;

    bpm = juce::jlimit(GroovePattern::minimumBpm, GroovePattern::maximumBpm, bpm);
    if (pattern.name.isEmpty())
        createLocked(bpm, projectMeter);
    if (pattern.bpm == bpm && !pattern.followsProjectBpm) return;

    pattern.bpm = bpm;
    pattern.followsProjectBpm = false;
    pattern.dirty = true;
    ++changes;
}

void GrooveSession::syncBpmToProject()
{
    const std::lock_guard lock(mutex);
    if (view.load() == GrooveView::recording || pattern.followsProjectBpm) return;

    pattern.followsProjectBpm = true;
    pattern.dirty = true;
    ++changes;
}

void GrooveSession::setTiming(int bars, int numerator, int denominator, double projectBpm)
{
    if ((bars != 2 && bars != 4 && bars != 8) || numerator < 1 || numerator > 99
        || denominator < 1 || denominator > 64 || !juce::isPowerOfTwo(denominator)) return;
    const std::lock_guard lock(mutex);
    if (view.load() != GrooveView::normal || !pattern.canConfigureTiming()) return;
    if (pattern.isUnselected()) createLocked(projectBpm, (numerator << 8) | denominator);
    if (pattern.bars == bars && pattern.numerator == numerator && pattern.denominator == denominator) return;
    pattern.bars = bars;
    pattern.numerator = numerator;
    pattern.denominator = denominator;
    pattern.dirty = true;
    ++changes;
}

void GrooveSession::startRecording(GroovePlayer& player, double projectBpm, int projectMeter,
                                   const std::array<int, 128>& slots)
{
    const std::lock_guard lock(mutex);
    if (view.load() != GrooveView::normal) return;
    if (pattern.name.isEmpty()) createLocked(projectBpm, projectMeter);
    // Keep the existing loop length when punching into a legacy MIDI groove.
    if (pattern.bars == 0)
        pattern.length = pattern.loopLength();
    pattern.dirty = true;
    for (auto& note : pattern.notes) note.recorded = false;
    slotForPitch = slots;
    undoParts.clear();
    firstUndoInPass = 0;
    held.fill(-1);
    consumedPass = 0;
    const auto epoch = ++selection;
    takeBeat.store(-pattern.numerator * 4.0 / pattern.denominator);
    recordingRequest = player.publish(&pattern, 0, epoch, 0, &slotForPitch);
    publishedRevision = ++changes;
    view.store(GrooveView::recording);
}

void GrooveSession::stopRecording(GroovePlayer& player)
{
    const std::lock_guard lock(mutex);
    if (view.load() == GrooveView::normal) return;
    if (recordingRequest)
    {
        player.publish(nullptr);
        drainLocked();
        pattern = snapshotLocked();
    }
    switched();
    view.store(GrooveView::normal);
}

void GrooveSession::refreshRecording(GroovePlayer& player)
{
    const std::lock_guard lock(mutex);
    if (!recordingRequest) return;
    if (!player.isRequested(recordingRequest))
    {
        drainLocked();
        pattern = snapshotLocked();
        switched();
        view.store(GrooveView::normal);
        return;
    }
    if (publishedRevision == changes.load()) return;
    auto snapshot = snapshotLocked();
    player.publish(&snapshot, recordingRequest, selection.load(), consumedSerial, &slotForPitch);
    publishedRevision = changes.load();
}

GrooveSession::UndoPart& GrooveSession::rememberPart(int slot)
{
    // Earlier passes are sealed. Within this pass, the last pad played is
    // undone first, even when the player switches back to it several times.
    auto it = std::find_if(undoParts.begin() + firstUndoInPass, undoParts.end(),
                           [slot](const UndoPart& part) { return part.slot == slot; });
    if (it == undoParts.end())
    {
        UndoPart before {slot, 0, {}};
        for (const auto& n : pattern.notes)
            if (n.instrumentSlot(slotForPitch) == slot) before.notes.push_back(n);
        before.currentNotes = before.notes.size();
        undoParts.push_back(std::move(before));
    }
    else
        std::rotate(it, std::next(it), undoParts.end());
    return undoParts.back();
}

void GrooveSession::revert()
{
    const std::lock_guard lock(mutex);
    if (view.load() != GrooveView::recording) return;
    drainLocked();
    if (undoParts.empty()) return;
    auto part = std::move(undoParts.back());
    undoParts.pop_back();
    firstUndoInPass = std::min(firstUndoInPass, undoParts.size());
    size_t out = 0;
    for (size_t i = 0; i < pattern.notes.size(); ++i)
    {
        const auto n = pattern.notes[i];
        const bool remove = n.instrumentSlot(slotForPitch) == part.slot;
        auto& index = held[size_t((n.channel - 1) * 128 + n.pitch)];
        if (index == int(i)) index = remove ? -1 : int(out);
        if (!remove) pattern.notes[out++] = n;
    }
    pattern.notes.resize(out);
    pattern.notes.insert(pattern.notes.end(), part.notes.begin(), part.notes.end());
    punchedInstruments[size_t(part.slot)] = false;
    pattern.dirty = true;
    ++changes;
}

void GrooveSession::publishClock(const GroovePlayer& player, int frames) noexcept
{
    if (player.recordingEpoch())
        takeBeat.store(player.beatAt(frames), std::memory_order_release);
}

uint64_t GrooveSession::capture(const juce::MidiMessage& message, int position, int slot,
                            const GroovePlayer& player) noexcept
{
    const auto epoch = player.recordingEpoch();
    if (!epoch) return 0;
    const double clock = player.beatAt(position);
    if (clock < 0) return 0;
    const double takeLength = player.length();
    const bool on = message.isNoteOn();
    const bool allOff = message.isAllNotesOff() || message.isAllSoundOff();
    if ((!allOff && !juce::isPositiveAndBelow(message.getNoteNumber(), 128))
        || !juce::isPositiveAndBelow(message.getChannel() - 1, 16)
        || (!on && !message.isNoteOff() && !allOff) || (on && slot < 0)) return 0;
    const double beat = std::fmod(clock, takeLength);
    const auto loopPass = uint64_t(std::floor(clock / takeLength)) + 1;
    const bool queued = enqueue({epoch, loopPass, beat, clock, allOff ? -1 : message.getNoteNumber(),
             on ? int(message.getVelocity()) : 0, message.getChannel(), slot, ++captureSerial});
    return on && queued ? captureSerial : 0;
}

bool GrooveSession::enqueue(const Event& event) noexcept
{
    unsigned w = writeIndex.load(std::memory_order_relaxed);
    const auto r = readIndex.load(std::memory_order_acquire);
    if (gapPending && w - r < capacity)
    {
        queue[w++ % capacity] = gap;
        writeIndex.store(w, std::memory_order_release);
        gapPending = false;
    }
    if (w - r >= capacity)
    {
        if (!gapPending)
        {
            gap = event;
            gap.pitch = -1;
            gap.channel = 0;
            gapPending = true;
        }
        return false;
    }
    queue[w % capacity] = event;
    writeIndex.store(w + 1, std::memory_order_release);
    return true;
}

void GrooveSession::consume(const Event& e)
{
    consumedSerial = e.serial;
    if (e.pass != consumedPass)
    {
        // A gate from a previous pass ends at the loop boundary, including
        // when several empty passes elapsed before the next input event.
        for (auto& index : held)
            if (index >= 0)
            {
                pattern.notes[size_t(index)].end = pattern.loopLength();
                index = -1;
                ++changes;
            }
        punchedInstruments.fill(false);
        firstUndoInPass = undoParts.size();
        consumedPass = e.pass;
    }
    const int base = (e.channel - 1) * 128;
    const auto release = [&](int key)
    {
        auto& idx = held[size_t(key)];
        if (idx < 0) return false;
        auto& n = pattern.notes[size_t(idx)];
        n.end = juce::jmin(pattern.loopLength(), n.start + juce::jmax(1/ticks, e.clockBeat - heldSince[size_t(key)]));
        idx = -1;
        return true;
    };
    bool changed = false;
    if (e.pitch < 0)
    {
        const int first = e.channel == 0 ? 0 : base;
        const int last = e.channel == 0 ? int(held.size()) : base + 128;
        for (int i = first; i < last; ++i) changed |= release(i);
    }
    else
    {
        changed = release(base + e.pitch);
        if (e.velocity > 0 && e.slot >= 0 && e.slot < 128)
        {
            auto& previous = rememberPart(e.slot);
            auto& punched = punchedInstruments[size_t(e.slot)];
            if (!punched)
            {
                punched = true;
                const double loopEnd = pattern.loopLength();
                auto& notes = pattern.notes;
                size_t out = 0;
                for (size_t i = 0; i < notes.size(); ++i)
                {
                    auto n = notes[i];
                    const bool sameInstrument = n.instrumentSlot(slotForPitch) == e.slot && n.start < loopEnd;
                    auto& index = held[size_t((n.channel - 1) * 128 + n.pitch)];
                    if (sameInstrument && n.start >= e.beat)
                    {
                        if (index == int(i)) index = -1;
                        --previous.currentNotes;
                        changed = true;
                        continue;
                    }
                    if (sameInstrument && n.end > e.beat)
                    {
                        n.end = e.beat;
                        if (index == int(i)) index = -1;
                        changed = true;
                    }
                    if (index == int(i)) index = int(out);
                    notes[out++] = n;
                }
                notes.resize(out);
            }
            // Keep enough room to restore each outstanding instrument part.
            size_t reserved = 0;
            // Older steps can only be reached after undoing this entire pass.
            for (size_t i = firstUndoInPass; i < undoParts.size(); ++i)
            {
                const auto& part = undoParts[i];
                if (part.currentNotes < part.notes.size())
                    reserved += part.notes.size() - part.currentNotes;
            }
            if (previous.currentNotes < previous.notes.size() || pattern.notes.size() + reserved < noteLimit)
            {
                held[size_t(base + e.pitch)] = int(pattern.notes.size());
                heldSince[size_t(base + e.pitch)] = e.clockBeat;
                ++previous.currentNotes;
                pattern.notes.push_back({e.beat, juce::jmin(pattern.loopLength(), e.beat + 0.125),
                                         e.pitch, e.velocity, e.channel, e.slot, true});
                changed = true;
            }
        }
    }
    if (changed)
    {
        pattern.dirty = true;
        ++changes;
    }
}

bool GrooveSession::drainLocked()
{
    const auto before = changes.load();
    unsigned r = readIndex.load(std::memory_order_relaxed);
    const auto end = writeIndex.load(std::memory_order_acquire);
    for (; r != end; ++r)
    {
        const auto& event = queue[r % capacity];
        if (event.epoch == selection.load()) consume(event);
    }
    readIndex.store(r, std::memory_order_release);
    return before != changes.load();
}

bool GrooveSession::drain()
{
    if (readIndex.load() == writeIndex.load()) return false;
    const std::lock_guard lock(mutex);
    return drainLocked();
}
