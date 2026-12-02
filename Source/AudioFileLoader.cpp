#include "AudioFileLoader.h"

namespace AudioFileLoader
{

Result load (const juce::File& file, double targetSampleRate, double maxSeconds)
{
    Result result;

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();                       // WAV, AIFF, FLAC, ...

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr)
    {
        result.error = "Could not read " + file.getFileName();
        return result;
    }

    const auto maxSamples  = (juce::int64) (reader->sampleRate * maxSeconds);
    const int numSamples   = (int) std::min (reader->lengthInSamples, maxSamples);
    const int numChannels  = (int) reader->numChannels;
    result.wasTruncated    = reader->lengthInSamples > maxSamples;

    // 1. Read the file into memory (+ a few zeros at the end for the resampler).
    juce::AudioBuffer<float> original (numChannels, numSamples + 8);
    original.clear();
    reader->read (&original, 0, numSamples, 0, true, true);

    // 2. Same sample rate? Then we're done.
    if (std::abs (reader->sampleRate - targetSampleRate) < 0.5)
    {
        original.setSize (numChannels, numSamples, true);   // drop the padding
        result.audio = std::move (original);
        return result;
    }

    // 3. Otherwise resample each channel, so a 44.1 kHz file
    //    doesn't play at the wrong pitch on a 48 kHz device.
    const double ratio = reader->sampleRate / targetSampleRate;   // input samples per output sample
    const int numOut   = (int) ((double) numSamples / ratio);

    result.audio.setSize (numChannels, numOut);
    for (int ch = 0; ch < numChannels; ++ch)
    {
        juce::LagrangeInterpolator interpolator;
        interpolator.process (ratio, original.getReadPointer (ch), result.audio.getWritePointer (ch), numOut);
    }
    return result;
}

} // namespace AudioFileLoader
