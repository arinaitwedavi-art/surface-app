# Surface work order — hand this whole file to the executing model

## HANDOFF STATUS (read first)

- `main` is green at `15ed062`. The working tree is clean. Nothing below is
  half-applied to the repo.
- `pending/metronome-and-ui.patch` is an UNAPPLIED 810-line diff, and
  `pending/Metronome.h` is a NEW file that the patch expects at `src/Metronome.h`.
  Apply with:
      copy pending\Metronome.h src\Metronome.h
      git apply pending\metronome-and-ui.patch
- The patch is INCOMPLETE. It will NOT link as-is. It contains, working:
  * Full metronome engine in `Engine.h/.cpp`: `MetronomeEngine` (from
    `src/Metronome.h`), styles list with built-ins "Simple" (procedural tick)
    and "Worship 50" (the real recorded click + hats/bell bed from
    `assets/metronome/*.h`), load/save/add/delete of user styles under
    `%APPDATA%\Surface\metronomes\`, and the audio callback now mixing the
    engine AFTER master gain.
  * Bug fixes: parameter cap removed (combo and learn snapshot uncapped),
    part rows cleared when their node is removed, `sampleRate`/`blockSize`
    written under `graphLock` in `audioDeviceAboutToStart`.
  * UI: window buttons are full header height (corner-clickable when
    maximised), pitch/MOD strip is 124 px with 44 px sliders, plugin windows
    always fit when the fit setting is on (remembered bounds only when off),
    the button under each fader is a MUTE for that fader (`Widget::pairId`,
    `storedValue`, `applyPairMute`, persisted in layout-v2.xml), Mix gains a
    style combo, hats+bell toggle and two volume sliders.
- The patch is MISSING these, and they are your first jobs after applying:
  1. `ChannelStrip` in the patched `UI.h` declares `mouseDown`,
     `mouseDoubleClick` and `showStripMenu()` with NO implementations in
     `UI.cpp` — the link will fail. Either implement them (right-click menu:
     six colour presets via `engine.setNodeColour`, rename via an AlertWindow
     text editor calling `engine.renameNode`; double-click resets the fader
     to 1.0 via `engine.setNodeGain`) or delete the three declarations.
  2. `SettingsView` in the patched `UI.h` has `nav[9]`, a `metroSection`
     enum value and eight metronome members, but `UI.cpp` still has the
     8-item names array, `for (i < 8)` loops and `jlimit (0, 7, index)`.
     Finish it: nine nav names with "Metronome" between MIDI and Routing,
     loops `i < 9`, `jlimit (0, 8, index)`, nav height divided by 9,
     visibility for the new members in `showSection`, bounds in `resized`,
     a section title in `paint`, and wiring:
       - style combo from `engine.getMetronomeStyles()`, select
         `engine.getMetronomeStyle()`, onChange → `engine.setMetronomeStyle`
       - Delete button → `engine.deleteMetronomeStyle (current)`, disabled
         for built-ins, then `rebuildMetronomeStyles()`
       - Add button → two FileChoosers (click WAV required, pattern WAV
         optional), then a name via AlertWindow text editor, then
         `engine.addMetronomeStyle (name, click, pattern, error)`; show
         `error` on failure; refresh the combo
       - hats+bell toggle → `engine.setPatternEnabled`
       - spacing combo (Every beat / Every 2 beats) → `engine.setClickEveryNBeats`
       - two volume sliders → `engine.setClickVolume` / `setPatternVolume`
     The Mix page's controls already exist in the patch; call
     `rebuildMetronomeControls()` from `MixView::rebuild` too.
  3. Not started at all: `MainComponent::keyPressed` additions —
     Ctrl+1..4 tab switching, Ctrl+P panic, Ctrl+E toggles Visual edit mode,
     Space toggles the metronome, Escape closes the device browser; and the
     status line in `MainComponent::timerCallback` appending
     "· Click <style> <bpm> BPM" when the metronome is on.
- Rules: apply the patch before new work; never push a red build (CI is the
  only compiler — windows-2022, ~4 minutes); one agent edits at a time;
  screenshot at 130% app zoom on a 150% DPI screen before calling UI work
  done; verify against section 5.

State of the repo this order was written against: `main` at `15ed062`.
Everything below is verified against the actual source. Nothing in this list is
optional polish; items in section 1 are bugs users have hit, section 2 is the
metronome feature, section 3 is the UI audit, section 4 is cheap add-ins.

Answers the metronome hand-off asked for (so they do not need asking again):
- Framework: JUCE 8.0.13, CMake, Windows. Engine callback is
  `Engine::audioDeviceIOCallbackWithContext` in `src/Engine.cpp`.
- Output: mix into the main stereo output, AFTER `masterGain` is applied, so
  the click is always audible at its own volume.
- Controls wanted: click on/off, hats+bell on/off, click volume, pattern
  volume, every-N-beats, BPM (shared with the existing Mix BPM slider),
  style selection, and add/delete of styles.

---

## 1. Bugs to fix first (users have hit these)

1.1 Parameter list is capped. `VisualView::rebuildParameterList` does
     `jmin (300, node->getParameterCount())` and `Engine::beginParameterLearn`
     snapshots `jmin (512, ...)`. A plugin with 1000+ parameters shows 300 and
     cannot learn past 512. Fix: no cap in the combo (a juce::ComboBox holds
     1000+ items fine), and snapshot the full parameter count. If paint cost
     matters later, add a search box above the combo — do not cap.

1.2 Quick learn must bind to the armed widget, in the order
     parameter-then-CC, and say what it is waiting for. The current code does
     this (`learnTarget`, `quickLearning` in `VisualView::timerCallback`);
     verify after fixing 1.1, because a parameter above index 512 could never
     be learned, which looks exactly like "quick learn doesn't work".

1.3 Window buttons are unreachable at the very top-right when maximised.
     `HeaderBar::resized` centres them vertically at 28px inside a 56px header,
     so the top ~20px of the screen is dead. Fix: make minimise/maximise/close
     full header height (y = 0, height = header height), keep 42px wide. The
     close button's hit area must include the exact screen corner.

1.4 Logo/name overlap is already fixed at `8cbbbbd` (name drawn at x=46,
     tabs at x=156). Verify visually; do not re-fix.

1.5 Pitch and MOD are too small. The perform strip is 92px tall and the
     sliders are 34x70. Make the strip 120px, sliders 40 wide and full strip
     height, labels above each. The keyboard keeps the remaining width.

1.6 Plugin windows open inconsistently (sometimes full size, sometimes
     scaled). Cause: a remembered size from `plugin-windows.txt` wins over
     the fit setting. Fix: when `AppConfig::fitPluginWindows` is on, always
     call `fitToWorkArea (true)` and use the remembered bounds only for
     position, never size. When off, use the remembered size.

1.7 The button under each fader must be a MUTE for that fader. Behaviour:
     label "Mute", same colour as the fader above it. Pressing it stores the
     fader's current value and sets the fader's mapped parameter to 0.0;
     pressing again restores the stored value. If the fader has no parameter,
     the button mutes the node's gain instead (engine.setNodeGain(nodeId, 0)
     / restore). Pairs are fader id N with button id N+1 in the default
     layout — encode the pairing explicitly (a `pairedWidget` field) rather
     than assuming ids.

1.8 `sampleRate`/`blockSize` are plain doubles read across threads — make
     them `std::atomic<double>`/`std::atomic<int>` (see Engine.h).

1.9 Deleting a node that a part row points at leaves the part dangling —
     clear `partNode` entries that reference the removed id in `removeNode`.

---

## 2. Metronome styles (the files are in `assets/metronome/`)

The hand-off engine (`assets/metronome/ClickEngine.h`) is fixed to two
compile-time arrays (`kClickData`, `kBedData`). Keep its DSP exactly as-is;
only the data source needs generalising so styles can be added and deleted.

2.1 Create `src/Metronome.h/.cpp` with:

```cpp
struct MetronomeStyle {
    juce::String name;
    std::vector<float> click;   // stereo interleaved
    std::vector<float> bed;      // stereo interleaved, one 4-beat bar
    bool builtIn = false;
};
```

and one playback engine copied from `wl::ClickEngine` with the two arrays
replaced by `style.click`/`style.bed`. Do not touch the scheduling, the
cubic interpolation, the voice management or the 5 ms ramps. `kBedFrames`
becomes `style.bed.size()/2`.

2.2 Built-in styles:
     - "Click" — keep the existing synthesised click from
       `audioDeviceIOCallbackWithContext` (the sine burst).
     - "Worship 50" — from `assets/metronome/click_sample.h` and
       `pattern_bed.h` (they are C arrays of int16 stereo at 48 kHz; convert
       once at prepare()).

2.3 User styles on disk: `%APPDATA%\Surface\metronomes\<name>\click.wav`
     and optional `pattern.wav`, stereo 44.1/48k. Load with
     `juce::AudioFormatManager` (register wav/aiff). The index lives in
     `metronomes.xml` next to them (name, files). Deleting a style removes
     the folder; built-ins cannot be deleted.

2.4 Engine API to add (message thread unless noted):
     - `juce::StringArray getMetronomeStyles() const;`
     - `void setMetronomeStyle (const juce::String& name);`  // prepares on
       the message thread, swaps under `graphLock`
     - `bool addMetronomeStyle (const juce::String& name, const juce::File& clickWav, const juce::File& patternWav);`
     - `bool deleteMetronomeStyle (const juce::String& name);`
     - params already partly there: `setMetronomeOn`, `setBpm`. Add
       `setClickVolume`, `setPatternVolume`, `setPatternEnabled`,
       `setClickEveryNBeats`.
     - audio thread: mix engine output into `outputBuffer` AFTER
       `outputBuffer.applyGain (masterGain...)`, same place the current
       click is generated. Replace the hand-written sine click entirely once
       the style engine exists — there is no "synthesised click" style
       unless you keep one deliberately as "Click".

2.5 UI:
     - Settings: new nav section "Metronome" (between MIDI and Routing).
       Contents: style list (radio), Add style (two file pickers + name
       prompt), Delete, click volume, pattern volume, click spacing
       (Every beat / Every 2 beats), pattern on/off.
     - Mix page: style combo, click on/off (existing toggle), BPM (existing
       slider), click/pattern volume sliders. Remove the old sine-burst
       code path from the callback.

2.6 Constraints: no allocation on the audio thread (the engine already
     obeys — prepare off-thread); style swap takes `graphLock`; a style whose
     WAVs fail to load is rejected with a message, not half-added.

---

## 3. UI audit — do these after 1 and 2

3.1 Consistent radii: 6px for controls and widgets, 8px for panels, window
     itself square. Grep `fillRoundedRectangle` and normalise the values.

3.2 Outlines: the design is flat. `drawButtonBackground` and
     `drawComboBox` should have no stroke at all — the fill difference
     (panelAlt vs bg) is the border. Keep strokes only for: selected widget,
     learning outline, cables, keyboard key separators.

3.3 Type scale, one set: 13 bold (titles), 12.5 body, 11.5 control labels,
     10 captions, 9.5 column heads. Replace ad-hoc sizes in VisualView and
     SettingsView paint code.

3.4 Node meters in Wiring should behave like Mix meters: smooth fall and a
     peak-hold line. Factor the meter drawing into one helper used by
     `paintNode` and `ChannelStrip::paint`.

3.5 Empty states: when the graph has only Input/Output, the Wiring canvas is
     blank — centre a single ghost node outline where a plugin would land.
     When the Visual canvas has no widgets, centre a ghost fader. No text.

3.6 Light mode: every new colour added by 2.x must have a light-mode value
     in `applyTheme`. The metronome section must restyle via `restyleTree`.

3.7 Animation consistency: one duration, ~140 ms, one curve
     (`value += (target - value) * 0.35` per 60 Hz tick). The header
     underline, inspector slide, press glow and any new ones must match.
     Nothing animates while its tab is hidden.

3.8 Alignment: the inspector's rows all start at `contentX + 12`; check the
     Style tab swatches and the MIDI tab rows share the same left edge as
     the tabs above them.

3.9 Meters: threshold for warn colour at 0.9 stays; add a second, softer
     clip indicator at 1.0 (warn line above the bar, no fill change).

---

## 4. Cheap add-ins

4.1 Ctrl+1..4 switches tabs (MainComponent::keyPressed).
4.2 Escape closes the device browser from anywhere, including the search
     box (`DeviceBrowser::keyPressed` — currently suspected broken).
4.3 Right-click a Mix strip: colour presets (same six as the node menu)
     and rename — reuse the node handlers.
4.4 Value tooltip on fader hover in Mix (afterDelay with the % value).
4.5 Double-click a part row's device combo clears it.
4.6 Status bar shows the metronome style and BPM when the click is on.

---

## 5. Verification required before calling any of it done

- Build green on CI (windows-2022, MSVC, the workflow already exists).
- Run at 130% app zoom on a 150% DPI screen — the user's actual setup.
- Check specifically: full parameter list of a 1000-parameter plugin;
  quick learn end-to-end with a hardware fader; window buttons clickable at
  the exact top-right pixel of a maximised window; plugin windows open at
  the same size every time with fit on; metronome at 50 and at 120 BPM;
  add and delete a style; mute button under fader mutes and restores.
- Nothing in section 3 ships without a screenshot comparison.
