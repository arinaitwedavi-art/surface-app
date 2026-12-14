// Metronome.h - style-based metronome engine
//
// The scheduling, interpolation, voice handling and ramps are copied from the
// worship-loop ClickEngine hand-off (assets/metronome/ClickEngine.h). Only the
// sample data source changed: a style supplies its own click and pattern bed,
// so styles can be added and deleted at runtime.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace surface
{

class MetronomeEngine
{
public:
    struct Params
    {
        bool  clickEnabled   = true;
        int   everyNBeats    = 2;      // 2 = every second beat, 1 = every beat
        int   beatsPerBar    = 4;
        bool  accentDownbeat = false;
        float accentGain     = 1.4f;
        float clickVolume    = 1.0f;
        bool  patternEnabled = true;
        float patternVolume  = 1.0f;
    };

    Params params;

    // call off the audio thread. Both buffers are stereo interleaved floats at
    // 48 kHz; the click is resampled to the host rate here, the bed is read at
    // tempo speed so it stays phase-locked like the original.
    void prepare (double sampleRate,
                  std::vector<float> click48,
                  std::vector<float> bed48)
    {
        sr_ = sampleRate > 0.0 ? sampleRate : 48000.0;

        const int sourceFrames = (int) (click48.size() / 2);
        const double ratio = 48000.0 / sr_;

        if (sourceFrames > 0)
        {
            const int outFrames = (int) std::ceil ((sourceFrames - 1) / ratio) + 1;
            click_.assign ((size_t) outFrames * 2, 0.0f);

            for (int i = 0; i < outFrames; ++i)
            {
                const double src = i * ratio;
                const int i0 = (int) src;
                const int i1 = std::min (i0 + 1, sourceFrames - 1);
                const float fr = (float) (src - i0);

                for (int ch = 0; ch < 2; ++ch)
                {
                    const float a = click48[(size_t) i0 * 2 + (size_t) ch];
                    const float b = click48[(size_t) i1 * 2 + (size_t) ch];
                    click_[(size_t) i * 2 + (size_t) ch] = a + (b - a) * fr;
                }
            }

            clickFrames_ = outFrames;
        }
        else
        {
            click_.clear();
            clickFrames_ = 0;
        }

        // the bed is resampled to the host rate so pitch does not depend on the
        // device rate; tempo is handled separately by the granular reader below
        const int bedFramesIn = (int) (bed48.size() / 2);

        if (bedFramesIn > 0)
        {
            const double bedRatio = 48000.0 / sr_;
            const int bedOut = (int) std::ceil ((bedFramesIn - 1) / bedRatio) + 1;
            bed_.assign ((size_t) bedOut * 2, 0.0f);

            for (int i = 0; i < bedOut; ++i)
            {
                const double src = i * bedRatio;
                const int i0 = (int) src;
                const int i1 = std::min (i0 + 1, bedFramesIn - 1);
                const float fr = (float) (src - i0);

                for (int ch = 0; ch < 2; ++ch)
                {
                    const float a = bed48[(size_t) i0 * 2 + (size_t) ch];
                    const float b = bed48[(size_t) i1 * 2 + (size_t) ch];
                    bed_[(size_t) i * 2 + (size_t) ch] = a + (b - a) * fr;
                }
            }

            bedFrames_ = bedOut;

            // append one grain of the start so a grain that runs past the bar
            // line reads the next bar's opening instead of splicing mid-window
            const int extension = juce::jmin (bedOut, kGrain);
            bed_.resize ((size_t) (bedOut + extension) * 2);

            for (int i = 0; i < extension; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    bed_[(size_t) (bedOut + i) * 2 + (size_t) ch] = bed_[(size_t) i * 2 + (size_t) ch];
        }
        else
        {
            bed_.clear();
            bedFrames_ = 0;
        }

        // Hann window for the granular reader: two grains at 50% overlap sum to 1
        window_.resize ((size_t) kGrain);
        for (int i = 0; i < kGrain; ++i)
            window_[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi
                                                          * (float) i / (float) kGrain);

        rampStep_ = (float) (1.0 / std::max (1.0, 0.005 * sr_));
        reset();
    }

    bool hasClick() const noexcept { return clickFrames_ > 0; }
    bool hasBed() const noexcept { return bedFrames_ > 0; }

    void reset()
    {
        for (auto& voice : voices_)
            voice.active = false;

        for (auto& grain : grains_)
        {
            grain.start = 0.0;
            grain.age = kGrain;
        }

        nextGrain_ = 0;
        hopCounter_ = 0;
        bedPos_ = -1.0;
        freeRunPpq_ = 0.0;
        bedGain_ = 0.0f;
    }

    // free-running: the app has no transport, the metronome keeps its own clock
    void process (float* left, float* right, int numSamples, bool running, double bpm)
    {
        if (numSamples <= 0 || left == nullptr || right == nullptr)
            return;

        const bool run = running && bpm > 1.0;
        const double samplesPerBeat = run ? sr_ * 60.0 / bpm : 0.0;

        if (run && params.clickEnabled && clickFrames_ > 0)
        {
            const double ppqEnd = freeRunPpq_ + numSamples / samplesPerBeat;
            const double step = std::max (1, params.everyNBeats);

            for (double k = std::ceil (freeRunPpq_ / step - 1e-9);; k += 1.0)
            {
                const double pos = k * step;

                if (pos >= ppqEnd - 1e-12)
                    break;

                const int delay = std::clamp ((int) std::llround ((pos - freeRunPpq_) * samplesPerBeat),
                                              0, numSamples - 1);
                const int beatsPerBar = std::max (1, params.beatsPerBar);
                double beatInBar = std::fmod (pos, (double) beatsPerBar);
                if (beatInBar < 0.0)
                    beatInBar += beatsPerBar;

                const bool downbeat = beatInBar < 1e-6 || beatInBar > beatsPerBar - 1e-6;
                trigger (delay, params.accentDownbeat && downbeat ? params.accentGain : 1.0f);
            }
        }

        renderClicks (left, right, numSamples);

        const bool bedOn = run && params.patternEnabled && bedFrames_ > 0;
        renderBed (left, right, numSamples, bedOn, samplesPerBeat);

        if (run)
            freeRunPpq_ += numSamples / (sr_ * 60.0 / bpm);
        else
            freeRunPpq_ = 0.0;
    }

private:
    static constexpr int kMaxVoices = 8;
    static constexpr double kBedBeats = 4.0;   // the bed is exactly one 4-beat bar
    static constexpr int kGrain = 2048;        // ~43 ms at 48 kHz

    struct Voice
    {
        bool active = false;
        double pos = 0.0;
        float gain = 1.0f;
        int delay = 0;
    };

    void trigger (int delay, float gain)
    {
        int index = 0;
        double oldest = -1.0;

        for (int i = 0; i < kMaxVoices; ++i)
        {
            if (! voices_[i].active)
            {
                index = i;
                oldest = 1e300;
                break;
            }

            if (voices_[i].pos > oldest)
            {
                oldest = voices_[i].pos;
                index = i;
            }
        }

        voices_[index] = Voice { true, 0.0, gain, delay };
    }

    void renderClicks (float* left, float* right, int numSamples)
    {
        const float volume = params.clickVolume;

        for (auto& voice : voices_)
        {
            if (! voice.active)
                continue;

            int i = voice.delay;
            voice.delay = 0;

            for (; i < numSamples; ++i)
            {
                const int i0 = (int) voice.pos;

                if (i0 >= clickFrames_ - 1)
                {
                    voice.active = false;
                    break;
                }

                const float fr = (float) (voice.pos - i0);
                const float* frame = &click_[(size_t) i0 * 2];
                const float g = voice.gain * volume;

                left[i] += (frame[0] + (frame[2] - frame[0]) * fr) * g;
                right[i] += (frame[1] + (frame[3] - frame[1]) * fr) * g;
                voice.pos += 1.0;
            }
        }
    }

    static inline float cubic (float y0, float y1, float y2, float y3, float f)
    {
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    void renderBed (float* left, float* right, int numSamples, bool on, double samplesPerBeat)
    {
        const float target = on ? 1.0f : 0.0f;
        const int frames = bedFrames_;

        if (frames <= 0)
            return;

        // starting after a stop: re-join the bar where the metronome clock is,
        // otherwise the bed resumes mid-bar and its hits drift against the click
        if (on && bedGain_ <= 0.0f)
        {
            for (auto& grain : grains_)
                grain.age = kGrain;

            bedPos_ = -1.0;
        }

        if (! on && bedGain_ <= 0.0f)
            return;

        // how much bed material one output sample consumes: 1.0 at the tempo the
        // bar was recorded at, more when the tempo is faster. Grains read at
        // rate 1.0, so pitch stays put and only the timing follows the tempo.
        const double framesPerBeat = frames / kBedBeats;
        const int total = (int) (bed_.size() / 2);
        double inc = 1.0;

        if (samplesPerBeat > 0.0)
            inc = framesPerBeat / samplesPerBeat;

        if (bedPos_ < 0.0 || bedPos_ >= frames)
        {
            double ppqInBar = std::fmod (freeRunPpq_, kBedBeats);
            if (ppqInBar < 0.0)
                ppqInBar += kBedBeats;

            bedPos_ = ppqInBar * framesPerBeat;
        }

        const float volume = params.patternVolume;

        for (int i = 0; i < numSamples; ++i)
        {
            if (bedGain_ < target)
                bedGain_ = std::min (target, bedGain_ + rampStep_);
            else if (bedGain_ > target)
                bedGain_ = std::max (target, bedGain_ - rampStep_);

            if (bedGain_ > 0.0f)
            {
                // start a new grain every half window
                if (hopCounter_ == 0)
                {
                    auto& grain = grains_[nextGrain_];
                    grain.start = bedPos_;
                    grain.age = 0;
                    nextGrain_ = (nextGrain_ + 1) % 2;
                    bedPos_ += inc * (kGrain / 2);

                    if (bedPos_ >= frames)
                        bedPos_ -= frames * std::floor (bedPos_ / frames);
                }

                float l = 0.0f;
                float r = 0.0f;

                for (auto& grain : grains_)
                {
                    if (grain.age < 0 || grain.age >= kGrain)
                        continue;

                    const double readPos = grain.start + grain.age;
                    const int i0 = juce::jlimit (0, total - 1, (int) readPos);
                    const int i1 = juce::jmin (i0 + 1, total - 1);
                    const float frac = (float) (readPos - (double) i0);
                    const int a = i0;
                    const int b = i1;
                    const float w = window_[(size_t) grain.age];

                    l += (bed_[(size_t) a * 2] + (bed_[(size_t) b * 2] - bed_[(size_t) a * 2]) * frac) * w;
                    r += (bed_[(size_t) a * 2 + 1] + (bed_[(size_t) b * 2 + 1] - bed_[(size_t) a * 2 + 1]) * frac) * w;

                    ++grain.age;
                }

                left[i] += l * bedGain_ * volume;
                right[i] += r * bedGain_ * volume;
            }

            if (++hopCounter_ >= kGrain / 2)
                hopCounter_ = 0;
        }
    }

    double sr_ = 48000.0;
    std::vector<float> click_, bed_, window_;
    int clickFrames_ = 0;
    int bedFrames_ = 0;
    Voice voices_[kMaxVoices];

    struct Grain
    {
        double start = 0.0;
        int age = kGrain;   // inactive until first spawned
    };

    Grain grains_[2];
    int nextGrain_ = 0;
    int hopCounter_ = 0;
    double bedPos_ = -1.0;

    double freeRunPpq_ = 0.0;
    float bedGain_ = 0.0f;
    float rampStep_ = 0.01f;
};

} // namespace surface
