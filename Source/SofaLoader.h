#pragma once

#include <juce_core/juce_core.h>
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
namespace SofaLoader
{
    struct Result
    {
        std::vector<std::vector<float>> left, right;  // [degree 0..359][sample]
        int numMeasuredDirections = 0;                // how many directions the file contains
        juce::String error;                           // empty if everything went fine
    };

    Result load (const juce::File& file, double targetSampleRate);
}
