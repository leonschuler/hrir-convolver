#include "ReverbTail.h"
#include <juce_core/juce_core.h>
#include <cmath>

namespace
{
    std::vector<float> makeEar (double sampleRate, float rt60, int latencySamples, juce::int64 seed)
    {
        const double preDelay = 0.020, fadeIn = 0.020;                 // seconds
        const double length   = preDelay + fadeIn + rt60;              // until about -60 dB
        const int total = (int) (length * sampleRate);
        const int skip  = std::min (latencySamples, (int) (preDelay * sampleRate));

        juce::Random random (seed);
        const double lowpass = std::exp (-2.0 * juce::MathConstants<double>::pi * 1500.0 / sampleRate);
        double low = 0.0;

        std::vector<float> ir ((size_t) std::max (1, total - skip), 0.0f);
        double energy = 0.0;

        for (int n = 0; n < total; ++n)
        {
            const double noise = random.nextDouble() * 2.0 - 1.0;
            low = (1.0 - lowpass) * noise + lowpass * low;             // one-pole low-pass
            const double high = noise - low;

            const double t = n / sampleRate - preDelay;                // time since the tail starts
            if (t < 0.0 || n < skip)
                continue;

            const double onset   = t < fadeIn ? 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * t / fadeIn) : 1.0;
            const double lowEnv  = std::exp (-6.91 * t / rt60);
            const double highEnv = std::exp (-6.91 * t / (0.5 * rt60));
            const double sample  = onset * (low * lowEnv + high * highEnv);

            ir[(size_t) (n - skip)] = (float) sample;
            energy += sample * sample;
        }

        const float scale = energy > 0.0 ? (float) (1.0 / std::sqrt (energy)) : 0.0f;
        for (auto& s : ir)
            s *= scale;
        return ir;
    }
}

ReverbTail::Result ReverbTail::make (double sampleRate, float rt60Seconds, int latencySamples)
{
    // Different seeds = independent noise for each ear (decorrelated).
    return { makeEar (sampleRate, rt60Seconds, latencySamples, 1),
             makeEar (sampleRate, rt60Seconds, latencySamples, 2) };
}
