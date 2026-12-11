#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "TestSource.h"
#include "Convolver.h"
#include "PartitionedConvolver.h"
#include "EarlyReflections.h"
#include "SofaLoader.h"
#include "HeadTracker.h"
#include <atomic>

// The "audio side" of the plugin.
// The host (Logic, or the Standalone app) calls processBlock() over and over,
// each time handing us a small buffer of audio (e.g. 512 samples) to process.
class HRIRConvolverProcessor final : public juce::AudioProcessor,
                                     private juce::Timer
{
public:
    HRIRConvolverProcessor();

    // ===== Called by the host (override) ==================================

    // --- Audio lifecycle ---
    // Called before playback starts: the place to allocate memory
    // (never allocate inside processBlock - it runs on the real-time thread).
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    // Called for every audio block. This is where all DSP happens.
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    // --- GUI ---
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }

    // --- Boilerplate the host asks about (not interesting for us) ---
    const juce::String getName() const override         { return JucePlugin_Name; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    bool isMidiEffect() const override                  { return false; }
    double getTailLengthSeconds() const override;       // how long the IR keeps ringing

    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // Saving/restoring plugin settings inside a Logic project:
    // the parameters (direction) and which IR / SOFA file was loaded.
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ===== Called by our code (the editor) ================================
    TestSource& getTestSource()                         { return testSource; }
    float getInputLevel() const                         { return inputLevel; }
    float getOutputLevel() const                        { return outputLevel; }

    // Loads an impulse response file (GUI thread). Returns a message for the GUI.
    // .wav/.aif/.flac: one IR (mono, or stereo = left/right ear).
    // .sofa: an HRIR dataset with 360 directions (Task 3a).
    juce::String loadImpulseResponse (const juce::File& file);
    void clearImpulseResponse();                                   // no HRIRs: passthrough

    // Where the HRIRs come from. New instances start with the KU100 set built into the
    // plugin (whole sphere, so floor and ceiling reflections come from below / above).
    enum class HrirSource { builtIn, file, none };
    HrirSource getHrirSource() const      { return hrirSource; }
    juce::String useBuiltInHrirs();                                // returns the status text
    static constexpr const char* builtInName = "KU100 (built in)";
    int getImpulseResponseLength() const;
    int getNumDirections() const          { return convolverLeft.getNumImpulseResponses(); }
    float getCriticalDistance() const;    // metres, from room size and RT60 (for the GUI)
    juce::String getImpulseResponseName() const                    // "" = none loaded
    {
        return hrirSource == HrirSource::builtIn ? juce::String (builtInName)
             : hrirSource == HrirSource::file    ? irFile.getFileName() : juce::String();
    }

    struct RoomSize { float width, length, height; };              // metres
    RoomSize getRoomSize() const;

    // Where the source really is: from the Angle or X / Y parameters, kept inside the room.
    // x = metres to the right, y = metres to the front; azimuth 0 = front, 90 = left.
    struct SourcePosition { float x, y, azimuth, distance; };
    SourcePosition getSourcePosition() const;
    bool isXYMode() const                 { return positionMode->load() > 0.5f; }
    bool hasEarlyReflections() const      { return earlyReflectionsOn->load() > 0.5f; }
    bool hasLateReverb() const            { return lateReverbOn->load() > 0.5f; }
    bool hasSecondOrder() const           { return secondOrderOn->load() > 0.5f; }
    juce::String getImpulseResponseStatus() const { return irStatus; }   // text for the GUI label

    // ===== Head-tracking experiment (Standalone only; no parameter, never saved) ========
    // With tracking on, every direction is turned by the head's yaw, so the room stays put
    // while the head turns. The experiment can also place the source itself (blind test).
    HeadTracker& getHeadTracker()                       { return headTracker; }
    void setHeadTracking (bool shouldTrack)             { headTrackingOn = shouldTrack; }
    bool isHeadTracking() const                         { return headTrackingOn; }
    void setExperimentDirection (float degrees)         { experimentDirection = degrees; }   // < 0 = off

    // The plugin's parameters: what Logic can automate and saves with the project.
    //   "azimuth":     source direction in degrees, 0 = front, 90 = left, 180 = back, 270 = right.
    //   "distance":    source distance in metres (direct sound gets quieter, reverb stays)
    //   "keepLoudness": distance changes only the direct-to-reverb ratio, not the total level
    //   "roomWidth", "roomLength", "roomHeight": room size in metres (sets the reverb level)
    //   "positionMode": Angle (azimuth + distance) or X / Y (sourceX + sourceY, metres)
    //   "rt60":        reverb time in seconds (how long the room rings)
    //   "reverbLevel": trim in dB on top of the physical reverb level (0 = physical, -60 = off)
    // The GUI slider is connected to it; the audio thread reads it once per block.
    juce::AudioProcessorValueTreeState parameters;

private:
    // ===== Members ========================================================
    TestSource testSource;
    // Task 2c: one convolver per ear. Both get the same (mono) source signal,
    // but each uses its own impulse response: left-ear IR and right-ear IR.
    Convolver  convolverLeft;
    Convolver  convolverRight;
    std::atomic<double> currentSampleRate { 48000.0 };
    std::atomic<float>* azimuth = nullptr;              // points into 'parameters' (lock-free to read)
    std::atomic<float>* distance = nullptr;
    std::atomic<float>* keepLoudness = nullptr;         // bool parameter: 0 or 1
    juce::SmoothedValue<float> directGain;              // 1/distance, gliding (no clicks)

    // Room, step 1: the late reverb tail, in parallel to the HRIR convolution.
    PartitionedConvolver reverb;
    std::atomic<float>* rt60 = nullptr;
    std::atomic<float>* reverbLevel = nullptr;
    std::atomic<float>* roomWidth = nullptr;
    std::atomic<float>* roomLength = nullptr;
    std::atomic<float>* roomHeight = nullptr;
    std::atomic<float>* positionMode = nullptr;         // 0 = Angle, 1 = X / Y
    std::atomic<float>* sourceX = nullptr;
    std::atomic<float>* sourceY = nullptr;

    // Room, step 3a: the 4 wall reflections, between direct sound and late reverb.
    EarlyReflections earlyReflections;
    std::atomic<float>* earlyReflectionsOn = nullptr;   // bool parameter: 0 or 1
    std::atomic<float>* lateReverbOn = nullptr;          // bool parameter: the late tail on/off
    std::atomic<float>* secondOrderOn = nullptr;         // bool parameter: 2nd-order reflections
    std::atomic<bool> hasElevationHrirs { false };       // true: floor/ceiling use the sphere table (3b)

    // Head-tracking experiment.
    HeadTracker headTracker;
    std::atomic<bool> headTrackingOn { false };
    std::atomic<float> experimentDirection { -1.0f };     // >= 0: the blind test sets the direction
    // Average energy of the loaded HRIRs (1 = passthrough). The reverb is calibrated
    // against it, so the direct/reverb ratio is right whatever the dataset's level is.
    std::atomic<float> directEnergy { 1.0f };
    juce::SmoothedValue<float> reverbGain;              // fades level changes (no zipper noise)
    juce::AudioBuffer<float> reverbScratch;             // 3 channels: dry source, tail L, tail R
    bool reverbWasOff = true;

    float builtRt60 = 0.0f;                              // message thread: what the tail was built for
    double builtSampleRate = 0.0;
    void timerCallback() override;                       // rebuilds the tail when RT60 changes
    void rebuildReverbIfNeeded();

    // Message thread only: which file is loaded, and at which sample rate it was resampled.
    HrirSource hrirSource = HrirSource::builtIn;
    juce::File irFile;
    double hrirSampleRate = 0.0;                         // 0 = not loaded yet
    juce::String irStatus { "Loading the built-in HRIR set..." };
    void reloadHrirs();                                  // same source, at the current sample rate
    juce::String installSofa (SofaLoader::Result sofa);  // hands a loaded set to all convolvers

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameters();
    juce::String loadFile (const juce::File& file);      // does the loading, returns the status text
    void rememberFile (const juce::File& file);

    // Peak levels of the last block, written by the audio thread and read by the GUI.
    // std::atomic makes this safe across the two threads.
    std::atomic<float> inputLevel  { 0.0f };
    std::atomic<float> outputLevel { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HRIRConvolverProcessor)
};
