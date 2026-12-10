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

    int longestLength (const std::vector<std::vector<float>>& bank)
    {
        size_t longest = 0;
        for (const auto& ir : bank)
            longest = std::max (longest, ir.size());
        return (int) longest;
    }
}

//==============================================================================
// ImpulseResponseBank: the IRs' spectra, computed once, shared read-only
//==============================================================================

ImpulseResponseBank::ImpulseResponseBank (std::vector<std::vector<float>> impulseResponses)
    : irs (std::move (impulseResponses)), longest (::longestLength (irs))   // :: = the helper above, not the member
{
}

std::shared_ptr<const ImpulseResponseBank::Spectra> ImpulseResponseBank::spectraFor (int maxBlockSize)
{
    // fftSize >= block + IR length - 1, so the circular FFT convolution equals normal convolution.
    const int order = fftOrderFor (maxBlockSize + longest - 1);

    const std::lock_guard<std::mutex> lock (cacheLock);         // never used on the audio thread
    if (auto existing = cache[order].lock())                     // someone already computed them
        return existing;

    auto spectra = std::make_shared<Spectra>();
    spectra->fftOrder = order;
    spectra->fftSize  = 1 << order;
    spectra->numIRs   = (int) irs.size();
    spectra->data.assign ((size_t) spectra->numIRs * (size_t) (2 * spectra->fftSize), 0.0f);

    // Zero-padded IR -> spectrum, for every IR in the bank. Done once here, not for every block.
    juce::dsp::FFT fft (order);
    for (int i = 0; i < spectra->numIRs; ++i)
    {
        auto* dest = spectra->data.data() + (size_t) i * (size_t) (2 * spectra->fftSize);
        std::copy (irs[(size_t) i].begin(), irs[(size_t) i].end(), dest);
        fft.performRealOnlyForwardTransform (dest, true);
    }

    cache[order] = spectra;
    return spectra;               // from here on const: shared_ptr<Spectra> -> shared_ptr<const Spectra>
}

//==============================================================================
// Engine: a bank of IR spectra, ready to use on the audio thread
//==============================================================================

Convolver::Engine::Engine (std::shared_ptr<const ImpulseResponseBank::Spectra> sharedSpectra, int maxBlock)
    : maxBlockSize (maxBlock),
      numIRs (sharedSpectra->numIRs),
      fftOrder (sharedSpectra->fftOrder),
      fftSize (sharedSpectra->fftSize),
      fft (fftOrder),
      spectra (std::move (sharedSpectra)),
      fftBuffer  ((size_t) (2 * fftSize), 0.0f),
      history    ((size_t) maxBlock, 0.0f),
      inputCopy  ((size_t) maxBlock, 0.0f),
      oldOut     ((size_t) maxBlock, 0.0f),
      newOut     ((size_t) maxBlock, 0.0f),
      discard    ((size_t) maxBlock, 0.0f)
{
    for (auto& lane : lanes)
        lane.overlap.assign ((size_t) fftSize, 0.0f);
}

void Convolver::Engine::processBlock (const float* input, float* output, int numSamples, int index)
{
    // Keep a copy of the input: input and output may be the same buffer (in-place).
    std::copy (input, input + numSamples, inputCopy.begin());

    Lane& current = lanes[active];

    if (current.index < 0)
        current.index = index;                        // very first block: nothing to fade from

    if (index == current.index)
    {
        // Normal case: same IR as before, one convolution.
        convolve (current, inputCopy.data(), output, numSamples);
    }
    else
    {
        // TASK 3d: the IR changed -> crossfade over this block.
        Lane& next = lanes[1 - active];
        next.index = index;
        std::fill (next.overlap.begin(), next.overlap.end(), 0.0f);

        // Warm up: run the recent input through the new IR and throw the output away.
        // This fills next.overlap with the tail the new IR WOULD have produced by now.
        convolve (next, history.data(), discard.data(), maxBlockSize);

        convolve (current, inputCopy.data(), oldOut.data(), numSamples);   // old IR
        convolve (next,    inputCopy.data(), newOut.data(), numSamples);   // new IR

        // Raised-cosine fade: smooth at both ends, and the two gains always add up to 1.
        for (int i = 0; i < numSamples; ++i)
        {
            const float fadeIn = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * ((float) i + 0.5f) / (float) numSamples);
            output[i] = (1.0f - fadeIn) * oldOut[(size_t) i] + fadeIn * newOut[(size_t) i];
        }

        active = 1 - active;                          // the new lane plays from now on
    }

    rememberInput (inputCopy.data(), numSamples);
}

void Convolver::Engine::rememberInput (const float* input, int numSamples)
{
    // history = the last maxBlockSize samples: shift left, append the new block.
    std::move (history.begin() + numSamples, history.end(), history.begin());
    std::copy (input, input + numSamples, history.end() - numSamples);
}

void Convolver::Engine::convolve (Lane& lane, const float* input, float* output, int numSamples)
{
    auto& overlap = lane.overlap;

    // 1. Block into the FFT buffer, rest zeros.
    std::fill (fftBuffer.begin(), fftBuffer.end(), 0.0f);
    std::copy (input, input + numSamples, fftBuffer.begin());

    // 2. Time -> frequency. JUCE stores the result as (re, im) pairs:
    //    fftBuffer[2k] = real part of bin k, fftBuffer[2k + 1] = imaginary part.
    //    For real signals, bins 0 .. fftSize/2 are enough (the rest is mirrored).
    fft.performRealOnlyForwardTransform (fftBuffer.data(), true);

    // 3. Multiply with the spectrum of the chosen IR, bin by bin (complex multiplication):
    //    (a + ib) * (c + id) = (ac - bd) + i(ad + bc)
    const float* irSpectrum = spectrum (lane.index);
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
    if (bank != nullptr)
        installEngine (std::make_unique<Engine> (bank->spectraFor (maxBlockSize), maxBlockSize));
}

void Convolver::setImpulseResponse (const float* ir, int length)
{
    setImpulseResponses ({ std::vector<float> (ir, ir + length) });   // a bank with one IR
}

void Convolver::setImpulseResponses (std::vector<std::vector<float>> irs)
{
    setBank (irs.empty() ? nullptr : std::make_shared<ImpulseResponseBank> (std::move (irs)));
}

void Convolver::setBank (std::shared_ptr<ImpulseResponseBank> newBank)
{
    if (newBank == nullptr || newBank->size() == 0)
    {
        clearImpulseResponse();
        return;
    }

    const juce::ScopedLock sl (setupLock);
    bank = std::move (newBank);
    irLength = bank->longestLength();
    numImpulseResponses = bank->size();
    installEngine (std::make_unique<Engine> (bank->spectraFor (maxBlockSize), maxBlockSize));
}

void Convolver::clearImpulseResponse()
{
    const juce::ScopedLock sl (setupLock);
    bank.reset();
    irLength = 0;
    numImpulseResponses = 0;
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

void Convolver::process (const float* input, float* output, int numSamples, int index)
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

    index = juce::jlimit (0, engine->numIRs - 1, index);

    // Normally numSamples <= maxBlockSize. Just in case a host sends more, process in chunks.
    for (int start = 0; start < numSamples; start += engine->maxBlockSize)
    {
        const int n = std::min (engine->maxBlockSize, numSamples - start);
        engine->processBlock (input + start, output + start, n, index);
    }
}
