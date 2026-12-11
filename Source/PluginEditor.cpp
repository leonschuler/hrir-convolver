#include "PluginEditor.h"

// ===== Knob ===============================================================================

Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& parameterId, juce::String knobName,
            std::function<juce::String (double)> formatValue, juce::Colour colour)
    : name (std::move (knobName)), format (std::move (formatValue))
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);       // drag up/down to turn
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
    slider.setTitle (name);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, parameterId, slider);

    // Double-click: back to the parameter's default value.
    auto* parameter = state.getParameter (parameterId);
    slider.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));

    slider.onValueChange = [this] { repaint(); };    // the value text below the knob
    addAndMakeVisible (slider);
}

void Knob::resized()
{
    slider.setBounds (getLocalBounds().removeFromTop (56).withSizeKeepingCentre (56, 56));
}

void Knob::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().withTrimmedTop (58);
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (format (slider.getValue()), area.removeFromTop (17), juce::Justification::centred);
    g.setColour (Theme::textDim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (name, area.removeFromTop (15), juce::Justification::centred);
}

// ===== Editor =============================================================================

namespace
{
    juce::String metres (double v)       { return juce::String (v, 1) + " m"; }
    juce::String sideways (double v)     { return (v > 0.005 ? "R " : v < -0.005 ? "L " : "") + juce::String (std::abs (v), 2) + " m"; }
    juce::String frontBack (double v)    { return (v > 0.005 ? "F " : v < -0.005 ? "B " : "") + juce::String (std::abs (v), 2) + " m"; }

    struct Preset { const char* name; float width, length, height, rt60; };
    constexpr Preset presets[] = { { "Studio", 8.0f, 6.0f, 3.0f, 0.5f },
                                   { "Living room", 5.0f, 4.0f, 2.6f, 0.5f },
                                   { "Hall", 30.0f, 40.0f, 15.0f, 2.0f } };

    void makeTab (juce::TextButton& button, int radioGroup)
    {
        button.getProperties().set (PluginLookAndFeel::tabProperty, true);
        button.setRadioGroupId (radioGroup);
        button.setColour (juce::TextButton::textColourOffId, Theme::textDim);
        button.setColour (juce::TextButton::textColourOnId, Theme::text);
    }
}

HRIRConvolverEditor::HRIRConvolverEditor (HRIRConvolverProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p),
      roomView (p),
      widthKnob      (p.parameters, "roomWidth",   "Width",       metres, Theme::head),
      lengthKnob     (p.parameters, "roomLength",  "Length",      metres, Theme::head),
      heightKnob     (p.parameters, "roomHeight",  "Height",      metres, Theme::head),
      reverbTimeKnob (p.parameters, "rt60",        "Reverb time", [] (double v) { return juce::String (v, 2) + " s"; }, Theme::head),
      reverbTrimKnob (p.parameters, "reverbLevel", "Reverb trim",
                      [] (double v) { return v <= -59.9 ? juce::String ("off") : juce::String (v, 1) + " dB"; }, Theme::textDim),
      directionDial (p),
      distanceKnob (p.parameters, "distance", "Distance", [] (double v) { return juce::String (v, 2) + " m"; }, Theme::accent),
      xyPad (p),
      xKnob (p.parameters, "sourceX", "X  left / right", sideways, Theme::accent),
      yKnob (p.parameters, "sourceY", "Y  back / front", frontBack, Theme::accent)
{
    setLookAndFeel (&lookAndFeel);

    // ---- Header ----------------------------------------------------------------------
    fileButton.onClick = [this] { showHrirMenu(); };
    testButton.onClick = [this]
    {
        auto& source = audioProcessor.getTestSource();
        source.setEnabled (! source.isEnabled());
    };
    menuButton.onClick = [this] { showMenu(); };
    status = audioProcessor.getImpulseResponseStatus();

    // ---- Room / Source tabs ------------------------------------------------------------
    makeTab (roomTab, 1);
    makeTab (sourceTab, 1);
    roomTab.setToggleState (true, juce::dontSendNotification);
    roomTab.onClick   = [this] { showView (false); };
    sourceTab.onClick = [this] { showView (true); };

    // ---- Room panel --------------------------------------------------------------------
    juce::TextButton* presetButtons[] = { &studioPreset, &livingRoomPreset, &hallPreset };
    for (int i = 0; i < 3; ++i)
        presetButtons[i]->onClick = [this, preset = presets[i]]
        {
            setParameter ("roomWidth",  preset.width);
            setParameter ("roomLength", preset.length);
            setParameter ("roomHeight", preset.height);
            setParameter ("rt60",       preset.rt60);
        };

    // ---- Source panel ------------------------------------------------------------------
    makeTab (angleTab, 2);
    makeTab (xyTab, 2);
    angleTab.onClick = [this] { setPositionMode (false); };
    xyTab.onClick    = [this] { setPositionMode (true); };

    earlyReflectionsAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "earlyReflections", earlyReflectionsToggle);
    lateReverbAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "lateReverb", lateReverbToggle);
    secondOrderAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "secondOrder", secondOrderToggle);
    keepLoudnessAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "keepLoudness", keepLoudnessToggle);

    for (auto* c : std::initializer_list<juce::Component*> {
             &fileButton, &testButton, &menuButton, &roomTab, &sourceTab, &roomView,
             &studioPreset, &livingRoomPreset, &hallPreset,
             &widthKnob, &lengthKnob, &heightKnob, &reverbTimeKnob, &reverbTrimKnob, &earlyReflectionsToggle, &secondOrderToggle,
             &lateReverbToggle, &angleTab, &xyTab, &directionDial, &distanceKnob, &xyPad, &xKnob, &yKnob,
             &keepLoudnessToggle, &inputMeter, &outputMeter })
        addAndMakeVisible (c);

    updateVisibility();
    setSize (880, 560);
    timerCallback();
    startTimerHz (30);
}

HRIRConvolverEditor::~HRIRConvolverEditor()
{
    setLookAndFeel (nullptr);       // the components must not use it after it is gone
}

void HRIRConvolverEditor::setParameter (const juce::String& id, float value)
{
    // beginChangeGesture / endChangeGesture: Logic records this as one automation move.
    auto* parameter = audioProcessor.parameters.getParameter (id);
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    parameter->endChangeGesture();
}

void HRIRConvolverEditor::showView (bool sourceView)
{
    roomTab.setToggleState (! sourceView, juce::dontSendNotification);
    sourceTab.setToggleState (sourceView, juce::dontSendNotification);
    roomView.setTopView (sourceView);
    updateVisibility();
    repaint();
}

void HRIRConvolverEditor::setPositionMode (bool xy)
{
    if (xy == audioProcessor.isXYMode())
        return;

    // Copy where the source is now into the other mode's parameters, so it doesn't jump.
    const auto position = audioProcessor.getSourcePosition();
    if (xy)
    {
        setParameter ("sourceX", position.x);
        setParameter ("sourceY", position.y);
    }
    else
    {
        setParameter ("azimuth", (float) (juce::roundToInt (position.azimuth) % 360));
        setParameter ("distance", position.distance);
    }
    setParameter ("positionMode", xy ? 1.0f : 0.0f);
    updateVisibility();
    repaint();
}

void HRIRConvolverEditor::updateVisibility()
{
    const bool sourceView = sourceTab.getToggleState();
    const bool xy = audioProcessor.isXYMode();

    for (auto* c : std::initializer_list<juce::Component*> { &studioPreset, &livingRoomPreset, &hallPreset, &widthKnob,
                                                              &lengthKnob, &heightKnob, &reverbTimeKnob, &reverbTrimKnob,
                                                              &earlyReflectionsToggle, &secondOrderToggle, &lateReverbToggle })
        c->setVisible (! sourceView);

    angleTab.setVisible (sourceView);
    xyTab.setVisible (sourceView);
    angleTab.setToggleState (! xy, juce::dontSendNotification);
    xyTab.setToggleState (xy, juce::dontSendNotification);

    directionDial.setVisible (sourceView && ! xy);
    distanceKnob.setVisible (sourceView && ! xy);
    xyPad.setVisible (sourceView && xy);
    xKnob.setVisible (sourceView && xy);
    yKnob.setVisible (sourceView && xy);
}

void HRIRConvolverEditor::timerCallback()
{
    inputMeter.setLevel (audioProcessor.getInputLevel());
    outputMeter.setLevel (audioProcessor.getOutputLevel());

    // Header buttons follow the processor's state.
    const auto irName = audioProcessor.getImpulseResponseName();
    fileButton.setButtonText (irName.isNotEmpty() ? irName : juce::String ("No HRIRs (passthrough)"));
    testButton.setToggleState (audioProcessor.getTestSource().isEnabled(), juce::dontSendNotification);

    // A preset button lights up while the room matches it.
    const auto room = audioProcessor.getRoomSize();
    const float rt60 = audioProcessor.parameters.getRawParameterValue ("rt60")->load();
    juce::TextButton* presetButtons[] = { &studioPreset, &livingRoomPreset, &hallPreset };
    for (int i = 0; i < 3; ++i)
    {
        const auto& preset = presets[i];
        const bool matches = std::abs (room.width - preset.width) < 0.05f && std::abs (room.length - preset.length) < 0.05f
                          && std::abs (room.height - preset.height) < 0.05f && std::abs (rt60 - preset.rt60) < 0.005f;
        presetButtons[i]->setToggleState (matches, juce::dontSendNotification);
    }

    // The position mode can be automated: follow it.
    if (angleTab.getToggleState() == audioProcessor.isXYMode())
        updateVisibility();

    // A very short sound file is almost certainly an IR loaded as a sound: warn.
    auto& testSource = audioProcessor.getTestSource();
    statusIsWarning = testSource.isEnabled() && testSource.getFileName().isNotEmpty()
                   && testSource.getFileLengthSeconds() < 0.1;

    directionDial.repaint();
    xyPad.repaint();
    repaint (readoutArea);
    repaint (statusArea);
    repaint (directionTextArea);
}

void HRIRConvolverEditor::paint (juce::Graphics& g)
{
    g.fillAll (Theme::window);

    // ---- Header ------------------------------------------------------------------------
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText ("HRIR Convolver", 20, 0, 140, 56, juce::Justification::centredLeft);
    g.setColour (Theme::textDim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (juce::String ("v") + JucePlugin_VersionString, 150, 0, 40, 56, juce::Justification::centredLeft);

    auto& testSource = audioProcessor.getTestSource();
    const auto statusText = statusIsWarning
        ? testSource.getFileName() + " is only " + juce::String (1000.0 * testSource.getFileLengthSeconds(), 1)
              + " ms long. Is it an IR? Load it with the HRIR button."
        : status;
    g.setColour (statusIsWarning ? juce::Colours::orange : Theme::textDim);
    g.drawFittedText (statusText, statusArea, juce::Justification::centredLeft, 1, 1.0f);

    g.setColour (Theme::hairline);
    g.drawHorizontalLine (56, 0.0f, (float) getWidth());
    g.drawVerticalLine (600, 56.0f, (float) getHeight());

    // ---- Tab bars (the selected tab draws itself) ---------------------------------------
    const auto drawTabBar = [&g] (juce::Rectangle<int> area)
    {
        g.setColour (Theme::control);
        g.fillRoundedRectangle (area.toFloat(), 10.0f);
        g.setColour (Theme::hairline);
        g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 10.0f, 1.0f);
    };
    drawTabBar (viewTabsArea);

    const bool sourceView = sourceTab.getToggleState();
    g.setColour (Theme::textDim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (sourceView ? "Drag the source around you" : "Drag to turn the room", viewHintArea,
                juce::Justification::centredRight);

    // ---- Readout under the room --------------------------------------------------------
    const auto position = audioProcessor.getSourcePosition();
    const float trim = audioProcessor.parameters.getRawParameterValue ("reverbLevel")->load();
    const float directToReverb = 20.0f * std::log10 (audioProcessor.getCriticalDistance() / position.distance) - trim;
    const auto degrees = juce::String (juce::roundToInt (position.azimuth) % 360) + juce::String::fromUTF8 ("°");

    auto readout = readoutArea;
    const auto pair = [&g, &readout] (const juce::String& name, const juce::String& value)
    {
        const juce::Font font (juce::FontOptions (13.0f));
        g.setFont (font);
        g.setColour (Theme::textDim);
        const int nameWidth = juce::GlyphArrangement::getStringWidthInt (font, name + " ");
        g.drawText (name, readout.removeFromLeft (nameWidth), juce::Justification::centredLeft);
        g.setColour (Theme::text);
        const int valueWidth = juce::GlyphArrangement::getStringWidthInt (font, value);
        g.drawText (value, readout.removeFromLeft (valueWidth), juce::Justification::centredLeft);
        readout.removeFromLeft (24);
    };
    pair ("Direction", degrees);
    pair ("Distance", juce::String (position.distance, 2) + " m");
    pair ("Direct vs reverb", trim <= -59.9f || ! audioProcessor.hasLateReverb() ? juce::String ("no reverb")
                                             : (directToReverb > 0 ? "+" : "") + juce::String (directToReverb, 1) + " dB");

    // ---- Right panel texts -------------------------------------------------------------
    if (! sourceView)
    {
        g.setColour (Theme::textDim);
        g.drawText ("Room", 620, 72, 240, 16, juce::Justification::centredLeft);
    }
    else
    {
        drawTabBar (modeTabsArea);
        g.setColour (Theme::textDim);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (audioProcessor.isXYMode() ? "Automate X and Y to move it freely."
                                              : "Automate Direction to circle around you.",
                    modeHintArea, juce::Justification::centredLeft);

        if (! audioProcessor.isXYMode())
        {
            const auto az = juce::roundToInt (position.azimuth) % 360;
            const char* words = az == 0 ? "front" : az == 90 ? "left" : az == 180 ? "behind" : az == 270 ? "right"
                              : az < 90 ? "front left" : az < 180 ? "back left" : az < 270 ? "back right" : "front right";
            g.setColour (Theme::text);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (degrees + "  " + words, directionTextArea.withHeight (18), juce::Justification::centred);
            g.setColour (Theme::textDim);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText ("Direction", directionTextArea.withTrimmedTop (18), juce::Justification::centred);
        }
    }
}

void HRIRConvolverEditor::resized()
{
    if (lab != nullptr)
        lab->setBounds (getLocalBounds());

    // Header (56 px): name, status, then the buttons from the right.
    auto header = getLocalBounds().removeFromTop (56).reduced (20, 12);
    menuButton.setBounds (header.removeFromRight (36));
    header.removeFromRight (8);
    testButton.setBounds (header.removeFromRight (96));
    header.removeFromRight (8);
    fileButton.setBounds (header.removeFromRight (180));
    statusArea = header.withTrimmedLeft (180).withTrimmedRight (12);

    // Left column: tabs, room, readout.
    viewTabsArea = { 20, 70, 146, 34 };
    roomTab.setBounds (23, 73, 70, 28);
    sourceTab.setBounds (93, 73, 70, 28);
    viewHintArea = { 300, 70, 280, 34 };
    roomView.setBounds (20, 114, 560, 378);
    readoutArea = { 20, 502, 560, 18 };

    // Right panel (x 620..860): Room controls.
    const int presetWidth = (240 - 12) / 3;
    studioPreset.setBounds     (620, 96, presetWidth, 30);
    livingRoomPreset.setBounds (620 + presetWidth + 6, 96, presetWidth, 30);
    hallPreset.setBounds       (620 + 2 * (presetWidth + 6), 96, presetWidth, 30);
    widthKnob.setBounds      (620, 144, 80, 94);
    lengthKnob.setBounds     (700, 144, 80, 94);
    heightKnob.setBounds     (780, 144, 80, 94);
    reverbTimeKnob.setBounds (620, 252, 80, 94);
    reverbTrimKnob.setBounds (700, 252, 80, 94);
    earlyReflectionsToggle.setBounds (620, 356, 240, 32);
    secondOrderToggle.setBounds (644, 388, 216, 32);     // indented: belongs to the early reflections
    lateReverbToggle.setBounds (620, 424, 240, 32);

    // Right panel: Source controls.
    modeTabsArea = { 620, 72, 240, 32 };
    angleTab.setBounds (623, 75, 117, 26);
    xyTab.setBounds    (740, 75, 117, 26);
    modeHintArea = { 620, 110, 240, 16 };
    directionDial.setBounds (674, 136, 132, 132);
    directionTextArea = { 620, 272, 240, 32 };
    distanceKnob.setBounds (700, 312, 80, 94);
    xyPad.setBounds (665, 136, 150, 150);
    xKnob.setBounds (660, 300, 80, 94);
    yKnob.setBounds (740, 300, 80, 94);

    // Right panel: always.
    keepLoudnessToggle.setBounds (620, 466, 240, 36);
    inputMeter.setBounds  (620, 516, 240, 14);
    outputMeter.setBounds (620, 536, 240, 14);
}

void HRIRConvolverEditor::showHrirMenu()
{
    using Source = HRIRConvolverProcessor::HrirSource;
    const auto source = audioProcessor.getHrirSource();

    juce::PopupMenu menu;
    menu.addItem (1, "Built-in: Neumann KU100 (whole sphere)", true, source == Source::builtIn);
    menu.addItem (2, "Load HRIR set (SOFA) or IR from file...", true, source == Source::file);
    menu.addItem (3, "No HRIRs (passthrough, for testing)", true, source == Source::none);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (fileButton), [this] (int result)
    {
        switch (result)
        {
            case 1: status = audioProcessor.useBuiltInHrirs(); break;
            case 2: chooseImpulseResponse(); break;
            case 3: audioProcessor.clearImpulseResponse(); status = audioProcessor.getImpulseResponseStatus(); break;
            default: break;      // menu closed
        }
        repaint();
    });
}

void HRIRConvolverEditor::showMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, "Test signal: play a sound file...");
    menu.addItem (2, "Test signal: noise bursts");
    // The experiment only exists in the Standalone app: in Logic this item is not there.
    if (audioProcessor.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        menu.addItem (4, "Head-tracking experiment (AirPods)...");
    menu.addSeparator();
    // The CC-BY licence of the built-in HRIRs asks for this credit.
    menu.addItem (3, juce::String::fromUTF8 ("HRIRs: Neumann KU100, TH K\u00f6ln (B. Bernsch\u00fctz), CC-BY 3.0"), false);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menuButton), [this] (int result)
    {
        auto& testSource = audioProcessor.getTestSource();
        switch (result)
        {
            case 1: chooseTestFile(); break;
            case 2: testSource.useNoiseBursts(); testSource.setEnabled (true); status = "Playing: noise bursts"; break;
            case 4: openHeadTrackingLab(); break;
            default: break;      // menu closed
        }
        repaint();
    });
}

void HRIRConvolverEditor::openHeadTrackingLab()
{
    lab = std::make_unique<HeadTrackingLab> (audioProcessor);
    // Close: remove the overlay a moment later, not inside its own button click.
    lab->onClose = [this]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<HRIRConvolverEditor> (this)]
        {
            if (safe != nullptr)
                safe->lab.reset();
        });
    };
    addAndMakeVisible (*lab);
    lab->setBounds (getLocalBounds());
}

juce::File HRIRConvolverEditor::startFolderFor (const juce::String& projectSubfolder) const
{
    // First time: the folder inside the repo (path baked in by CMake), if it exists.
    // Otherwise the user's home folder.
    const auto folder = juce::File (HRIR_PROJECT_DIR).getChildFile (projectSubfolder);
    return folder.isDirectory() ? folder : juce::File::getSpecialLocation (juce::File::userHomeDirectory);
}

void HRIRConvolverEditor::chooseTestFile()
{
    // The FileChooser must stay alive while the dialog is open, so it's a member.
    fileChooser = std::make_unique<juce::FileChooser> ("Choose a sound to play (dry, e.g. speech or music)",
                                                       lastSoundFolder.isDirectory() ? lastSoundFolder
                                                                                     : startFolderFor ("test-data"),
                                                       "*.wav;*.aif;*.aiff;*.flac");

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();
                                  if (file == juce::File{})
                                      return;   // user cancelled

                                  lastSoundFolder = file.getParentDirectory();
                                  auto& testSource = audioProcessor.getTestSource();
                                  const auto error = testSource.loadFile (file);
                                  if (error.isEmpty())
                                      testSource.setEnabled (true);
                                  status = error.isNotEmpty() ? error : "Playing: " + file.getFileName() + " (looping)";
                                  repaint();
                              });
}

void HRIRConvolverEditor::chooseImpulseResponse()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Choose an HRIR set (SOFA) or an impulse response (WAV)",
                                                       lastIrFolder.isDirectory() ? lastIrFolder
                                                                                  : startFolderFor ("hrir-data"),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.sofa");

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();
                                  if (file == juce::File{})
                                      return;   // user cancelled

                                  lastIrFolder = file.getParentDirectory();
                                  status = audioProcessor.loadImpulseResponse (file);
                                  repaint();
                              });
}
