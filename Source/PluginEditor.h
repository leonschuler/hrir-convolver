#pragma once

#include "PluginProcessor.h"
#include "PluginLookAndFeel.h"
#include "LevelMeter.h"
#include "RoomView.h"
#include "SourceControls.h"
#include "HeadTrackingLab.h"

// One knob: a rotary slider attached to a parameter, with its value and name below.
// Drag up/down to turn it, double-click to go back to the default.
class Knob final : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& parameterId, juce::String name,
          std::function<juce::String (double)> format, juce::Colour colour);

    void paint (juce::Graphics&) override;       // value and name text
    void resized() override;

    juce::Slider slider;

private:
    juce::String name;
    std::function<juce::String (double)> format;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// The "GUI side" of the plugin: the window you see.
// It runs on the message (GUI) thread, separate from the audio thread.
//
//  ┌ header: name, status, HRIR file, test signal, ... menu ──────────────────────┐
//  │ [Room | Source]                         │ Room panel  (presets + 5 knobs)    │
//  │ RoomView: the room in 3D / from above   │   or                               │
//  │ Direction · Distance · Direct vs reverb │ Source panel (Angle: dial, X/Y: pad) │
//  │                                         │ Keep loudness, meters              │
//  └──────────────────────────────────────────────────────────────────────────────┘
class HRIRConvolverEditor final : public juce::AudioProcessorEditor,
                                  private juce::Timer
{
public:
    explicit HRIRConvolverEditor (HRIRConvolverProcessor&);
    ~HRIRConvolverEditor() override;

    // ===== Called by JUCE (override) ======================================
    void paint (juce::Graphics&) override;   // draws the window (texts, dividers)
    void resized() override;                 // positions child components

private:
    void timerCallback() override;           // 30x per second: meters, texts, button states

    // ===== Called by our code =============================================
    void showView (bool sourceView);         // Room / Source tab
    void setPositionMode (bool xy);          // Angle / X/Y tab (keeps the source where it is)
    void updateVisibility();                 // which panel's controls are shown
    void setParameter (const juce::String& id, float value);   // one change, as one gesture
    void showHrirMenu();                     // the HRIR button: built-in set, file, passthrough
    void showMenu();                         // the "..." menu: test signal, credits
    void chooseTestFile();                   // file dialog: sound to play
    void chooseImpulseResponse();            // file dialog: HRIR set or IR
    juce::File startFolderFor (const juce::String& projectSubfolder) const;

    // ===== Members ========================================================
    HRIRConvolverProcessor& audioProcessor;  // access to the audio side
    PluginLookAndFeel lookAndFeel;           // declared first: destroyed last

    // Header
    juce::TextButton fileButton, testButton { "Test signal" }, menuButton { "..." };
    juce::String status;                     // grey text in the header
    bool statusIsWarning = false;

    // Left: the room
    juce::TextButton roomTab { "Room" }, sourceTab { "Source" };
    RoomView roomView;

    // Right: Room panel
    juce::TextButton studioPreset { "Studio" }, livingRoomPreset { "Living room" }, hallPreset { "Hall" };
    Knob widthKnob, lengthKnob, heightKnob, reverbTimeKnob, reverbTrimKnob;
    juce::ToggleButton earlyReflectionsToggle { "Early reflections" }, lateReverbToggle { "Late reverb" };
    juce::ToggleButton secondOrderToggle { "+ 2nd order (more CPU)" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> earlyReflectionsAttachment, lateReverbAttachment,
                                                                          secondOrderAttachment;

    // Right: Source panel
    juce::TextButton angleTab { "Angle" }, xyTab { "X / Y" };
    DirectionDial directionDial;
    Knob distanceKnob;
    XYPad xyPad;
    Knob xKnob, yKnob;

    // Right: always
    juce::ToggleButton keepLoudnessToggle { "Keep loudness" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> keepLoudnessAttachment;
    LevelMeter inputMeter  { "IN",  Theme::textDim };
    LevelMeter outputMeter { "OUT", Theme::accent };

    // Text areas painted in paint() (set in resized()).
    juce::Rectangle<int> statusArea, viewTabsArea, viewHintArea, readoutArea, modeTabsArea, modeHintArea, directionTextArea;

    std::unique_ptr<juce::FileChooser> fileChooser;
    std::unique_ptr<HeadTrackingLab> lab;     // head-tracking experiment overlay (Standalone only)
    void openHeadTrackingLab();
    juce::File lastIrFolder, lastSoundFolder;   // file dialogs reopen where you last picked a file

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HRIRConvolverEditor)
};
