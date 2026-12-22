# Surface: changes in this build

## Performance Mode
- New **Performance** button in the title bar (saved as `performanceMode` in Surface settings) with an on/off state.
- When on: Surface raises its process priority while playing, skips Rhythm-page UI timers/repaints while another tab is open, slows plugin-parameter polling (10 Hz → ~5 Hz visible, ~3 Hz hidden), scales back Fine-fader glow/ripple animation (fader audio slew still works), throttles MIDI device rescans and Android phone-link/layout cache rebuilds when no phone is connected, and keeps the cached layout updates lean.
- ASIO stays the default audio driver; Windows Audio remains only a fallback.

## Rhythm polish pass
- **Metronome and Styles are separate:** the compact metronome row is always present, while Styles now starts unloaded on launch with a **Load/Unload** button beside its title. Unloading stops style playback and frees the stereo drum kits from RAM; loading builds the kit outside the audio lock and swaps it in safely.
- **One shared tempo:** Tap, the tempo slider, -/+, and the editable BPM field all drive the single Rhythm tempo that the metronome also follows. After the last tap for the time signature (4 in 4/4, 3 in 3/4), Tap sets that tempo and starts the selected style immediately (or starts the metronome when Styles are unloaded).
- **Space and transport:** when Styles are loaded, Space and Play/Stop control the style only, with Space starting or bar-quantised stopping; the metronome is untouched. When Styles are unloaded, Space toggles the metronome only. Play starts on a fresh bar, and Stop waits for the next bar line. Start/Stop buttons show play/stop symbols instead of words.
- **Sync Start:** arms the loaded style and disarms after one use; the first incoming MIDI note-on starts the style on a new bar, without touching the metronome.
- **Section buttons:** all Intro A-D, Main A-D and Ending A-D buttons sit in one grouped row as equal, taller (nearly square) buttons; Fill moved beside Start/Stop/Sync Start in the transport row. Pending sections and a pending/playing Fill blink faster in solid red while the current section/Main stays lit.
- **Accent colour:** buttons use the Appearance accent (off = light tint, on = dark accent). Defaults are now orange `#FF9F43` in dark mode and deep burnt orange `#C2410C` in light mode, and the old default blue/gold primaries migrate automatically. The active sidebar item has a filled accent-tint background with no outline.
- **Drums/Percussion faders:** both are now long, thin horizontal liquid tanks (about half the card width, centred) with the same Fine-fader smoothing, glow and touch ripple.
- **Reverb presets:** a Rhythm-only reverb selector offers 13 types from Off and rooms through plates, halls and cathedral; the default return is roughly half the old amount and never touches plugin effects.
- **Library management:** Import... can still import `.prs`/`.sty` files or folders into a category, and now opens Manage / delete for Surface's own rhythm style copies and custom metronome styles. Deleting never removes original files or folders outside Surface's library, and deleted built-in seed styles are not re-copied.
- **ASIO preference kept:** the last working ASIO setup is tried first on every launch and saved separately. Falling back to another driver never overwrites the remembered ASIO setup.
- **Pedal-safe MIDI filtering:** blocking CCs still stops unwanted controllers (such as CC7 from a PSR E373), but sustain/performance pedals (CC64 and CC66-69) always pass through and are never learned.
- **Android Rhythm panel link:** Surface now pushes the Rhythm state and style library over the existing phone link and accepts Rhythm actions (play/stop, sections, Fill, Sync Start, tempo/Tap, reverb preset, style load/unload/selection, Drums/Percussion faders). Additive to protocol v1; older phones and desktops keep working.

## Rhythm playback correctness and UI
- **Rhythm is now drum/percussion kits only.** All pitched instruments (Bass, Chords, Pad, Phrase 1/2) and their samples, banks and presets were removed. Only Drums and Percussion from the style are parsed and played; all melodic channels are ignored.
- **Stereo drum kits, full natural tails:** the baked kit now contains five stereo kits from the JJazzLab SoundFont (Standard, Electronic, Analog, Brush, SFX; 116 drum notes each where available, interleaved L/R) rendered up to 4 seconds with the natural decay kept and only a tiny click guard in the player. The style's SInt drum-kit selection chooses the kit.
- **Reverb and chorus:** SInt CC91 reverb sends and CC93 chorus sends are applied per note through a stereo reverb and stereo chorus bus on the rhythm mix, then summed with the dry kit before the limiter.
- **CASM + SInt:** each section's CASM map routes source channels to Drums/Percussion; channels mapped to melodic parts are skipped. SInt CC7 volume and CC10 pan still apply, with FluidSynth-style squared volume and velocity curves and equal-power pan.
- **Mix bus/master fixes (audio review):** master fader applies to plugins, metronome and the rhythm bus together; one soft output limiter after the master fader protects the summed mix. Rhythm has its own soft limiter too. Voice pool is 160; drum levels are evened toward the kit median peak (clamped 0.5x-2x).
- **Category / Style / Search:** select a category folder first, then the beat inside it. The search box filters styles by name across every category. Import folder copies additional `.prs` styles into Surface's own library (`%APPDATA%\Surface\rhythms`).
- **Button style:** Rhythm buttons follow the Appearance accent; see the Rhythm polish pass above for the current tint/blink rules.
- **Pending section blink:** tapping another section while playing blinks the incoming button while the current section stays lit, then the new section lights normally. Fill blinks while pending/playing while the underlying Main stays selected.
- **Import single files:** Import... menu can import one or more `.prs`/`.sty` files into the selected category or a newly named category, import files to a new category, or import a folder as its own category.
- **Cleaner layout:** removed the INTRO/MAIN/ENDING row captions (labels stay inside the buttons), fixed Fill and disabled absent sections clearly. The Drums/Percussion faders are shorter and collapsible under **Levels**; when hidden the freed space becomes a style-information panel. Faders match the Visual faders with Fine-fader smoothing, liquid crest/glow and touch ripple.
- **Space bar:** superseded by the Rhythm polish pass above (style transport when Styles are loaded, metronome toggle when unloaded).
- Rhythm stays an internal audio player: it sends no MIDI, shares no channel with Visual/plugins and applies no learned CCs.

## Rhythm section (fifth tab)
- Added a fifth **Rhythm** tab using the same flat Surface controls.
- **Metronome moved out of Mix into Rhythm.** One shared tempo bar: Play/Stop, BPM -/+, metronome On/Off (no confusing "click" wording) and metronome style.
- Imports and plays Yamaha `.prs` / `.sty` styles with Intro A-D, Main A-D, Fill and Ending A-D sections; fills return to the current Main, intros lead into Main A, endings stop cleanly.
- Built-in stereo drum-kit player baked from the **JJazzLab SoundFont** so rhythm plays with the external keyboard off and keeps working after JJazzLab is uninstalled. Surface keeps its own copy of styles in `%APPDATA%\Surface\rhythms`.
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
