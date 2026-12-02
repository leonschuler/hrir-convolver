#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "AudioFileLoader.h"

HRIRConvolverProcessor::HRIRConvolverProcessor()
    // Declare our audio "buses": one stereo input, one stereo output.
    // (Later, for HRIR rendering, the input becomes mono: one source -> two ears.)
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    // In the Standalone app, play the test signal by default (no mic needed).
    // In Logic, start with the real track input.
    testSource.setEnabled (juce::JUCEApplicationBase::isStandaloneApp());
}

void HRIRConvolverProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    // Now we know the sample rate and the maximum block size,
    // so this is where memory gets allocated (FFT buffers inside the convolver).
    currentSampleRate = sampleRate;
    testSource.prepare (sampleRate);
    convolver.prepare (samplesPerBlock);
}

bool HRIRConvolverProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Accept mono or stereo, as long as input and output match.
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return out == layouts.getMainInputChannelSet();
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

    inputLevel = buffer.getMagnitude (0, numSamples);

    // TASK 2a: convolve channel 0 with the impulse response, in place.
    // (No IR loaded = the convolver passes the audio through unchanged.)
    if (buffer.getNumChannels() > 0)
    {
        auto* channel0 = buffer.getWritePointer (0);
        convolver.process (channel0, channel0, numSamples);

        // Mono for now: copy the result to the other channels.
        // (Task 2c: one convolver per ear, with a stereo HRIR.)
        for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
            buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);
    }

    outputLevel = buffer.getMagnitude (0, numSamples);
}

double HRIRConvolverProcessor::getTailLengthSeconds() const
{
    return convolver.getImpulseResponseLength() / currentSampleRate.load();
}

juce::String HRIRConvolverProcessor::loadImpulseResponse (const juce::File& file)
{
    // Read the file at the device's sample rate. Max 3 s: the simple Overlap-Add
    // uses one big FFT per block, which gets expensive for long IRs (Task 2d fixes that).
    auto loaded = AudioFileLoader::load (file, currentSampleRate.load(), 3.0);
    if (loaded.error.isNotEmpty())
        return loaded.error;

    // Task 2a is mono: use the first channel. (Task 2c: left + right for HRIRs.)
    const int length = loaded.audio.getNumSamples();
    convolver.setImpulseResponse (loaded.audio.getReadPointer (0), length);

    juce::String message = "IR: " + file.getFileName() + "  (" + juce::String (length) + " samples, "
                         + juce::String (1000.0 * length / currentSampleRate.load(), 0) + " ms)";
    if (loaded.audio.getNumChannels() > 1)
        message << ", using channel 1 only";
    if (loaded.wasTruncated)
        message << ", cut to 3 s";
    return message;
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
