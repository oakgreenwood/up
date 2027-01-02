# Groove recording and audition

Realtime audio audit: FAIL

## Audited realtime entry points

- `processBlock`, `processBlockBypassed`, stopped preparation and release.
- Audition note start, note release, voice stealing, hard stop and voice render.
- Processor timer, editor, state save/restore and file writer as the other ends
  of the recording and playback handoffs.

## Reachability inspected

- `processBlock` reads host tempo/meter and adopts a prepared timeline. Mapped
  input, local hits and grid auditions enqueue fixed-size records. Slot lookup
  uses the existing 128-entry audio map. MIDI-file operations, searches, stream
  flushes, tempo/meter text and host dirty notifications run outside render.
- REC publishes a timeline with a one-bar negative starting beat and a
  positive fixed length. Empty recording timelines advance through count-in
  and wraps. Empty auditions stay stopped. Capture tests the exact input
  frame against beat zero and computes the pass from absolute beat time.
  The render loop retains exact incoming MIDI offsets during recording.
- Beat-to-frame arithmetic uses bounded finite BPM and sample rate and caps
  conversion to an integer frame. Each dispatch consumes an event or a wrap,
  with a combined ceiling of 2,048 per callback. A zero-frame block neither
  captures nor advances. Single-frame render slices use the existing voice
  path. MIDI note construction uses JUCE short-message storage.
- Block start or wrap makes at most one atomic compare/exchange per adoption
  attempt. A phase-preserving refresh between held notes uses a binary search
  over at most 65,536 prepared events. The writer resolves note pitches to
  instrument slots before publishing. A punch updates one fixed slot entry
  and scans at most 128 held pitch flags. Only matching groove gates issue
  short note-offs through the existing sampler release path. The audio side
  allocates no storage for this scan. On a same-frame tie inside a pass,
  live input can suppress a scheduled note-on. Loop wraps and note-offs keep
  priority. Capture checks the selection epoch when draining and tags edits
  with the producer sequence.
- Preview uses the sampler's audition identity and channel 15. Stop scans the
  eight prepared voices. JUCE stopVoice calls the existing voice stop, which
  clears the current note and releases its warp-cache lease. The sampler
  retains registered sounds and the prewarmer owns cache reclamation. JUCE's
  synth lock and voice-steal scratch remain on the existing playback path.
- Live Play can run beside the existing timeline. The editor routes Space to
  the same stop methods as its transport controls. The stop command goes
  through the existing non-render timeline writer and ring drain. Editor
  hide, hidden-editor polling and destruction use the same stop path. They
  finalize held gates in the working pattern before invalidating the take
  epoch. Render adopts the stop at a block boundary, releases the audition
  voices and resets the metronome.
- Bypass/release stop the active timeline and its groove voices. Audition
  events are excluded from both the input recorder and host output.

## Findings

**[BLOCKER] Source/Playback/RealtimeWarpPlayer.cpp:78.** Auditioning a
warp-enabled instrument can reach voice start, a prepared-cache miss and
RubberBand's R2 reset. The reset scavenges deferred allocations and can
reconfigure processing on the render thread. A full realtime pass requires
prepared playback or an allocation-free miss path in the shared warp player.

**[BLOCKER] Source/Midi/ShakeMidiState.h:174.** The existing Live Play MIDI
output calls MidiBuffer::addEvent on the output buffer. JUCE inserts storage
when capacity is insufficient. Groove playback itself emits no host MIDI.
Proving adequate host-buffer capacity or providing an owned preallocated
output handoff is required for a callback-wide allocation guarantee.

## Cross-thread ownership

- During audition, the audio callback publishes the normalized loop phase and
  request ID together in a lock-free 64-bit scalar after each positive-length
  block. The editor polls that scalar and paints the matching preview. This
  handoff adds no container growth, object reclamation or render-thread UI calls.

- The editor starts recording directly through the existing non-render writer.
  Timing edits are guarded by the session mutex and allowed only for a stopped,
  empty pattern. REC publishes the selected meter and positive
  loop length with the complete timeline. Legacy groove length is pinned before
  publication so punches cannot shorten it during a take. The first-note UI
  transition reads the drained working pattern on the message thread.
- The processor owns the fixed 16,384-entry capture ring. Audio writes event
  data before publishing its write index. A mutex serializes non-render
  consumers. They acquire the published prefix and release the read index
  after copying/consuming it. Overflow drops new input and queues a gate-close
  marker when space returns. Selection epochs discard records for old drafts.
  Only non-render consumers compact note vectors or rebuild files.
- Audio owns the beat accumulator, cursor, punch serials and sounding-pitch
  mask. A lock-free double publishes position to the editor and gate-length
  snapshots. REC initializes the displayed count-in. The host meter is
  retained on audio and published to setup via an atomic integer.
- The processor owns the working pattern, held indices, slot map and per-pad
  undo snapshots. The editor, processor timer and host state functions access
  them under the non-render session mutex. REVERT compacts the note vector
  and remaps retained held indices. Each edited pad has one snapshot per pass.
  Earlier passes remain available for repeated undo until the take ends.
  History memory grows with edited parts during long takes. Snapshot
  creation and destruction, sorting and file
  serialization all run on the non-render side.
- A serialized writer constructs one exclusive timeline slot. Release/acquire
  publication transfers its index, request identity and refresh flag together.
  A superseding writer reclaims an unread pending slot. The render reader
  returns its old slot only on successful compare/exchange. Audio never
  destroys a timeline. Processor teardown owns final destruction.

## Verification

Static audit of the final changes and the reachable JUCE and Rubber Band source.
Builds, host validation, allocation instrumentation and listening tests were
not run.

## Residual risks

The ring drops new events at capacity. The 32,768-note pattern limit reserves
space for instrument undo. Newly captured or reverted notes reach loop playback
through the processor's message-thread timer. A stalled message thread can
delay their first replay. Dense timelines can reach the dispatch ceiling.
Visual tick and cursor updates are limited by the host UI refresh rate.

## Conclusion

The shared warp fallback and Live Play MIDI output allocation remain blockers
to a callback-wide realtime pass.

## Empty-card timing follow-up

Realtime audio audit: PASS for the empty-card timing handoff.

- Audited entry points include `processBlock` timeline adoption and recording
  clock updates, and `processBlockBypassed` timeline reset.
- The editor reads the existing atomic host meter to display setup. An edit
  writes the working draft under the non-render session mutex. REC copies the
  validated meter and positive loop length into the existing timeline slots.
  The same 2, 4 or 8 bars and power-of-two denominator bounds apply.
- The writer owns timeline storage and publishes the slot index atomically.
  Audio adopts the slot without taking the session mutex or releasing storage.
  Zero-frame blocks skip capture, click generation and clock advancement.
- Static source review and whitespace check completed. Xcode could not write
  its cache in the sandbox. The elevated build was declined.
- The callback-wide blockers above are outside the timing handoff. Interactive
  host verification remains open.

No new realtime allocation, wait or ownership change was found in the timing path.
