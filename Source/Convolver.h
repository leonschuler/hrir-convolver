#pragma once

#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

// A set of IRs that several Convolvers can SHARE, e.g. one HRIR set used by the direct sound
// and all the reflections. The big part of a convolver is the SPECTRA of its IRs (the FFT of
// every IR, computed once when loading). This class computes them once per FFT size and hands
// out read-only copies:
//   - const: after they are computed, nobody writes to them. Readers only, so any number of
//     convolvers (on the audio thread) can use them at the same time WITHOUT a lock.
//   - std::shared_ptr: counts how many engines use them; the last one to let go frees them.
//     (Engines are deleted on the message thread, so the audio thread never frees memory.)
class ImpulseResponseBank
{
public:
    struct Spectra
    {
        int fftOrder = 0, fftSize = 0, numIRs = 0;
        std::vector<float> data;                 // numIRs spectra, 2 * fftSize floats each
        const float* get (int index) const { return data.data() + (size_t) index * (size_t) (2 * fftSize); }
    };

    explicit ImpulseResponseBank (std::vector<std::vector<float>> impulseResponses);

    // The spectra for convolvers with this maximum block size. Computed on the first call,
    // then shared. Message thread / prepareToPlay only: it may allocate and compute FFTs.
    std::shared_ptr<const Spectra> spectraFor (int maxBlockSize);

    int size() const          { return (int) irs.size(); }
    int longestLength() const { return longest; }

private:
    const std::vector<std::vector<float>> irs;
    const int longest;
    std::mutex cacheLock;                                       // two convolvers may ask at once
    std::map<int, std::weak_ptr<const Spectra>> cache;          // by FFT order; weak = doesn't keep them alive
};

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
// Task 3: a Convolver can hold a whole "shelf" (bank) of IRs, e.g. 360 HRIRs, one per direction.
// All their spectra are computed when loading; process() gets an index that picks one of them.
//
// Task 3d: switching abruptly from one IR to another makes the output jump -> a click.
// So the Engine has TWO "lanes", each with its own IR index and overlap buffer.
// When the index changes, the idle lane takes the new IR and, for ONE block, both lanes run:
// the old one fades out, the new one fades in. Then the new lane is the active one.
// Before that, the new lane is "warmed up" with the most recent input (history), so it sounds
// as if it had been running all along (exact as long as the IR is not longer than a block).
//
// Threading: setImpulseResponse()/prepare() run on the message thread, process() on the audio thread.
// A new IR builds a complete new Engine on the message thread, which is then swapped in under a lock.
class Convolver
{
public:
    // ===== Called by our code: message thread (setup) =====================
    void prepare (int maxBlockSize);                                  // from prepareToPlay
    void setImpulseResponse (const float* impulseResponse, int length); // one IR (a bank of 1)
    void setImpulseResponses (std::vector<std::vector<float>> bank);  // many IRs, e.g. 360 directions
    void setBank (std::shared_ptr<ImpulseResponseBank> bank);         // the same, shared with other convolvers
    void clearImpulseResponse();                                      // back to passthrough

    // ===== Called by our code: audio thread ===============================
    // input and output may be the same pointer (in-place processing).
    // index picks the IR from the bank (clamped to the bank size; 0 for a single IR).
    void process (const float* input, float* output, int numSamples, int index = 0);

    // ===== Called by our code: any thread (atomic) ========================
    int getImpulseResponseLength() const { return irLength; }
    int getNumImpulseResponses() const   { return numImpulseResponses; }

private:
    // Everything the audio thread needs for one IR, allocated in one go.
    struct Engine
    {
        // One convolution "lane": which IR it uses and its own running overlap buffer.
        struct Lane
        {
            int index = -1;              // -1 = not used yet
            std::vector<float> overlap;  // fftSize floats
        };

        Engine (std::shared_ptr<const ImpulseResponseBank::Spectra> spectra, int maxBlockSize);
        void processBlock (const float* input, float* output, int numSamples, int index);  // numSamples <= maxBlockSize
        void convolve (Lane& lane, const float* input, float* output, int numSamples);     // steps 1-7 (Overlap-Add)
        void rememberInput (const float* input, int numSamples);
        const float* spectrum (int index) const { return spectra->get (index); }

        const int maxBlockSize;
        const int numIRs;
        const int fftOrder;              // fftSize = 2^fftOrder
        const int fftSize;
        juce::dsp::FFT fft;
        const std::shared_ptr<const ImpulseResponseBank::Spectra> spectra;   // shared, read-only
                                         // (2 * fftSize floats each, JUCE's layout)
        std::vector<float> fftBuffer;    // scratch space for the current block (2 * fftSize floats)

        Lane lanes[2];
        int active = 0;                  // which lane is playing
        std::vector<float> history;      // the last maxBlockSize input samples (to warm up a lane)
        std::vector<float> inputCopy, oldOut, newOut, discard;   // scratch, maxBlockSize each
    };

    void installEngine (std::unique_ptr<Engine> newEngine);

    // Message thread only (protected by setupLock):
    juce::CriticalSection setupLock;
    std::shared_ptr<ImpulseResponseBank> bank;   // kept so we can rebuild when the block size changes
    int maxBlockSize = 512;

    std::atomic<int> irLength { 0 };              // longest IR in the bank
    std::atomic<int> numImpulseResponses { 0 };

    // Shared between threads (protected by engineLock):
    juce::SpinLock engineLock;
    std::unique_ptr<Engine> engine;      // nullptr = no IR loaded = passthrough
};
