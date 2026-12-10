#pragma once

#include <cmath>
#include <vector>

// Room, step 2b: the physics that sets how loud the reverb is.
// Everything in SI units: metres, cubic metres, seconds.
//
// Sabine:             RT60 = 0.161 * V / A       (A = equivalent absorption area in m^2;
//                                                  0.161 s/m = 24 ln(10) / 343 m/s)
// Critical distance:  r_c  = sqrt (A / (16 pi))   (omnidirectional source)
//                          = 0.057 * sqrt (V / RT60)
// At r_c the direct sound and the reverb carry the same energy. Closer, the direct
// sound dominates; further away, the reverb does, so the total level hardly changes.
namespace RoomAcoustics
{
    inline float criticalDistance (float volume, float rt60)
    {
        const float absorptionArea = 0.161f * volume / rt60;                       // Sabine, solved for A
        return std::sqrt (absorptionArea / (16.0f * 3.14159265f));
    }

    // Average energy (sum of squares) of a set of impulse responses. For an HRIR set this is
    // the "diffuse-field" average: how much the head amplifies sound from all directions
    // together. The reverb comes from all directions, so it is scaled against this value.
    inline float averageEnergy (const std::vector<std::vector<float>>& irs)
    {
        if (irs.empty())
            return 1.0f;

        double sum = 0.0;
        for (const auto& ir : irs)
            for (float x : ir)
                sum += (double) x * x;

        return (float) (sum / (double) irs.size());
    }
}
