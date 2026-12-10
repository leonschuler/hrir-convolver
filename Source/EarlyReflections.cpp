#include "EarlyReflections.h"

void EarlyReflections::prepare (double sampleRate, int maxBlockSize, float maxDelaySeconds)
{
    maxBlock = maxBlockSize;
    for (size_t p = 0; p < numPaths; ++p)
    {
        left[p].prepare (maxBlockSize);
        right[p].prepare (maxBlockSize);
        delay[p].reset (sampleRate, 0.05);
        gain[p].reset (sampleRate, 0.05);
    }

    maxDelay = (float) (maxDelaySeconds * sampleRate);
    delayLine.assign ((size_t) maxDelay + (size_t) maxBlockSize + 4, 0.0f);
    writePosition = 0;
    firstBlock = true;

    delayed.assign ((size_t) maxBlockSize, 0.0f);
    wetLeft.assign ((size_t) maxBlockSize, 0.0f);
    wetRight.assign ((size_t) maxBlockSize, 0.0f);
}

void EarlyReflections::setImpulseResponses (const std::vector<std::vector<float>>& leftBank,
                                            const std::vector<std::vector<float>>& rightBank,
                                            const std::vector<std::vector<float>>& sphereLeft,
                                            const std::vector<std::vector<float>>& sphereRight)
{
    auto bank = [] (const std::vector<std::vector<float>>& irs)
    {
        return irs.empty() ? nullptr : std::make_shared<ImpulseResponseBank> (irs);
    };
    setBanks (bank (leftBank), bank (rightBank), bank (sphereLeft), bank (sphereRight));
}

void EarlyReflections::setBanks (const Bank& leftBank, const Bank& rightBank, const Bank& sphereLeft, const Bank& sphereRight)
{
    // All paths share the same banks: only the pointer is copied, not the spectra.
    for (size_t p = 0; p < numPaths; ++p)
    {
        const bool vertical = RoomAcoustics::isVertical ((int) p) && sphereLeft != nullptr;
        left[p].setBank (vertical ? sphereLeft : leftBank);
        right[p].setBank (vertical ? sphereRight : rightBank);
    }
}

void EarlyReflections::clearImpulseResponses()
{
    for (size_t p = 0; p < numPaths; ++p)
    {
        left[p].clearImpulseResponse();
        right[p].clearImpulseResponse();
    }
}

void EarlyReflections::process (const float* input, float* outLeft, float* outRight, int numSamples,
                                const std::array<Path, numPaths>& paths)
{
    // The scratch buffers hold maxBlock samples: longer blocks go in pieces.
    for (int start = 0; start < numSamples; start += maxBlock)
        processChunk (input + start, outLeft + start, outRight + start, std::min (maxBlock, numSamples - start), paths);
}

void EarlyReflections::processChunk (const float* input, float* outLeft, float* outRight, int numSamples,
                                     const std::array<Path, numPaths>& paths)
{
    const int size = (int) delayLine.size();

    // 1. Write the dry source into the ring buffer (always, so it's ready when turned on).
    for (int i = 0; i < numSamples; ++i)
        delayLine[(size_t) ((writePosition + i) % size)] = input[i];

    for (size_t p = 0; p < numPaths; ++p)
    {
        const float targetDelay = juce::jlimit (0.0f, maxDelay, paths[p].delaySamples);
        if (firstBlock)
        {
            delay[p].setCurrentAndTargetValue (targetDelay);
            gain[p].setCurrentAndTargetValue (paths[p].gain);
        }
        delay[p].setTargetValue (targetDelay);
        gain[p].setTargetValue (paths[p].gain);

        // Off and not fading: skip the work.
        if (! gain[p].isSmoothing() && gain[p].getTargetValue() <= 0.0f)
        {
            delay[p].skip (numSamples);
            continue;
        }

        // 2. Read the source 'delay' samples ago. The delay is usually not a whole number,
        //    so blend the two neighbouring samples (linear interpolation).
        for (int i = 0; i < numSamples; ++i)
        {
            double readPosition = (double) (writePosition + i) - (double) delay[p].getNextValue();
            if (readPosition < 0.0)
                readPosition += size;
            const int i0 = (int) readPosition;
            const float fraction = (float) (readPosition - i0);
            const float a = delayLine[(size_t) (i0 % size)];
            const float b = delayLine[(size_t) ((i0 + 1) % size)];
            delayed[(size_t) i] = gain[p].getNextValue() * (a + fraction * (b - a));
        }

        // 3. Through the HRIR pair for this reflection's direction, then add to the output.
        left[p].process  (delayed.data(), wetLeft.data(),  numSamples, paths[p].direction);
        right[p].process (delayed.data(), wetRight.data(), numSamples, paths[p].direction);
        juce::FloatVectorOperations::add (outLeft,  wetLeft.data(),  numSamples);
        juce::FloatVectorOperations::add (outRight, wetRight.data(), numSamples);
    }

    firstBlock = false;
    writePosition = (writePosition + numSamples) % size;
}
