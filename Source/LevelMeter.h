#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_basics/juce_audio_basics.h>   // juce::Decibels

// A simple horizontal level meter (GUI thread only).
// The editor feeds it a new peak level ~30x per second.
class LevelMeter final : public juce::Component
{
public:
    explicit LevelMeter (juce::String labelText);

    // ===== Called by JUCE (override) ======================================
    void paint (juce::Graphics& g) override;

    // ===== Called by our code =============================================
    void setLevel (float newPeak);

private:
    juce::String label;
    float level = 0.0f;
};
