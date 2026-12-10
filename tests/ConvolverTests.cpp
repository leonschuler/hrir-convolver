// Checks our FFT/Overlap-Add Convolver against slow but obviously correct direct convolution.
// Build & run:  cmake --build build --target ConvolverTests && ctest --test-dir build --output-on-failure

#include "../Source/Convolver.h"
#include "../Source/SofaLoader.h"
#include "../Source/PartitionedConvolver.h"
#include "../Source/ReverbTail.h"
#include "../Source/RoomAcoustics.h"
#include "../Source/EarlyReflections.h"
#if HRIR_HAS_BUILTIN_SET
 #include <HrirBuiltinData.h>
#endif
#include <cstdio>
#include <random>

namespace
{
    // Textbook convolution: y[n] = sum over k of x[k] * h[n - k]
    std::vector<float> directConvolution (const std::vector<float>& x, const std::vector<float>& h)
    {
        std::vector<float> y (x.size(), 0.0f);   // we only compare the first x.size() samples
        for (size_t n = 0; n < x.size(); ++n)
            for (size_t k = 0; k < h.size() && k <= n; ++k)
                y[n] += h[k] * x[n - k];
        return y;
    }

    std::vector<float> randomSignal (size_t length, std::mt19937& rng)
    {
        std::uniform_real_distribution<float> dist (-1.0f, 1.0f);
        std::vector<float> v (length);
        for (auto& s : v) s = dist (rng);
        return v;
    }

    // Runs 'input' through the Convolver in blocks. blockSize 0 = random block sizes (like a real host).
    std::vector<float> runConvolver (Convolver& conv, const std::vector<float>& input,
                                     int maxBlock, int blockSize, std::mt19937& rng)
    {
        std::vector<float> output (input.size());
        std::uniform_int_distribution<int> randomBlock (1, maxBlock);
        size_t pos = 0;
        while (pos < input.size())
        {
            const int n = (int) std::min<size_t> ((size_t) (blockSize > 0 ? blockSize : randomBlock (rng)),
                                                   input.size() - pos);
            conv.process (input.data() + pos, output.data() + pos, n);
            pos += (size_t) n;
        }
        return output;
    }

    float maxError (const std::vector<float>& a, const std::vector<float>& b)
    {
        float err = 0.0f;
        for (size_t i = 0; i < a.size(); ++i)
            err = std::max (err, std::abs (a[i] - b[i]));
        return err;
    }
}

int main (int argc, char** argv)
{
    std::mt19937 rng (42);
    int failures = 0;

    struct Case { int irLength; int maxBlock; int blockSize; const char* what; };
    const Case cases[] = {
        { 1,     512, 512, "IR of 1 sample (identity)" },
        { 100,   512, 512, "IR shorter than the block" },
        { 512,   512, 512, "IR as long as the block" },
        { 2000,  256, 256, "IR longer than the block (tail spans several blocks)" },
        { 30000, 512, 512, "long IR (0.6 s at 48 kHz)" },
        { 2000,  512, 0,   "random block sizes, like a real host" },
        { 100,   64,  64,  "tiny blocks" },
    };

    for (const auto& c : cases)
    {
        const auto ir    = randomSignal ((size_t) c.irLength, rng);
        const auto input = randomSignal (20000, rng);

        Convolver conv;
        conv.prepare (c.maxBlock);
        conv.setImpulseResponse (ir.data(), (int) ir.size());

        const auto expected = directConvolution (input, ir);
        const auto actual   = runConvolver (conv, input, c.maxBlock, c.blockSize, rng);

        // Allow for float rounding, relative to the signal's size (a sum of up to irLength products).
        const float tolerance = 1e-5f * std::sqrt ((float) c.irLength) * 10.0f;
        const float err = maxError (expected, actual);
        const bool ok = err <= tolerance;
        failures += ok ? 0 : 1;
        std::printf ("%s  %-55s max error %.2e (limit %.1e)\n", ok ? "PASS" : "FAIL", c.what, err, tolerance);
    }

    // Without an IR the Convolver must pass the audio through unchanged.
    {
        Convolver conv;
        conv.prepare (512);
        const auto input  = randomSignal (5000, rng);
        const auto output = runConvolver (conv, input, 512, 512, rng);
        const bool ok = maxError (input, output) == 0.0f;
        failures += ok ? 0 : 1;
        std::printf ("%s  %-55s\n", ok ? "PASS" : "FAIL", "no IR loaded = passthrough");
    }

    // Task 3c/3d: switching between IRs of a bank while running, with a crossfade.
    // The ideal result is two filters that have BOTH been running all along, blended:
    //   y = (1 - fadeIn) * (x * h_old) + fadeIn * (x * h_new)   during the switching block,
    //   y = x * h_current                                        in every other block.
    // The warm-up makes this exact while the IR is not longer than a block.
    {
        const int block = 256;
        const auto ir0 = randomSignal (200, rng), ir1 = randomSignal (200, rng);
        const auto input = randomSignal (20 * block, rng);
        const auto full0 = directConvolution (input, ir0), full1 = directConvolution (input, ir1);

        Convolver conv;
        conv.prepare (block);
        conv.setImpulseResponses ({ ir0, ir1 });

        std::vector<float> actual (input.size()), expected (input.size());
        int previous = 0;
        for (size_t start = 0; start < input.size(); start += block)
        {
            const int index = (start / block) % 3 == 0 ? 0 : 1;      // switch every few blocks
            conv.process (input.data() + start, actual.data() + start, block, index);

            for (int i = 0; i < block; ++i)
            {
                const float fadeIn = index == previous ? 1.0f
                                   : 0.5f - 0.5f * std::cos (3.14159265f * ((float) i + 0.5f) / (float) block);
                const auto& oldFull = previous == 0 ? full0 : full1;
                const auto& newFull = index == 0 ? full0 : full1;
                expected[start + (size_t) i] = (1.0f - fadeIn) * oldFull[start + (size_t) i]
                                             + fadeIn * newFull[start + (size_t) i];
            }
            previous = index;
        }
        const float err = maxError (expected, actual);
        const bool ok = err <= 1e-3f;
        failures += ok ? 0 : 1;
        std::printf ("%s  %-55s max error %.2e\n", ok ? "PASS" : "FAIL", "crossfade when switching IRs (vs. ideal blend)", err);
    }

    // Task 2d: partitioned convolution for long IRs (the reverb tail).
    // Must equal direct convolution, delayed by exactly B samples (its latency),
    // for any host block size.
    for (const int blockSize : { 512, 100, 0 })
    {
        const int B = PartitionedConvolver::partitionSize;
        const auto irL = randomSignal (20000, rng), irR = randomSignal (7000, rng);
        const auto input = randomSignal (30000, rng);
        auto fullL = directConvolution (input, irL), fullR = directConvolution (input, irR);

        PartitionedConvolver conv;
        conv.setImpulseResponses (irL, irR);

        std::vector<float> outL (input.size()), outR (input.size());
        std::uniform_int_distribution<int> randomBlock (1, 1024);
        for (size_t pos = 0; pos < input.size();)
        {
            const int n = (int) std::min<size_t> ((size_t) (blockSize > 0 ? blockSize : randomBlock (rng)), input.size() - pos);
            conv.process (input.data() + pos, outL.data() + pos, outR.data() + pos, n);
            pos += (size_t) n;
        }

        float err = 0.0f;
        for (size_t i = (size_t) B; i < input.size(); ++i)
            err = std::max ({ err, std::abs (outL[i] - fullL[i - (size_t) B]), std::abs (outR[i] - fullR[i - (size_t) B]) });
        for (size_t i = 0; i < (size_t) B; ++i)                    // the first B samples: silence
            err = std::max ({ err, std::abs (outL[i]), std::abs (outR[i]) });

        const float tolerance = 1e-5f * std::sqrt (20000.0f) * 10.0f;
        const bool ok = err <= tolerance;
        failures += ok ? 0 : 1;
        char what[80];
        std::snprintf (what, sizeof (what), "partitioned convolution, %s blocks", blockSize == 512 ? "512-sample" : blockSize == 100 ? "100-sample" : "random");
        std::printf ("%s  %-55s max error %.2e (limit %.1e)\n", ok ? "PASS" : "FAIL", what, err, tolerance);
    }

    // Room step 1: the reverb tail. Both ears must have energy 1 and be DIFFERENT
    // (decorrelated), otherwise the reverb would sit inside the head.
    {
        const auto tail = ReverbTail::make (48000.0, 1.0f, PartitionedConvolver::partitionSize);
        double eL = 0, eR = 0, cross = 0;
        for (size_t i = 0; i < tail.left.size(); ++i)
        {
            eL += tail.left[i] * tail.left[i];
            eR += tail.right[i] * tail.right[i];
            cross += tail.left[i] * tail.right[i];
        }
        const double correlation = cross / std::sqrt (eL * eR);
        const bool ok = std::abs (eL - 1.0) < 1e-3 && std::abs (eR - 1.0) < 1e-3 && std::abs (correlation) < 0.1;
        failures += ok ? 0 : 1;
        std::printf ("%s  %-55s energy L %.3f, R %.3f, correlation %+.3f\n", ok ? "PASS" : "FAIL",
                     "reverb tail: unit energy, ears decorrelated", eL, eR, correlation);
    }

    // Room step 2b: critical distance. 144 m^3 with RT60 0.5 s: A = 0.161 * 144 / 0.5 = 46.4 m^2,
    // r_c = sqrt (46.4 / 16 pi) = 0.96 m. A concert hall (15000 m^3, 2 s) is ~4.9 m.
    {
        const float studio = RoomAcoustics::criticalDistance (144.0f, 0.5f);
        const float hall   = RoomAcoustics::criticalDistance (15000.0f, 2.0f);
        const bool ok = std::abs (studio - 0.961f) < 0.01f && std::abs (hall - 4.90f) < 0.05f;
        if (! ok) ++failures;
        std::printf ("%s  %-55s room %.3f m, hall %.2f m\n", ok ? "PASS" : "FAIL",
                     "critical distance (Sabine)", studio, hall);
    }

    // Shared spectra: two convolvers with the SAME bank use one copy of the spectra and give
    // exactly the same result as a convolver with its own copy.
    {
        std::mt19937 random (7);
        std::uniform_real_distribution<float> noise (-1.0f, 1.0f);
        std::vector<std::vector<float>> irs (8, std::vector<float> (100));
        for (auto& ir : irs) for (auto& x : ir) x = noise (random);

        auto shared = std::make_shared<ImpulseResponseBank> (irs);
        Convolver a, b, own;
        for (auto* c : { &a, &b, &own }) c->prepare (256);
        a.setBank (shared);
        b.setBank (shared);
        own.setImpulseResponses (irs);

        std::vector<float> input (256), outA (256), outB (256), outOwn (256);
        bool same = true;
        for (int block = 0; block < 20; ++block)
        {
            for (auto& x : input) x = noise (random);
            a.process (input.data(), outA.data(), 256, block % 8);
            b.process (input.data(), outB.data(), 256, (block + 3) % 8);
            own.process (input.data(), outOwn.data(), 256, block % 8);
            same = same && outA == outOwn;
        }
        const bool onlyOnce = shared->spectraFor (256) == shared->spectraFor (256);   // same pointer
        const bool ok = same && onlyOnce;
        if (! ok) ++failures;
        std::printf ("%s  %-55s\n", ok ? "PASS" : "FAIL", "shared spectra: one copy, same output");
    }

    // Room step 3a: image sources. Source at x = 1 (right), y = 2 (front) in an 8 x 6 m room.
    // Front wall (y = 3): image at (1, 4), distance sqrt(17) = 4.12 m, direction 346 deg
    // (a bit right of front). Right wall (x = 4): image at (7, 2), 7.28 m, 286 deg.
    // Back wall (y = -3): image at (1, -8), path hits the wall at x = 1/8 * 3 = 0.375.
    // Wall gain: A = 46.4 m^2, S = 180 m^2, alpha = 0.258, sqrt(1 - alpha) = 0.862.
    {
        const auto images = RoomAcoustics::imageSources (1.0f, 2.0f, 8.0f, 6.0f, 3.0f, 1.6f);
        const auto& right = images[0];
        const auto& front = images[2];
        const auto& back  = images[3];
        const float wall = RoomAcoustics::wallReflectionGain (8.0f, 6.0f, 3.0f, 0.5f);
        const bool ok = std::abs (front.distance - 4.123f) < 0.01f && std::abs (front.azimuth - 345.96f) < 0.1f
                     && std::abs (right.distance - 7.280f) < 0.01f && std::abs (right.azimuth - 285.95f) < 0.1f
                     && std::abs (back.hits[0].x - 0.375f) < 0.001f && std::abs (back.hits[0].y + 3.0f) < 0.001f
                     && std::abs (wall - 0.862f) < 0.002f;
        if (! ok) ++failures;
        std::printf ("%s  %-55s front %.2f m %.1f deg, right %.2f m %.1f deg, wall %.3f\n", ok ? "PASS" : "FAIL",
                     "image sources (first order, 4 walls)", front.distance, front.azimuth,
                     right.distance, right.azimuth, wall);
    }

    // Room step 3b: floor and ceiling. Same source, 3 m high room, ears at 1.6 m.
    // Floor image at z = -1.6: 3.2 m below the ears, sqrt(5) = 2.24 m away horizontally,
    // so the path is sqrt(5 + 3.2^2) = 3.90 m long and comes from atan(3.2 / 2.24) = 55 deg below.
    // Ceiling image at z = 4.4: 2.8 m above, path sqrt(5 + 2.8^2) = 3.58 m, 51.4 deg above. Both hit halfway.
    {
        const auto images = RoomAcoustics::imageSources (1.0f, 2.0f, 8.0f, 6.0f, 3.0f, 1.6f);
        const auto& floor   = images[4];
        const auto& ceiling = images[5];
        const bool ok = std::abs (floor.distance - 3.904f) < 0.01f && std::abs (floor.elevation + 55.06f) < 0.1f
                     && std::abs (ceiling.distance - 3.583f) < 0.01f && std::abs (ceiling.elevation - 51.38f) < 0.1f
                     && std::abs (floor.hits[0].z) < 1e-5f && std::abs (ceiling.hits[0].z - 3.0f) < 1e-5f
                     && std::abs (floor.hits[0].x - 0.5f) < 1e-5f && std::abs (floor.azimuth - 333.43f) < 0.1f;   // same as the source
        if (! ok) ++failures;
        std::printf ("%s  %-55s floor %.2f m %+.1f deg, ceiling %.2f m %+.1f deg\n", ok ? "PASS" : "FAIL",
                     "image sources: floor and ceiling", floor.distance, floor.elevation,
                     ceiling.distance, ceiling.elevation);
    }

    // Room step 3c: second order, same room and source.
    // Front wall, then right wall (corner): image at (8-1, 6-2) = (7, 4), path sqrt(65) = 8.06 m.
    //   The path hits the front wall at (2.75, 3) first, then the right wall at (4, 2.29).
    // Twice across (left, then right wall): image at (2*8 + 1, 2) = (17, 2), path 17.12 m,
    //   first hit on the LEFT wall (x = -4) at y = 2 * 12/17 = 1.41.
    // Ceiling + floor: image at z = 2*3 + 1.6 = 7.6, 6 m above the ears: sqrt(5 + 36) = 6.40 m, 69.6 deg up.
    {
        const auto images = RoomAcoustics::imageSources (1.0f, 2.0f, 8.0f, 6.0f, 3.0f, 1.6f);
        const auto& corner = images[10];      // mirror counts (1, 1, 0)
        const auto& across = images[6];       // (2, 0, 0)
        const auto& upDown = images[14];      // (0, 0, 2)
        const auto near = [] (float a, float b) { return std::abs (a - b) < 0.01f; };
        const bool ok = corner.order == 2 && across.order == 2 && upDown.order == 2 && images[5].order == 1
                     && near (corner.distance, 8.062f) && near (corner.hits[0].x, 2.75f) && near (corner.hits[0].y, 3.0f)
                     && near (corner.hits[1].x, 4.0f) && near (corner.hits[1].y, 2.286f)
                     && near (across.distance, 17.117f) && near (across.hits[0].x, -4.0f) && near (across.hits[0].y, 1.412f)
                     && near (upDown.distance, 6.403f) && std::abs (upDown.elevation - 69.56f) < 0.1f
                     && ! RoomAcoustics::isVertical (13) && RoomAcoustics::isVertical (14);
        if (! ok) ++failures;
        std::printf ("%s  %-55s corner %.2f m, across %.2f m, up %.2f m %+.1f deg\n", ok ? "PASS" : "FAIL",
                     "image sources: second order", corner.distance, across.distance, upDown.distance, upDown.elevation);
    }

    // Room step 3a: the early reflection engine without HRIRs (passthrough). An impulse in
    // must come out once per path, at that path's delay, with that path's gain.
    {
        EarlyReflections er;
        er.prepare (48000.0, 256);
        const std::array<EarlyReflections::Path, EarlyReflections::numPaths> paths {
            { { 0, 100.0f, 0.5f }, { 0, 333.0f, 0.25f }, { 0, 700.0f, 0.125f }, { 0, 50.0f, 0.0f },
              { 0, 900.0f, 0.0625f }, { 0, 20.0f, 0.0f } } };
        std::vector<float> input (1024, 0.0f), outL (1024, 0.0f), outR (1024, 0.0f);
        input[0] = 1.0f;
        for (int start = 0; start < 1024; start += 256)
            er.process (input.data() + start, outL.data() + start, outR.data() + start, 256, paths);

        float rest = 0.0f;
        for (size_t i = 0; i < outL.size(); ++i)
            if (i != 100 && i != 333 && i != 700 && i != 900)
                rest = std::max (rest, std::abs (outL[i]));
        const bool ok = std::abs (outL[100] - 0.5f) < 1e-6f && std::abs (outL[333] - 0.25f) < 1e-6f
                     && std::abs (outL[700] - 0.125f) < 1e-6f && std::abs (outL[900] - 0.0625f) < 1e-6f
                     && rest < 1e-6f && outR == outL;
        if (! ok) ++failures;
        std::printf ("%s  %-55s %.3f %.3f %.3f, rest %.1g\n", ok ? "PASS" : "FAIL",
                     "early reflections: delays and gains", outL[100], outL[333], outL[700], rest);
    }

    // Task 3a: the KU100 SOFA file, if it was downloaded (tools/download_hrirs.sh).
    // Checks the angle convention: at 90 deg (left) the LEFT ear must be clearly louder.
    const auto sofaFile = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File();
    if (sofaFile.existsAsFile())
    {
        const auto set = SofaLoader::load (sofaFile, 48000.0);
        auto energy = [] (const std::vector<float>& ir) { float e = 0; for (float v : ir) e += v * v; return e; };
        const bool loaded = set.error.isEmpty() && set.left.size() == 360;
        const float ildAt90  = loaded ? 10.0f * std::log10 (energy (set.left[90])  / energy (set.right[90]))  : 0.0f;
        const float ildAt270 = loaded ? 10.0f * std::log10 (energy (set.left[270]) / energy (set.right[270])) : 0.0f;
        const bool ok = loaded && ildAt90 > 6.0f && ildAt270 < -6.0f && set.sphereLeft.empty();   // CIRC360: no elevations
        failures += ok ? 0 : 1;
        std::printf ("%s  %-55s ILD at 90 deg %+.1f dB, at 270 deg %+.1f dB %s\n", ok ? "PASS" : "FAIL",
                     "SOFA set: 90 deg = left ear louder", ildAt90, ildAt270, set.error.toRawUTF8());
    }
    else
        std::printf ("SKIP  SOFA test (run tools/download_hrirs.sh first)\n");

    // Room step 3b: the whole-sphere set gives the extra table with elevations.
    // Sound from straight above reaches both ears about equally; from the left, the left ear is louder.
    const auto sphereFile = sofaFile.getSiblingFile ("HRIR_L2702.sofa");
    if (sphereFile.existsAsFile())
    {
        const auto set = SofaLoader::load (sphereFile, 48000.0);
        auto energy = [] (const std::vector<float>& ir) { float e = 0; for (float v : ir) e += v * v; return e; };
        const bool loaded = set.error.isEmpty()
                         && set.sphereLeft.size() == (size_t) (SofaLoader::numAzimuths * SofaLoader::numElevations);
        const auto up   = (size_t) SofaLoader::sphereIndex (0.0f, 90.0f);
        const auto left = (size_t) SofaLoader::sphereIndex (90.0f, 0.0f);
        const float ildUp   = loaded ? 10.0f * std::log10 (energy (set.sphereLeft[up])   / energy (set.sphereRight[up]))   : 99.0f;
        const float ildLeft = loaded ? 10.0f * std::log10 (energy (set.sphereLeft[left]) / energy (set.sphereRight[left])) : 0.0f;
        const bool ok = loaded && std::abs (ildUp) < 2.0f && ildLeft > 6.0f;
        failures += ok ? 0 : 1;
        std::printf ("%s  %-55s ILD up %+.1f dB, left %+.1f dB %s\n", ok ? "PASS" : "FAIL",
                     "SOFA sphere table (L2702)", ildUp, ildLeft, set.error.toRawUTF8());
    }

   #if HRIR_HAS_BUILTIN_SET
    // The set built into the plugin is read from memory: it must give exactly the same HRIRs.
    if (sphereFile.existsAsFile())
    {
        const auto fromFile   = SofaLoader::load (sphereFile, 48000.0);
        const auto fromMemory = SofaLoader::loadFromMemory (BinaryData::HRIR_L2702_sofa,
                                                            (size_t) BinaryData::HRIR_L2702_sofaSize, "built in", 48000.0);
        const bool ok = fromMemory.error.isEmpty() && fromMemory.left == fromFile.left
                     && fromMemory.sphereRight == fromFile.sphereRight;
        failures += ok ? 0 : 1;
        std::printf ("%s  %-55s %s\n", ok ? "PASS" : "FAIL", "built-in HRIR set (from memory) = file",
                     fromMemory.error.toRawUTF8());
    }
   #endif

    std::printf ("\n%s\n", failures == 0 ? "All tests passed." : "Some tests FAILED.");
    return failures == 0 ? 0 : 1;
}
