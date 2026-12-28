#include "Recording.hpp"
#include "SDK/Messages/CommandMessages.hpp"
#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Tools/FirmwareVersion.hpp"
#include <algorithm>

namespace Walk {
void Recording::notify()
{
    SDK::send_msg<SDK::Message::CommandAppNewActivity>(kernel);
}

void Recording::recover()
{
    if (writer.recoverInterrupted()) notify();
}

bool Recording::begin()
{
    recover();
    started = std::time(nullptr);
    turned = false;
    splitDistance = splitTime = 0;
    lastRecord = -1;
    maximum = lapMax = 0;
    ActivityWriter::AppInfo info{};
    info.timestamp = started;
    info.appVersion = SDK::ParseVersion(BUILD_VERSION).u32;
    info.devID = DEV_ID;
    info.appID = APP_ID;
    active = writer.start(info);
    return active;
}

void Recording::sample(const Journey& trip)
{
    if (!active) return;
    const auto& v = trip.view();
    const auto& pos = trip.position();
    const int elapsed = v.now-v.started;
    // Only new samples belong in the file. A timer tick and its GPS event
    // can be delivered separately, and location can briefly drop out.
    if (elapsed > lastRecord && trip.freshPosition()) {
        lastRecord = elapsed;
        using Record = ActivityWriter::RecordData;
        Record r{};
        r.timestamp = started+elapsed;
        r.latitude = pos.lat;
        r.longitude = pos.lon;
        r.set(Record::Field::COORDS);
        if (pos.hasAltitude()) {
            r.altitude = pos.altitude;
            r.set(Record::Field::ALTITUDE);
        }
        if (pos.speed >= 0 && pos.speed <= 10) {
            r.speed = pos.speed;
            r.set(Record::Field::SPEED);
            maximum = std::max(maximum,r.speed);
            lapMax = std::max(lapMax,r.speed);
        }
        writer.addRecord(r);
    }
    if (!turned && v.leg == Leg::Back) {
        lap(trip,false);
        turned = true;
    }
}

void Recording::lap(const Journey& trip, bool last)
{
    const auto& v = trip.view();
    const int elapsed = v.now-v.started;
    if (elapsed <= splitTime) return;
    ActivityWriter::LapData data{};
    data.timeStart = started+splitTime;
    data.timestamp = started+elapsed;
    data.elapsed = data.duration = elapsed-splitTime;
    data.distance = std::max(0,v.covered-splitDistance);
    data.speedAvg = data.distance/data.duration;
    data.speedMax = std::max(lapMax,data.speedAvg);
    data.ascent = turned ? std::max(0.f,trip.descentOut()-v.climb) : trip.ascentOut();
    data.descent = turned ? (v.endedEarly ? 0 : trip.ascentOut()) : trip.descentOut();
    if (last) data.trigger = SDK::Fit::LapTrigger::SessionEnd;
    writer.addLap(data);
    splitTime = elapsed;
    splitDistance = v.covered;
    lapMax = 0;
}

bool Recording::finish(const Journey& trip)
{
    if (!active) return false;
    const auto& v = trip.view();
    ActivityWriter::TrackData data{};
    data.timeStart = started;
    data.duration = data.elapsed = v.now-v.started;
    data.timestamp = started+data.duration;
    data.distance = v.covered;
    data.speedAvg = data.distance/std::max(1,v.now-v.started);
    data.speedMax = std::max(maximum,data.speedAvg);
    data.ascent = trip.ascentOut()+std::max(0.f,trip.descentOut()-v.climb);
    data.descent = trip.descentOut()+(v.endedEarly ? 0.f : trip.ascentOut());
    writer.pause(data.timestamp);
    lap(trip,true);
    active = false;
    const bool saved = writer.stop(data);
    if (saved) notify();
    return saved;
}

void Recording::discard()
{
    if (active) writer.discard();
    active = false;
}
} // namespace Walk
