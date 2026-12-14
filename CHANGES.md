# Surface: changes in this build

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
- `sendMidiOut` still drops hardware feedback when the audio thread holds the lock.
- MIDI output is still sent from the audio thread (`sendMessageNow`).
- Parameter learn is a heuristic: a parameter driven by the plugin's own
  modulation can still win if nothing else moves more.
- Not compiled or run here; build on Windows and test before release.
