#pragma once

#include <juce_dsp/juce_dsp.h>
#include <memory>
#include <vector>

// Convolution for LONG impulse responses, like a 2-second reverb tail (Task 2d).
// One mono input, two outputs (left ear, right ear), each with its own IR.
//
// Why not the Overlap-Add Convolver? It does ONE big FFT per block, sized for the whole IR.
// For a 2 s IR at 48 kHz that is an FFT of 262144 points, ~94 times per second: far too slow.
//
// Uniformly partitioned convolution (overlap-save) instead cuts the IR into small pieces
// ("partitions") of B = 512 samples and FFTs each of them ONCE, when loading:
//
//   IR = [ part 0 | part 1 | part 2 | ... | part P-1 ]      each B samples long
//
// Every B input samples:
//   1. FFT the last 2B input samples (size 2B = 1024, small and fast)
//   2. keep the last P of these input spectra in a "frequency-domain delay line" (FDL)
//   3. output spectrum = input spectrum now      * part 0
//                      + input spectrum 1 B ago  * part 1
//                      + input spectrum 2 B ago  * part 2  ...      (just multiply-adds)
//   4. one inverse FFT; its second half is the next B output samples (overlap-SAVE)
//
// So per block: 1 small FFT + 2 small inverse FFTs + P multiply-adds, instead of giant FFTs.
//
// Price: it works on fixed chunks of B samples, so the output is B samples LATE (latency).
// For a reverb tail that's fine: the tail starts after a pre-delay anyway, and the
// tail generator simply removes these B samples from the start of the IR.
//
// Threading: same as Convolver. setImpulseResponses() builds a new Engine on the message
// thread and swaps it in under a SpinLock; process() runs on the audio thread.
class PartitionedConvolver
{
public:
    static constexpr int partitionSize = 512;   // B; also the latency in samples

    // ===== Called by our code: message thread ============================
    void setImpulseResponses (const std::vector<float>& left, const std::vector<float>& right);
    void clear();                                         // no IR: outputs silence

    // ===== Called by our code: audio thread ===============================
    // Writes (not adds) the convolved signal to outLeft/outRight. Any block size works.
    void process (const float* input, float* outLeft, float* outRight, int numSamples);
    void reset();                                         // forget the past input (silence)

private:
    struct Engine
    {
        Engine (const std::vector<float>& left, const std::vector<float>& right);
        void processPartition();                          // steps 1-4, every B samples
        void reset();

        static constexpr int B = partitionSize;
        static constexpr int fftOrder = 10;               // 2^10 = 1024 = 2B
        static constexpr int N = 2 * B;                   // FFT size
        static constexpr int spectrumSize = N + 2;        // bins 0..N/2 as (re, im) pairs

        juce::dsp::FFT fft { fftOrder };
        int numPartitions = 0;
        std::vector<float> irLeft, irRight;               // P spectra each, one after another
        std::vector<float> fdl;                           // P input spectra (ring buffer)
        int fdlHead = 0;                                  // where the newest spectrum is

        std::vector<float> window;                        // the last 2B input samples
        std::vector<float> fftBuffer;                     // 2N floats, JUCE's layout
        std::vector<float> accLeft, accRight;             // output spectra (2N floats)

        // B-sample chunks: collect input, hand out output, one sample at a time.
        std::vector<float> inFifo, outFifoLeft, outFifoRight;
        int fifoPos = 0;
    };

    juce::SpinLock engineLock;
    std::unique_ptr<Engine> engine;
};
