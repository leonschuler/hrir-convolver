#pragma once

#include "Convolver.h"
#include <array>

// Room, step 3a/3b: the first reflections from the 4 walls, the floor and the ceiling
// (image source method).
//
// Each reflection is the source heard again, a little later, a little quieter and from
// another direction (the wall's). So each one gets:
//   1. a DELAY:  (path via the wall - direct path) / speed of sound
//   2. a GAIN:   wall reflection / path length (1/r, like the direct sound)
//   3. an HRIR pair for ITS direction (its own two Convolvers, same HRIR set as the direct sound)
// and all of them are added on top of the direct sound.
//
// The delay line is ONE ring buffer with the dry source; every path reads it at its own
// delay. Delay and gain glide (50 ms), so moving the source doesn't click. (A gliding delay
// changes the pitch a tiny bit while you move: that's the Doppler effect, also real.)
class EarlyReflections
{
public:
    static constexpr int numPaths = 6;       // right, left, front, back wall, floor, ceiling
    static constexpr int firstVerticalPath = 4;

    struct Path
    {
        int direction;          // HRIR index: degrees 0..359 (walls), sphere index (floor, ceiling)
        float delaySamples;     // relative to the direct sound
        float gain;             // linear, 0 = off
    };

    void prepare (double sampleRate, int maxBlockSize, float maxDelaySeconds = 0.3f);

    // Same HRIRs as the direct sound (copied into each path's convolvers). Floor and ceiling
    // get the whole-sphere table if there is one (else the same as the walls: ear height).
    void setImpulseResponses (const std::vector<std::vector<float>>& left, const std::vector<std::vector<float>>& right,
                              const std::vector<std::vector<float>>& sphereLeft = {},
                              const std::vector<std::vector<float>>& sphereRight = {});
    // The same with banks that are shared with the direct sound (no copies: saves memory).
    using Bank = std::shared_ptr<ImpulseResponseBank>;
    void setBanks (const Bank& left, const Bank& right, const Bank& sphereLeft, const Bank& sphereRight);
    void clearImpulseResponses();

    // Adds the reflections of 'input' (the dry mono source) to outLeft and outRight.
    void process (const float* input, float* outLeft, float* outRight, int numSamples,
                  const std::array<Path, numPaths>& paths);

private:
    void processChunk (const float* input, float* outLeft, float* outRight, int numSamples,
                       const std::array<Path, numPaths>& paths);

    std::array<Convolver, numPaths> left, right;

    std::vector<float> delayLine;        // ring buffer with the dry source
    int writePosition = 0;
    float maxDelay = 0.0f;               // samples

    std::array<juce::SmoothedValue<float>, numPaths> delay, gain;
    bool firstBlock = true;              // jump straight to the first values (no glide from 0)

    int maxBlock = 512;
    std::vector<float> delayed, wetLeft, wetRight;   // scratch, maxBlock each
};
