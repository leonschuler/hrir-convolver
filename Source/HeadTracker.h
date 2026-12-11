#pragma once

#include <memory>

// Head-tracking EXPERIMENT (Standalone app only, never used in Logic).
// Reads the head's rotation from AirPods (Pro, 3, 4, Max) via Apple's Core Motion
// (CMHeadphoneMotionManager, macOS 14+). On other systems it just reports "unsupported".
//
// Threading: Core Motion calls us on its own thread (~25-50 updates/s) and we store the
// angle in an atomic, so the audio thread can read it without waiting.
class HeadTracker
{
public:
    HeadTracker();
    ~HeadTracker();

    enum class State { unsupported, notAllowed, waiting, connected };

    void start();                       // message thread
    void stop();                        // message thread; waits for the last update to finish
    State getState() const;             // any thread
    float getYawDegrees() const;        // any thread: + = head turned LEFT, 0 = straight ahead
    void recenter();                    // "where I look now is straight ahead"

private:
    // "pimpl" (pointer to implementation): the Objective-C types stay inside HeadTracker.mm,
    // so this header remains plain C++ for every file that includes it.
    struct Impl;
    std::unique_ptr<Impl> impl;
};
