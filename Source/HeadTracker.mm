#include "HeadTracker.h"

#import <CoreMotion/CoreMotion.h>
#include <atomic>
#include <chrono>
#include <cmath>

// Objective-C++ (.mm): C++ and Objective-C in one file. [object message] is an Objective-C
// method call; ^(...) { } is a "block", Objective-C's lambda.
// No ARC here: objects made with alloc/init are released by hand in stop().

struct HeadTracker::Impl
{
    id manager = nil;                       // CMHeadphoneMotionManager (macOS 14+)
    NSOperationQueue* queue = nil;          // the thread Core Motion calls us on
    std::atomic<float> yaw { 0.0f };        // degrees, as Core Motion reports it
    std::atomic<float> zero { 0.0f };       // yaw at the last recenter
    std::atomic<double> lastUpdate { 0.0 }; // seconds; no update for 0.5 s = not connected
    std::atomic<bool> denied { false };
    bool supported = false;

    static double now()
    {
        using namespace std::chrono;
        return duration<double> (steady_clock::now().time_since_epoch()).count();
    }
};

HeadTracker::HeadTracker() : impl (std::make_unique<Impl>()) {}
HeadTracker::~HeadTracker()  { stop(); }

void HeadTracker::start()
{
    if (impl->manager != nil)
        return;

    if (@available (macOS 14.0, *))
    {
        auto* manager = [[CMHeadphoneMotionManager alloc] init];
        impl->supported = true;
        const auto status = [CMHeadphoneMotionManager authorizationStatus];
        impl->denied = status == CMAuthorizationStatusDenied || status == CMAuthorizationStatusRestricted;

        impl->queue = [[NSOperationQueue alloc] init];
        impl->queue.maxConcurrentOperationCount = 1;
        Impl* state = impl.get();
        [manager startDeviceMotionUpdatesToQueue: impl->queue
                                     withHandler: ^(CMDeviceMotion* motion, NSError* error)
        {
            if (error != nil)
            {
                // Code 1 = not authorised (the user said no to motion access).
                if (error.code == 1)
                    state->denied = true;
                return;
            }
            // Yaw = rotation around the vertical axis, counter-clockwise seen from above
            // = turning LEFT is positive, like our azimuth (90 = left).
            state->yaw = (float) (motion.attitude.yaw * 180.0 / M_PI);
            state->lastUpdate = Impl::now();
            state->denied = false;
        }];
        impl->manager = manager;
    }
}

void HeadTracker::stop()
{
    if (impl->manager == nil)
        return;

    if (@available (macOS 14.0, *))
        [(CMHeadphoneMotionManager*) impl->manager stopDeviceMotionUpdates];

    // A block may still be running on the queue: wait for it before we free anything.
    [impl->queue waitUntilAllOperationsAreFinished];
    [impl->manager release];
    [impl->queue release];
    impl->manager = nil;
    impl->queue = nil;
    impl->lastUpdate = 0.0;
}

HeadTracker::State HeadTracker::getState() const
{
    if (! impl->supported)                         return State::unsupported;
    if (impl->denied)                              return State::notAllowed;
    if (Impl::now() - impl->lastUpdate > 0.5)      return State::waiting;
    return State::connected;
}

float HeadTracker::getYawDegrees() const
{
    // Relative to the recentered direction, wrapped to -180..180.
    float angle = std::remainder (impl->yaw.load() - impl->zero.load(), 360.0f);
    return angle;
}

void HeadTracker::recenter()
{
    impl->zero = impl->yaw.load();
}
