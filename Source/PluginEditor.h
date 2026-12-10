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
    void chooseTestFile();                   // opens the file dialog (load sound file button)
    void chooseImpulseResponse();            // opens the file dialog (load IR button)
    void updateSourceControls();             // label text + greyed-out state of section 1
    void updateDirectionControls();          // direction slider only makes sense with a SOFA set
    juce::File startFolderFor (const juce::String& projectSubfolder) const;   // where a file dialog opens

    // ===== Members ========================================================
    HRIRConvolverProcessor& audioProcessor;  // access to the audio side

    // Section 1: SOURCE (what you hear)
    juce::ToggleButton testSourceToggle   { "Use test signal instead of input" };
    juce::TextButton   noiseBurstsButton  { "Noise bursts" };
    juce::TextButton   loadTestFileButton { "Load sound file..." };
    juce::Label        testFileLabel;

    // Section 2: DIRECTION FILTER (where it comes from)
    juce::TextButton   loadIrButton { "Load IR / SOFA..." };
    juce::TextButton   clearIrButton { "Clear" };
    juce::Label        irLabel;
    juce::Label        directionLabel;
    juce::Slider       directionSlider;      // Task 3b: 0..359 degrees
    juce::Label        directionHint;
    juce::Label        distanceLabel;
    juce::Slider       distanceSlider;       // Room step 2
    juce::ToggleButton keepLoudnessToggle { "Keep loudness (distance changes only the direct/reverb ratio)" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> keepLoudnessAttachment;
    // Connects the slider to the "azimuth" parameter (both ways). Declared after the slider,
    // so it is destroyed first (members are destroyed in reverse order).
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> directionAttachment, distanceAttachment;

    // Section 3: ROOM (late reverb tail)
    juce::Label  rt60Label, reverbLevelLabel;
    juce::Slider rt60Slider, reverbLevelSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> rt60Attachment, reverbLevelAttachment;
    juce::Label  roomSizeLabel { {}, "Room W x L x H" };
    juce::Slider roomWidthSlider, roomLengthSlider, roomHeightSlider;     // Room step 2b
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> roomWidthAttachment, roomLengthAttachment,
                                                                          roomHeightAttachment;
    juce::Label  criticalDistanceLabel;          // "critical distance 0.97 m", updated by the timer
    LevelMeter         inputMeter  { "IN" };
    LevelMeter         outputMeter { "OUT" };

    // Where paint() draws the two section headings (set in resized()).
    juce::Rectangle<int> sourceHeading, filterHeading, roomHeading;

    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::File lastIrFolder, lastSoundFolder;   // file dialogs reopen where you last picked a file

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HRIRConvolverEditor)
};
