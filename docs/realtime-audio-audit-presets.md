# Realtime audio audit: PASS

## Audited realtime entry points

- `AudioPluginAudioProcessor::processBlock` and `processBlockBypassed`.
- Groove dispatch, capture, and stop handling in `GroovePlayer`,
  `GrooveSession`, and `PercussionSynthesiser`.
- Sampler note start and voice reads of the restored map and sample settings.
- Imported noise selection, warp startup requests, and APVTS parameter callbacks.

## Reachability inspected

- Preset file I/O, state-tree copies, dirty checks, and embedded MIDI decoding
  run on the message thread or in the host's state callbacks. The render path
  has no route into those operations or the preset state mutex.
- `processBlock` adopts the published MIDI map and any pending groove command.
  A restore publishes a stop. The callback stops groove voices through the
  existing voice pool. Capture uses the fixed event ring and validates the
  selection epoch. Audio uses prepared timeline pointers and scalar atomics.
- Embedded groove data validates note count and indices, finite beat positions
  and tempo, and supported meter bounds before timeline publication. Timeline
  dispatch retains its 2,048-event block limit. Capture and metronome generation
  skip zero-frame blocks.
- APVTS changes reach the existing fixed parameter lookup and per-note cache
  stores. Noise restore queues decoding and swaps availability through the
  existing pinned slots. Warp restore requests work through the startup
  generation atomic.

## Cross-thread ownership

- Working grooves, preset lists, and their contents belong to the processor's
  non-render threads. The groove writer constructs timelines in an exclusive
  slot and exchanges slot indices atomically. Audio neither clears a vector nor
  releases its storage. Superseded slots are reused by the writer.
- The sample-map editor builds fixed route tables and publishes them through
  the existing three-slot exchange. Audio owns its active index. Parameter
  state uses fixed scalar caches. Sample audio and metadata remain owned by the
  sampler through preset switches.
- The noise worker owns and reclaims imported buffers under the existing
  pin protocol. Audio releases atomic pins. Warp preparation and reclamation
  remain with the prewarmer worker.

## Verification

- Built the macOS Debug shared plugin target for arm64 and x86_64.
- Ran processor smoke checks with an isolated preset directory. Covered Save as,
  duplicate names, missing preset files, overwrite, exact note timing, groove
  tempo, sample assignments and gain, Init, clean and dirty project recall,
  portable imported noise, and zero, single-frame, and variable block sizes.
- Rendered the 181 × 162 preset menu offscreen and compared it with the Figma
  reference, including both packaged divider placements.

## Residual risks

- The existing restore path publishes parameter, sample-map, and groove changes
  independently. A transition block can observe changes from more than one
  publication. Save and dirty checks may wait on a pending noise import on the
  calling thread.
- Windows and interactive DAW host behavior were not exercised here.

## Conclusion

No realtime blocker found in the preset save, switch, and restore paths.
