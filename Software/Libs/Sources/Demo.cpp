#include "Demo.hpp"
#include <algorithm>

namespace Walk {
namespace {
constexpr int DemoStart = 7*3600 + 30*60 + 30;
constexpr int DemoEnd = 8*3600;
constexpr float RunSpeed = 1000.f / 360.f;

// The guided tour feeds a synthetic trail through the production route engine.
// No simulated coordinates or clock values enter a live outing.
Fix demoFix(float metres, float speed)
{
    const float section = 250.f;
    const float direction[][2] = {
        {0.8f,0.6f}, {0,1}, {0.8f,0.6f}, {1,0}, {0.6f,-0.8f},
        {1,0}
    };
    float x=0, y=0;
    for (const auto& d : direction) {
        const float travel = std::min(section, metres);
        x += travel*d[0];
        y += travel*d[1];
        metres -= travel;
        if (metres <= 0) break;
    }
    return {y/111195.f, x/111195.f, speed, 3};
}
}

void Demo::begin(Journey& trip, bool buzz)
{
    step = 0;
    metres = 0;
    trip.reset({720,360,2,buzz});
    trip.fix(DemoStart,demoFix(0,RunSpeed));
    trip.start(DemoStart,DemoEnd);
    trip.tick(DemoStart);
}

int Demo::target(uint32_t elapsedMs) const
{
    // The guided demo holds on both decisions for three seconds to let
    // the user read them. Only playback is affected, never the real clock.
    int t = std::min<uint32_t>(elapsedMs,71000)*30/1000;
    for (const int key : {568,751}) {
        if (t > key) t = std::max(key,t-90);
    }
    return t;
}

Cue Demo::advance(Journey& trip)
{
    // Nine minutes running, a crossing stop through the walk cutoff at
    // 07:40 and a return at 07:43. R1 can turn the runner earlier.
    const int now = DemoStart + ++step;
    const bool outbound = trip.view().leg == Leg::Out;
    const float velocity = outbound ? (step <= 540 ? RunSpeed : 0.f) :
        (trip.view().forecast.walkSlack >= 10 ? 1000.f/720.f : RunSpeed);
    metres = outbound ? std::min(step,540)*RunSpeed :
        std::max(0.f,metres-velocity);
    trip.fix(now,demoFix(metres,velocity));
    if (outbound && step == 750) trip.turn(now);
    return trip.tick(now);
}
} // namespace Walk
