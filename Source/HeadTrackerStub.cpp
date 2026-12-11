// Windows / Linux: no AirPods head tracking (Core Motion is Apple only).
#include "HeadTracker.h"

struct HeadTracker::Impl {};

HeadTracker::HeadTracker() : impl (std::make_unique<Impl>()) {}
HeadTracker::~HeadTracker() = default;
void HeadTracker::start() {}
void HeadTracker::stop() {}
HeadTracker::State HeadTracker::getState() const { return State::unsupported; }
float HeadTracker::getYawDegrees() const { return 0.0f; }
void HeadTracker::recenter() {}
