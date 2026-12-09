#include "TestSource.h"
#include "AudioFileLoader.h"

void TestSource::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    burstPosition = 0;
}

juce::String TestSource::loadFile (const juce::File& file)
{
    // 1. Read the file and resample it to the device's sample rate (up to 10 minutes).
    auto loaded = AudioFileLoader::load (file, sampleRate.load(), 600.0);
    if (loaded.error.isNotEmpty())
        return loaded.error;

    // 2. Mix down to mono: we render ONE sound source.
    const int numChannels = loaded.audio.getNumChannels();
    const int numSamples  = loaded.audio.getNumSamples();

    juce::AudioBuffer<float> mono (1, numSamples);
    mono.clear();
    for (int ch = 0; ch < numChannels; ++ch)
        mono.addFrom (0, 0, loaded.audio, ch, 0, numSamples, 1.0f / (float) numChannels);

    // 3. Hand the new audio to the audio thread. Only the swap is locked,
    //    so the audio thread is blocked for a tiny moment at most.
    {
        const juce::SpinLock::ScopedLockType lock (swapLock);
        std::swap (fileAudio, mono);
        filePosition = 0;
    }
    // 'mono' now holds the OLD audio and is freed here, on the GUI thread
    // (never free memory on the audio thread).
    fileName = file.getFileName();
    fileLengthSeconds = numSamples / sampleRate.load();
    return {};
}

void TestSource::useNoiseBursts()
{
    // Same pattern as loadFile: swap in an EMPTY buffer under the lock,
    // the old audio is freed here on the GUI thread. Empty = noise bursts.
    juce::AudioBuffer<float> empty;
    {
        const juce::SpinLock::ScopedLockType lock (swapLock);
        std::swap (fileAudio, empty);
        filePosition = 0;
    }
    fileName.clear();
    fileLengthSeconds = 0.0;
}

void TestSource::render (juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();

    if (buffer.getNumChannels() == 0)
        return;

    // If the GUI is swapping in a new file right now, output silence for this block
    // instead of waiting (waiting on the audio thread would cause dropouts).
    const juce::SpinLock::ScopedTryLockType lock (swapLock);
    if (! lock.isLocked())
    {
        buffer.clear();
        return;
    }

    auto* out = buffer.getWritePointer (0);

    if (fileAudio.getNumSamples() > 0)
    {
        // Loop the file.
        const auto* in = fileAudio.getReadPointer (0);
        for (int i = 0; i < numSamples; ++i)
        {
            out[i] = in[filePosition];
            filePosition = (filePosition + 1) % fileAudio.getNumSamples();
        }
    }
    else
    {
        // Noise bursts: 200 ms of noise, then 300 ms of silence, at about -20 dB.
        const int period   = (int) (0.5 * sampleRate);
        const int burstLen = (int) (0.2 * sampleRate);
        for (int i = 0; i < numSamples; ++i)
        {
            out[i] = burstPosition < burstLen ? (random.nextFloat() * 2.0f - 1.0f) * 0.1f : 0.0f;
            burstPosition = (burstPosition + 1) % period;
        }
    }

    // Same mono signal on every channel.
    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);
}
