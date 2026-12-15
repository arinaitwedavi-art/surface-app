# Surface UI redesign: brief for OpenCode

You are working in the Surface project (JUCE 8, C++). This folder is the project root.
Read this whole file before you change anything.

## 0. Where the reference is
The visual reference lives in the project at:

    docs/design-reference/

- `B_calm_studio__1_visual.html` ... `B_calm_studio__5_plugins.html`: dark mode reference, one file per screen.
- `C_clean_light__1_visual.html` ... `C_clean_light__5_plugins.html`: light mode reference, one file per screen.
- `OVERVIEW_B_calm_studio.png`, `OVERVIEW_C_clean_light.png`: whole-set pictures for a quick look.

Open the HTML files in a browser at 1280 × 800. They use absolute positions, so each element's
`left`, `top`, `width` and `height` in the file are the exact values to match.
The HTML is the source of truth for layout and colour. Where a value in this brief conflicts with
the HTML, the brief wins and you report the difference.

Hybrid rule: dark mode uses the B file, light mode uses the C file. Structure is the same in both.

## 1. Goal
Clean, modern interface in two modes. Keep every existing feature. Add the features in section 6.

## 2. Do not change
- Audio engine: `src/Engine.cpp` audio callback, plugin hosting, graph processing.
- MIDI mapping and learn logic in `src/Engine.cpp` (except the clock hooks in section 6).
- Phone link protocol in `src/AndroidLink.h`, and its message formats.
- Metronome sound in `src/Metronome.h` (bed, clicks, loop crossfade).
- Session file data format, apart from the new extension, the version field and the optional per-control colour attribute in section 3.

## 3. Colour roles
Stored per mode (light and dark). Each role is editable in Settings → Appearance.

| Role | Light | Dark | Used for |
|---|---|---|---|
| Primary | `#2563EB` | `#7AA2FF` | selected nav item, main buttons, focus ring, fader fill, knob arc, active button fill |
| Secondary | `#E1E6EB` | `#2C343E` | slider and knob tracks, inactive meter segments |
| Tertiary | `#D97706` | `#FFCB6B` | solo button, highlights, badges |
| Background | `#F3F5F7` | `#15181D` | window background |
| Surface | `#FFFFFF` | `#232A32` | cards and panels |
| Border | `#E1E6EB` | `#2E3640` | 1 px card and divider lines |
| Text | `#18222D` | `#EEF2F6` | body text, fader thumb |
| Muted | `#66737F` | `#8D99A6` | labels, hints |
| Success | `#16A34A` | `#4ADE80` | connected, saved |
| Warning | `#D97706` | `#FFCB6B` | warnings |
| Danger | `#DC2626` | `#F07178` | mute button, errors, panic button, top two meter segments |

Rule: Primary is only used for the selected item, the main action, focus, and the active visual of a control (fill, arc, on state). Nothing else.

**Per-control colour (overrides the role).** Any fader, knob, button, mixer strip or canvas widget can have its own colour.
- Default: no override. The control uses its role colour (Primary for fills and arcs).
- Set it from the widget inspector (Visual) or the strip's right-click menu (Mix): "Colour…" opens a colour picker with a hex field, and "Use theme colour" clears the override.
- Store the override with the widget in the session file, as an optional attribute (for example `colour="#E11D48"`). Old session files with no colour attribute load with the default.
- Changing a global role in Settings → Appearance updates every control that has no override. Controls with an override keep their colour.
- The override replaces the Primary fill of a fader, the arc of a knob, and the fill of an active button. It does not change text, borders or the sidebar.

## 4. Control visuals (exact)
These describe what the controls look like. Match them in code.

**Fader (vertical)**
- Track: 6 px wide, full height of the fader, radius 3 px, colour = Secondary.
- Fill: same 6 px width, from the bottom up to the value, colour = Primary, radius 3 px.
- Thumb: 26 × 14 px, radius 3 px, colour = Text. Centre of the thumb sits at the top of the fill.
- Label: 11 px, Muted, centred, 6 px below the track.
- Card behind a fader: 84 px wide, height = fader height + 62 px, Surface fill, 1 px Border, radius 10 px.

**Knob (rotary)**
- Outer circle: diameter 60 px, Surface fill, 2 px ring in Secondary.
- Arc: 3 px, Primary, round ends. Starts at 135° and sweeps 270° clockwise at full value.
- Label: 11 px, Muted, centred, 8 px below the knob.

**Button**
- Height 30 px, width 92–110 px depending on label, radius 8 px, 1 px Border.
- Off: Surface fill, Text colour label, 12 px bold.
- On: Primary fill, label in dark text (`#0D1013`) in dark mode and white in light mode.
- Mute: when on, fill = Danger. Solo: when on, fill = Tertiary.
- Active toggles also get a 1.5 px outline in Text colour, so the state is visible without colour.

**Meter (vertical, mixer strips)**
- 12 segments, each 10 px wide, 22 px tall, 4 px apart, radius 2 px.
- Segments 1–9: Primary when lit. Segments 10–11: Tertiary when lit. Segment 12: Danger when lit.
- Unlit segments: Secondary.

**Card / panel**
- Surface fill, 1 px Border, radius 10 px. Inside padding 12 px. Gap between cards 16 px.

**Sidebar item**
- Height 34 px. Selected: Primary tint background (Primary at 15% opacity), 3 px Primary bar on the left edge, label in Primary.

## 5. Animation
Level: Subtle by default, with Off. Everything is 150 ms or less.
- Page change: fade, 120 ms.
- Dialog and plugin browser open: fade plus 2% scale, 150 ms. Close is the reverse.
- Card hover: soft shadow, 120 ms.
- Button hover and press: colour change, 120 ms.
- Fader and knob moved by MIDI or the phone: smooth over 60 ms, never delayed.
- Meters: no animation.
- Off, or Windows "Show animations" off: all of the above are instant.

## 6. Features

**Welcome dialog (first run, and Help → Welcome)**
- Title "Welcome to Surface". Question "Choose your look", two large buttons: Light, Dark. Default: follow Windows.
- Second question: "Start with an empty rig" or "Load a starter layout".
- Continue button saves the choices. Does not show again unless reopened from Help.

**Editable colours (Settings → Appearance)**
- One row per colour role: swatch, hex field, Reset.
- Reset all. Changes apply immediately, with no restart.
- Separate values for light and dark.
- Export and import a theme as `.srftheme` (plain text, one `role=#hex` line per role).

**Crash log**
- On an unhandled exception, write `%LOCALAPPDATA%\Surface\logs\crash-YYYYMMDD-HHMMSS.txt` with: app version, Windows version, audio device, sample rate, exception text.
- Keep the last 10 files. Help → "Open log folder".
- No network, no upload.

**File extension and double-click**
- New extension `.srf`. Save always writes `.srf`.
- Still open `.surface` and `.ivory` files.
- The installer registers `.srf` for the current user in `HKCU\Software\Classes`, with the app icon and an "Open with Surface" action. The uninstaller removes it.
- Check that `.srf` isn't claimed by another tool on the build machine. Report it if it is.

**MIDI clock**
- Receive: when an external clock is detected, the metronome follows its tempo. When the clock stops for 1 s, the metronome returns to its own tempo.
- Send: off by default. Toggle per MIDI output. When on, send clock at the current tempo, plus start and stop.
- Status bar shows "Clock: external" or "Clock: internal".

**Metronome settings**
- Tempo, tap tempo, count-in (1 or 2 bars), pattern on or off, follow or drive clock as above.

## 7. Work order
Build after each step, and fix errors before the next step.
1. Colour roles: one function that applies the roles for the current mode, plus the per-control colour override (section 3).
2. Control visuals (section 4): change `SurfaceLookAndFeel` in `src/UI.cpp`, in `drawLinearSlider`, `drawRotarySlider` and `drawButtonBackground`. Most controls update through these. Then change the canvas widgets in `VisualView::paintWidget` and the mixer meters to the same spec.
3. Layout: menu bar, status bar, sidebar, page structure.
4. Screens, one at a time, in this order: Visual, Mix, Wiring, Settings, Plugin browser. Compare each with its HTML file.
5. Welcome dialog.
6. Animation layer, with Off.
7. Colour editing in Settings → Appearance.
8. Crash log.
9. File extension and installer registration.
10. MIDI clock send and receive, and the metronome follow.

## 8. Acceptance
- Windows build: no errors, no new warnings.
- Each screen compared with its HTML at 1280 × 800, in both modes. Take a screenshot of each screen and put it in `docs/review/`.
- Changing a colour role updates every control that uses it, with no restart.
- Every animation is 150 ms or less. Off makes them instant.
- Audio unchanged: play the same session before and after, and confirm it sounds the same.

## 9. Report back
For each step: what changed, which files, and every place you differed from this brief, with the reason.
