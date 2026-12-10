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
    struct Point { float x, y, z; };

    struct ImageSource
    {
        float x, y, z;              // where the mirror image is
        float distance;             // = length of the path source -> wall(s) -> listener
        float azimuth;              // degrees, 0 = front, 90 = left (like the direction parameter)
        float elevation;            // degrees, 0 = ear height, +90 = straight up, -90 = straight down
        int order;                  // number of reflections: 1 or 2
        std::array<Point, 2> hits;  // where the path hits the walls, from the source on (for drawing)
    };

    // How high the ears are: a standing/sitting person, but never above a low ceiling.
    inline float earHeight (float roomHeight)  { return std::min (1.6f, roomHeight - 0.3f); }

    // Room step 3c: all images up to the 2nd order, in this order:
    //    0..5   1st order: right, left, front, back wall (3a), floor, ceiling (3b)
    //    6..13  2nd order, horizontal: twice across the room (4), via two walls at a corner (4)
    //   14..23  2nd order with floor or ceiling (10): these come from above or below
    // Each image is given by how often it is mirrored along each axis: n = -2..2
    // (n > 0: towards +x / +y / up, |n| = how many walls on that axis).
    inline constexpr int numFirstOrder = 6, numImages = 24;
    inline constexpr int mirrorCounts[numImages][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, -1 }, { 0, 0, 1 },
        { 2, 0, 0 }, { -2, 0, 0 }, { 0, 2, 0 }, { 0, -2, 0 }, { 1, 1, 0 }, { 1, -1, 0 }, { -1, 1, 0 }, { -1, -1, 0 },
        { 0, 0, 2 }, { 0, 0, -2 }, { 1, 0, 1 }, { 1, 0, -1 }, { -1, 0, 1 }, { -1, 0, -1 },
        { 0, 1, 1 }, { 0, 1, -1 }, { 0, -1, 1 }, { 0, -1, -1 } };

    // Uses the floor or ceiling: the direction has an elevation (needs the whole-sphere HRIRs).
    inline constexpr bool isVertical (int image)  { return mirrorCounts[image][2] != 0; }

    // Mirroring n times along one axis, with the room from -size/2 to +size/2 on it:
    //   n = 1: size - c,   n = -1: -size - c,   n = 2: 2 size + c,   n = -2: -2 size + c
    // = n * size + (-1)^n * c  (every reflection flips the sign once).
    inline float mirror (float c, int n, float size)  { return (float) n * size + (n % 2 == 0 ? c : -c); }

    // The reverse: fold a point of the "mirrored rooms" back into the real room
    // (like folding a paper strip at every wall).
    inline float fold (float c, float size)
    {
        const float period = 2.0f * size;
        float u = std::fmod (c + size / 2.0f, period);
        if (u < 0.0f)  u += period;
        if (u > size)  u = period - u;
        return u - size / 2.0f;
    }

    inline std::array<ImageSource, numImages> imageSources (float x, float y, float width, float length,
                                                            float height, float ear)
    {
        const float toDegrees = 180.0f / 3.14159265f;
        const float size[3] = { width, length, height };
        // z is counted from the room's middle height, so all three axes work the same way.
        const float source[3]   = { x, y, ear - height / 2.0f };
        const float listener[3] = { 0.0f, 0.0f, ear - height / 2.0f };

        std::array<ImageSource, numImages> result {};
        for (int i = 0; i < numImages; ++i)
        {
            float image[3];
            for (int a = 0; a < 3; ++a)
                image[a] = mirror (source[a], mirrorCounts[i][a], size[a]);

            // The straight line ears -> image crosses a (mirrored) wall once per reflection.
            // A wall of axis a sits at c = +-size/2, +-3 size/2, ...; t = fraction of the way.
            float crossings[2] = { 0.0f, 0.0f };
            int numCrossings = 0;
            for (int a = 0; a < 3; ++a)
            {
                const int n = mirrorCounts[i][a];
                for (int k = 0; k < std::abs (n); ++k)
                {
                    const float wall = (n > 0 ? 1.0f : -1.0f) * size[a] * ((float) k + 0.5f);
                    crossings[numCrossings++] = (wall - listener[a]) / (image[a] - listener[a]);
                }
            }
            if (numCrossings == 2 && crossings[0] < crossings[1])
                std::swap (crossings[0], crossings[1]);       // the sound starts at the image end

            ImageSource& r = result[(size_t) i];
            for (int h = 0; h < numCrossings; ++h)
            {
                float point[3];
                for (int a = 0; a < 3; ++a)
                    point[a] = fold (listener[a] + crossings[h] * (image[a] - listener[a]), size[a]);
                r.hits[(size_t) h] = { point[0], point[1], point[2] + height / 2.0f };
            }

            const float dx = image[0], dy = image[1], up = image[2] - listener[2];
            const float horizontal = std::hypot (dx, dy);
            float azimuth = std::atan2 (-dx, dy) * toDegrees;
            if (azimuth < 0.0f)
                azimuth += 360.0f;

            r.x = dx;  r.y = dy;  r.z = image[2] + height / 2.0f;
            r.distance  = std::hypot (horizontal, up);
            r.azimuth   = azimuth;
            r.elevation = std::atan2 (up, horizontal) * toDegrees;
            r.order     = numCrossings;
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
