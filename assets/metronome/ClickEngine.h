// ClickEngine.h - worship-loop metronome (header-only, C++17, no dependencies)
//
// Reproduces the "WORSHIP LOOP - 50 BPM (4/4)" practice track from the real recording:
//   * CLICK    : the real two-part click (sharp tick + larger hit ~51 ms later), stereo.
//                Played on beat 1 and beat 3 of every bar (i.e. every 2 beats).
//   * PATTERN  : the real hi-hats (16th-note pattern, loud/soft) and the long bell on beat 4,
//                one 4-beat bar of audio, looped and locked to the host's quarter-note position.
//
// At 50 BPM the output is the original audio. At other tempos the click keeps its natural sound
// (it is only re-triggered at the right times), while the PATTERN layer follows the tempo like a
// tape/turntable (it speeds up/slows down, so its pitch moves with tempo). Turn it off or ask for
// a time-stretcher if you need the exact timbre at every tempo.
//
// Real-time safe: no allocation, locks or I/O inside process*(). Call prepare() off the audio thread.
// Output is ADDED to the buffers.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "click_sample.h"
#include "pattern_bed.h"

namespace wl {

class ClickEngine {
public:
    struct Params {
        // click layer
        bool   clickEnabled   = true;
        int    everyNBeats    = 2;      // click spacing in beats. 2 = reference, 1 = every beat
        int    beatsPerBar    = 4;      // only used for the optional accent
        bool   accentDownbeat = false;  // louder click on beat 1 of the bar (reference: off)
        float  accentGain     = 1.4f;
        float  clickVolume    = 1.0f;
        double offsetBeats    = 0.0;    // shifts the click grid (and nothing else)
        // pattern layer (hi-hats + bell)
        bool   patternEnabled = true;
        float  patternVolume  = 1.0f;
    };
    Params params;

    void prepare(double sampleRate) {
        sr_ = sampleRate > 0 ? sampleRate : 48000.0;
        // click: pre-resampled to the host rate (linear; one-off, off the audio thread)
        const double ratio = (double)kSourceRate / sr_;
        const int outFrames = (int)std::ceil((kClickFrames - 1) / ratio) + 1;
        click_.assign((size_t)outFrames * 2, 0.0f);
        for (int i = 0; i < outFrames; ++i) {
            const double src = i * ratio; const int i0 = (int)src; const int i1 = std::min(i0 + 1, kClickFrames - 1);
            const float fr = (float)(src - i0);
            for (int ch = 0; ch < 2; ++ch) {
                const float a = kClickData[i0 * 2 + ch] / 32768.0f, b = kClickData[i1 * 2 + ch] / 32768.0f;
                click_[(size_t)i * 2 + ch] = a + (b - a) * fr;
            }
        }
        clickFrames_ = outFrames;
        // pattern: float copy of the bar, read with cubic interpolation
        bed_.resize((size_t)kBedFrames * 2);
        for (int i = 0; i < kBedFrames * 2; ++i) bed_[(size_t)i] = kBedData[i] / 32768.0f;
        rampStep_ = (float)(1.0 / std::max(1.0, 0.005 * sr_));   // 5 ms fade in/out
        reset();
    }

    void reset() {
        for (auto& v : voices_) v.active = false;
        freeRunPpq_ = 0.0; bedGain_ = 0.0f;
    }

    // ---- host-synced: ppqStart = host quarter-note position of the block's first sample ----
    void process(float* L, float* R, int n, bool playing, double ppqStart, double bpm) {
        if (clickFrames_ == 0 || n <= 0) return;
        const bool run = playing && bpm > 1.0;
        const double spb = run ? sr_ * 60.0 / bpm : 0.0;       // samples per beat
        if (run && params.clickEnabled) {
            const double ppqEnd = ppqStart + n / spb;
            const double step = std::max(1, params.everyNBeats), off = params.offsetBeats;
            for (double k = std::ceil((ppqStart - off) / step - 1e-9);; k += 1.0) {
                const double pos = off + k * step;
                if (pos >= ppqEnd - 1e-12) break;
                const int d = std::clamp((int)std::llround((pos - ppqStart) * spb), 0, n - 1);
                const int bpb = std::max(1, params.beatsPerBar);
                double bp = std::fmod(pos, (double)bpb); if (bp < 0) bp += bpb;
                const bool down = bp < 1e-6 || bp > bpb - 1e-6;
                trigger(d, params.accentDownbeat && down ? params.accentGain : 1.0f);
            }
        }
        renderClicks(L, R, n);
        renderPattern(L, R, n, run && params.patternEnabled, ppqStart, spb);
    }

    // ---- free-running (internal clock, ignores host transport) ----
    void processFree(float* L, float* R, int n, double bpm) {
        process(L, R, n, true, freeRunPpq_, bpm);
        if (bpm > 1.0) freeRunPpq_ += n / (sr_ * 60.0 / bpm);
    }
    void resetFreeRun() { freeRunPpq_ = 0.0; }

private:
    static constexpr int    kSourceRate = 48000;
    static constexpr double kBedBeats   = 4.0;                     // the pattern is exactly one 4-beat bar
    static constexpr double kBedFramesPerBeat = kBedFrames / kBedBeats;   // 57600 -> 1.2 s per beat @ 50 BPM
    static constexpr int    kMaxVoices  = 8;

    struct Voice { bool active = false; double pos = 0.0; float gain = 1.0f; int delay = 0; };

    void trigger(int delay, float gain) {
        int idx = 0; double oldest = -1.0;
        for (int i = 0; i < kMaxVoices; ++i) {
            if (!voices_[i].active) { idx = i; oldest = 1e300; break; }
            if (voices_[i].pos > oldest) { oldest = voices_[i].pos; idx = i; }
        }
        voices_[idx] = Voice{ true, 0.0, gain, delay };
    }

    void renderClicks(float* L, float* R, int n) {
        const float vol = params.clickVolume;
        for (auto& v : voices_) {
            if (!v.active) continue;
            int i = v.delay; v.delay = 0;
            for (; i < n; ++i) {
                const int i0 = (int)v.pos;
                if (i0 >= clickFrames_ - 1) { v.active = false; break; }
                const float fr = (float)(v.pos - i0); const float* a = &click_[(size_t)i0 * 2];
                const float g = v.gain * vol;
                L[i] += (a[0] + (a[2] - a[0]) * fr) * g;
                R[i] += (a[1] + (a[3] - a[1]) * fr) * g;
                v.pos += 1.0;
            }
        }
    }

    // 4-point Catmull-Rom (cubic Hermite); exact at integer positions
    static inline float cubic(float y0, float y1, float y2, float y3, float f) {
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    void renderPattern(float* L, float* R, int n, bool on, double ppqStart, double spb) {
        const float target = on ? 1.0f : 0.0f;
        if (!on && bedGain_ <= 0.0f) return;
        const int F = kBedFrames;
        double pos = 0.0, inc = 1.0;
        if (spb > 0.0) {
            double ppqInBar = std::fmod(ppqStart, kBedBeats); if (ppqInBar < 0) ppqInBar += kBedBeats;
            pos = ppqInBar * kBedFramesPerBeat;
            inc = kBedFramesPerBeat / spb;                          // bed frames per output sample
        }
        const float vol = params.patternVolume;
        for (int i = 0; i < n; ++i) {
            if (bedGain_ < target) bedGain_ = std::min(target, bedGain_ + rampStep_);
            else if (bedGain_ > target) bedGain_ = std::max(target, bedGain_ - rampStep_);
            if (bedGain_ > 0.0f) {
                const int i1 = (int)pos; const float f = (float)(pos - i1);
                const int a = (i1 - 1 + F) % F, b = i1 % F, c = (i1 + 1) % F, d = (i1 + 2) % F;
                const float g = bedGain_ * vol;
                L[i] += cubic(bed_[(size_t)a * 2], bed_[(size_t)b * 2], bed_[(size_t)c * 2], bed_[(size_t)d * 2], f) * g;
                R[i] += cubic(bed_[(size_t)a * 2 + 1], bed_[(size_t)b * 2 + 1], bed_[(size_t)c * 2 + 1], bed_[(size_t)d * 2 + 1], f) * g;
            }
            pos += inc; if (pos >= F) pos -= F;
        }
    }

    double sr_ = 48000.0;
    std::vector<float> click_, bed_;
    int clickFrames_ = 0;
    Voice voices_[kMaxVoices];
    double freeRunPpq_ = 0.0;
    float bedGain_ = 0.0f, rampStep_ = 0.01f;
};

} // namespace wl
