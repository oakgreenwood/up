# Samples And Velocity

Read for sample loading/naming, MIDI mapping, velocity groups/gain, or variations.
For transient JSON or note-off behavior, also read
[playback, warp, and transients](playback-warp-and-transients.md).

## Loading And Naming

`juce_add_binary_data` embeds `audio/samples/*.wav`; the CMake glob excludes `*.wav.asd`.
The parser strips BinaryData's `samples_` prefix, then accepts a numeric note
index `N` with optional `vX` (velocity group), `nY` (variation), and `pZ` (pitch
slot), e.g. `1_v2_n3_p1.wav`. Each omitted optional index defaults to `1`.
An optional final `_u` or `_d` token selects a playback direction,
e.g. `26_v2_n3_u.wav` or `26_v2_n3_p2_d.wav`. Direction tokens are case-insensitive.
Duplicate `v`/`n`/`p` tokens, non-positive values, unknown tokens, or repeated /
non-final direction tokens skip the sample.

Pitch slots and directional pairs expand the note map before MIDI assignment.
Each `(noteIndex, pitchIndex)` with any direction suffix reserves two adjacent
notes: the first always requests `_u`, the second always requests `_d`. Ordinary
slots reserve one. Later numbered groups shift by the inserted slots, preserving
numeric gaps and existing pitch-slot order. `midiNote = 48 + mappedNoteIndex - 1`
continues to identify the group's first note. A directional pair extending past
MIDI 127 is omitted entirely. Each directional pair also has an accent alias at
`47 - floor((midiNote - 48) / 2)`. This uses pitches below the regular sample
map and preserves its U and D pitches.

Playback/editing uses one group per `(noteIndex, pitchIndex)`, ignoring
velocity/variation/direction. The UI grid combines all pitch groups with the
same `noteIndex` into one cell and displays the ordinary pitches, including
up/down pairs. `1_v1_n2` and `1_v1_n3` share a cell; `4_v1_n1_p1` and
`4_v1_n1_p2` also share a cell but retain independent editing groups. The SAMPLE
tab's start/end trim belongs to the selected pitch group. The start maps onto each layer/variation's own length; the end
removes the same amount of time from each source's end. Its waveform
uses the lowest numbered variation in the velocity layer selected by MIDI
velocity 64, or the nearest populated layer if that one is empty. Directional
groups also show a separate waveform for each available direction, applying
the same selection rule to that direction's loaded files.

RP lists one entry per loaded sample number. Its label uses the first nonempty
`name` from a loaded variation's transient JSON, with the filename number as
fallback. The chosen sample starts at the destination's first MIDI note and
brings every pitch, direction, velocity layer, and numbered variation. Each
pitch keeps its bundled WAV levels, velocity-layer gain curve, and saved Gain
setting. The difference in MIDI range width shifts later numbered pads and
preserves gaps between them. Accent aliases follow the new directional roots.
The source remains available at its own slot and in the picker.

`getEmbeddedSampleGroups()` shares the loader's resource-name collection and
pitch-slot mapping to inventory numbered noise-trigger choices before APVTS is
constructed. It does not decode audio. Noise trigger selection uses the group's
mapped MIDI root note and therefore includes all of its velocity layers,
variations and playing voices. The inventory stays immutable during rendering.
Each loaded sound also owns an immutable noise-trigger table: one start hit for
one-shots, JSON markers for loops/warp sources, and prepared source peak values.
The noise's 80/20 strength rule combines these peaks with the existing velocity,
sample Gain and ADSR multipliers; it does not change percussion velocity gain.
See [noise modulation](playback-warp-and-transients.md#noise-pump--follow).

## Velocity Inventory And Selection

Current `audio/samples/*.wav` inventory:

The warp/loop flags and optional original BPM come from each sample's transient
JSON. Every bundled `warp=true` source—sample groups 13, 20, and 22–25—
declares `"bpm": 153`.

| Note index | MIDI note | Loaded velocity groups and variations |
| --- | ---: | --- |
| 1 | 48 | `v1:n1-n4`, `v2:n1-n4`, `v3:n1-n4`, `v4:n1-n4` |
| 2 | 49 | `v1:n1-n3`, `v2:n1-n2`, `v3:n1-n2` |
| 3 | 50 | `v1:n1-n3`, `v2:n1-n3` |
| 4 | 51 | `v1:n1-n3`, `v2:n1-n3` |
| 5 | 52 | `v1:n1-n4` |
| 6 | 53 | `v1:n1-n3` |
| 7 | 54 | `v1:n1-n3`, `v2:n1-n3`, `v3:n1-n3`, `v4:n1-n3` |
| 8 | 55 | `v1:n1-n3` |
| 9 | 56 | `v1:n1-n4`, `v2:n1-n3`, `v3:n1-n3` |
| 10-25 | 57-72 | one default sample each: `v1:n1` |
| 26 | 73 (`u`), 74 (`d`), 35 (accent) | `v1:n1-n4`, `v2:n1-n4`, `v3:n1-n4`, each with `_u` and `_d` |

Per MIDI note, `groupCount` is the highest velocity-group index, not the count
of non-empty groups. If a selected group is empty, search outward by distance,
checking the higher group before the lower group at each distance.

Each mapped note, resolved velocity layer and actual sample direction has its
own variation history. A pool with multiple `n` values skips the last one it
played. Each eligible variation has weight `1 / (1 + plays - fewestPlays)`, where
`fewestPlays` is the lowest eligible play count. Tied counts have equal weight.
One variation plays on every hit, and two alternate. Files that share an `n`
value in the same pool share its count. Once that value is selected, its file
is chosen uniformly. Normal down hits and accents share the down pool.

The groove metronome applies the same weighted rule to two independent pools
from `audio/metronome/*.wav`. Each filename stem ending in `High` is one
downbeat variation, and each ending in `Base` is one variation for the other
beats. The suffix match is case-insensitive.

## Alternating Directions

Directional MIDI notes select fixed directions, independently of playback
history: repeating the first note repeatedly requests `_u`; repeating the second
requests `_d`. The accent alias also requests `_d`. These notes share one
selector entry, effects/trim cache
and noise-trigger identity, keyed by the first note. Different pitch slots remain
separate groups. Note-off tracks each actual input note independently. Velocity
and variation selection remain independent for each direction.
Pad audition cycles through the mapped notes for its pitch slots on successive
clicks, using U then D for each directional slot. Each hit uses velocity 100 and
the ordinary layer and numbered-variation selection rules. A mouse press keeps
the note held for the chosen variation, so its JSON determines whether it uses
note-off release and whether it loops.

The first SHAKE hit defines the up direction for the session from the opening
displacement. The opposite direction is down.
A pause of at least 30 ms lets the next movement repeat the
same direction. A down stroke sends the group's `_d` note and supplies the
reference cursor speed for the next up stroke. An up stroke can send the
accent pitch once a D sound has started since SHAKE last sent a D or accent
note. Its measured speed must exceed the reference by at least the Accent
Threshold, which defaults to one editor width per second. Accents must be
at least 1.2 seconds apart. If the emitted velocity falls in the group's v3
range after limiting consecutive hits, SHAKE sends ordinary U and retains
its accent timing and direction history. An accent uses its own output velocity
for layer and variation selection. The next physical D sends
`_u` once and still supplies a D speed reference. Until that D arrives, another
U plays `_u`.
Two seconds without a stroke, playback or recording starts, and playing
another mapped sample group clear the accent reference and pending substitution
and keep the session axis. Starting a new SHAKE session or selecting
another group establishes a new axis at the next stroke. Incoming fixed notes
retain their named direction, including the accent pitch in recorded clips.

Ordinary `_d` playback starts 20 ms into the original sample, subject to the
selected trim, and fades in over 10 ms. Accented `_d` starts at the selected
trim and fades in over 100 ms. These linear fades use output time and layer
with the editable sample Attack.

If the selected velocity layer lacks the required direction, search the other
layers by distance, preferring the higher layer on ties. A matching direction
anywhere in the group takes priority over ordinary samples. If that direction
is absent from every layer, use the nearest ordinary pool, then the nearest
opposite-direction pool. The requested MIDI direction remains fixed even when its sample is borrowed. Borrowed samples retain their actual velocity-layer
gain ranges; the incoming velocity is clamped to that range for the gain ramp.

Starting an actual `_d` fades all active `_u` voices in the same mapped
group. Starting an actual `_u` fades that group's active `_d` voices.
Loose adjusts each outgoing voice's fade between the incoming sample's first
positive JSON transient time (100 ms fallback) and the outgoing voice's
remaining playback time to its trimmed end. The remaining length caps the fade.

These rules apply across velocity layers, variations and MIDI
channels; other groups and pitch slots are unaffected. Choking follows the
actual sound's immutable direction tag, including direction fallbacks. Ordinary
fallback sounds do not schedule this fade.

The fade begins when the new opposite-direction hit reaches the output after
the existing voice-effect latency. A quadratic ease-out multiplies the final voice
output, including effect tails, from unity to exact zero, then clears the voice.
Further hits do not postpone a scheduled fade. Directional voice stealing
prefers a voice other than the group's opposite-direction voices so their fades
can complete; if every voice is a matching opposite-direction voice, the existing
hard steal remains necessary within the fixed voice count.

The loader builds separate ordinary/up/down variation pools before rendering.
Only successful voice starts update the preallocated play counts and last
variation. History survives pauses, transport changes and preparation within
the same instance and starts fresh when the sample mappings are built.
See the [direction playback audit](realtime-audio-audit-sample-directions.md)
for the existing warp fallback blocker.

### Cursor-Generated Hits

The immutable group inventory records whether any successfully loaded sound has
a direction suffix. The sample editor uses this flag to enable `SHAKE` without
reading mutable synthesiser state. Gestures use the
selected group's adjacent U and D notes and its accent alias. TRACK MIDI selects the route: on sends through
`ULICHPERC MIDI`, with returned DAW MIDI playing/capturing the sound; off uses
the existing bounded local queue for internal playback/capture.
The gesture tracks stroke direction on the session axis. If a hit is rejected
immediately, the gesture rebases the cursor and keeps the last accepted hit's
history. SHAKE detects a hit after 20 logical pixels of travel or when an
armed partial stroke reaches 75 ms. The speed for MIDI
velocity is the qualifying travel divided by time since stroke onset. A
timeout includes time spent stationary.
The square-root MIDI curve uses a 2.0x speed multiplier through velocity 70,
then decreases the multiplier to 1.4x at full scale. The curve uses a fixed
reference speed of two editor widths per second.
The 23-point accent comparison uses the current U's measured MIDI velocity and the
previous D's measured velocity after LINK U/D. For this comparison, the link
uses the preceding U's measured velocity as its reference before output limiting.
The v3 exclusion uses the previous hit's emitted velocity after linking and
output limiting.
Successive SHAKE hits normally change the emitted velocity by at most 20 points.
When a U reference is available, each physical D stroke's
measured velocity is clamped within five points of the last accepted physical
U stroke's emitted velocity. The physical directions govern the link even
when the accent sequence uses a different note. A stroke-history reset or
two-second pause clears the U reference and the first hit uses its measured
velocity. The emitted velocity governs
layer and gain on either route. See [SHAKE tuning controls](ui.md#cursor-shake-mode).
Transport resets still invalidate the gesture generation, but
routing and the expected-note input check do not depend on recording state.
Only TRACK MIDI mode arms the missing-input warning; internal audition stays quiet.

The export cache captures local/returned SHAKE notes and other incoming MIDI notes for
mapped samples, retaining velocity and MIDI channel. Its four-second take split
applies only while stopped; the accent-reference timeout above still
applies independently during all transport modes. See [captured MIDI](ui.md#captured-midi)
for transport boundaries and live copy/drag snapshots. Incoming capture does not
add incoming notes to the generated plugin MIDI output.

Generated local/helper notes use channel 1 and a 30 ms gate, shortened before an
overlapping retrigger. Ordinary one-shots still ignore note-off. Warped/looping
sounds retain their existing incoming MIDI note-off semantics. Returned notes
feed audio, MIDI activity, noise triggers and capture; they are not echoed to
plugin MIDI output. Local mode retains its supported generated MIDI output.
Recording/replaying notes retains random variation policy.
See [shake UI](ui.md#cursor-shake-mode) and the
[virtual MIDI audit](realtime-audio-audit-virtual-midi.md).

### Touchpad-Generated Hits

The numbered pad uses its lowest loaded pitch slot as the primary note for
Touchpad Live Play. When a physical contact is available, a touch outside the
centred 45% by 45% rectangle selects that pad's `p2` mapped MIDI note if loaded.
Each pitch keeps its own velocity layers, variations and sample-specific
settings. Both share the generated-note gate, local MIDI output and take capture
used by cursor shake. See [Touchpad Live Play](ui.md#touchpad-live-play).

### Microphone-Generated Hits

AUDIO TRIGGER plays the non-directional pad's primary mapped MIDI note. At a
peak of -38 dBFS or above, the detector measures the maximum absolute input
amplitude in a 5 ms window, across both channels if stereo. Accepted peaks
use the original velocity curve, with velocity 1 at -35 dBFS or quieter and
velocity 127 at -5 dBFS or louder. Onsets are at least 70 ms apart. The detector
rearms after 12 ms below -41 dBFS. It can also recognize a new attack over
sustained audio when the input and its 1 ms amplitude envelope reach -38 dBFS
and the envelope is at least three times its recent 10 ms average. Both paths
use the same 5 ms peak window.
To reduce retriggering from speaker bleed, a peak at least 4 dB quieter than
the last accepted hit is suppressed if it arrives 210–260 ms later. The
guard still applies after that suppressed onset. Hits use the ordinary
velocity layers and variations.
TRACK MIDI determines whether the hit uses the local gate, take capture and
supported plugin MIDI output or is sent through the DAW's MIDI input.

## Velocity Ranges

Convert JUCE velocity once at note-on:

```cpp
midiVelocity = clamp(round(velocity * 127.0f), 1, 127);
```

| Group count | Group 1 | Group 2 | Group 3 | Group 4 |
| ---: | --- | --- | --- | --- |
| 1 | 1-127 | - | - | - |
| 2 | 1-63 | 64-127 | - | - |
| 3 | 1-42 | 43-85 | 86-127 | - |
| 4 | 1-31 | 32-63 | 64-100 | 101-127 |

Four groups use the special ranges above. Other counts use
`ceil(groupIndex * 128 / groupCount)`, clamped to MIDI velocity `1..127`.

## Velocity Gain

Select one group and variation without crossfading. `PercussionVoice::startNote`
computes the within-group gain ramp. Render multiplies `env * velocityGain` by
the independently smoothed sample-specific Gain multiplier (-20..20 dB, default
0 dB); the velocity calculation below remains unchanged:

```cpp
t = groupMax > groupMin
      ? clamp((midiVelocity - groupMin) / (groupMax - groupMin), 0.0f, 1.0f)
      : 0.0f;

groupSpanDb = 20.0f / groupCount;
velocityGainDb = (-0.5f * groupSpanDb) + (t * groupSpanDb) + 4.0f;
velocityGain = Decibels::decibelsToGain(velocityGainDb);
```

`velocityGroupIndex` does not directly affect the formula. Every group uses the
same ramp; gain resets at group boundaries as `t` returns to `0`.

| Group count | dB span per selected group | Gain at group min | Gain at group midpoint | Gain at group max |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 20.00 dB | -6.00 dB / 0.50x | +4.00 dB / 1.58x | +14.00 dB / 5.01x |
| 2 | 10.00 dB | -1.00 dB / 0.89x | +4.00 dB / 1.58x | +9.00 dB / 2.82x |
| 3 | 6.67 dB | +0.67 dB / 1.08x | +4.00 dB / 1.58x | +7.33 dB / 2.33x |
| 4 | 5.00 dB | +1.50 dB / 1.19x | +4.00 dB / 1.58x | +6.50 dB / 2.11x |

Boundary examples:

- 4 groups: velocity `31` ends group 1 at `+6.50 dB`; `32` starts group 2 at `+1.50 dB`.
- 3 groups: velocity `42` ends at `+7.33 dB`; `43` starts the next group at `+0.67 dB`.
- 2 groups: velocity `63` ends at `+9.00 dB`; `64` starts the next group at `-1.00 dB`.
