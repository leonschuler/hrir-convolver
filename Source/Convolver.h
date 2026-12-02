#pragma once

#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <memory>
#include <vector>

// Fast convolution of ONE audio channel with an impulse response (IR),
// using the FFT and the Overlap-Add method (Task 2a).
//
// The idea in one sentence: convolution in time = multiplication in frequency.
//
// For every audio block of n samples:
//   1. copy the block into a buffer of fftSize samples, rest = zeros   (zero-padding)
//   2. FFT                                                             (time -> frequency)
//   3. multiply with the IR's spectrum (computed once, when loading)   (= convolution)
//   4. inverse FFT                                                     (frequency -> time)
//      The result is n + irLength - 1 samples long: LONGER than the block.
//   5. ADD it into a running "overlap" buffer                          (the "Add" in Overlap-Add)
//   6. the first n samples of that buffer are finished -> output
//   7. shift the buffer left by n; the rest (the IR's tail) waits for the next blocks
//
// fftSize >= maxBlockSize + irLength - 1, so the result never wraps around
// (an FFT computes CIRCULAR convolution; enough zero-padding makes it equal to normal convolution).
//
// Threading: setImpulseResponse()/prepare() run on the message thread, process() on the audio thread.
// A new IR builds a complete new Engine on the message thread, which is then swapped in under a lock.
class Convolver
{
public:
    // ===== Called by our code: message thread (setup) =====================
    void prepare (int maxBlockSize);                                  // from prepareToPlay
    void setImpulseResponse (const float* impulseResponse, int length); // when an IR file is loaded
    void clearImpulseResponse();                                      // back to passthrough

    // ===== Called by our code: audio thread ===============================
    // input and output may be the same pointer (in-place processing).
    void process (const float* input, float* output, int numSamples);

    // ===== Called by our code: any thread (atomic) ========================
    int getImpulseResponseLength() const { return irLength; }

private:
    // Everything the audio thread needs for one IR, allocated in one go.
    struct Engine
    {
        Engine (const std::vector<float>& impulseResponse, int maxBlockSize);
        void processBlock (const float* input, float* output, int numSamples);   // numSamples <= maxBlockSize

        const int maxBlockSize;
        const int fftOrder;              // fftSize = 2^fftOrder
        const int fftSize;
        juce::dsp::FFT fft;
        std::vector<float> irSpectrum;   // FFT of the zero-padded IR (2 * fftSize floats, JUCE's layout)
        std::vector<float> fftBuffer;    // scratch space for the current block (2 * fftSize floats)
        std::vector<float> overlap;      // running sum of block results (fftSize floats)
    };

    void installEngine (std::unique_ptr<Engine> newEngine);

    // Message thread only (protected by setupLock):
    juce::CriticalSection setupLock;
    std::vector<float> impulseResponse;  // kept so we can rebuild when the block size changes
    int maxBlockSize = 512;

    std::atomic<int> irLength { 0 };

    // Shared between threads (protected by engineLock):
    juce::SpinLock engineLock;
    std::unique_ptr<Engine> engine;      // nullptr = no IR loaded = passthrough
};
