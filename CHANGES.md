# Surface: changes in this build

## Rhythm playback correctness and UI
- **Mix bus/master fixes (audio review):** master fader now applies to plugins, metronome and the rhythm bus together; one soft output limiter after the master fader protects the summed mix from clipping. Rhythm has its own soft limiter too. Voice pool raised from 64 to 160 so busy drum parts do not cut off ringing hits. Pitched release tail uses 80 ms at the source sample rate.
- **Kit balance:** pan uses an equal-power law without a +3 dB hard-pan boost, and drum levels are gently evened toward the kit median peak (clamped 0.5x-2x). Missing pitched programs use the nearest available instrument instead of the first bank.
- **CASM channel mapping:** every style section now uses the Yamaha CASM map to route source MIDI channels to Drums, Percussion, Bass, Chords, Pad, Phrase 1 and Phrase 2, instead of assuming channels 9-16. Notes on channels 1-8 are no longer dropped or mis-assigned.
- **SInt instruments, volumes and pan:** parses the Yamaha SInt section for each source channel's bank/program, CC7 volume, CC10 pan and MegaVoice flag. Tyros/XG addresses are resolved to GM sounds using JJazzLab's own `YamahaRefSynth.ins` table (embedded in the app).
- **Full drum range:** the baked kit now contains every note the JJazzLab SoundFont renders (116 drum notes, including XG percussion notes below 27 and above 87 that were previously silent, such as the half-beat snare hits in LoveSong).
- **All 85 GM instruments used by the style library** are baked from the JJazzLab SoundFont (no external JJazzLab dependency). Volume and velocity use the same squared curves as FluidSynth/JJazzLab, with per-channel pan and a separate soft-limited rhythm bus so stacked hits cannot clip into plugins.
- **Category → Style → Search:** select a category folder first, then the beat inside it. The search box filters styles by name across every category. Import folder copies additional `.prs` styles into Surface's own library (`%APPDATA%\Surface\rhythms`).
- **New flat button style:** dark/black when off, solid accent with white text when active, red for Stop. No more light-gray off buttons.
- **Cleaner layout:** removed the INTRO/MAIN/ENDING row captions (labels stay inside the buttons), fixed the Fill button placement and disabled absent sections clearly. Faders are shorter, collapsible under **Levels**, and when hidden the freed space becomes a style-information panel. Faders match the Visual faders with Fine-fader smoothing, liquid crest/glow and touch ripple.
- **Space bar:** starts/toggles the metronome when stopped; when the rhythm is playing it pauses both rhythm and metronome. Stop and finished Endings also stop the shared metronome.
- Rhythm stays an internal audio player: it sends no MIDI, shares no channel with Visual/plugins and applies no learned CCs, so it cannot move Visual controls or trigger MIDI mappings.

## Rhythm section (fifth tab)
- Added a fifth **Rhythm** tab using the same flat Surface controls.
- **Metronome moved out of Mix into Rhythm.** One shared tempo bar: Play/Stop, BPM -/+, metronome On/Off (no confusing "click" wording) and metronome style.
- Imports and plays Yamaha `.prs` / `.sty` styles with Intro A-D, Main A-D, Fill and Ending A-D sections; fills return to the current Main, intros lead into Main A, endings stop cleanly.
- Built-in sample player baked from the **JJazzLab SoundFont** (actual drum kit and instrument samples) so rhythm plays with the external keyboard off and keeps working after JJazzLab is uninstalled. Surface keeps its own copy of styles in `%APPDATA%\Surface\rhythms`.
- Three quick presets: **Drums only** (default), **Drums + Bass**, **Full accompaniment**. Individual part buttons and liquid-style faders (collapsible under **Levels**) for Drums, Percussion, Bass, Chords, Pad, Phrase 1 and Phrase 2. Part faders follow Fine faders smoothing and animation modes.
- Samples are resampled from the actual device sample rate, so changing audio sample rate does not alter rhythm pitch or the existing plugin tuning behavior.

## Fine faders
- New **Fine** setting near PANIC on Windows (and near Focus on phone): Off, Quick, Medium, Smooth, Smooth +, or Smooth ++. When on, faders and knobs in Visual and Mix (and phone synced/local controls) slew/fade to the new value instead of jumping immediately; Off restores instant response. The mode is saved and synced with the phone.
- Smooth / Smooth + / Smooth ++ add a liquid touch-follow animation while the fade runs: glowing moving crest and sheen on faders, pulsing aura on knobs, plus a touch ripple at the pointer/finger. Speed matches the chosen fade; Off/Quick/Medium stay still.

## Cross-control isolation fix
- A widget bound to a plugin parameter no longer also injects its learned CC into the plugin graph, and mapped hardware CCs are consumed by their mapping instead of being reinterpreted by the plugin's own CC map. Moving P1 Volume no longer also moves C Performance Volume (for example the MONTAGE internal CC7 mapping), while CC-only controls and hardware feedback continue to work.

## Requested
- Default Visual layout: nine faders across the top, one button directly under each.
  The old layout is saved as layout.xml; the new one is layout-v2.xml, so the new default appears.
  Existing custom layouts are not migrated (they remain in layout.xml).
- Red PANIC button in the header. It stops all notes and is kept red when the appearance changes.
- Header laid out so nothing overlaps. The window minimum width is now 690 px.
- App name is Surface throughout. Logo design unchanged, redrawn at 1024 px (replace assets/ivory-host.png with the original artwork if you have a vector or high-resolution source).
- The .ico file is removed from assets; the build uses the PNG only.

## Bugs fixed
- Bypassing a device now sends all-notes-off, so its voices cannot hang.
- Loading a session never creates a loop of connections, and drops links to missing nodes.
- The audio thread no longer allocates for MIDI shaping (shapedMidi is reused).
- The Mix tab no longer refreshes its strips while hidden.
- Node colour presets are defined once.
- Window work area uses the display the window is on.
- CI cache key matches JUCE 8.0.13; ASIO requirement noted in CMakeLists.txt.
- Learn fixes from the previous build (device box, parameter and MIDI learn, quick learn, timeout).

## Fixed in this round
- Link: a value is recorded as sent only after the queue accepts it, so a full
  queue retries next tick instead of losing the update until the widget moves again.
- A muted fader keeps the level you set for unmute but stays at zero: moving it
  while muted no longer plays, and unmute no longer restores the old position.
- The device sample rate can be changed in the ASIO panel without the app being
  told, which left every plugin running at the old rate and therefore off pitch.
  The engine now watches the device and re-prepares the plugins when rate or
  buffer size changes.
- Metronome bed: a grain that crossed the bar line spliced mid-window (the
  scratch/double hit at the end of the bar); the bar is now appended so grains
  read through it, and the bed re-joins the bar after a stop instead of resuming
  mid-bar out of phase with the click.
- Android link: `set` now requires a paired client, five wrong codes lock pairing for
  a minute, the outgoing queue is cleared per connection, reads assemble bytes
  before decoding, the layout is cached on the message thread, values are sent
  only when they change and the widget under the phone's finger is not echoed.
- Android link: widgets without a CC omit `cc` (the phone uses `set`/`value`).
- Android link: `learn`, `cc` and `learned` added, so a learn started on the phone
  arms the desktop's CC learn and the phone's controller moves drive the mapping.
- MIDI learn: one path only (MIDI thread on arrival); no disk I/O on the MIDI
  thread; UI-originated CC is no longer pushed into the mapping/learn ring.
- MIDI learn: parameter learn takes the parameter with the largest movement after
  it has held the lead for three polls, instead of the first one to differ.
- Mute stores the fader position only on the unmute-to-mute transition.
- Editor windows are closed before a session load destroys their plugins, and a
  double click cannot build two editors.
- The audio callback repeats the last block while the graph lock is busy.
- `sampleRate` / `blockSize` are atomics.
- Escape closes the device browser from the search box.
- Installer waits up to 8 s for a clean exit instead of killing after 400 ms.
- Unused engine functions removed; `Surface.exe`, `pending/` and duplicate assets
  are no longer tracked.

## Still open
- Visual widgets are pushed to the canvas edge when the inspector opens and do not return.
- Accent colour is not re-applied to buttons created with a fixed colour when the accent changes.
- Mix strips overflow below about 680 px width.
- Window placement mixes logical and physical pixels; verify at 150 % scaling.
- Scan thread is not waited for on quit.
- `sendMidiOut` now queues into a lock-free fifo, so hardware feedback (LEDs,
  motorised faders) is never dropped when the other thread holds a lock.
- Parameter learn is a heuristic: a parameter driven by the plugin's own
  modulation can still win if nothing else moves more.
- Not compiled or run here; build on Windows and test before release.
