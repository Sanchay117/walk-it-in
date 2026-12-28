#pragma once
#include "Journey.hpp"

namespace Walk {
// A fixed route for exercising the same start, fix, turn and cue logic as GPS.
class Demo {
public:
    void begin(Journey& trip, bool buzz);
    int position() const { return step; }
    int target(uint32_t elapsedMs) const;
    Cue advance(Journey& trip);

private:
    int step = 0;
    float metres = 0;
};
} // namespace Walk
