#include "PluginProcessor.h"
#include "RoomAcoustics.h"
#include "PluginEditor.h"
#include "AudioFileLoader.h"
#include "SofaLoader.h"
#include "ReverbTail.h"
#if HRIR_HAS_BUILTIN_SET
 #include <HrirBuiltinData.h>
#endif

HRIRConvolverProcessor::HRIRConvolverProcessor()
    // Declare our audio "buses": one mono input (the sound source),
    // one stereo output (left ear, right ear).
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::mono(),   true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "HRIRConvolver", createParameters())
{
    azimuth     = parameters.getRawParameterValue ("azimuth");
    distance    = parameters.getRawParameterValue ("distance");
    keepLoudness = parameters.getRawParameterValue ("keepLoudness");
    roomWidth   = parameters.getRawParameterValue ("roomWidth");
    roomLength  = parameters.getRawParameterValue ("roomLength");
    roomHeight  = parameters.getRawParameterValue ("roomHeight");
    positionMode = parameters.getRawParameterValue ("positionMode");
    sourceX     = parameters.getRawParameterValue ("sourceX");
    sourceY     = parameters.getRawParameterValue ("sourceY");
    earlyReflectionsOn = parameters.getRawParameterValue ("earlyReflections");
    lateReverbOn = parameters.getRawParameterValue ("lateReverb");
    secondOrderOn = parameters.getRawParameterValue ("secondOrder");
    rt60        = parameters.getRawParameterValue ("rt60");
    reverbLevel = parameters.getRawParameterValue ("reverbLevel");

    // Check 5x per second (message thread) whether the reverb time changed.
    startTimerHz (5);

    // In the Standalone app, play the test signal by default (no mic needed).
    // In Logic, start with the real track input.
    testSource.setEnabled (juce::JUCEApplicationBase::isStandaloneApp());
}

juce::AudioProcessorValueTreeState::ParameterLayout HRIRConvolverProcessor::createParameters()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // RULES FOR PARAMETERS (or Logic's automation breaks):
    // Logic identifies a parameter by its POSITION in the plugin's parameter list, not by
    // its ID. JUCE orders that list by the version hint (the number in ParameterID { "id", N }),
    // then by a hash of the ID. So:
    //   1. Never change or remove an existing ID or its version hint.
    //   2. A new parameter gets a version hint HIGHER than every existing one.
    // Then old parameters keep their positions and new ones are appended at the end.
    //   hint 1: rt60, reverbLevel, azimuth (in that order)   hint 2: distance, keepLoudness
    //   hint 3: roomWidth, roomLength, roomHeight   hint 4: positionMode, sourceX, sourceY
    //   hint 5: earlyReflections   hint 6: lateReverb   hint 7: secondOrder
    // Changing a DEFAULT value is safe (saved projects store their own values).
    // Changing a RANGE is not: automation is stored as 0..1 and would map to new values.

    // Whole degrees, like the HRIR set (one HRIR per degree).
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "azimuth", 1 }, "Direction",
        juce::NormalisableRange<float> (0.0f, 359.0f, 1.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel (juce::String::fromUTF8 ("\u00b0"))));

    // Distance: 1 m = the level as it is (gain 1). The skew gives the near range more of the slider.
    juce::NormalisableRange<float> distanceRange (0.3f, 20.0f, 0.01f);
    distanceRange.setSkewForCentre (2.0f);
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "distance", 2 }, "Distance", distanceRange, 1.0f,
        juce::AudioParameterFloatAttributes().withLabel ("m")));

    // Pure 1/r makes far sources almost inaudible (4 m = -12 dB). In a mix you want the
    // DISTANCE, not a fader move, so by default the total level is kept constant.
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "keepLoudness", 2 }, "Keep loudness", false));

    // Room size in metres. Default 8 x 6 x 3 m = 144 m^3: with RT60 0.5 s the critical
    // distance is ~1 m, so at the default distance direct sound and reverb are equally loud.
    // The skew gives small rooms more of the knob (centre of the knob = centreMetres).
    auto addRoomSize = [&layout] (const char* id, const char* name, float maxMetres, float defaultMetres, float centreMetres)
    {
        juce::NormalisableRange<float> range (2.0f, maxMetres, 0.1f);
        range.setSkewForCentre (centreMetres);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 3 }, name, range, defaultMetres,
            juce::AudioParameterFloatAttributes().withLabel ("m")));
    };
    addRoomSize ("roomWidth",  "Room width",  30.0f, 8.0f, 8.0f);     // left - right
    addRoomSize ("roomLength", "Room length", 40.0f, 6.0f, 8.0f);     // front - back
    addRoomSize ("roomHeight", "Room height", 15.0f, 3.0f, 4.0f);

    // Two ways to place the source (new UI): "Angle" uses azimuth + distance (automate the
    // direction to circle around you), "X / Y" uses sourceX + sourceY in metres
    // (x = to the right, y = to the front; automate both to move freely).
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "positionMode", 4 }, "Position mode", juce::StringArray { "Angle", "X / Y" }, 0));
    for (auto [id, name, defaultMetres] : { std::tuple { "sourceX", "Source X", 0.0f }, std::tuple { "sourceY", "Source Y", 1.0f } })
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 4 }, name, juce::NormalisableRange<float> (-20.0f, 20.0f, 0.01f), defaultMetres,
            juce::AudioParameterFloatAttributes().withLabel ("m")));

    // Room step 3a: the first reflections from the 4 walls. A switch, to hear the difference.
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "earlyReflections", 5 }, "Early reflections", true));

    // A switch for the late tail, to hear what the early reflections do on their own
    // (the trim keeps its setting, so switching back gives the same mix).
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "lateReverb", 6 }, "Late reverb", true));

    // Room step 3c: the 18 reflections via two walls. Off by default: 3x the reflection CPU.
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "secondOrder", 7 }, "2nd-order reflections", false));

    // Reverb time: a small room is ~0.3 s, a living room ~0.5 s, a concert hall ~2 s.
    // The skew gives the short times more of the slider.
    juce::NormalisableRange<float> rt60Range (0.2f, 3.0f, 0.01f);
    rt60Range.setSkewForCentre (0.8f);
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "rt60", 1 }, "Reverb time", rt60Range, 0.5f,
        juce::AudioParameterFloatAttributes().withLabel ("s")));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "reverbLevel", 1 }, "Reverb trim",
        juce::NormalisableRange<float> (-60.0f, 0.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    return layout;
}

void HRIRConvolverProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    // Now we know the sample rate and the maximum block size,
    // so this is where memory gets allocated (FFT buffers inside the convolver).
    currentSampleRate = sampleRate;
    testSource.prepare (sampleRate);
    convolverLeft.prepare (samplesPerBlock);
    convolverRight.prepare (samplesPerBlock);
    earlyReflections.prepare (sampleRate, samplesPerBlock);

    reverbScratch.setSize (3, samplesPerBlock);
    reverbGain.reset (sampleRate, 0.05);                 // level changes glide over 50 ms
    directGain.reset (sampleRate, 0.05);
    directGain.setCurrentAndTargetValue (1.0f / getSourcePosition().distance);   // glides to the exact value in the first block
    rebuildReverbIfNeeded();

    // First start, or the IRs were resampled for another sample rate (e.g. Logic switched
    // from 48 to 44.1 kHz): load them (again). Allowed here: prepareToPlay is not the
    // real-time audio callback.
    if (std::abs (hrirSampleRate - sampleRate) > 0.5)
        reloadHrirs();
}

void HRIRConvolverProcessor::timerCallback()
{
    rebuildReverbIfNeeded();
}

void HRIRConvolverProcessor::rebuildReverbIfNeeded()
{
    // Message thread: building the tail allocates and FFTs ~100k samples, never on the audio thread.
    const float wantedRt60 = rt60->load();
    const double sampleRate = currentSampleRate.load();
    if (std::abs (wantedRt60 - builtRt60) < 0.005f && std::abs (sampleRate - builtSampleRate) < 0.5)
        return;

    builtRt60 = wantedRt60;
    builtSampleRate = sampleRate;
    const auto tail = ReverbTail::make (sampleRate, wantedRt60, PartitionedConvolver::partitionSize);
    reverb.setImpulseResponses (tail.left, tail.right);
}

void HRIRConvolverProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Parameters + the loaded file's path, as XML, into the Logic project.
    auto state = parameters.copyState();
    state.setProperty ("irFile", irFile.getFullPathName(), nullptr);
    state.setProperty ("hrirSource", hrirSource == HrirSource::file ? "file"
                                   : hrirSource == HrirSource::none ? "none" : "builtIn", nullptr);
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
    // Projects from before the built-in set have no "hrirSource": a path means a file.
    const auto source = state.getProperty ("hrirSource", savedFile.getFullPathName().isNotEmpty() ? "file" : "builtIn").toString();
    parameters.replaceState (state);

    if (source == "none")
        clearImpulseResponse();
    else if (source == "file" && savedFile.existsAsFile())
        loadImpulseResponse (savedFile);
    else if (source == "file")
    {
        useBuiltInHrirs();
        irStatus = "File not found: " + savedFile.getFullPathName() + ". Using the built-in set.";
    }
    else
        useBuiltInHrirs();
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
    const auto position = getSourcePosition();          // from Angle or X / Y, kept inside the room

    // Head-tracking experiment: the room stands still and the head turns, so every direction
    // is seen relative to the head. Head turned 30 deg left = the source is 30 deg further right.
    const float headYaw = headTrackingOn.load() ? headTracker.getYawDegrees() : 0.0f;
    const auto relativeToHead = [headYaw] (float azimuthDegrees)
    {
        const float a = std::fmod (azimuthDegrees - headYaw, 360.0f);
        return a < 0.0f ? a + 360.0f : a;
    };
    const int direction = juce::roundToInt (relativeToHead (position.azimuth)) % 360;

    // ROOM, step 1: keep a copy of the dry source for the reverb tail (the HRIR
    // convolution below overwrites channel 0). The scratch buffer was sized in prepareToPlay.
    const int reverbSamples = std::min (numSamples, reverbScratch.getNumSamples());
    reverbScratch.copyFrom (0, 0, buffer, 0, 0, reverbSamples);

    const float* source = buffer.getReadPointer (0);
    convolverRight.process (source, buffer.getWritePointer (1), numSamples, direction);
    convolverLeft.process  (source, buffer.getWritePointer (0), numSamples, direction);

    // ROOM, step 2: distance. The direct sound follows the 1/r law (inverse distance law):
    // twice as far = half the pressure = -6 dB. The late reverb does NOT change: in a room
    // it fills the whole space evenly. So the direct-to-reverb ratio falls with distance,
    // and that ratio is the strongest cue our ears use to judge how far away a sound is.
    const float level  = reverbLevel->load();
    const float direct = 1.0f / position.distance;                                 // 1/r, gain 1 at 1 m

    // The reverb level follows from the room (Room step 2b). Energies, relative to the
    // direct sound at 1 m:  direct = 1/r^2,  reverb = 1/r_c^2  (equal at r = r_c).
    // sqrt(directEnergy): the direct sound passes through the HRIR, which has its own level;
    // the reverb tail has energy 1, so it gets the HRIRs' average level to match.
    // Then the trim: 0 dB = physical, lower = drier mix, -60 dB = off.
    const float trim = level <= -59.9f || ! hasLateReverb() ? 0.0f : juce::Decibels::decibelsToGain (level);
    const float room = trim * std::sqrt (directEnergy.load()) / getCriticalDistance();

    // "Keep loudness": scale direct AND reverb by the same factor so the total energy
    // stays what it is at 1 m. The ratio direct/room (the distance cue) is untouched.
    //   energy at 1 m:  1^2      + room^2
    //   energy at r:    direct^2 + reflections^2 + room^2
    //
    // ROOM, step 3a: the early reflections (image sources, see RoomAcoustics.h). Each one
    // is the source mirrored in a wall: its own direction, a delay of (path - direct path) / c,
    // and the gain wall * 1/path (the same 1/r law as the direct sound).
    // ROOM, step 3b: + floor and ceiling. They come from below / above, so with a whole-sphere
    // HRIR set (L2702) they use its table with elevations; otherwise the ear-height HRIR.
    // ROOM, step 3c: + 18 second-order images (via two walls): gain wall^2 * 1/path.
    const auto roomSize = getRoomSize();
    const float wall = hasEarlyReflections()
                         ? RoomAcoustics::wallReflectionGain (roomSize.width, roomSize.length, roomSize.height, rt60->load())
                         : 0.0f;
    const auto images = RoomAcoustics::imageSources (position.x, position.y, roomSize.width, roomSize.length,
                                                     roomSize.height, RoomAcoustics::earHeight (roomSize.height));
    const int maxOrder = hasSecondOrder() ? 2 : 1;
    const bool withElevation = hasElevationHrirs.load();
    const float samplesPerMetre = (float) (currentSampleRate.load() / 343.0);   // speed of sound 343 m/s
    std::array<EarlyReflections::Path, EarlyReflections::numPaths> paths {};
    float reflectionEnergy = 0.0f;
    for (size_t p = 0; p < paths.size(); ++p)
    {
        const auto& image = images[p];
        const float gain = image.order > maxOrder ? 0.0f
                                                  : (image.order == 2 ? wall * wall : wall) / image.distance;
        reflectionEnergy += gain * gain;
        const bool vertical = RoomAcoustics::isVertical ((int) p);
        const float imageAzimuth = relativeToHead (image.azimuth);
        const int hrirIndex = vertical && withElevation ? SofaLoader::sphereIndex (imageAzimuth, image.elevation)
                                                        : juce::roundToInt (imageAzimuth) % 360;
        paths[p] = { hrirIndex, (images[p].distance - position.distance) * samplesPerMetre, gain };
    }

    float makeUp = 1.0f;
    if (keepLoudness->load() > 0.5f)
        makeUp = std::sqrt ((1.0f + room * room) / (direct * direct + reflectionEnergy + room * room));
    for (auto& path : paths)
        path.gain *= makeUp;

    directGain.setTargetValue (direct * makeUp);
    if (directGain.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float gain = directGain.getNextValue();
            buffer.setSample (0, i, gain * buffer.getSample (0, i));
            buffer.setSample (1, i, gain * buffer.getSample (1, i));
        }
    }
    else
    {
        buffer.applyGain (0, 0, numSamples, directGain.getTargetValue());
        buffer.applyGain (1, 0, numSamples, directGain.getTargetValue());
    }

    // The reflections are added on top of the direct sound (from the dry copy).
    earlyReflections.process (reverbScratch.getReadPointer (0), buffer.getWritePointer (0),
                              buffer.getWritePointer (1), reverbSamples, paths);

    // The late reverb: the SAME for every direction (it's diffuse), so it is simply
    // added on top of the direct sound. -60 dB = off (saves CPU).
    reverbGain.setTargetValue (room * makeUp);

    if (reverbGain.getCurrentValue() == 0.0f && reverbGain.getTargetValue() == 0.0f)
    {
        if (! reverbWasOff)
            reverb.reset();                              // start clean when turned on again
        reverbWasOff = true;
    }
    else
    {
        reverbWasOff = false;
        reverb.process (reverbScratch.getReadPointer (0), reverbScratch.getWritePointer (1),
                        reverbScratch.getWritePointer (2), reverbSamples);

        for (int i = 0; i < reverbSamples; ++i)
        {
            const float gain = reverbGain.getNextValue();
            buffer.addSample (0, i, gain * reverbScratch.getSample (1, i));
            buffer.addSample (1, i, gain * reverbScratch.getSample (2, i));
        }
    }

    outputLevel = juce::jmax (buffer.getMagnitude (0, 0, numSamples),
                              buffer.getMagnitude (1, 0, numSamples));
}

double HRIRConvolverProcessor::getTailLengthSeconds() const
{
    // The longer of the two: the HRIR/IR, or the reverb tail (pre-delay + fade-in + RT60).
    return juce::jmax (getImpulseResponseLength() / currentSampleRate.load(), 0.04 + (double) rt60->load());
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
    earlyReflections.clearImpulseResponses();
    hasElevationHrirs = false;
    irFile = juce::File();
    hrirSource = HrirSource::none;
    hrirSampleRate = currentSampleRate.load();
    irStatus = "No HRIRs: passthrough";
    directEnergy = 1.0f;                             // passthrough: the source as it is
}

HRIRConvolverProcessor::RoomSize HRIRConvolverProcessor::getRoomSize() const
{
    return { roomWidth->load(), roomLength->load(), roomHeight->load() };
}

HRIRConvolverProcessor::SourcePosition HRIRConvolverProcessor::getSourcePosition() const
{
    // 1. Where the parameters put the source, as x (right) and y (front) in metres.
    //    Angle mode: azimuth 0 = front, 90 = left, so x = -d sin(az), y = d cos(az).
    //    The head-tracking experiment's blind test may set the direction itself.
    float x = sourceX->load(), y = sourceY->load();
    const float experiment = experimentDirection.load();
    if (! isXYMode() || experiment >= 0.0f)
    {
        const float az = juce::degreesToRadians (experiment >= 0.0f ? experiment : azimuth->load());
        x = -distance->load() * std::sin (az);
        y =  distance->load() * std::cos (az);
    }

    // 2. Keep it inside the room (20 cm from the walls): you can't stand behind a wall.
    const auto room = getRoomSize();
    x = juce::jlimit (-room.width  / 2 + 0.2f, room.width  / 2 - 0.2f, x);
    y = juce::jlimit (-room.length / 2 + 0.2f, room.length / 2 - 0.2f, y);

    // 3. Back to direction + distance: that's what the audio code needs.
    float azimuthDegrees = juce::radiansToDegrees (std::atan2 (-x, y));
    if (azimuthDegrees < 0.0f)
        azimuthDegrees += 360.0f;
    return { x, y, azimuthDegrees, std::max (0.3f, std::hypot (x, y)) };
}

float HRIRConvolverProcessor::getCriticalDistance() const
{
    const float volume = roomWidth->load() * roomLength->load() * roomHeight->load();
    return RoomAcoustics::criticalDistance (volume, rt60->load());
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

        rememberFile (file);
        return "HRIR set: " + file.getFileName() + "  " + installSofa (std::move (sofa));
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
    directEnergy = 0.5f * (RoomAcoustics::averageEnergy ({ { audio.getReadPointer (0), audio.getReadPointer (0) + length } })
                         + RoomAcoustics::averageEnergy ({ { audio.getReadPointer (rightChannel), audio.getReadPointer (rightChannel) + length } }));
    // The reflections use the same IR, but only a short one (an HRIR pair): a long room IR
    // already contains its own reflections, and 8 more long convolutions would cost a lot of CPU.
    hasElevationHrirs = false;
    if (length <= 2048)
        earlyReflections.setImpulseResponses ({ { audio.getReadPointer (0), audio.getReadPointer (0) + length } },
                                              { { audio.getReadPointer (rightChannel), audio.getReadPointer (rightChannel) + length } });
    else
        earlyReflections.clearImpulseResponses();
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
    hrirSource = HrirSource::file;
    hrirSampleRate = currentSampleRate.load();       // reload if the rate changes
}

juce::String HRIRConvolverProcessor::installSofa (SofaLoader::Result sofa)
{
    const int length = (int) sofa.left.front().size();
    directEnergy = 0.5f * (RoomAcoustics::averageEnergy (sofa.left) + RoomAcoustics::averageEnergy (sofa.right));

    // One bank per ear and table, SHARED by the direct sound and all reflections: the spectra
    // exist once per ear instead of once per convolver (~75 MB -> ~15 MB per instance).
    auto bank = [] (std::vector<std::vector<float>>& irs)
    {
        return irs.empty() ? nullptr : std::make_shared<ImpulseResponseBank> (std::move (irs));
    };
    const bool withSphere = ! sofa.sphereLeft.empty();
    const auto left = bank (sofa.left), right = bank (sofa.right);
    const auto sphereLeft = bank (sofa.sphereLeft), sphereRight = bank (sofa.sphereRight);

    // Swap the tables first, then switch the index type (for one block a floor reflection
    // may use an index of the other table: Convolver clamps it, so at worst one odd block).
    earlyReflections.setBanks (left, right, sphereLeft, sphereRight);
    hasElevationHrirs = withSphere;
    convolverLeft.setBank (left);
    convolverRight.setBank (right);

    return "(" + juce::String (sofa.numMeasuredDirections) + " measured directions, " + juce::String (length)
         + " samples" + (hasElevationHrirs.load() ? ", whole sphere)" : ", ear height only)");
}

juce::String HRIRConvolverProcessor::useBuiltInHrirs()
{
   #if HRIR_HAS_BUILTIN_SET
    // The SOFA file is inside the plugin binary (cmake/builtin_hrir.cmake): read it from memory.
    auto sofa = SofaLoader::loadFromMemory (BinaryData::HRIR_L2702_sofa, (size_t) BinaryData::HRIR_L2702_sofaSize,
                                            builtInName, currentSampleRate.load());
    if (sofa.error.isNotEmpty())
        return irStatus = sofa.error;

    irFile = juce::File();
    hrirSource = HrirSource::builtIn;
    hrirSampleRate = currentSampleRate.load();
    irStatus = "Built-in HRIR set: Neumann KU100  " + installSofa (std::move (sofa));
   #else
    clearImpulseResponse();
    irStatus = "This build has no built-in HRIR set: passthrough";
   #endif
    return irStatus;
}

void HRIRConvolverProcessor::reloadHrirs()
{
    if (hrirSource == HrirSource::file && irFile.existsAsFile())
        loadImpulseResponse (irFile);
    else if (hrirSource == HrirSource::none)
        hrirSampleRate = currentSampleRate.load();
    else
        useBuiltInHrirs();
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
