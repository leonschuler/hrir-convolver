#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

// Reads audio files (WAV, AIFF, FLAC) into memory. Used for test sounds and impulse responses.
// GUI thread only: reading files is far too slow for the audio thread.
namespace AudioFileLoader
{
    struct Result
    {
        juce::AudioBuffer<float> audio;   // all channels, resampled to the target rate
        juce::String error;               // empty if everything went fine
        bool wasTruncated = false;        // true if the file was longer than maxSeconds
    };

    // Reads 'file' and resamples every channel to 'targetSampleRate'.
    // At most 'maxSeconds' of audio are read.
    Result load (const juce::File& file, double targetSampleRate, double maxSeconds);
}
