#pragma once

#include <vector>

// Builds a synthetic late-reverb tail: one IR per ear (Room, step 1).
// GUI/message thread only (it allocates and fills big buffers).
//
// What a real room's late reverb looks like, and how we fake each part:
//   - It sounds like NOISE that dies away       -> random noise * exponential decay
//   - It decays by 60 dB in RT60 seconds         -> envelope exp(-6.91 * t / RT60)
//   - Highs die faster than lows (air, walls)    -> split into low/high band, highs use RT60/2
//   - It comes from EVERYWHERE (diffuse)         -> INDEPENDENT noise for each ear.
//     If both ears got the same tail, it would sound "inside the head" again;
//     different (decorrelated) tails are what puts the room around you.
//   - It starts a little after the direct sound  -> pre-delay + soft fade-in
//     (the gap will be filled by the early reflections later).
//
// Each ear's IR is scaled to an energy of 1, the same as a single impulse, so the
// reverb level parameter directly means "tail energy relative to the source".
namespace ReverbTail
{
    struct Result { std::vector<float> left, right; };

    // latencySamples: removed from the start (the PartitionedConvolver adds it back as delay).
    Result make (double sampleRate, float rt60Seconds, int latencySamples);
}
