#include "Convolver.h"

namespace
{
    // Smallest order such that 2^order >= numSamples.
    int fftOrderFor (int numSamples)
    {
        int order = 1;
        while ((1 << order) < numSamples)
            ++order;
        return order;
    }
}

//==============================================================================
// Engine: one IR, ready to use on the audio thread
//==============================================================================

Convolver::Engine::Engine (const std::vector<float>& ir, int maxBlock)
    : maxBlockSize (maxBlock),
      fftOrder (fftOrderFor (maxBlock + (int) ir.size() - 1)),
      fftSize (1 << fftOrder),
      fft (fftOrder),
      irSpectrum ((size_t) (2 * fftSize), 0.0f),
      fftBuffer  ((size_t) (2 * fftSize), 0.0f),
      overlap    ((size_t) fftSize, 0.0f)
{
    // Zero-padded IR -> spectrum. Done once here, not for every block.
    std::copy (ir.begin(), ir.end(), irSpectrum.begin());
    fft.performRealOnlyForwardTransform (irSpectrum.data(), true);
}

void Convolver::Engine::processBlock (const float* input, float* output, int numSamples)
{
    // 1. Block into the FFT buffer, rest zeros.
    std::fill (fftBuffer.begin(), fftBuffer.end(), 0.0f);
    std::copy (input, input + numSamples, fftBuffer.begin());

    // 2. Time -> frequency. JUCE stores the result as (re, im) pairs:
    //    fftBuffer[2k] = real part of bin k, fftBuffer[2k + 1] = imaginary part.
    //    For real signals, bins 0 .. fftSize/2 are enough (the rest is mirrored).
    fft.performRealOnlyForwardTransform (fftBuffer.data(), true);

    // 3. Multiply with the IR spectrum, bin by bin (complex multiplication):
    //    (a + ib) * (c + id) = (ac - bd) + i(ad + bc)
    for (int k = 0; k <= fftSize / 2; ++k)
    {
        const float a = fftBuffer[(size_t) (2 * k)],  b = fftBuffer[(size_t) (2 * k + 1)];
        const float c = irSpectrum[(size_t) (2 * k)], d = irSpectrum[(size_t) (2 * k + 1)];

        fftBuffer[(size_t) (2 * k)]     = a * c - b * d;
        fftBuffer[(size_t) (2 * k + 1)] = a * d + b * c;
    }

    // 4. Frequency -> time. Now fftBuffer[0 .. fftSize) holds
    //    block * IR, which is numSamples + irLength - 1 samples long.
    fft.performRealOnlyInverseTransform (fftBuffer.data());

    // 5. Overlap-ADD: add this block's result onto what earlier blocks left behind.
    for (int i = 0; i < fftSize; ++i)
        overlap[(size_t) i] += fftBuffer[(size_t) i];

    // 6. The first numSamples are complete: no later block can add to them anymore.
    std::copy (overlap.begin(), overlap.begin() + numSamples, output);

    // 7. Shift left by numSamples; the tail waits for the next block. Fill the end with zeros.
    std::move (overlap.begin() + numSamples, overlap.end(), overlap.begin());
    std::fill (overlap.end() - numSamples, overlap.end(), 0.0f);
}

//==============================================================================
// Convolver: setup on the message thread
//==============================================================================

void Convolver::prepare (int newMaxBlockSize)
{
    const juce::ScopedLock sl (setupLock);
    maxBlockSize = newMaxBlockSize;

    // The FFT size depends on the block size, so rebuild the engine (allocating is fine here).
    if (! impulseResponse.empty())
        installEngine (std::make_unique<Engine> (impulseResponse, maxBlockSize));
}

void Convolver::setImpulseResponse (const float* ir, int length)
{
    const juce::ScopedLock sl (setupLock);
    impulseResponse.assign (ir, ir + length);
    irLength = length;
    installEngine (std::make_unique<Engine> (impulseResponse, maxBlockSize));
}

void Convolver::clearImpulseResponse()
{
    const juce::ScopedLock sl (setupLock);
    impulseResponse.clear();
    irLength = 0;
    installEngine (nullptr);
}

void Convolver::installEngine (std::unique_ptr<Engine> newEngine)
{
    {
        const juce::SpinLock::ScopedLockType lock (engineLock);
        std::swap (engine, newEngine);
    }
    // 'newEngine' now holds the OLD engine. It is deleted here, on the message thread,
    // so the audio thread never frees memory.
}

//==============================================================================
// Convolver: audio thread
//==============================================================================

void Convolver::process (const float* input, float* output, int numSamples)
{
    // If a new IR is being swapped in right now, output silence for this one block
    // instead of waiting (waiting on the audio thread causes dropouts).
    const juce::SpinLock::ScopedTryLockType lock (engineLock);
    if (! lock.isLocked())
    {
        std::fill (output, output + numSamples, 0.0f);
        return;
    }

    // No IR loaded: passthrough.
    if (engine == nullptr)
    {
        if (output != input)
            std::copy (input, input + numSamples, output);
        return;
    }

    // Normally numSamples <= maxBlockSize. Just in case a host sends more, process in chunks.
    for (int start = 0; start < numSamples; start += engine->maxBlockSize)
    {
        const int n = std::min (engine->maxBlockSize, numSamples - start);
        engine->processBlock (input + start, output + start, n);
    }
}
