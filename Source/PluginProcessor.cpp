#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "AudioFileLoader.h"
#include "SofaLoader.h"

HRIRConvolverProcessor::HRIRConvolverProcessor()
    // Declare our audio "buses": one mono input (the sound source),
    // one stereo output (left ear, right ear).
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::mono(),   true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "HRIRConvolver", createParameters())
{
    azimuth = parameters.getRawParameterValue ("azimuth");

    // In the Standalone app, play the test signal by default (no mic needed).
    // In Logic, start with the real track input.
    testSource.setEnabled (juce::JUCEApplicationBase::isStandaloneApp());
}

juce::AudioProcessorValueTreeState::ParameterLayout HRIRConvolverProcessor::createParameters()
{
    // Whole degrees, like the HRIR set (one HRIR per degree).
    return { std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "azimuth", 1 }, "Direction",
        juce::NormalisableRange<float> (0.0f, 359.0f, 1.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel (juce::String::fromUTF8 ("\u00b0"))) };
}

void HRIRConvolverProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    // Now we know the sample rate and the maximum block size,
    // so this is where memory gets allocated (FFT buffers inside the convolver).
    currentSampleRate = sampleRate;
    testSource.prepare (sampleRate);
    convolverLeft.prepare (samplesPerBlock);
    convolverRight.prepare (samplesPerBlock);

    // The IRs were resampled for the old sample rate (e.g. Logic switched from 48 to 44.1 kHz):
    // load the file again. Allowed here: prepareToPlay is not the real-time audio callback.
    if (irFile.existsAsFile() && std::abs (irFileSampleRate - sampleRate) > 0.5)
        loadImpulseResponse (irFile);
}

void HRIRConvolverProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Parameters + the loaded file's path, as XML, into the Logic project.
    auto state = parameters.copyState();
    state.setProperty ("irFile", irFile.getFullPathName(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void HRIRConvolverProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    // Called when Logic opens a project: restore the parameters, then reload the file.
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    const juce::File savedFile (state.getProperty ("irFile").toString());
    parameters.replaceState (state);

    if (savedFile.existsAsFile())
        loadImpulseResponse (savedFile);
    else if (savedFile.getFullPathName().isNotEmpty())
        irStatus = "File not found: " + savedFile.getFullPathName();
}

bool HRIRConvolverProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Output must be stereo (two ears). Input may be mono or stereo;
    // a stereo input is mixed down to mono in processBlock (one source).
    const auto in = layouts.getMainInputChannelSet();

    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void HRIRConvolverProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // Prevents very tiny float values ("denormals") from slowing down the CPU.
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();

    // Housekeeping: if there are more output than input channels,
    // the extra outputs may contain garbage, so we clear them.
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    // Testing: optionally replace the input with the built-in test signal.
    if (testSource.isEnabled())
        testSource.render (buffer);

    // One sound source: if the input is stereo, mix it down to mono in channel 0.
    if (getTotalNumInputChannels() > 1)
    {
        buffer.addFrom (0, 0, buffer, 1, 0, numSamples);
        buffer.applyGain (0, 0, numSamples, 0.5f);
    }

    inputLevel = buffer.getMagnitude (0, numSamples);

    // TASK 2c: stereo convolution. The mono source in channel 0 is convolved
    // twice: with the right-ear IR into channel 1, then with the left-ear IR
    // into channel 0 (in place). Order matters: channel 0 must still hold the
    // dry source when the right ear reads it.
    // (No IR loaded = both convolvers pass the audio through unchanged.)
    if (buffer.getNumChannels() < 2)
        return;     // never happens: isBusesLayoutSupported requires stereo out

    // TASK 3c: pick the HRIR for the current direction. With a SOFA set loaded, each
    // convolver holds 360 HRIRs, one per degree; read the direction ONCE so both ears
    // use the same one. (A single IR file ignores the index.)
    const int direction = juce::roundToInt (azimuth->load()) % 360;

    const float* source = buffer.getReadPointer (0);
    convolverRight.process (source, buffer.getWritePointer (1), numSamples, direction);
    convolverLeft.process  (source, buffer.getWritePointer (0), numSamples, direction);

    outputLevel = juce::jmax (buffer.getMagnitude (0, 0, numSamples),
                              buffer.getMagnitude (1, 0, numSamples));
}

double HRIRConvolverProcessor::getTailLengthSeconds() const
{
    return getImpulseResponseLength() / currentSampleRate.load();
}

int HRIRConvolverProcessor::getImpulseResponseLength() const
{
    return juce::jmax (convolverLeft.getImpulseResponseLength(),
                       convolverRight.getImpulseResponseLength());
}

void HRIRConvolverProcessor::clearImpulseResponse()
{
    convolverLeft.clearImpulseResponse();
    convolverRight.clearImpulseResponse();
    irFile = juce::File();
    irStatus = "No IR loaded: passthrough";
}

juce::String HRIRConvolverProcessor::loadImpulseResponse (const juce::File& file)
{
    irStatus = loadFile (file);
    return irStatus;
}

juce::String HRIRConvolverProcessor::loadFile (const juce::File& file)
{
    // Task 3a: an HRIR dataset. Each ear's convolver gets all 360 HRIRs at once.
    if (file.hasFileExtension ("sofa"))
    {
        auto sofa = SofaLoader::load (file, currentSampleRate.load());
        if (sofa.error.isNotEmpty())
            return sofa.error;

        const int length = (int) sofa.left.front().size();
        convolverLeft.setImpulseResponses (std::move (sofa.left));
        convolverRight.setImpulseResponses (std::move (sofa.right));
        rememberFile (file);

        return "HRIR set: " + file.getFileName() + "  (" + juce::String (sofa.numMeasuredDirections)
             + " measured directions, " + juce::String (length) + " samples)";
    }

    // Read the file at the device's sample rate. Max 3 s: the simple Overlap-Add
    // uses one big FFT per block, which gets expensive for long IRs (Task 2d fixes that).
    auto loaded = AudioFileLoader::load (file, currentSampleRate.load(), 3.0);
    if (loaded.error.isNotEmpty())
        return loaded.error;

    // Task 2c: a stereo file is an HRIR pair: channel 1 = left ear, channel 2 = right ear.
    // A mono file goes to both ears (sounds centred, like before).
    // Note: the two ears are swapped one after the other, so for one block the
    // left ear may already use the new IR while the right still uses the old one.
    // Inaudible for loading files; Task 3c/3d handles live switching properly.
    const auto& audio = loaded.audio;
    const int length = audio.getNumSamples();
    const int rightChannel = audio.getNumChannels() > 1 ? 1 : 0;
    convolverLeft.setImpulseResponse  (audio.getReadPointer (0), length);
    convolverRight.setImpulseResponse (audio.getReadPointer (rightChannel), length);
    rememberFile (file);

    juce::String message = "IR: " + file.getFileName() + "  (" + juce::String (length) + " samples, "
                         + juce::String (1000.0 * length / currentSampleRate.load(), 0) + " ms, "
                         + (audio.getNumChannels() > 1 ? "stereo L/R" : "mono -> both ears") + ")";
    if (audio.getNumChannels() > 2)
        message << ", using channels 1+2 only";
    if (loaded.wasTruncated)
        message << ", cut to 3 s";
    return message;
}

void HRIRConvolverProcessor::rememberFile (const juce::File& file)
{
    irFile = file;                                   // saved with the project
    irFileSampleRate = currentSampleRate.load();     // reload if the rate changes
}

juce::AudioProcessorEditor* HRIRConvolverProcessor::createEditor()
{
    return new HRIRConvolverEditor (*this);
}

// JUCE calls this function to create the plugin instance.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HRIRConvolverProcessor();
}
