#include "HeadTrackingLab.h"
#include "PluginLookAndFeel.h"

HeadTrackingLab::HeadTrackingLab (HRIRConvolverProcessor& p) : processor (p)
{
    setOpaque (true);
    processor.getHeadTracker().start();

    closeButton.onClick = [this] { if (onClose) onClose(); };
    recenterButton.onClick = [this] { processor.getHeadTracker().recenter(); };
    trackingToggle.setToggleState (processor.isHeadTracking(), juce::dontSendNotification);
    trackingToggle.onClick = [this] { processor.setHeadTracking (trackingToggle.getToggleState()); };
    startButton.onClick = [this] { startTest(); };
    frontButton.onClick = [this] { answer (true); };
    backButton.onClick  = [this] { answer (false); };

    for (auto* tab : { &nearAxisTab, &wideTab })
    {
        tab->getProperties().set (PluginLookAndFeel::tabProperty, true);    // drawn like the Room / Source tabs
        tab->setRadioGroupId (1);
        tab->setClickingTogglesState (true);
        tab->setColour (juce::TextButton::textColourOffId, Theme::textDim);
        tab->setColour (juce::TextButton::textColourOnId, Theme::text);
    }
    nearAxisTab.setToggleState (true, juce::dontSendNotification);

    for (auto* c : std::initializer_list<juce::Component*> { &closeButton, &recenterButton, &trackingToggle,
                                                              &nearAxisTab, &wideTab,
                                                              &startButton, &frontButton, &backButton })
        addAndMakeVisible (c);
    frontButton.setVisible (false);
    backButton.setVisible (false);

    startTimerHz (30);
}

HeadTrackingLab::~HeadTrackingLab()
{
    if (current >= 0)
        processor.getTestSource().setEnabled (testSignalWasOn);
    processor.setExperimentDirection (-1.0f);
    processor.setHeadTracking (false);
    processor.getHeadTracker().stop();
}

// ---- Blind test ---------------------------------------------------------------------------

void HeadTrackingLab::startTest()
{
    // 10 sounds: 5 in front, 5 behind, in random order. Each at a random angle from the
    // front/back axis on a random side: 0, 10, 20 or 30 deg (near the axis) or 15, 30, 45,
    // 60 deg (wide). The back one is the front one mirrored at the ear axis: same ITD and ILD,
    // so only the spectrum (and head movement) can tell. 0 deg = straight ahead / behind:
    // both ears get exactly the same signal, the hardest case.
    testNearAxis = nearAxisTab.getToggleState();
    trials.clear();
    for (int i = 0; i < 10; ++i)
    {
        const float offset = testNearAxis ? 10.0f * (float) random.nextInt (4)          // 0, 10, 20, 30
                                          : 15.0f * (float) (1 + random.nextInt (4));   // 15, 30, 45, 60
        const bool left = random.nextBool();
        const bool front = i < 5;
        float azimuth = front ? (left ? offset : 360.0f - offset)
                              : (left ? 180.0f - offset : 180.0f + offset);
        if (azimuth >= 360.0f)
            azimuth -= 360.0f;
        trials.push_back ({ azimuth, front });
    }
    for (int i = (int) trials.size() - 1; i > 0; --i)                       // shuffle
        std::swap (trials[(size_t) i], trials[(size_t) random.nextInt (i + 1)]);

    testWithTracking = trackingToggle.getToggleState();
    backAsFront = frontAsBack = 0;
    testSignalWasOn = processor.getTestSource().isEnabled();
    current = 0;
    trackingToggle.setEnabled (false);       // the conditions stay fixed during a run
    nearAxisTab.setEnabled (false);
    wideTab.setEnabled (false);
    startButton.setVisible (false);
    frontButton.setVisible (true);
    backButton.setVisible (true);
    startTrial();
}

void HeadTrackingLab::startTrial()
{
    nextTrialAt = 0.0;
    processor.setExperimentDirection (trials[(size_t) current].azimuth);
    processor.getTestSource().setEnabled (true);
    frontButton.setEnabled (true);
    backButton.setEnabled (true);
    repaint();
}

void HeadTrackingLab::answer (bool heardFront)
{
    if (current < 0 || nextTrialAt > 0.0)
        return;

    const bool wasFront = trials[(size_t) current].front;
    if (wasFront && ! heardFront)  ++frontAsBack;
    if (! wasFront && heardFront)  ++backAsFront;

    if (++current >= (int) trials.size())
    {
        finishTest();
        return;
    }

    // A short silence, so the jump to the next position isn't heard as a movement.
    processor.getTestSource().setEnabled (false);
    frontButton.setEnabled (false);
    backButton.setEnabled (false);
    nextTrialAt = juce::Time::getMillisecondCounterHiRes() + 700.0;
    repaint();
}

void HeadTrackingLab::finishTest()
{
    results.push_back ({ testWithTracking, testNearAxis, (int) trials.size(), backAsFront, frontAsBack });
    current = -1;
    nextTrialAt = 0.0;
    processor.setExperimentDirection (-1.0f);
    processor.getTestSource().setEnabled (testSignalWasOn);
    trackingToggle.setEnabled (true);
    nearAxisTab.setEnabled (true);
    wideTab.setEnabled (true);
    startButton.setVisible (true);
    frontButton.setVisible (false);
    backButton.setVisible (false);
    repaint();
}

void HeadTrackingLab::timerCallback()
{
    if (nextTrialAt > 0.0 && juce::Time::getMillisecondCounterHiRes() >= nextTrialAt)
        startTrial();
    repaint (trackerCard);
}

// ---- Drawing --------------------------------------------------------------------------------

void HeadTrackingLab::resized()
{
    trackerCard = { 20, 76, 840, 132 };
    testCard    = { 20, 220, 840, 150 };
    resultsCard = { 20, 382, 840, 158 };
    headArea    = { 760, 92, 84, 84 };

    closeButton.setBounds (780, 20, 80, 32);
    trackingToggle.setBounds (36, 160, 200, 36);
    recenterButton.setBounds (250, 164, 100, 30);
    startButton.setBounds (36, 316, 260, 36);
    angleTabsArea = { 640, 230, 204, 32 };
    nearAxisTab.setBounds (643, 233, 99, 26);
    wideTab.setBounds     (742, 233, 99, 26);
    frontButton.setBounds (36, 300, 160, 52);
    backButton.setBounds (210, 300, 160, 52);
}

void HeadTrackingLab::paint (juce::Graphics& g)
{
    g.fillAll (Theme::window);

    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("Head-tracking experiment", 20, 18, 500, 26, juce::Justification::centredLeft);
    g.setColour (Theme::textDim);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText ("Standalone only. Turn off Apple's Spatial Audio for your AirPods (Control Center), "
                "or it processes our sound a second time.", 20, 44, 740, 20, juce::Justification::centredLeft);

    for (auto card : { trackerCard, testCard, resultsCard })
    {
        g.setColour (Theme::control);
        g.fillRoundedRectangle (card.toFloat(), 10.0f);
        g.setColour (Theme::hairline);
        g.drawRoundedRectangle (card.toFloat().reduced (0.5f), 10.0f, 1.0f);
    }

    const auto heading = [&g] (const juce::String& text, int x, int y)
    {
        g.setColour (Theme::text);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (text, x, y, 400, 20, juce::Justification::centredLeft);
    };

    // ---- 1. AirPods ----
    auto& tracker = processor.getHeadTracker();
    const auto state = tracker.getState();
    const float yaw = tracker.getYawDegrees();
    heading ("AirPods", 36, 90);

    juce::String line1, line2;
    switch (state)
    {
        case HeadTracker::State::unsupported:
            line1 = "Head tracking needs macOS 14 or later.";  break;
        case HeadTracker::State::notAllowed:
            line1 = "No access to motion data.";
            line2 = "System Settings > Privacy & Security > Motion & Fitness: allow HRIR Convolver.";  break;
        case HeadTracker::State::waiting:
            line1 = "Waiting for AirPods (Pro, 3, 4 or Max) connected to this Mac...";
            line2 = "Put them in. The first time, macOS asks for access to motion data.";  break;
        case HeadTracker::State::connected:
            line1 = "Connected. Head: " + juce::String (std::abs (yaw), 0) + juce::String::fromUTF8 ("° ")
                    + (std::abs (yaw) < 0.5f ? "straight ahead" : (yaw > 0.0f ? "left" : "right"));
            line2 = "Turn your head left: it should say left. Look straight ahead and press Recenter.";  break;
    }
    g.setFont (juce::FontOptions (13.0f));
    g.setColour (state == HeadTracker::State::connected ? Theme::accentText : Theme::textDim);
    g.drawText (line1, 36, 114, 700, 18, juce::Justification::centredLeft);
    g.setColour (Theme::textDim);
    g.drawText (line2, 36, 134, 700, 18, juce::Justification::centredLeft);

    // A head seen from above: the nose shows where it looks (up = straight ahead).
    {
        const auto area = headArea.toFloat();
        const auto centre = area.getCentre();
        g.setColour (Theme::track);
        g.drawEllipse (area.reduced (2.0f), 1.0f);
        const float angle = juce::degreesToRadians (-yaw);       // left = counter-clockwise on screen
        const float r = area.getWidth() * 0.22f;
        g.setColour (state == HeadTracker::State::connected ? Theme::head : Theme::track);
        g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (centre));
        const juce::Point<float> nose (centre.x + 1.5f * r * std::sin (angle), centre.y - 1.5f * r * std::cos (angle));
        g.drawLine ({ centre, nose }, 3.0f);
    }

    // ---- 2. Blind test ----
    heading ("Blind test: front or back?", 36, 234);
    g.setColour (Theme::textDim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("Angle from front/back axis", 440, 230, 192, 32, juce::Justification::centredRight);
    g.setColour (Theme::window);
    g.fillRoundedRectangle (angleTabsArea.toFloat(), 9.0f);
    g.setFont (juce::FontOptions (13.0f));
    g.setColour (Theme::textDim);
    if (current < 0)
    {
        g.drawText ("The source plays from the front or from behind (mirrored, same left/right cues). Answer what you hear.",
                    36, 258, 800, 18, juce::Justification::centredLeft);
        g.drawText ("Run it with Head tracking off and on, and compare. Moving your head is allowed both times.",
                    36, 278, 800, 18, juce::Justification::centredLeft);
    }
    else
    {
        g.setColour (Theme::text);
        g.drawText ("Sound " + juce::String (current + 1) + " of " + juce::String ((int) trials.size())
                        + (testWithTracking ? "   (head tracking ON)" : "   (head tracking OFF)")
                        + (nextTrialAt > 0.0 ? "   ..." : "   Where does it come from?"),
                    36, 260, 800, 18, juce::Justification::centredLeft);
    }

    // ---- 3. Results ----
    heading ("Results", 36, 396);
    g.setFont (juce::FontOptions (13.0f));
    if (results.empty())
    {
        g.setColour (Theme::textDim);
        g.drawText ("No runs yet.", 36, 420, 400, 18, juce::Justification::centredLeft);
    }
    int y = 420;
    const int first = std::max (0, (int) results.size() - 5);      // the last 5 runs
    for (int i = first; i < (int) results.size(); ++i)
    {
        const auto& r = results[(size_t) i];
        const int wrong = r.backAsFront + r.frontAsBack;
        g.setColour (r.tracking ? Theme::accentText : Theme::text);
        g.drawText ("Run " + juce::String (i + 1) + (r.nearAxis ? juce::String::fromUTF8 (" (0\u201330\u00b0)")
                                                                 : juce::String::fromUTF8 (" (15\u201360\u00b0)"))
                        + (r.tracking ? ", tracking ON:  " : ", tracking OFF: ")
                        + juce::String (wrong) + " of " + juce::String (r.trials) + " wrong ("
                        + juce::String (100 * wrong / r.trials) + " %)   back heard as front: " + juce::String (r.backAsFront)
                        + ", front heard as back: " + juce::String (r.frontAsBack),
                    36, y, 800, 18, juce::Justification::centredLeft);
        y += 22;
    }
}
