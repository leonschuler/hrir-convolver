#include "PartitionedConvolver.h"

namespace
{
    // Cuts 'ir' into partitions of B samples and stores the FFT of each (zero-padded to N = 2B).
    std::vector<float> partitionSpectra (const std::vector<float>& ir, int numPartitions,
                                         juce::dsp::FFT& fft, int B, int N, int spectrumSize)
    {
        std::vector<float> spectra ((size_t) numPartitions * (size_t) spectrumSize, 0.0f);
        std::vector<float> buffer ((size_t) (2 * N));

        for (int p = 0; p < numPartitions; ++p)
        {
            std::fill (buffer.begin(), buffer.end(), 0.0f);
            const size_t start = (size_t) p * (size_t) B;
            const size_t count = std::min ((size_t) B, ir.size() - std::min (ir.size(), start));
            std::copy (ir.begin() + (long) start, ir.begin() + (long) (start + count), buffer.begin());

            fft.performRealOnlyForwardTransform (buffer.data(), true);
            std::copy (buffer.begin(), buffer.begin() + spectrumSize,
                       spectra.begin() + (long) ((size_t) p * (size_t) spectrumSize));
        }
        return spectra;
    }

    // acc += a * b, complex, for every bin (the "multiply-add" of step 3).
    void multiplyAdd (float* acc, const float* a, const float* b, int numBins)
    {
        for (int k = 0; k < numBins; ++k)
        {
            const float ar = a[2 * k], ai = a[2 * k + 1];
            const float br = b[2 * k], bi = b[2 * k + 1];
            acc[2 * k]     += ar * br - ai * bi;
            acc[2 * k + 1] += ar * bi + ai * br;
        }
    }
}

//==============================================================================
// Engine
//==============================================================================

PartitionedConvolver::Engine::Engine (const std::vector<float>& left, const std::vector<float>& right)
{
    const size_t longest = std::max (left.size(), right.size());
    numPartitions = std::max (1, (int) ((longest + B - 1) / B));

    irLeft  = partitionSpectra (left,  numPartitions, fft, B, N, spectrumSize);
    irRight = partitionSpectra (right, numPartitions, fft, B, N, spectrumSize);

    fdl.assign ((size_t) numPartitions * (size_t) spectrumSize, 0.0f);
    window.assign ((size_t) N, 0.0f);
    fftBuffer.assign ((size_t) (2 * N), 0.0f);
    accLeft.assign ((size_t) (2 * N), 0.0f);
    accRight.assign ((size_t) (2 * N), 0.0f);
    inFifo.assign ((size_t) B, 0.0f);
    outFifoLeft.assign ((size_t) B, 0.0f);
    outFifoRight.assign ((size_t) B, 0.0f);
}

void PartitionedConvolver::Engine::reset()
{
    std::fill (fdl.begin(), fdl.end(), 0.0f);
    std::fill (window.begin(), window.end(), 0.0f);
    std::fill (inFifo.begin(), inFifo.end(), 0.0f);
    std::fill (outFifoLeft.begin(), outFifoLeft.end(), 0.0f);
    std::fill (outFifoRight.begin(), outFifoRight.end(), 0.0f);
    fifoPos = 0;
}

void PartitionedConvolver::Engine::processPartition()
{
    // 1. Slide the window: [older B | newest B]. FFT of these 2B samples.
    std::copy (window.begin() + B, window.end(), window.begin());
    std::copy (inFifo.begin(), inFifo.end(), window.begin() + B);

    std::fill (fftBuffer.begin(), fftBuffer.end(), 0.0f);
    std::copy (window.begin(), window.end(), fftBuffer.begin());
    fft.performRealOnlyForwardTransform (fftBuffer.data(), true);

    // 2. Store it as the newest entry of the frequency-domain delay line (a ring buffer).
    fdlHead = (fdlHead + 1) % numPartitions;
    std::copy (fftBuffer.begin(), fftBuffer.begin() + spectrumSize,
               fdl.begin() + (long) ((size_t) fdlHead * (size_t) spectrumSize));

    // 3. Output spectrum = sum over p of (input spectrum from p chunks ago) * (IR partition p).
    std::fill (accLeft.begin(), accLeft.end(), 0.0f);
    std::fill (accRight.begin(), accRight.end(), 0.0f);
    const int numBins = N / 2 + 1;

    for (int p = 0; p < numPartitions; ++p)
    {
        const int slot = (fdlHead - p + numPartitions) % numPartitions;
        const float* x = fdl.data() + (size_t) slot * (size_t) spectrumSize;
        multiplyAdd (accLeft.data(),  x, irLeft.data()  + (size_t) p * (size_t) spectrumSize, numBins);
        multiplyAdd (accRight.data(), x, irRight.data() + (size_t) p * (size_t) spectrumSize, numBins);
    }

    // 4. Back to time. The FIRST half is wrapped-around garbage (circular convolution);
    //    the SECOND half is correct: that's the "save" in overlap-save.
    fft.performRealOnlyInverseTransform (accLeft.data());
    fft.performRealOnlyInverseTransform (accRight.data());
    std::copy (accLeft.begin() + B,  accLeft.begin() + N,  outFifoLeft.begin());
    std::copy (accRight.begin() + B, accRight.begin() + N, outFifoRight.begin());
}

//==============================================================================
// PartitionedConvolver
//==============================================================================

void PartitionedConvolver::setImpulseResponses (const std::vector<float>& left, const std::vector<float>& right)
{
    auto newEngine = std::make_unique<Engine> (left, right);   // allocate + FFT here (message thread)
    {
        const juce::SpinLock::ScopedLockType lock (engineLock);
        std::swap (engine, newEngine);
    }
    // newEngine now holds the old engine: freed here, not on the audio thread.
}

void PartitionedConvolver::clear()
{
    std::unique_ptr<Engine> old;
    {
        const juce::SpinLock::ScopedLockType lock (engineLock);
        std::swap (engine, old);
    }
}

void PartitionedConvolver::reset()
{
    const juce::SpinLock::ScopedTryLockType lock (engineLock);
    if (lock.isLocked() && engine != nullptr)
        engine->reset();
}

void PartitionedConvolver::process (const float* input, float* outLeft, float* outRight, int numSamples)
{
    const juce::SpinLock::ScopedTryLockType lock (engineLock);
    if (! lock.isLocked() || engine == nullptr)
    {
        std::fill (outLeft,  outLeft  + numSamples, 0.0f);
        std::fill (outRight, outRight + numSamples, 0.0f);
        return;
    }

    auto& e = *engine;

    // Sample by sample: put one in, take one out. Every B samples, compute the next chunk.
    // This makes any host block size work (even 37 samples), at a fixed latency of B.
    for (int i = 0; i < numSamples; ++i)
    {
        e.inFifo[(size_t) e.fifoPos] = input[i];
        outLeft[i]  = e.outFifoLeft[(size_t) e.fifoPos];
        outRight[i] = e.outFifoRight[(size_t) e.fifoPos];

        if (++e.fifoPos == Engine::B)
        {
            e.processPartition();
            e.fifoPos = 0;
        }
    }
}
