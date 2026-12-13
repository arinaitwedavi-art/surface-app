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

## Still open
- Visual widgets are pushed to the canvas edge when the inspector opens and do not return.
- Accent colour is not re-applied to buttons created with a fixed colour when the accent changes.
- Mix strips overflow below about 680 px width.
- Window placement mixes logical and physical pixels; verify at 150 % scaling.
- Escape may not close the device browser (verify).
- Plugin editor ownership in openPluginEditor (verify against JUCE rules).
- Scan thread is not waited for on quit.
- sampleRate and blockSize are plain members shared across threads.
- sendMidiOut drops hardware feedback when the audio thread holds the lock.
- MIDI output is sent from the audio thread (sendMessageNow).
- Visual CC feedback can re-enter the mapping path.
- Unused engine functions remain (clearSolo, isNodeMuted, getMidiOutputDevices, getLearnedCc, getLearnedChannel, getNumCcMappings, hasUnsavedChanges, isCcLearning, isParameterLearning, getCurrentBlockSize).
- Not compiled or run here; build on Windows and test before release.
