# UI

Read for selector layout or MIDI activity. For selected-group identity, parameter
attachments, automation, or persistence, see [parameters and state](parameters-and-state.md).
Audio/message-thread activity handoff changes require the
[realtime audio audit](../.agents/skills/realtime-audio-audit/SKILL.md).

The plugin editor defaults to 100% (1320 × 670 logical pixels), with 18-pixel
inner padding at that scale.
The main editor background is `#CDD0C3`.

`PluginEditor.cpp` assembles and positions the editor components. Look in
`Source/UI/Editor/` for the editor's Groove, Live Play and noise-import handlers.

## Editor layout and zoom

Right-click the editor background to choose 70%, 85%, 100%, 115%, or 130%.
The editor requests nominal window sizes of 924 × 469, 1122 × 570, 1320 × 670,
1518 × 771, and 1716 × 871, respectively, before host display scaling. If the
host provides less space, the editor fits the layout uniformly within it.
The last selected zoom is a per-user preference shared across instances,
projects, and plugin formats. Each editor reads it when opened. Editors
that are already open keep their current zoom.

Lay out components once in the 1320 × 670 content component. Its transform
scales text, icons, gaps, and hit targets together, independently of host DPI.
Compute shared edges and remaining space from the surrounding component bounds.
The groove panel fills the remaining left column and the groove browser uses
the pad grid's bounds at every zoom level. OS dialogs and host window chrome
use their own scaling.

## Grooves

GROOVES fills the global page column between the left margin and the pad grid,
using the pad-to-noise section gap. The four global knobs share the row below.
GROOVES opens a searchable list in the pad grid’s bounds. The funnel reveals
an inclusive BPM range and a BEAT selector containing the active preset's time
signatures. The browser lists patterns with at least one note from the active
preset. Name, BPM and BEAT filters apply to those patterns.

Press a row’s play icon to loop that pattern through the sampler at its stored
tempo. A gray playhead tracks the loop in the playing row or current pattern
preview. Pause, close or Escape stops the audition. Clicking the rest of the row
loads that pattern and returns to the pads. The current pattern also has a
loop/pause control. Click its name to edit it in place. Press Enter to
commit the name or Escape to cancel. The bookmark appears for a draft with at
least one note and unsaved changes. It saves the groove to the active preset's
list and the shared library.
GROOVES prompts before opening the browser when the working pattern has
at least one note and unsaved changes. **Save** saves the groove to the library
before browsing. **Discard** opens the browser and lets the user replace the
draft by selecting a different groove. Closing the browser or auditioning a row
keeps the draft. NEW uses the same prompt before replacing the current groove.
Click the dimmed backdrop or press Escape to close the prompt and keep editing.
A failed save keeps the working pattern active.

NEW starts an empty numbered four-bar draft using the project meter (4/4
when unavailable). The bookmark and the groove prompt’s **Save** button write a shared MIDI
file. With no working pattern, including after Init, the card shows
the same four-bar setup with the current project meter. Editing its timing starts
a draft. The empty card shows bars and meter in place of the pattern name,
play button and MIDI drag icon. Choose 2, 4 or 8 bars. Click either meter
number to type, drag it horizontally or vertically, or use arrow keys. The
numerator accepts 1–99 and the denominator accepts 1, 2, 4, 8, 16, 32 or 64.
The active number has a gray highlight. The first recorded note brings back
the usual controls, which become usable when recording stops. If REVERT empties
a new pattern, its timing controls reappear.

The header BPM follows project tempo by default. Click to type, drag horizontally
or vertically, or use the arrow keys to set a fixed whole value from 20 to 999.
Double-click to restore project sync. Editing BPM before the first groove is
created starts a draft.

REC counts one bar in the selected meter at the groove's BPM, then plays and
records the pattern in a loop. The Woodpecker shows Back at rest and briefly
switches to Hit when a metronome click begins. The metronome clicks on each
denominator beat, accenting the start of each bar. The filled recording circle
pulses, the BPM and meter controls lock,
and the preview shows the loop position and newly recorded hits in red.
The first recorded hit on a pad in each loop pass clears that pad’s notes
from the hit onward, across all its pitch and SHAKE variations.
Notes crossing the hit are shortened. REVERT restores the last played pad
to its state before its latest pass,
including its U, D and accent pitches. Press REVERT repeatedly to undo earlier
pad passes until the notes match the pattern at the start of the take. STOP ends the take and unlocks the card.
Closing or hiding the editor stops the count-in, recording and pattern
playback. Recorded notes stay in the working pattern. Opening GROOVES also
stops a take. Space stops an active take or pattern
preview when the host delivers the key to the plugin. Starting a take or
preview gives the editor keyboard focus if needed. Space retains its normal
behavior in text fields.

The current groove and library previews draw SHAKE accents on the corresponding
D lane for that pitch and MIDI channel. Audition, saved grooves and dragged MIDI
use the original accent note.
Drag the file icon to a DAW to export the current working notes as one MIDI
clip, including the groove tempo, meter, channels and velocities.

## Presets

Click the preset name in the header to open **Save as…**, **Init preset**, and
the saved preset list. The arrows cycle through saved presets in natural sort
order. From Init, Next opens the first saved preset and Previous opens the last.
Use the dropdown to select Init, which restores the startup settings, follows
the host tempo, and clears the working groove and its list.

Changing presets or choosing Init with unsaved edits opens a **Save** and **Discard**
prompt over a dimmed backdrop. Click the backdrop or press Escape to keep editing
the current preset. Save updates a named preset. Saving edits from Init opens
the name dialog before switching. A failed save leaves the current preset active.
Save as includes the working pattern in the new preset's groove list when it
contains at least one note. Empty setup can still be recalled with the preset.
A successful preset load leaves groove playback and recording stopped.

## Background Noise

The global page groups noise in a `NOISE RYTHM` panel at the bottom-right
of the padded editor area, with a transparent panel over the editor background, a
black heading/border, #6B6D68 uppercase captions, black waveform/text and
#8E8B8B slider tracks.
Inside the frame, controls run vertically: SOURCE dropdown, waveform, TRIGGER
dropdown, a shared VOLUME / RELEASE slider row split into equal widths with an
18-pixel gap, then PUMP/FOLLOW. Release shows integer milliseconds in its hover/drag
popup, matching Volume's interaction. Attack and Rise controls have
been removed. The other global controls remain to its left. The former global
Tempo sync button is removed; loop tempo and playback mode are in the SAMPLE tab.
The panel takes 30% of the padded area's width and 60% of its height
(385 x 380 px at the default editor size). Compact vertical spacing and a
40-pixel-high waveform fit its controls inside the shorter panel. Text sizes
are unchanged. The sample grid occupies the bottom centre with a 30-pixel gap
between its right edge and the noise panel.

Source starts with an `Upload file` action, then lists every embedded `audio/noise/*.wav` without its extension, followed by
one entry for each custom noise. Empty reserved host slots are omitted. Both dropdowns
use bold black text, simple chevrons and no box/background; long source names
truncate with an ellipsis. Trigger defaults to All samples and includes each
numbered sample group. Volume fills its thick track from the left; modulation
fills from centre toward the thumb, with PUMP/FOLLOW captions at opposite ends.
All three sliders have black rounded vertical handles; Release fills from the left.

`Upload file` opens an asynchronous native file picker with multi-selection and
an extension filter from the same registered audio decoders used by noise imports.
It adds files through the existing import queue. The action is not a source or
host parameter choice: the default and current selection stay unchanged when
opening or cancelling the picker. It stays first when the custom list refreshes.
Closing the editor cancels its pending picker. Selected files still undergo the
normal decode and size checks; an extension alone does not guarantee valid audio.

`NoiseWaveformEditor` draws the full source from 1024 immutable min/max bins,
combining stereo peaks without cancellation and scaling by the source peak for
visibility. A black frame contains the waveform; excluded audio is shaded with
20% black. Drag either endpoint handle to change the loop region. Clicking
elsewhere in the waveform moves the nearest handle. Grabbing either handle
smoothly stops noise once; playback stays stopped throughout the drag and
restarts from the final selected start after release. Its gain setting is
unchanged, so a muted source stays muted. Canceling a drag by hiding/closing the
editor, switching source or replacing imported audio also releases the temporary
stop. Handles stay ordered, with
extra hit space around the full-file endpoints. Even a host-collapsed region's
start remains reachable from its left side. Source changes terminate a drag;
a 30 Hz message-thread timer follows source/trim automation without touching
sample data. Bundled peak summaries are built during processor construction; imported peaks
are built on the background loader and copied into the UI on publication.

A single one-pixel `#CDD0C3` vertical playhead line follows active noise playback
at the existing 30 Hz UI refresh rate. It is shown only on the currently playing
source and within the displayed trim range. Stopping/muting noise, completing
the trim-stop fade, bypass and release clear it. The line resumes when playback
restarts. Pump/Follow modulation does not stop the underlying loop or its cursor.
The line has no marker, label or separate interaction.

Drop one or several supported audio files anywhere over the plugin editor to add custom
noises without replacing earlier entries. Imports queue in the background; the
last accepted file is selected and trim resets to the full file. Previously
added sounds remain selectable. Up to 64 custom entries are supported. Imported
display names remove square brackets and their contents
(including multiple/nested groups), then trim/collapse whitespace. For example,
`Street [120 BPM] [take 2].wav` displays as `Street`; an empty result displays as
`Imported audio`. Repeated names get numeric suffixes. This cleaned name is saved
and is also applied to older
restored imports. The actual file on disk is not renamed.
Gain remains unchanged, so a muted instance stays muted. WAV,
AIFF, FLAC, Ogg/Vorbis and MP3 are supported, with additional codecs supplied by
the platform. Imported audio is embedded in saved plugin state and survives
moving/deleting the original file. Further drops append entries; bundled and
previous custom choices remain available. Decode failures show an error dialog. The
128 MiB per-file and 512 MiB total-library limits apply to decoded mono/stereo
float audio, not compressed file size. Failed files leave existing entries intact.
While supported files hover anywhere over the editor, the entire noise panel
is covered by an opaque `#A5A4A4` overlay with centred black `Drop noise` text.
The editor owns the drop target, so moving across child controls keeps the
overlay active. It clears on exit, drop or editor hiding. Drops also work while
Edit Samples is open; the overlay appears at the noise panel's usual bounds.

Volume defaults fully left to `−∞ dB` (off); its next step is -60 dB, then
0.1 dB steps through +10 dB. Hover/drag shows gain in the popup; double-click
returns to silence. Raising gain starts the selected region independently of
MIDI and transport. Returning fully left fades out and stops playback.

Pump/Follow defaults to zero/centre. Left ducks noise, reaching complete ducking
on hits after the attack. Right lowers the untriggered background throughout
its travel. Both sides use square-root depth for a stronger response near centre
and a gentler approach to full effect: +/-35 on the -50..+50 scale corresponds
to about 84% effective depth. Slider position/fill still represents the raw saved
amount. The separate Follow trigger boost
uses a square-root response, reaching its ceiling 30% of the way from centre to
full right (+15 on a -50..+50 scale); full right reaches silence between hits
after release. Double-click returns to neutral. Release uses a horizontal
slider with an integer-ms popup, ranging 1..2000 ms with 150 ms default and
double-click reset. Attack is fixed at 5 ms and Follow Rise at +12 dB, including
for older projects; neither has a knob or value readout. Release returns noise
in Pump and fades it out in Follow.

`NoisePanel` owns the controls, layout, attachments and source menu refresh.
The editor places the panel, opens the native upload picker and handles
editor-wide drops. The whole panel hides while Edit Samples is open, ending
any active waveform gesture. Noise parameters remain global, saved/automatable
and excluded from Apply to All. See
[trim playback](playback-warp-and-transients.md#background-noise) for the 2 ms
edit fades and region-boundary crossfade.

## Sample Effects Modal

### Touchpad Live Play

LP on a non-directional pad opens the same `#D9D9D9` playing area used for
cursor shake. It replaces the grid, section gap and noise panel. The groove
panel stays visible and pattern playback can continue during Live Play.
Opening the groove browser closes Live Play and uses the grid area. The
Live Play surface shows centred black (`#000000`) `HIT TOUCHPAD TO PLAY` and two bottom controls,
`TRACK MIDI` and `AUDIO TRIGGER`. The first click or tap-to-click in the area
plays a hit. Use the close cross or click empty editor background to dismiss the
area. Interacting with a control keeps Live Play open.
The grid returns to its previous page.

Pads with a separate `p2` pitch show a one-pixel `#989191` outline for the
centre pitch zone, spanning 45% of the area's width and height.

With a macOS trackpad, put the pointer inside the area before touching the
trackpad so AppKit can report the contact. The centre 45% of both physical axes
plays `p1`; outside that rectangle plays `p2` if it exists. The pointer position
only determines whether the area receives the click. Force Touch measures the
peak pressure during the first 65 ms of the press, or until release if sooner,
and maps it linearly from velocity 30 at zero pressure to 127 at 0.40 pressure.
Higher readings stay at 127. A Force Touch click with zero captured pressure
plays at 30. Clicks that don't advertise pressure support use velocity 100.
Mouse clicks and other clicks without contact coordinates use the primary pitch.
Windows passes single-finger taps and clicks as mouse events, which use the
primary pitch at velocity 100.

The pad ignores another press within 30 ms of the last accepted hit, across
both pitch zones. The interval starts at mouse-down, before any Force Touch
measurement delay, and applies to both TRACK MIDI routes.

TRACK MIDI uses the same saved switch and DAW return-input check as cursor
shake. With it off, the area plays locally. With it on, the area sends the
selected pitch and velocity through `ULICHPERC MIDI` while open and unbypassed.

Turning on AUDIO TRIGGER switches the area to `PLAY INTO THE MIC`, hides the
touchpad pitch outline and uses the same TRACK MIDI routing switch. It also
shows `Input routing` below the switch. Clicking it opens a modal guide for the
detected DAW or Standalone. The modal is centered and takes 40% of the editor's
width and height. It uses black text and a square black border on `#A5A4A4`,
over a 70% black overlay. A matching screenshot fits below the instructions
with a 15 px gap and keeps its aspect ratio. Click anywhere in the editor or
press Escape to dismiss the guide. Hosts without a dedicated guide get general
instrument sidechain instructions. Turning AUDIO TRIGGER off restores
touchpad play. Closing the area stops detection. The switch retains its
choice for the lifetime of the editor. See [microphone routing](building.md#live-play-audio-input)
and [input velocity](samples-and-velocity.md#microphone-generated-hits).
With TRACK MIDI on, a dedicated worker forwards microphone notes while the
editor continues its regular refresh. The plugin plays the sample when Live
returns the note.

Routing screenshots are embedded PNGs under `ui/info/AUDIO TRIGGER`. Their
basenames match the resource names in `Source/UI/InputRoutingGuide.h` with
`.png` replacing `_png`. For example, Ableton Live uses `ableton.png`.

### Cursor Shake Mode

The grid cell's LP button opens a dedicated shake area for its first directional
pitch slot. The opaque `#D9D9D9` area replaces the sample grid, the 30-pixel
section gap, and the noise panel, using their combined
bounds. The other global effects remain visible to its left. Opening the area
always disables shake first; it does not immediately claim the MIDI helper or
start generating notes.

Centred `MOVE CURSOR TO SHAKE` text is 30 px bold and `#716C6C` while disabled.
The smaller 22 px black `CLICK TO START` text beneath it is a prompt.
Clicking inside the area outside TRACK MIDI and ACCENTS toggles shaking,
including clicks on either text. Enabling shake turns the instruction black
and changes the prompt to `CLICK TO STOP`. Clicking again disables new shake
gestures, restores the grey instruction and returns the prompt to
`CLICK TO START`. The area stays open.
A `TRACK MIDI: ON` / `TRACK MIDI: OFF` button sits at the area's bottom
centre and uses the existing saved routing choice. Clicking it also enables
shake if disabled; an already enabled session stays enabled.

The Loose knob sits above the playing area. It and the other interactive
controls keep Live Play open. Click empty editor background or the cross above
the area's top-right corner to dismiss it.
Closing or hiding the editor stops new gestures, invalidates the old target,
releases the helper lease and pending input checks, and restores the grid/noise
panel. Existing sounding voices retain their normal tails. Reopening starts
disabled again. The grid's selected page is retained.

While this area is open, cursor shaking is confined to its bounds and excludes
TRACK MIDI. Leaving the area rebases the gesture so
re-entry does not turn the pointer jump into a stroke. Mouse-button drags do
not shake. ED opens the separate sample editor.

When the sample editor is open for a group containing `_u` or `_d` sounds, `SHAKE`
appears at the top right, on both tabs. It defaults off and is editor-session
state, not a saved/automatable parameter. When enabled, cursor movement anywhere
inside the editor triggers the selected group without clicking, except over
the SHAKE tuning controls. Knob/handle drags retain their normal editing behavior and do
not generate shake hits. Leaving the editor rebases the cursor so re-entry does
not interpret the jump as a stroke. Hiding/closing the editor or closing sample
editing disables the mode. Selecting another directional group resets the
gesture and target; selecting an ordinary group turns it off.

`TRACK MIDI` appears directly below SHAKE for directional groups, on both tabs.
It defaults off for new state and reuses the saved `virtualMidiInput` choice:
off = internal SHAKE audition; on = send through `ULICHPERC MIDI`, playing only
returned DAW input instead of also triggering locally. Normal incoming MIDI
continues to play in either mode. Mode changes reset stroke and accent history,
the target, and pending checks. The active session keeps its direction axis.
The button follows restored project
state and is not an automatable host parameter. There is no routing popup or
RECORD/PLAY control, and no recording-state detector or Control Surface is needed.

With TRACK MIDI off, the existing fixed local SHAKE queue supplies audio/capture
and generated plugin MIDI output where supported. No helper lease is held and
no missing-input warning is armed. With TRACK MIDI on, the helper is claimed
only while SHAKE is enabled and not bypassed. DAW input routing/monitoring is
required (normally armed with Monitor Auto in Live); returned MIDI alone supplies
new playback/capture. Pending old direct note-offs may flush and existing voice
tails can finish; the switch prevents new local triggers rather than killing
ordinary MIDI voices. Discovery remains timer work, not mouse-motion work.

TRACK MIDI + SHAKE explicitly selects the input check, independently of whether
the DAW is stopped, playing or recording. The first unanswered stroke for each
U, D or accent pitch starts a one-second wait before sending. Only incoming positive
note-ons of that exact pitch, on any channel, acknowledge it. Local generated
activity, note-offs, resets and other pitches do not. Repeated unanswered strokes
do not extend the deadline; failed helper sends still arm it.

After timeout, the editor timer shows `Enable ULICHPERC MIDI in your DAW settings.`
The asynchronous alert appears once per TRACK MIDI/SHAKE target session. Turning
TRACK MIDI or SHAKE off, changing target, bypass, hide/close cancels pending checks.
Recording start/stop alone does not change the selected mode or cancel checks.
An unrelated controller playing the same pitch can satisfy the check; this is
input presence, not source-port identification or proof of recorded clips.

Stroke Travel is 20 logical pixels. The first hit measures displacement from the starting point
and defines U. Later hits measure travel along the U/D axis. Velocity uses
average speed from the start of the qualifying stroke.

Stroke Timeout is 75 ms. A stroke arms the fallback after traveling one quarter of the trigger distance,
with a 3 px minimum. A further move reaching Stroke Travel before the deadline
sends the hit immediately. An armed stroke can fire at the deadline even if the
cursor stops. A reversal cancels the old stroke. The fallback averages motion
over the elapsed measurement including any time spent still.

D points opposite U. Hits are at least 12 ms apart to reject jitter. After
calibration, movement near perpendicular to the axis does not start a stroke.
After at least 30 ms without cursor movement, the next stroke can use either
direction.

SHAKE accents are automatic. U must exceed the previous D by at least
23 MIDI velocity points.
The comparison uses U's measured velocity and D's velocity after LINK U/D,
using measured U as the link reference. The 20-point output limit applies
to the velocity sent as MIDI.
D can play in any velocity layer, and accents must be at least 1.2 seconds
apart. The v3 check uses the previous hit's emitted MIDI velocity after
linking and output limiting. If that velocity is in v3, the next U plays as
an ordinary U. If a D or accent note is still waiting for playback, the next
U can also play as an ordinary U.
The SHAKE velocity curve uses a 2.0x speed multiplier through measured velocity
70. Above that speed, the multiplier decreases to 1.4x at full scale, about
2.8 editor widths per second. Measured MIDI velocity ranges from 1 to 127.
By default, consecutive SHAKE hits can differ by at most 20 MIDI velocity points.
D is linked to within five points of the last accepted U for both full-travel
and timeout strokes. D's cursor speed determines its velocity within that range.
After two seconds without a hit or a stroke-history reset, the next hit uses
its measured velocity and linking resumes once a U stroke is accepted.
Loose ranges from 0% to 100% for both directions. At the default 0%, U fades
over the incoming D sample's first positive JSON transient time, and D fades
over the incoming U sample's transient time. The fallback is 100 ms. The
outgoing sample's remaining playback time caps the fade and sets its duration
at 100%.
Double-click restores 0%.

The first stroke sends the selected group's `_u` MIDI note. Later strokes
follow the calibrated axis. A qualifying U stroke plays an accented `_d`, and
the next physical D plays `_u` once. Normal D playback begins at 20 ms with a
10 ms fade-in. Accented D uses the selected start with a 100 ms fade-in. The
accent has a separate MIDI pitch so recorded clips preserve the fade. The axis lasts
for the SHAKE session. A two-second pause clears the accent reference. Host
playback and recording starts also clear stroke history. Ordinary one-shots
finish their tails when the cursor stops. Generated MIDI is described in
[shake recording](building.md#shake-midi-recording).

### Captured MIDI

The cache captures Live Play and mapped incoming MIDI notes during DAW playback,
recording and stopped audition. Playback start and recording start each replace
the old take, including punch-in during playback. While neither playing nor
recording, the first captured note after at least four seconds without a captured
note-on replaces the old take. Long pauses during playback/recording do not
split it. The same take continues through stop/punch-out until another start or
stopped-idle boundary. An empty replacement leaves nothing to export.

`DRAG MIDI` sits next to SHAKE on both sample-editing tabs. It is enabled after
the first captured note and exports the notes collected so far, including while
playing/recording. Drag it onto the plugin's MIDI track or another MIDI track at
the desired insertion point. This imports a standard MIDI clip without a separate
recording track or plugin MIDI-output routing.

`ADD MIDI` appears at the left of the tab row in a recognized Live 11/generic
newer Live host on macOS/Windows; known Live 6..10 hosts hide it. It snapshots
the same MIDI file as DRAG MIDI and requests
insertion on the requesting plugin's track, at the take's original Arrangement
start. It is disabled without a take or while an insertion is pending. Its
caption changes to `ADDING...`, then briefly `ADDED` after Live acknowledges
success; failures show a message. This legacy insertion client needs a separate
insertion companion. The included `ULICHPERC_Transport` script supplies recording
state only; see [its setup and limits](../integrations/ableton/README.md).
Neither the system clipboard nor application activation handling is used.

The bridge matches the request's fresh ULICH Link parameter token against
devices on tracks, including nested rack chains. It does not infer the track
from selection or a potentially duplicated name. Ambiguous/missing matches,
overlapping clips, frozen/recording destinations and unknown original host
positions fail explicitly. A stale/absent script reports setup instructions.
Message-thread IPC polling is capped at 5 Hz while pending; it stops after
15 seconds and never automatically retries an uncertain insertion. The native
drag workflow remains available in every host.

Recording start also clears SHAKE stroke history, including when punching into
recording during playback. The first cached stroke follows the session's
calibrated direction and can be U or D.

The clip retains silence measured from a playback/recording start, plus note
velocities, channels and beat timing. A stopped-idle take begins at its first hit.
Open notes close at the exported snapshot's end; dragging does not stop playback
or end capture. Closing/reopening the editor retains the current take within the
same processor instance. The cache is runtime-only and is not saved in plugin
state. AU in Ableton Live can capture SHAKE returned through a configured virtual
MIDI input; direct AU MIDI output remains unavailable there.

Export creates a uniquely named `.mid` in the system temp directory only when
dragging begins. Files are retained for asynchronous DAW import, including after
editor close, processor destruction or a new recording. The fixed cache holds
32768 notes and at most 65536 quarter-note beats. A capped take keeps its captured prefix and exports
with `partial` in the filename. See the [cache audit](realtime-audio-audit-shake-cache.md).

The cell's ED button selects its sample group and opens the sample-effects
modal. For a cell containing multiple pitch slots, ED uses the most recently
observed starting slot, falling back to the first slot before any playback.
Pitch slots retain their independent settings. The modal uses
an opaque `#D9D9D9` background, spans the editor width inside the existing
18-pixel padding, is anchored to the bottom of that padded area, and occupies
70% of the editor height. Two tabs, `EFFECTS` and `SAMPLE`, sit on one row
centred at the top. `EFFECTS` is initially selected and contains Pitch, Formant, Mono,
Punch, the sample equaliser, and Apply to All. `SAMPLE` contains Gain, Panorama,
and a sample waveform with start/end trim handles. A column on its right shows
START, ATTACK, END and RELEASE in milliseconds, with grey captions and black
editable values. Each accepts typing or keyboard arrows in 1 ms steps. START
and END use the representative source's timeline; the waveform handles and
fields stay synchronized. Switching tabs preserves values and the selected
sample group. For groups whose representative sample has `warp=true`, these
four value fields are hidden. Their trim handles remain available on the
waveform, while the Attack/Release line handles and fade shading are hidden.

For `warp=true, loop=false` groups, a `BEAT SNAP` button appears below the
waveform. It starts off and toggles transient snapping on or off. For
`warp=true, loop=true` groups, a `BEAT SNAP` label and snap-target dropdown
appear instead. `OFF` is the first dropdown option; `TRANSIENTS` is selected
by default. The button and dropdown retain separate choices across sample/tab
changes for the current editor session. The dropdown also offers `1/4`, `1/8`,
and `1/16` note grids,
anchored at the source start and calculated from the representative source's
original BPM, independent of target/project tempo. When snapping is enabled,
small downward triangles in `#8E8B8B` appear immediately above the waveform's
top border at the selected transient or grid points. Dragging or clicking to
move either trim handle selects the nearest valid target, or the actual
beginning/end of the sample for its respective handle.
The handles stay at least one sample frame apart. Sample boundaries remain
available even without a metadata transient or grid point there, but do not get
triangles unless a metadata transient is present.
Changing either control leaves existing trim values intact until edited. Snapped trims
use the existing saved/automatable start/end parameters; the editor-only controls
do not constrain host automation or add a saved parameter. Non-warp groups
retain free trimming even when a snap target is selected for another group.

For a sample group whose representative source has `warp=true` or `loop=true`,
the SAMPLE tab also shows a target BPM input, TEMPO SYNC button, PRESERVE
PITCH / SPEED + PITCH mode button, and the original source BPM in `#8E8B8B`
text. The displayed original BPM comes from JSON when present, otherwise from
the 153 BPM source fallback. The default target follows the project's changing
tempo. TEMPO SYNC is fully opaque while following the project and 60% opaque
when off; switching it off sets the target to the original source BPM, so later
project tempo changes do not change playback speed. Switching it on resumes
following the project. Entering a number also fixes the target for that group
and shows the button at 60% opacity. This mode follows the existing saved
per-group target BPM parameter (zero means synced). Samples without warp or loop
metadata hide these controls.

The `SAMPLE` waveform shows the first numbered variation from the velocity
layer that contains MIDI velocity 64. If that layer is empty, it uses the
nearest populated layer. Directional groups show separate labeled U and D
waveforms for the available directions, with the same selection rule applied
within each direction. The existing representative source stays on top and
defines the shared trim handles, fade handles, and millisecond values.
Additional plots show the shared edits mapped to each source's own length.
It uses 1024 min/max bins per channel prepared while embedded samples load,
without scanning source audio in the editor. Stereo sources have two stacked
lanes; mono sources have one. The waveform takes about one third of the modal
width with an approximately 3:1 plot, and the waveform/value group is centred.
For `warp=true` groups, the waveform width is 1.6 times the ordinary width,
with its height unchanged; it is centred by itself because the value column
is hidden.
The full waveform is drawn inside a black frame; the excluded parts are shaded.
Drag either handle to set normalized
start/end positions. Clicking elsewhere moves the nearest handle, and the
handles stay at least one displayed sample frame apart. Changing groups,
switching tabs, closing the modal, or hiding the editor ends a trim gesture.
The trim applies to every velocity layer and variation in the group. The start
handle uses each source's own length. The end handle removes the same duration
from the end of every source, so different original lengths remain different.
An already sounding one-shot keeps the range it had at note start. A held loop
uses a changed start from its next repeat; it uses a changed end in the current
pass if that end is still ahead of its playback position, or from the next
repeat otherwise.

A one-pixel `#CDD0C3` line shows playback in the SAMPLE waveform at the same
30 Hz refresh rate as the noise playhead. Each plot follows the most recently
started voice still playing in its direction within the selected group. Each
voice's position within its own trimmed region is mapped onto the displayed
variation's trim range, so variations of different lengths still show their
progress. The line disappears when no matching source is playing or the plugin
is bypassed.

Attack and Release belong to the selected sample group. Both accept 0..2000 ms;
Attack defaults to 0 ms and Release to 60 ms. For non-warp groups, slanted line
handles above the plot set the attack's end and release's beginning. Drag right to lengthen
Attack, or left to lengthen Release. Grey triangles show both source-time
fades, anchored to the trimmed start/end; changing trim moves the fade handles
with those boundaries. Fades clamp to the selected region's length, and may
overlap. The same parameter gestures drive the line handles and numeric fields.
Release now also fades the end of one-shot samples; key-held samples retain
their note-off fade.

The modal does not dim the rest of the editor. Global effect controls are hidden
while it is open. A click on empty editor background outside the modal closes
it, while an outside interactive child control keeps it open. The cross icon
just above the modal's top-right corner also closes it.

## Global Transient Fade

The global `Transient Fade` knob sits immediately right of Pomyatost. It adjusts
the lead-in to later warped transients from 0 to 100 ms in 1 ms steps while
Pomyatost is active. Pomyatost shapes the lead-in to the first warped transient
and to all non-warped transients. Double-click restores Transient Fade to 0 ms.
Its APVTS attachment supports automation and state recall.

## Global OTT

The global `OTT` knob sits to the right of Transient Fade, with the existing
image knob style and an `OTT` label, without a numeric input or value display.
It controls compression strength from 0% to 100% in 1% steps, defaults to 0%,
and double-click resets to 0%. Its ordinary APVTS attachment supplies automation
and saved global state. Sample selection and Apply to All do not change it.

## Sample Gain

The `Gain` knob sits on the `SAMPLE` tab beside Panorama, using the same image
knob style. It controls the selected sample group from -20 to +20 dB in 0.1 dB
steps, defaults to 0 dB, and resets to 0 dB on double-click. Its editable value
field displays values such as `+6.0 dB` and uses the same signed one-decimal
formatting, validation, focus styling, hidden caret, commit/cancel behavior,
automation handling, and selection refresh as Pitch and Formant. Its APVTS
attachment participates in automation and Apply to All.

## Punch

The Punch knob retains its internal `0.0..1.0` range and uses 0.01 steps. Its
editable field presents that value as a whole percentage from `0%` to `100%`.
Typing `50` or `50%` commits an internal value of `0.5`. Input accepts values
from 0 through 100, ASCII digits, and one optional trailing percent sign. Values
above 100, signs, decimal points, letters, whitespace, and misplaced or repeated
percent signs are rejected immediately. The field shares the other numeric
inputs' focus, commit/cancel, automation, and sample-selection behavior.

## Mono

The Mono knob sits to the right of Formant on `EFFECTS`, with the same image knob
and editable percentage input as Punch. It ranges from 0% (original stereo) to
100% (summed mono), in 1% steps, defaults to 0%, and double-click resets it to 0%.

Typing `50` or `50%` commits 50%. The shared percentage validator accepts ASCII
digits and one optional trailing `%`, rejects signs, decimals, whitespace,
letters, repeated/misplaced `%` and values above 100, including oversized pasted
integers without overflow. Empty/incomplete input restores the current value on
commit. Enter, Tab/focus loss, Escape, selection refresh and automation during
editing follow the existing numeric input behavior. Arrow edits change by 1%.
The attachment and parameter registry provide automation, per-sample saved state,
Apply to All and automatic effect-dropdown selection on an actual UI edit.

## Panorama

Panorama sits to the right of Gain on `SAMPLE`. It is sample-specific, ranges
from -50 to +50 in one-unit steps, and defaults/resets on double-click to 0.
The input displays `C` at zero, `1L` through `50L` on the left, and `1R` through
`50R` on the right. Negative signed integers choose the left side; positive
integers choose the right. The knob, arrow keys and APVTS range all use step 1.

The input accepts signed integers such as `-25`, `0`, `+25`, unsigned direction
notation such as `25L`/`25R`, and `C` (letters are case-insensitive). It rejects
magnitudes over 50, decimals, whitespace, arbitrary letters, multiple signs or
directions, and combinations of a sign with an L/R suffix. Range checking is
digit-by-digit to reject oversized pastes without integer overflow. Empty text,
a sign or an L/R alone can occur during editing but cannot commit a value.
The existing numeric input handles commit/cancel, selection refresh and host
automation; successful edits select Panorama in Apply to All. Restored missing
values display `C`. Panorama processes the sound after Mono; see
[playback](playback-warp-and-transients.md#sample-panorama).

## Sample Equaliser

The EQ panel is 425 x 170 pixels, giving a 2.5:1 width-to-height ratio. Plot
coordinates reach the black border with no inner padding. Dots on the endpoints
are clipped by the component edge but remain draggable.
The transparent graph below the sample controls has a thin black border, no grid
or frequency/dB labels, and four solid black, unnumbered draggable dots:
low shelf, bell 1, bell 2, high shelf. Drag horizontally for frequency on a
logarithmic 20 Hz..20 kHz axis and vertically for -15..+15 dB gain. All Q values
are fixed at 1.0. Each band defaults to 0 dB; default frequencies are 100, 500,
2500 and 10000 Hz. The upper graph/filter frequency is limited to 45% of the
current sample rate when that is below 20 kHz. There are no extra knobs, band
switches, Q controls or numeric editors.

The black curve displays the combined response of the actual four filters.
Each dot displays its own band's frequency and gain independently of the
combined curve, with no connector lines. Vertical dragging directly sets that
band's gain within -15..+15 dB; the other bands do not affect its position.
The combined response is clipped to the display range. Coincident dots can
be selected in turn by repeated clicks. Dragging preserves the initial grab offset
and sends paired frequency/gain host gestures. Changing samples or closing the
editor ends the gesture; a drag cannot continue writing into a different sample.
The EQ has its own 60 Hz message-thread timer; the other editor controls retain
their 30 Hz timer. The response curve is cached until values, rate or geometry
change. Frequency/bin coordinates are cached by rate and geometry. The spectrum
uses two polygon segments per logical pixel, capped at 2048 segments, and keeps
FFT peaks that fall between segment endpoints when multiple bins share a segment.
Monotone cubic interpolation smooths the widely spaced low-frequency bins without
overshooting their measured levels; peak preservation is skipped in these expanded
segments to avoid steps. A further triangular average spans six display segments
(normally three pixels) on each side to soften remaining corners. It slightly
softens narrow peaks and operates on fresh display values without accumulating
across frames. This smoothing runs only on the message thread and does not change
the filters or FFT size. Silent unchanged paths do not request further repaints.

The spectrum, filled with opaque `#8E8B8B`, shows only the selected sample group's summed playing voices,
after EQ and before global Rzhavchina/OTT. A message-thread 2048-point Hann FFT
combines stereo channel powers without phase cancellation. Windows overlap by
75%, publishing a fresh complete frame every 512 audio samples after the first
2048 samples. Only the newest matching packet is transformed each timer tick,
limiting work to two FFTs per tick. Display levels use a -90..0 dBFS range
independently of the EQ gain axis and decay at 60 dB per second using elapsed
time, so the higher refresh rate does not speed up the decay.
Selection clears the old display; tagged frames from other notes/rates are
ignored. Spectrum capture stops with the editor closed, and its fixed queue may
drop display frames without blocking audio. Host blocks above 32768 frames skip
analysis only; EQ and playback still process the whole block.

EQ appears once in the existing Apply to All dropdown. Clicking a dot or editing
any EQ parameter selects it; applying EQ copies all eight values as one effect.
The dots are its only editing controls (no arrow-key EQ editing).

## Apply To All

`APPLY TO ALL` sits below the sample-specific effects. An effect dropdown sits
directly to its right, with no value or status text below the button. The dropdown
lists the effects marked for Apply to All in
`PluginParameters::sampleSpecificParameters`.
Scalar effects use the parameter's host-facing name; grouped parameters use one
shared effect entry, so EQ appears once. It starts with Gain selected. The collapsed dropdown has no border
or background; only its selected effect name and arrow are visible.

Editing a registered sample-specific effect or clicking its knob or effect-name
label selects that effect in the dropdown. A click selects immediately without
requiring a value change and gives the editor keyboard focus for arrow controls.
The user may also choose an effect directly. Clicking the button reads the selected
effect's current settings from the selected sample and copies them to all sample
groups (all eight frequency/gain values for EQ). Changing samples keeps the effect selection, so the button then uses the
new sample's current value. Changing a global effect does not affect the dropdown.

The selected effect is also the keyboard target. With no modifier keys, Up or
Right increases Gain, Pitch, or Formant by 0.1, while Down or Left decreases it
by 0.1. Punch and Mono change by 1%, which converts to 0.01 in their stored `0..1` range.
Panorama changes by 1, crossing from `1L` through `C` to `1R` as it increases.
Values clamp at their parameter bounds. Arrow edits work from the knob, its value
field, or after choosing an effect in the dropdown, and send a normal parameter
change gesture. Holding Shift with an arrow multiplies the usual value step by
ten for focused knobs, sliders, numeric value fields (including while editing),
and the selected effect. The same shortcut works on macOS, Windows, and Linux; other
modifier combinations retain their normal key behavior.

Edit tracking listens to APVTS parameter gestures, independently of control type.
New effects registered in `PluginParameters::sampleSpecificParameters` therefore
participate automatically when their controls use standard attachments/gestures.
Ordinary automation, selection synchronization, and UI refreshes do not count as
edits. See [parameters and state](parameters-and-state.md#apply-to-all) for batch
publication and persistence.

## Pitch

The Pitch knob changes playback speed and duration for non-warp one-shots,
affecting new hits only. The Keep length button and pitch-preparation status
label are removed. Warp-enabled samples retain their existing tempo/pitch processing and
background caching. Pitch ranges from -12 to +12 semitones in 0.1-semitone
steps. An editable field below the knob displays exactly one decimal place and
includes the sign for non-negative values and the `st` suffix, for example
`+11.3 st`. Input accepts an optional single leading sign, ASCII digits and one
decimal point following a digit. Typing or pasting extra fractional digits keeps
only the first: `+11.35` immediately becomes `+11.3`. The exact displayed unit
suffix may remain in the field, but arbitrary letters, whitespace, other
characters, misplaced signs and multiple decimal points reject the entire edit
without replacing selected text. Empty text, a lone sign and a trailing decimal
point are allowed while editing; committing these incomplete values restores the
latest parameter display with its unit. `NumericValueInput` implements these
editable fields and is also used for groove tempo and meter entry.

Clicking the value selects its text for editing. Enter, Tab or clicking elsewhere
commits a complete value; Escape cancels. Valid numeric input still uses the
existing parameter range and snapping. The fields are separate editable labels
listening to their sliders, so automation updates the knob/audio while leaving
an unfinished edit intact. Committing a changed value sends a normal slider
change gesture; cancelling or closing an untouched field displays the latest
automated value. Selection refresh discards any remaining edit for the old
sample before displaying the new sample's value.
Formatting and parsing callbacks are installed after the APVTS attachment, which
otherwise replaces them during construction.

At rest, each sample-effect value is drawn without a background
or border. While editing, the full input rectangle uses a light-grey background
and a visible focus outline.
Selected text remains black and has no colored selection highlight. The caret is
hidden while typing. Units are visible before editing and restored after a value
is committed.

Every editable numeric value and rotary knob supports dragging in either
direction: up or right increases, down or left decreases. After the pointer
moves three pixels, the larger horizontal or vertical displacement chooses
the axis for that drag; the axis then stays fixed until release. Numeric values
use their linked slider's value curve and 150-pixel full-range sensitivity.
A numeric drag sends one host change gesture, while a click still opens text
entry. This applies to sample effects, sample timing, and loop BPM.
Selection changes or hiding a field end an active numeric drag.

## Formant

The single Formant knob sits immediately right of Pitch on `EFFECTS`, followed
by Mono and Punch. It is the former PSOLA Formant3 option, retaining
its EQ/saturation coloration, -12..+12 semitone range, zero default and double-click
reset. Its APVTS attachment supports selection refresh, automation, state and
Apply to All. The separate LPC knob is removed. Host display and the Apply to All
effect selection also say Formant; the underlying PSOLA parameter ID is preserved
for saved values and automation. Its editable field uses the same validation,
editing behavior and signed one-decimal semitone format as Pitch. At zero,
natural varispeed formants remain.
See [playback](playback-warp-and-transients.md#formant) for tracking/latency limits
and [state](parameters-and-state.md) for the inert former LPC host slot.

## Sample Grid and Activity

`SampleGroupSelector` is a message-thread 3-column, 3-row grid, centred horizontally
and aligned to the bottom of the editor's 18-pixel padded area. It occupies 40%
of that area's width and 70% of its height, including the page selector below.
Its width is capped to preserve a 30-pixel section gap before the noise panel
while keeping the grid horizontally centred (454 pixels wide at the default
editor size).
Cells have 12-pixel horizontal and vertical gaps, a `#D9D9D9` background and a
one-pixel border. The sample's original number is centred at the bottom. All MIDI
note names for a numbered sample (all pitch slots and both directional notes)
appear together at the top left. Velocity layers and variations do not add cells.
Cells are ordered by the immutable inventory, nine numbered sounds per page;
the last page leaves unused space empty.

The cell border uses `#CA7A7A` while a trigger is active, including when the pad actions
are visible. At rest the border is black when actions are visible and
`#8E8B8B` otherwise. Cell text uses black when actions are visible.
Hovering or clicking the pad body hides the notes
and shows three 30-pixel circle buttons across the top: LP, ED and RP.
Pressing the pad auditions at velocity 100. A warp or loop sample plays until
mouse release or the end of the sample. Samples marked as loops repeat while
held and use their release fade when the button is released. The clicked pad
keeps its actions visible until the pointer enters another pad or a page is selected. Repeated
clicks cycle through its pitch slots in order, playing U then D for each
directional slot before advancing. The buttons retain their separate actions.
Their background is `#A5A4A4`, with black
text and outline. LP opens the shake area for directional sounds and the
touchpad area for other sounds. ED opens editing. RP opens the replacement picker.
These are real JUCE button children,
with hover maintained while moving between the cell and its buttons.

When the editor background or sample grid has keyboard focus, Left and Right
move one pad in sample order, and Up and Down move one row. Navigation starts
from the selected or hovered pad, or selects the first pad on the current page
if neither is present. Each new selection auditions a hit using the same
pitch/direction cycle as a click. Moving to a pad on another page opens that
page and updates its indicator. Moving the pointer onto a different pad
clears the keyboard selection and shows the hovered pad's actions.

Pages are selected with 32-pixel horizontal lines and 15-pixel gaps, centred
below the grid. Lines use `#B2B2B2` normally, `#696868` when selected and
`#CA7A7A` while a trigger on that page is active. A roughly 60 Hz poll reads
the voice's trigger snapshot. Note-off clears the highlight even during a
one-shot tail or while the sustain pedal holds the note. Mouse-held auditions
clear on release, and keyboard auditions use a short internal gate. The grid
preserves its current page while the sample editor, Live Play area or replacement
picker is open.

See the [grid handoff audit](realtime-audio-audit-sample-grid.md).

### Sample Replacement Picker

RP targets the entire numbered pad. The picker opens in the same position and
size as the pad grid, including the page selector area. The noise panel stays
visible and usable while the picker is open.

The picker has three columns with one entry per numbered sample, a vertical scrollbar
when needed, and a partial final row when the inventory requires one. Labels
use JSON names or the sample number from the filename.

Press an entry to audition its first pitch. Holding and releasing work as on
the pad grid. A click shows the black outline and replacement icon.
Click the same entry again to confirm and return to the grid. Clicking a
different entry previews that choice. The close button and Escape cancel the
pending choice. Search and filter are placeholders. An entry uses the main grid's
`#CA7A7A` red while an incoming MIDI trigger is active for any of its pitches.

The grid updates its displayed MIDI notes after confirmation. The new sample
starts at the pad's first note and brings all pitch slots, U/D pairs, velocity
layers and variations. Later pads shift by the difference in MIDI range width.
The numbered pad keeps its slot identity. ED opens the assigned pitch's settings,
and Live Play uses the updated MIDI map.
