# Worship-loop metronome: hand-off

Goal: add this metronome to my VST host app. The engine is finished and tested. Your job is only to
wire it into my app (parameters/UI + audio callback). Do NOT redesign it and do NOT replace any sound
with a synthesized one: every sound here was extracted from my reference recording and I want it to
sound exactly like that.

## What the reference track contains (measured)
One bar = 4 beats = 4.8 s at 50 BPM (the whole 8:39 file is this bar repeating, 107 times).
Sounds, at 16th-note slots of 0.3 s (slot 0 = beat 1):
- **Click** on beat 1 and beat 3 (slots 0 and 8, every 2.400 s). It is a two-part sound: a sharp tick,
  then a bigger hit about 51 ms later, ~2 kHz, stereo (left/right slightly detuned).
- **Hi-hats** on the 16th notes, alternating loud and soft. Each slot is its own recorded hit (they are
  not copies of one sample), and the hit under the clicks is covered by the click.
- **Bell** (long, shimmery, ~1.2 s decay) on beat 4 (slot 12), ringing into the next bar.

## Files
- `ClickEngine.h`    header-only C++17 engine. Real-time safe. No dependencies.
- `click_sample.h`   the real click (140 ms, stereo, 48 kHz, int16).
- `pattern_bed.h`    the real hi-hats + bell: one 4-beat bar (4.8 s), clicks removed, stereo, 48 kHz, int16 (about 1.5 MB of source).
- `worship_click.wav`, `pattern_bed.wav`   the same two sounds as WAVs for listening.
- `demo_30s_50bpm.wav`   30 s rendered by the engine at 50 BPM (compare to the reference by ear).
- `test_render.cpp`   standalone test: `g++ -std=c++17 -O2 test_render.cpp -o test_render && ./test_render 48000 50 30`

## How it behaves
- Clicks are triggered sample-accurately from the host's quarter-note position (ppq), so transport
  jumps and loops stay in sync. The click always plays at its natural speed and pitch.
- The hi-hat/bell layer is one 4-beat bar read from the same ppq position, so it is always phase-locked
  to the clicks. At **50 BPM it is the original audio**. At other tempos it plays faster/slower like tape,
  so its pitch moves with tempo. If I need natural pitch at every tempo, tell me and add a time-stretcher
  (e.g. Rubber Band or Signalsmith Stretch) around the pattern layer. Do not do this unless I ask.
- The pattern layer assumes a 4-beat loop regardless of the host's time signature.
- Fades in/out over 5 ms on play/stop. Tempo is read once per block.
- Output is ADDED to the buffers.

## API
```cpp
wl::ClickEngine metro;
metro.prepare(sampleRate);            // NOT on the audio thread (allocates)
metro.params.clickEnabled   = true;
metro.params.everyNBeats    = 2;      // 2 = reference, 1 = every beat
metro.params.accentDownbeat = false;  // optional louder beat 1 (reference has none)
metro.params.clickVolume    = 1.0f;
metro.params.patternEnabled = true;   // hi-hats + bell
metro.params.patternVolume  = 1.0f;

// audio thread, host-synced:
metro.process(L, R, numSamples, isPlaying, ppqAtBlockStart, bpm);
// or free-running with its own clock:
metro.processFree(L, R, numSamples, bpm);
```

## JUCE example
```cpp
wl::ClickEngine metro;
void prepareToPlay(double sr, int) override { metro.prepare(sr); }
void processBlock(juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override {
    double ppq = 0.0, bpm = 50.0; bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition()) {
            playing = pos->getIsPlaying();
            if (auto b = pos->getBpm())         bpm = *b;
            if (auto p = pos->getPpqPosition()) ppq = *p;
        }
    auto* L = buf.getWritePointer(0);
    auto* R = buf.getNumChannels() > 1 ? buf.getWritePointer(1) : buf.getWritePointer(0);
    metro.process(L, R, buf.getNumSamples(), playing, ppq, bpm);
}
```
If my app is not JUCE, ask me what it is and adapt only the glue code.

## Please ask me first
- Which framework/language my app uses, and whether the metronome gets its own output bus or mixes into the master.
- Which controls I want in the UI (click on/off, hats+bell on/off, volumes, every-N-beats, BPM source).
