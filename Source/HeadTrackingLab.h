#pragma once

#include "PluginProcessor.h"

// Head-tracking EXPERIMENT (Standalone only): an overlay over the whole window, so the room
// view can't give the answer away.
//   1. AirPods status, a "Head tracking" switch and "Recenter".
//   2. A blind test: the source is placed in front OR behind (mirrored at the ear axis, the
//      "cone of confusion"), you answer Front / Back. Run it with tracking off and on and
//      compare how often front and back get mixed up.
class HeadTrackingLab final : public juce::Component,
                              private juce::Timer
{
public:
    explicit HeadTrackingLab (HRIRConvolverProcessor&);
    ~HeadTrackingLab() override;        // stops the tracker, gives the source back

    std::function<void()> onClose;      // the editor removes the overlay

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void startTest();
    void answer (bool heardFront);
    void startTrial();                  // places the source for the current trial
    void finishTest();

    HRIRConvolverProcessor& processor;

    juce::TextButton closeButton { "Close" }, recenterButton { "Recenter" };
    juce::ToggleButton trackingToggle { "Head tracking" };
    juce::TextButton startButton { "Start blind test (10 sounds)" };
    juce::TextButton frontButton { "Front" }, backButton { "Back" };
    // How far from the front/back axis the sounds may be. Near the axis it's a pure
    // front/back question; wider, the left/right difference gets bigger than front/back.
    juce::TextButton nearAxisTab { juce::String::fromUTF8 ("0\u201330\u00b0") },
                     wideTab     { juce::String::fromUTF8 ("15\u201360\u00b0") };
    juce::Rectangle<int> angleTabsArea;

    struct Trial { float azimuth; bool front; };
    std::vector<Trial> trials;
    int current = -1;                   // -1 = no test running
    bool testWithTracking = false;
    bool testNearAxis = true;
    int backAsFront = 0, frontAsBack = 0;
    double nextTrialAt = 0.0;           // ms; > 0 = short silence before the next sound
    bool testSignalWasOn = false;

    struct Result { bool tracking, nearAxis; int trials, backAsFront, frontAsBack; };
    std::vector<Result> results;

    juce::Random random;
    juce::Rectangle<int> trackerCard, testCard, resultsCard, headArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HeadTrackingLab)
};
