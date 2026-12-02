// Checks our FFT/Overlap-Add Convolver against slow but obviously correct direct convolution.
// Build & run:  cmake --build build --target ConvolverTests && ctest --test-dir build --output-on-failure

#include "../Source/Convolver.h"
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

int main()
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

    std::printf ("\n%s\n", failures == 0 ? "All tests passed." : "Some tests FAILED.");
    return failures == 0 ? 0 : 1;
}
