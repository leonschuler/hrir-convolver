#include "SofaLoader.h"
#include <mysofa.h>
#include <cmath>

namespace
{
    // Direction (azimuth, elevation in degrees) -> unit vector, so we can measure angles between directions.
    struct Vec { double x, y, z; };

    Vec toVector (double azimuthDeg, double elevationDeg)
    {
        const double az = juce::degreesToRadians (azimuthDeg);
        const double el = juce::degreesToRadians (elevationDeg);
        return { std::cos (el) * std::cos (az), std::cos (el) * std::sin (az), std::sin (el) };
    }

    double dot (Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

    // RAII: frees the libmysofa data however we leave the function (like a destructor would).
    struct SofaHandle
    {
        MYSOFA_HRTF* hrtf = nullptr;
        ~SofaHandle() { if (hrtf != nullptr) mysofa_free (hrtf); }
    };
}

namespace
{
    SofaLoader::Result convert (SofaHandle& sofa, int err, const juce::String& name, double targetSampleRate);
}

SofaLoader::Result SofaLoader::load (const juce::File& file, double targetSampleRate)
{
    // 1. Read the file.
    int err = MYSOFA_OK;
    SofaHandle sofa;
    sofa.hrtf = mysofa_load (file.getFullPathName().toRawUTF8(), &err);
    return convert (sofa, err, file.getFileName(), targetSampleRate);
}

SofaLoader::Result SofaLoader::loadFromMemory (const void* data, size_t size, const juce::String& name,
                                               double targetSampleRate)
{
    int err = MYSOFA_OK;
    SofaHandle sofa;
    sofa.hrtf = mysofa_load_data (static_cast<const char*> (data), size, &err);
    return convert (sofa, err, name, targetSampleRate);
}

namespace
{
SofaLoader::Result convert (SofaHandle& sofa, int err, const juce::String& name, double targetSampleRate)
{
    using namespace SofaLoader;
    Result result;

    if (sofa.hrtf == nullptr || err != MYSOFA_OK)
    {
        result.error = "Could not read " + name + " (libmysofa error " + juce::String (err) + ")";
        return result;
    }

    auto* h = sofa.hrtf;
    if (h->R != 2)
    {
        result.error = name + " has " + juce::String ((int) h->R) + " receivers, expected 2 ears";
        return result;
    }

    // 2. Resample all IRs to the device's sample rate if needed (libmysofa does this for us).
    if (std::abs (h->DataSamplingRate.values[0] - targetSampleRate) > 0.5
        && mysofa_resample (h, (float) targetSampleRate) != MYSOFA_OK)
    {
        result.error = "Could not resample " + name;
        return result;
    }

    // 3. Make sure the positions are (azimuth, elevation, distance), not x/y/z.
    mysofa_tospherical (h);

    // 4. For every whole degree, find the nearest measured direction (largest dot product
    //    = smallest angle) and copy its two IRs. Data.IR is laid out as [direction][ear][sample].
    const int numSamples = (int) h->N;
    result.numMeasuredDirections = (int) h->M;
    result.left.resize (360);
    result.right.resize (360);

    // The measured direction closest to (azimuth, elevation), copied into left/right[index].
    auto copyNearest = [&] (double azimuth, double elevation, std::vector<std::vector<float>>& left,
                            std::vector<std::vector<float>>& right, size_t index)
    {
        const Vec wanted = toVector (azimuth, elevation);
        int best = 0;
        double bestDot = -2.0;

        for (int m = 0; m < (int) h->M; ++m)
        {
            const float* pos = h->SourcePosition.values + 3 * m;
            const double d = dot (wanted, toVector (pos[0], pos[1]));
            if (d > bestDot) { bestDot = d; best = m; }
        }

        const float* irLeft  = h->DataIR.values + ((size_t) best * 2 + 0) * (size_t) numSamples;
        const float* irRight = h->DataIR.values + ((size_t) best * 2 + 1) * (size_t) numSamples;
        left[index].assign (irLeft, irLeft + numSamples);
        right[index].assign (irRight, irRight + numSamples);
    };

    for (int degree = 0; degree < 360; ++degree)
        copyNearest (degree, 0.0, result.left, result.right, (size_t) degree);

    // 5. Room step 3b: does the file reach above or below ear height? Then also the sphere table.
    bool hasElevations = false;
    for (int m = 0; m < (int) h->M; ++m)
        hasElevations = hasElevations || std::abs (h->SourcePosition.values[3 * m + 1]) > 20.0f;

    if (hasElevations)
    {
        result.sphereLeft.resize ((size_t) (numAzimuths * numElevations));
        result.sphereRight.resize ((size_t) (numAzimuths * numElevations));
        for (int el = 0; el < numElevations; ++el)
            for (int az = 0; az < numAzimuths; ++az)
                copyNearest (az * azimuthStep, el * elevationStep - 90, result.sphereLeft, result.sphereRight,
                             (size_t) sphereIndex ((float) (az * azimuthStep), (float) (el * elevationStep - 90)));
    }

    return result;
}
}   // namespace
