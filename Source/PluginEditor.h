#pragma once

#include "PluginProcessor.h"
#include "LevelMeter.h"

// The "GUI side" of the plugin: the window you see.
// It runs on the message (GUI) thread, separate from the audio thread.
class HRIRConvolverEditor final : public juce::AudioProcessorEditor,
                                  private juce::Timer
{
public:
    explicit HRIRConvolverEditor (HRIRConvolverProcessor&);

    // ===== Called by JUCE (override) ======================================
    void paint (juce::Graphics&) override;   // draws the window
    void resized() override;                 // positions child components

private:
    void timerCallback() override;           // 30x per second: update the meters

    // ===== Called by our code =============================================
    void chooseTestFile();                   // opens the file dialog (load test file button)
    void chooseImpulseResponse();            // opens the file dialog (load IR button)

    // ===== Members ========================================================
    HRIRConvolverProcessor& audioProcessor;  // access to the audio side

    juce::ToggleButton testSourceToggle   { "Use test signal instead of input" };
    juce::TextButton   loadTestFileButton { "Load test file..." };
    juce::Label        testFileLabel;
    juce::TextButton   loadIrButton { "Load IR..." };
    juce::TextButton   clearIrButton { "Clear" };
    juce::Label        irLabel;
    LevelMeter         inputMeter  { "IN" };
    LevelMeter         outputMeter { "OUT" };

    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HRIRConvolverEditor)
};
