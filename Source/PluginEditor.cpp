#include "PluginEditor.h"

HRIRConvolverEditor::HRIRConvolverEditor (HRIRConvolverProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    auto& testSource = audioProcessor.getTestSource();

    testSourceToggle.setToggleState (testSource.isEnabled(), juce::dontSendNotification);
    testSourceToggle.onClick = [this]
    {
        audioProcessor.getTestSource().setEnabled (testSourceToggle.getToggleState());
    };

    loadTestFileButton.onClick = [this] { chooseTestFile(); };

    testFileLabel.setText ("No file loaded: playing noise bursts", juce::dontSendNotification);
    testFileLabel.setColour (juce::Label::textColourId, juce::Colours::grey);

    loadIrButton.onClick  = [this] { chooseImpulseResponse(); };
    clearIrButton.onClick = [this]
    {
        audioProcessor.clearImpulseResponse();
        irLabel.setText ("No IR loaded: passthrough", juce::dontSendNotification);
    };

    irLabel.setText (audioProcessor.getImpulseResponseLength() > 0
                         ? "IR loaded (" + juce::String (audioProcessor.getImpulseResponseLength()) + " samples)"
                         : "No IR loaded: passthrough",
                     juce::dontSendNotification);
    irLabel.setColour (juce::Label::textColourId, juce::Colours::grey);

    for (auto* c : std::initializer_list<juce::Component*> { &testSourceToggle, &loadTestFileButton, &testFileLabel,
                                                             &loadIrButton, &clearIrButton, &irLabel,
                                                             &inputMeter, &outputMeter })
        addAndMakeVisible (c);

    setSize (520, 340);
    startTimerHz (30);
}

void HRIRConvolverEditor::chooseTestFile()
{
    // The FileChooser must stay alive while the dialog is open, so it's a member.
    fileChooser = std::make_unique<juce::FileChooser> ("Choose a dry test sound",
                                                       juce::File{}, "*.wav;*.aif;*.aiff;*.flac");

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();
                                  if (file == juce::File{})
                                      return;   // user cancelled

                                  const auto error = audioProcessor.getTestSource().loadFile (file);
                                  testFileLabel.setText (error.isEmpty() ? "Looping: " + file.getFileName() : error,
                                                         juce::dontSendNotification);
                              });
}

void HRIRConvolverEditor::chooseImpulseResponse()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Choose an impulse response",
                                                       juce::File{}, "*.wav;*.aif;*.aiff;*.flac");

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();
                                  if (file == juce::File{})
                                      return;   // user cancelled

                                  irLabel.setText (audioProcessor.loadImpulseResponse (file),
                                                   juce::dontSendNotification);
                              });
}

void HRIRConvolverEditor::timerCallback()
{
    inputMeter.setLevel (audioProcessor.getInputLevel());
    outputMeter.setLevel (audioProcessor.getOutputLevel());
}

void HRIRConvolverEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1e1f24));

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (24.0f));
    g.drawText ("HRIR Convolver", 20, 15, getWidth() - 40, 30, juce::Justification::centredLeft);

    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText ("Task 2c: stereo convolution (one convolver per ear)", 20, 45, getWidth() - 40, 20,
                juce::Justification::centredLeft);
}

void HRIRConvolverEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    area.removeFromTop (60);   // space for the title

    testSourceToggle.setBounds (area.removeFromTop (28));
    area.removeFromTop (6);

    auto fileRow = area.removeFromTop (28);
    loadTestFileButton.setBounds (fileRow.removeFromLeft (140));
    fileRow.removeFromLeft (10);
    testFileLabel.setBounds (fileRow);
    area.removeFromTop (6);

    auto irRow = area.removeFromTop (28);
    loadIrButton.setBounds (irRow.removeFromLeft (80));
    irRow.removeFromLeft (4);
    clearIrButton.setBounds (irRow.removeFromLeft (56));
    irRow.removeFromLeft (10);
    irLabel.setBounds (irRow);

    area.removeFromTop (30);
    inputMeter.setBounds (area.removeFromTop (16));
    area.removeFromTop (10);
    outputMeter.setBounds (area.removeFromTop (16));
}
