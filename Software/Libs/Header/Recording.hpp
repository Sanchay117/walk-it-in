#pragma once
#include "ActivityWriter.hpp"
#include "Journey.hpp"

namespace Walk {
// The SDK owns the FIT encoding, checkpoint and recovery format. This class
// supplies watch-specific laps and monotonic timestamps for a single trip.
class Recording {
public:
    explicit Recording(SDK::Kernel& k) : kernel(k), writer(k,"Activity") {}
    void recover();
    bool begin();
    void sample(const Journey& trip);
    bool finish(const Journey& trip);
    void discard();
private:
    SDK::Kernel& kernel;
    ActivityWriter writer;
    bool active = false, turned = false;
    std::time_t started = 0;
    int lastRecord = -1, splitTime = 0, splitDistance = 0;
    float maximum = 0, lapMax = 0;
    void lap(const Journey& trip, bool last);
    void notify();
};
} // namespace Walk
