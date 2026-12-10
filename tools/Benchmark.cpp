// How much CPU does the audio part take? Runs the same DSP blocks as processBlock on
// 10 s of noise (48 kHz, blocks of 512) and prints the time per part, as a percentage of
// real time on ONE core (100 % = that core would be busy all the time).
// Build & run:  cmake --build build-release --target Benchmark && build-release/Benchmark_artefacts/Release/Benchmark

#include "../Source/Convolver.h"
#include "../Source/EarlyReflections.h"
#include "../Source/PartitionedConvolver.h"
#include "../Source/ReverbTail.h"
#include "../Source/SofaLoader.h"
#include <HrirBuiltinData.h>
#include <chrono>
#include <cstdio>
#include <random>

int main()
{
    constexpr double sampleRate = 48000.0;
    constexpr int block = 512, seconds = 10, numBlocks = (int) (seconds * sampleRate) / block;

    auto set = SofaLoader::loadFromMemory (BinaryData::HRIR_L2702_sofa, (size_t) BinaryData::HRIR_L2702_sofaSize,
                                           "built in", sampleRate);
    std::printf ("HRIR length %d samples, block %d, %d s of audio\n", (int) set.left[0].size(), block, seconds);

    // Memory of the shared spectra (one bank per ear and table, like the plugin).
    {
        const auto horizontal = std::make_shared<ImpulseResponseBank> (set.left)->spectraFor (block);
        const auto sphere     = std::make_shared<ImpulseResponseBank> (set.sphereLeft)->spectraFor (block);
        const double mb = 2.0 * (double) (horizontal->data.size() + sphere->data.size()) * sizeof (float) / 1e6;
        std::printf ("spectra, shared (both ears, both tables): %.1f MB\n\n", mb);
    }

    std::vector<float> input ((size_t) block), outL ((size_t) block), outR ((size_t) block);
    std::mt19937 rng (1);
    std::uniform_real_distribution<float> noise (-0.5f, 0.5f);

    auto run = [&] (const char* name, auto&& processOneBlock)
    {
        double busy = 0.0;
        for (int b = 0; b < numBlocks; ++b)
        {
            for (auto& x : input) x = noise (rng);
            const auto start = std::chrono::steady_clock::now();
            processOneBlock (b);
            busy += std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        }
        std::printf ("%-52s %6.2f %% of one core\n", name, 100.0 * busy / seconds);
        return busy;
    };

    // 1. Direct sound: one convolver per ear, 360 HRIRs, the direction moves (crossfades).
    Convolver left, right;
    left.prepare (block);  right.prepare (block);
    left.setImpulseResponses (set.left);  right.setImpulseResponses (set.right);
    double total = run ("direct sound (2 convolvers)", [&] (int b)
    {
        left.process (input.data(), outL.data(), block, b % 360);
        right.process (input.data(), outR.data(), block, b % 360);
    });

    // 2. Early reflections: 6 paths, each with its own delay and HRIR pair.
    EarlyReflections early;
    early.prepare (sampleRate, block);
    early.setImpulseResponses (set.left, set.right, set.sphereLeft, set.sphereRight);
    std::array<EarlyReflections::Path, EarlyReflections::numPaths> paths {};
    const double firstOrder = run ("early reflections, 1st order (6 paths, 12 convolvers)", [&] (int b)
    {
        for (size_t p = 0; p < paths.size(); ++p)
            paths[p] = { (b + (int) p * 40) % 360, 200.0f + 150.0f * (float) p, p < 6 ? 0.3f : 0.0f };
        early.process (input.data(), outL.data(), outR.data(), block, paths);
    });
    total += firstOrder;
    const double secondOrder = run ("early reflections, + 2nd order (24 paths)", [&] (int b)
    {
        for (size_t p = 0; p < paths.size(); ++p)
            paths[p] = { (b + (int) p * 13) % 360, 200.0f + 50.0f * (float) p, 0.3f };
        early.process (input.data(), outL.data(), outR.data(), block, paths);
    });

    // 3. Late reverb: partitioned convolution with the synthetic tail.
    for (float rt60 : { 0.5f, 2.0f })
    {
        PartitionedConvolver reverb;
        const auto tail = ReverbTail::make (sampleRate, rt60, PartitionedConvolver::partitionSize);
        reverb.setImpulseResponses (tail.left, tail.right);
        const auto name = "late reverb, RT60 " + juce::String (rt60, 1) + " s";
        const double t = run (name.toRawUTF8(), [&] (int) { reverb.process (input.data(), outL.data(), outR.data(), block); });
        if (rt60 > 1.0f) total += t;
    }

    std::printf ("\n%-52s %6.2f %% of one core\n", "total (direct + 1st order + 2 s reverb)", 100.0 * total / seconds);
    std::printf ("%-52s %6.2f %% of one core\n", "total with 2nd order", 100.0 * (total - firstOrder + secondOrder) / seconds);
    return 0;
}
