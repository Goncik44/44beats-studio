#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <vector>

// The mixer's effects. All of them belong to the audio thread; only the
// prepare() functions allocate.

/** Soft clipping: quiet parts come up a lot, peaks are squashed. */
inline float distort (float x) noexcept                        { return 0.6f * std::tanh (6.0f * x); }

/** A two-pole low-pass for one stereo channel (trapezoidal state variable filter). */
struct LowPass
{
    float s1[2] {}, s2[2] {};
    float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;

    void reset() noexcept                                      { s1[0] = s1[1] = s2[0] = s2[1] = 0.0f; }

    void set (float frequency, double sampleRate) noexcept
    {
        constexpr float damping = 1.414f;                      // no peak at the cutoff
        const float limited = juce::jmin (frequency, (float) sampleRate * 0.45f);
        const float g = std::tan (juce::MathConstants<float>::pi * limited / (float) sampleRate);
        a1 = 1.0f / (1.0f + g * (g + damping));
        a2 = g * a1;
        a3 = g * a2;
    }

    float next (int channel, float x) noexcept
    {
        const float v3 = x - s2[channel];
        const float v1 = a1 * s1[channel] + a2 * v3;
        const float v2 = s2[channel] + a2 * s1[channel] + a3 * v3;
        s1[channel] = 2.0f * v1 - s1[channel];
        s2[channel] = 2.0f * v2 - s2[channel];
        return v2;
    }
};

/** A stereo echo. The delay glides to a new length, so a tempo change does not click. */
class Echo
{
public:
    void prepare (double sampleRate)
    {
        line.setSize (2, juce::roundToInt (sampleRate * 1.2));   // three steps at 60 BPM are 0.75 s
        reset();
    }

    void reset() noexcept                                      { line.clear(); write = 0; delay = 0.0; }

    /** Feeds `input` into the echo and adds what comes back to `out`. */
    void process (const juce::AudioBuffer<float>& input, juce::AudioBuffer<float>& out,
                  int numSamples, double delaySamples) noexcept
    {
        const int size = line.getNumSamples();
        const double target = juce::jlimit (1.0, (double) size - 2.0, delaySamples);

        if (delay <= 0.0)
            delay = target;

        for (int i = 0; i < numSamples; ++i)
        {
            delay += (target - delay) * 0.0005;

            if (std::abs (target - delay) < 0.01)
                delay = target;

            double read = write - delay;

            if (read < 0.0)
                read += size;

            const int first = (int) read;
            const int second = first + 1 < size ? first + 1 : 0;
            const auto t = (float) (read - first);

            for (int channel = 0; channel < 2; ++channel)
            {
                auto* data = line.getWritePointer (channel);
                const float y = data[first] + (data[second] - data[first]) * t;
                data[write] = input.getSample (channel, i) + 0.35f * y;
                out.addSample (channel, i, 0.6f * y);
            }

            write = write + 1 < size ? write + 1 : 0;
        }
    }

private:
    juce::AudioBuffer<float> line;
    int write = 0;
    double delay = 0.0;
};

/** The level a sidechained channel is turned to: down at each hit, then back up. */
struct Ducker
{
    static constexpr float floor = 0.2f;

    float level = 1.0f;
    int attackLeft = 0;

    void reset() noexcept                                      { level = 1.0f; attackLeft = 0; }
    void trigger (int attackSamples) noexcept                  { attackLeft = juce::jmax (1, attackSamples); }

    void fill (float* out, int numSamples, float release) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            if (attackLeft > 0)
                level += (floor - level) / (float) attackLeft--;
            else
                level += (1.0f - level) * release;

            out[i] = level;
        }
    }
};

/** Never lets a sample past the ceiling: turns down at once, comes back slowly. */
struct Limiter
{
    static constexpr float ceiling = 0.97f;

    float gain = 1.0f;

    void process (juce::AudioBuffer<float>& buffer, int numSamples, float release) noexcept
    {
        auto* left = buffer.getWritePointer (0);
        auto* right = buffer.getWritePointer (1);

        for (int i = 0; i < numSamples; ++i)
        {
            const float highest = juce::jmax (std::abs (left[i]), std::abs (right[i]));
            gain += (1.0f - gain) * release;

            if (highest * gain > ceiling)
                gain = ceiling / highest;

            left[i] *= gain;
            right[i] *= gain;
        }
    }
};
