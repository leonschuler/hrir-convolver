#pragma once

#include <juce_core/juce_core.h>
#include <cmath>
#include <vector>

// Reads an HRIR dataset in the SOFA format (Task 3a), using the libmysofa library.
// GUI thread only: reading and resampling files is far too slow for the audio thread.
//
// SOFA files store many measured directions, each with one IR per ear.
// We turn that into a simple table with exactly 360 entries: one HRIR pair for every
// whole degree of azimuth at ear height (0 deg = front, 90 = left, 180 = back, 270 = right,
// the SOFA convention). For each degree we take the NEAREST measured direction.
//   - HRIR_CIRC360 (measured every 1 deg at ear height): an exact match for every degree.
//   - HRIR_L2702 (whole sphere): the nearest of its 2702 points, about 2 deg off at most.
//
// Room step 3b: floor and ceiling reflections come from below and above. If the file covers
// more than ear height (L2702 does, CIRC360 doesn't), we also build a second, coarser table
// over the whole sphere: every 5 deg of azimuth x every 10 deg of elevation (-90 .. +90).
namespace SofaLoader
{
    constexpr int azimuthStep = 5, elevationStep = 10;
    constexpr int numAzimuths = 360 / azimuthStep;             // 72
    constexpr int numElevations = 180 / elevationStep + 1;     // 19: -90, -80, ..., +90

    // Which entry of the sphere table is closest to a direction (degrees).
    inline int sphereIndex (float azimuthDegrees, float elevationDegrees)
    {
        const int az = ((int) std::lround (azimuthDegrees / azimuthStep) % numAzimuths + numAzimuths) % numAzimuths;
        const int el = juce::jlimit (0, numElevations - 1, (int) std::lround ((elevationDegrees + 90.0f) / elevationStep));
        return el * numAzimuths + az;
    }

    struct Result
    {
        std::vector<std::vector<float>> left, right;  // [degree 0..359][sample]
        std::vector<std::vector<float>> sphereLeft, sphereRight;  // [sphereIndex][sample], empty if no elevations
        int numMeasuredDirections = 0;                // how many directions the file contains
        juce::String error;                           // empty if everything went fine
    };

    Result load (const juce::File& file, double targetSampleRate);

    // The same from a SOFA file that is already in memory (the set built into the plugin).
    Result loadFromMemory (const void* data, size_t size, const juce::String& name, double targetSampleRate);
}
