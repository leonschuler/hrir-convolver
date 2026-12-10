#include "PluginEditor.h"

HRIRConvolverEditor::HRIRConvolverEditor (HRIRConvolverProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    // ---- Section 1: SOURCE --------------------------------------------------
    testSourceToggle.setToggleState (audioProcessor.getTestSource().isEnabled(), juce::dontSendNotification);
    testSourceToggle.onClick = [this]
    {
        audioProcessor.getTestSource().setEnabled (testSourceToggle.getToggleState());
        updateSourceControls();
    };

    noiseBurstsButton.onClick = [this]
    {
        audioProcessor.getTestSource().useNoiseBursts();
        updateSourceControls();
    };

    loadTestFileButton.onClick = [this] { chooseTestFile(); };

    // ---- Section 2: DIRECTION FILTER ---------------------------------------

    loadIrButton.onClick  = [this] { chooseImpulseResponse(); };
    clearIrButton.onClick = [this]
    {
        audioProcessor.clearImpulseResponse();
        irLabel.setText ("No IR loaded: passthrough", juce::dontSendNotification);
        updateDirectionControls();
    };

    // Task 3b: the direction slider, attached to the "azimuth" parameter. Moving it sets the
    // parameter (one atomic float); Logic's automation moves the slider the other way round.
    // The audio thread picks the matching HRIR at the start of its next block.
    directionLabel.setText ("Direction", juce::dontSendNotification);
    directionSlider.setTextValueSuffix (juce::String::fromUTF8 ("\u00b0"));
    directionSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 24);
    directionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.parameters, "azimuth", directionSlider);
    directionHint.setText (juce::String::fromUTF8 ("0\u00b0 front, 90\u00b0 left, 180\u00b0 back, 270\u00b0 right"),
                           juce::dontSendNotification);
    directionHint.setColour (juce::Label::textColourId, juce::Colours::grey);

    // ---- Section 3: ROOM ----------------------------------------------------
    // Same pattern as the direction: each slider is attached to a parameter.
    auto setUpRoomSlider = [this] (juce::Label& label, const juce::String& text, juce::Slider& slider,
                                   const juce::String& parameterId,
                                   std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& attachment)
    {
        label.setText (text, juce::dontSendNotification);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 24);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            audioProcessor.parameters, parameterId, slider);
        addAndMakeVisible (label);
        addAndMakeVisible (slider);
    };
    setUpRoomSlider (distanceLabel, "Distance", distanceSlider, "distance", distanceAttachment);
    distanceSlider.setTextValueSuffix (" m");
    addAndMakeVisible (keepLoudnessToggle);
    keepLoudnessAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "keepLoudness", keepLoudnessToggle);
    setUpRoomSlider (rt60Label, "Reverb time", rt60Slider, "rt60", rt60Attachment);
    setUpRoomSlider (reverbLevelLabel, "Reverb trim", reverbLevelSlider, "reverbLevel", reverbLevelAttachment);

    // Room size: three small number boxes in one row (drag up/down or type a value).
    for (auto [slider, id, attachment] : { std::tuple { &roomWidthSlider,  "roomWidth",  &roomWidthAttachment },
                                           std::tuple { &roomLengthSlider, "roomLength", &roomLengthAttachment },
                                           std::tuple { &roomHeightSlider, "roomHeight", &roomHeightAttachment } })
    {
        slider->setSliderStyle (juce::Slider::LinearBarVertical);
        slider->setTextValueSuffix (" m");
        *attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            audioProcessor.parameters, id, *slider);
        addAndMakeVisible (slider);
    }
    addAndMakeVisible (roomSizeLabel);
    criticalDistanceLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (criticalDistanceLabel);
    rt60Slider.setTextValueSuffix (" s");
    reverbLevelSlider.setTextValueSuffix (" dB");

    irLabel.setText (audioProcessor.getImpulseResponseStatus(), juce::dontSendNotification);
    irLabel.setColour (juce::Label::textColourId, juce::Colours::grey);

    for (auto* c : std::initializer_list<juce::Component*> { &testSourceToggle, &noiseBurstsButton,
                                                             &loadTestFileButton, &testFileLabel,
                                                             &loadIrButton, &clearIrButton, &irLabel,
                                                             &directionLabel, &directionSlider, &directionHint,
                                                             &inputMeter, &outputMeter })
        addAndMakeVisible (c);

    updateSourceControls();
    updateDirectionControls();
    setSize (560, 720);
    startTimerHz (30);
}

juce::File HRIRConvolverEditor::startFolderFor (const juce::String& projectSubfolder) const
{
    // First time: the folder inside the repo (path baked in by CMake), if it exists.
    // Otherwise the user's home folder.
    const auto folder = juce::File (HRIR_PROJECT_DIR).getChildFile (projectSubfolder);
    return folder.isDirectory() ? folder : juce::File::getSpecialLocation (juce::File::userHomeDirectory);
}

void HRIRConvolverEditor::updateDirectionControls()
{
    // One IR file has no directions to choose from: grey the slider out.
    const bool hasSet = audioProcessor.getNumDirections() > 1;
    directionSlider.setEnabled (hasSet);
    directionLabel.setEnabled (hasSet);
    directionHint.setText (hasSet ? juce::String::fromUTF8 ("0\u00b0 front, 90\u00b0 left, 180\u00b0 back, 270\u00b0 right")
                                  : "Load a .sofa HRIR set to choose a direction",
                           juce::dontSendNotification);
}

void HRIRConvolverEditor::updateSourceControls()
{
    auto& testSource = audioProcessor.getTestSource();
    const bool enabled = testSource.isEnabled();

    // The two buttons only matter while the test signal is on: grey them out otherwise.
    noiseBurstsButton.setEnabled (enabled);
    loadTestFileButton.setEnabled (enabled);

    juce::String text;
    auto colour = juce::Colours::grey;

    if (! enabled)
        text = "Using the audio input (microphone / Logic track)";
    else if (testSource.getFileName().isEmpty())
        text = "Playing: noise bursts";
    else if (testSource.getFileLengthSeconds() < 0.1)
    {
        // A file this short is almost certainly an impulse response, loaded with
        // the wrong button: looped, it sounds like a constant buzz.
        text = testSource.getFileName() + " is only "
             + juce::String (1000.0 * testSource.getFileLengthSeconds(), 1)
             + " ms long. Is it an IR? Use 'Load IR...' below.";
        colour = juce::Colours::orange;
    }
    else
        text = "Playing: " + testSource.getFileName() + " (looping)";

    testFileLabel.setText (text, juce::dontSendNotification);
    testFileLabel.setColour (juce::Label::textColourId, colour);
}

void HRIRConvolverEditor::chooseTestFile()
{
    // The FileChooser must stay alive while the dialog is open, so it's a member.
    fileChooser = std::make_unique<juce::FileChooser> ("Choose a sound to play (dry, e.g. speech or music)",
                                                       lastSoundFolder.isDirectory() ? lastSoundFolder
                                                                                     : startFolderFor ("test-data"), "*.wav;*.aif;*.aiff;*.flac");

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();
                                  if (file == juce::File{})
                                      return;   // user cancelled

                                  lastSoundFolder = file.getParentDirectory();
                                  const auto error = audioProcessor.getTestSource().loadFile (file);
                                  updateSourceControls();
                                  if (error.isNotEmpty())
                                      testFileLabel.setText (error, juce::dontSendNotification);
                              });
}

void HRIRConvolverEditor::chooseImpulseResponse()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Choose an impulse response (WAV) or an HRIR set (SOFA)",
                                                       lastIrFolder.isDirectory() ? lastIrFolder
                                                                                  : startFolderFor ("hrir-data"), "*.wav;*.aif;*.aiff;*.flac;*.sofa");

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();
                                  if (file == juce::File{})
                                      return;   // user cancelled

                                  lastIrFolder = file.getParentDirectory();
                                  irLabel.setText (audioProcessor.loadImpulseResponse (file),
                                                   juce::dontSendNotification);
                                  updateDirectionControls();
                              });
}

void HRIRConvolverEditor::timerCallback()
{
    inputMeter.setLevel (audioProcessor.getInputLevel());
    outputMeter.setLevel (audioProcessor.getOutputLevel());

    criticalDistanceLabel.setText ("Critical distance " + juce::String (audioProcessor.getCriticalDistance(), 2)
                                       + " m: here direct sound and reverb are equally loud. Trim 0 dB = physical.",
                                   juce::dontSendNotification);
}

void HRIRConvolverEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1e1f24));

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (24.0f));
    g.drawText ("HRIR Convolver", 20, 15, getWidth() - 40, 30, juce::Justification::centredLeft);

    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText ("HRIR direction (Task 3) + room: distance, physical reverb level", 20, 45, getWidth() - 40, 20,
                juce::Justification::centredLeft);

    // Section headings (positions come from resized()).
    auto drawHeading = [&g] (juce::Rectangle<int> r, const juce::String& title, const juce::String& hint)
    {
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (title, r, juce::Justification::centredLeft);
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (hint, r.withTrimmedLeft (juce::GlyphArrangement::getStringWidthInt (
                                                 juce::Font (juce::FontOptions (15.0f, juce::Font::bold)), title) + 10),
                    juce::Justification::centredLeft);
    };
    drawHeading (sourceHeading, "1  SOURCE", "what you hear");
    drawHeading (filterHeading, "2  DIRECTION FILTER (IR / HRIR)", "where it comes from");
    drawHeading (roomHeading, "3  ROOM", "distance and late reverb");

    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawHorizontalLine (filterHeading.getY() - 8, 20.0f, (float) getWidth() - 20.0f);
    g.drawHorizontalLine (roomHeading.getY() - 8, 20.0f, (float) getWidth() - 20.0f);
}

void HRIRConvolverEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    area.removeFromTop (60);   // space for the title

    // Section 1: SOURCE
    sourceHeading = area.removeFromTop (22);
    area.removeFromTop (4);
    testSourceToggle.setBounds (area.removeFromTop (28));
    area.removeFromTop (6);

    auto fileRow = area.removeFromTop (28);
    noiseBurstsButton.setBounds (fileRow.removeFromLeft (110));
    fileRow.removeFromLeft (4);
    loadTestFileButton.setBounds (fileRow.removeFromLeft (140));
    area.removeFromTop (2);
    testFileLabel.setBounds (area.removeFromTop (24));   // own row: room for warnings
    area.removeFromTop (22);

    // Section 2: DIRECTION FILTER
    filterHeading = area.removeFromTop (22);
    area.removeFromTop (6);

    auto irRow = area.removeFromTop (28);
    loadIrButton.setBounds (irRow.removeFromLeft (140));
    irRow.removeFromLeft (4);
    clearIrButton.setBounds (irRow.removeFromLeft (56));
    area.removeFromTop (2);
    irLabel.setBounds (area.removeFromTop (24));
    area.removeFromTop (8);

    auto directionRow = area.removeFromTop (28);
    directionLabel.setBounds (directionRow.removeFromLeft (70));
    directionSlider.setBounds (directionRow);
    directionHint.setBounds (area.removeFromTop (22).withTrimmedLeft (70));
    area.removeFromTop (22);

    // Section 3: ROOM
    roomHeading = area.removeFromTop (22);
    area.removeFromTop (6);
    for (auto [label, slider] : { std::pair { &distanceLabel, &distanceSlider }, std::pair { &rt60Label, &rt60Slider },
                                  std::pair { &reverbLevelLabel, &reverbLevelSlider } })
    {
        auto row = area.removeFromTop (28);
        label->setBounds (row.removeFromLeft (100));
        slider->setBounds (row);
        area.removeFromTop (4);

        if (slider == &distanceSlider)                    // the toggle belongs to distance
        {
            keepLoudnessToggle.setBounds (area.removeFromTop (24).withTrimmedLeft (100));
            area.removeFromTop (4);

            auto sizeRow = area.removeFromTop (28);       // room size: W x L x H in one row
            roomSizeLabel.setBounds (sizeRow.removeFromLeft (100));
            const int boxWidth = sizeRow.getWidth() / 3;
            for (auto* box : { &roomWidthSlider, &roomLengthSlider, &roomHeightSlider })
                box->setBounds (sizeRow.removeFromLeft (boxWidth).reduced (3, 0));
            area.removeFromTop (4);
        }
    }
    criticalDistanceLabel.setBounds (area.removeFromTop (22).withTrimmedLeft (100));

    area.removeFromTop (30);
    inputMeter.setBounds (area.removeFromTop (16));
    area.removeFromTop (10);
    outputMeter.setBounds (area.removeFromTop (16));
}
