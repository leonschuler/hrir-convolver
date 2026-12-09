#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>

// A built-in test signal, so we can hear the plugin without a microphone or Logic.
// When enabled, it REPLACES the plugin's input with either:
//   - a looping WAV file (mixed down to mono, because we render ONE sound source), or
//   - noise bursts, if no file is loaded (great for judging direction later).
//
// Threading: loadFile() runs on the GUI thread, render() on the audio thread.
// They share 'fileAudio', so swapping in a new file is protected by a SpinLock.
class TestSource
{
public:
    // ===== Called by our code: audio thread ===============================
    void prepare (double newSampleRate);              // from prepareToPlay
    void render (juce::AudioBuffer<float>& buffer);   // from processBlock: overwrites all channels

    // ===== Called by our code: GUI thread =================================
    juce::String loadFile (const juce::File& file);   // returns an error message, or "" on success
    void useNoiseBursts();                            // forget the file, back to noise bursts

    // What is playing (GUI thread only): empty name = noise bursts.
    juce::String getFileName() const        { return fileName; }
    double getFileLengthSeconds() const     { return fileLengthSeconds; }

    // ===== Called by our code: any thread (atomic) ========================
    void setEnabled (bool shouldBeEnabled)  { enabled = shouldBeEnabled; }
    bool isEnabled() const                  { return enabled; }

private:
    // ===== Members ========================================================
    std::atomic<bool>   enabled    { false };
    std::atomic<double> sampleRate { 48000.0 };

    juce::SpinLock swapLock;
    juce::AudioBuffer<float> fileAudio;   // mono, empty = use noise bursts
    juce::String fileName;                // GUI thread only
    double fileLengthSeconds = 0.0;       // GUI thread only
    int filePosition  = 0;
    int burstPosition = 0;
    juce::Random random;
};
