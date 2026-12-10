#pragma once

#include <algorithm>
#include <array>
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

    // ===== Room step 3a: early reflections (image source method) =====================
    //
    // A flat wall reflects like a mirror. The reflected sound reaches us as if it came from
    // the source's MIRROR IMAGE behind the wall: same distance as the path via the wall,
    // and from the direction of the point where the path hits the wall.
    // Listener's ears at (0, 0, ear), x to the right, y to the front, z up (all in metres).
    // The walls are at x = +-W/2 and y = +-L/2, the floor at z = 0, the ceiling at z = H.
    // The source is at ear height too (z = ear).
    struct ImageSource
    {
        float x, y, z;              // where the mirror image is
        float distance;             // = length of the path source -> wall -> listener
        float azimuth;              // degrees, 0 = front, 90 = left (like the direction parameter)
        float elevation;            // degrees, 0 = ear height, +90 = straight up, -90 = straight down
        float wallX, wallY, wallZ;  // where the path hits the wall (for drawing it)
    };

    // How high the ears are: a standing/sitting person, but never above a low ceiling.
    inline float earHeight (float roomHeight)  { return std::min (1.6f, roomHeight - 0.3f); }

    // The 6 first-order images: right, left, front, back wall (step 3a), floor, ceiling (3b).
    inline std::array<ImageSource, 6> firstOrderImages (float x, float y, float width, float length,
                                                        float height, float ear)
    {
        const float hw = width / 2.0f, hl = length / 2.0f;
        const float images[6][3] = { {  2 * hw - x, y, ear }, { -2 * hw - x, y, ear },   // mirror in x = +-W/2
                                     { x,  2 * hl - y, ear }, { x, -2 * hl - y, ear },   // mirror in y = +-L/2
                                     { x, y, -ear },          { x, y, 2 * height - ear } };  // floor, ceiling
        const float planes[6] = { hw, -hw, hl, -hl, 0.0f, height };   // where each wall is
        const float toDegrees = 180.0f / 3.14159265f;

        std::array<ImageSource, 6> result {};
        for (size_t i = 0; i < 6; ++i)
        {
            const float ix = images[i][0], iy = images[i][1], iz = images[i][2];
            const float up = iz - ear;                          // height of the image above the ears
            const float horizontal = std::hypot (ix, iy);

            float azimuth = std::atan2 (-ix, iy) * toDegrees;
            if (azimuth < 0.0f)
                azimuth += 360.0f;

            // The straight line ears -> image crosses the wall exactly at the reflection point:
            // the fraction s of the way to the image where it reaches the wall's plane.
            const float s = i < 2 ? planes[i] / ix
                          : i < 4 ? planes[i] / iy
                                  : (planes[i] - ear) / up;     // floor and ceiling: s = 0.5
            result[i] = { ix, iy, iz, std::hypot (horizontal, up), azimuth, std::atan2 (up, horizontal) * toDegrees,
                          s * ix, s * iy, ear + s * up };
        }
        return result;
    }

    // How much of the sound pressure a wall reflects. Sabine's A is the room's absorption
    // area; spread over the whole surface S it gives the average absorption alpha = A / S
    // (0 = hard mirror, 1 = open window). The energy reflected is 1 - alpha, the pressure
    // sqrt (1 - alpha). So the reflections get weaker when you turn the reverb time down.
    inline float wallReflectionGain (float width, float length, float height, float rt60)
    {
        const float volume  = width * length * height;
        const float surface = 2.0f * (width * length + width * height + length * height);
        const float alpha   = std::min (0.99f, 0.161f * volume / rt60 / surface);
        return std::sqrt (1.0f - alpha);
    }
}
