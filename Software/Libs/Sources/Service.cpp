#include "Service.hpp"
#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Messages/SensorLayerMessages.hpp"
#include "SDK/SensorLayer/DataParsers/SensorDataParserGpsLocation.hpp"
#include "SDK/SensorLayer/DataParsers/SensorDataParserGpsSpeed.hpp"
#include <ctime>

#define LOG_MODULE_PRX "WalkItIn"
#define LOG_MODULE_LEVEL LOG_LEVEL_INFO
#include "SDK/UnaLogger/Logger.h"

using namespace Walk;
Service::Service(SDK::Kernel& k) : kernel(k),
    location(SDK::Sensor::Type::GPS_LOCATION,0,0),
    speed(SDK::Sensor::Type::GPS_SPEED,0,0), history(k.fs), fit(k) {}

static std::tm dateNow()
{
    const std::time_t utc = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &utc);
#else
    localtime_r(&utc, &local);
#endif
    return local;
}

void Service::run()
{
    Settings settings(kernel);
    prefs = settings.read();
    trip.reset(prefs);
    history.load();
    fit.recover();
    const auto local = dateNow();
    today = civilDay(local);
    const int initial = local.tm_hour*3600 + local.tm_min*60 + local.tm_sec;
    const uint32_t start = kernel.sys.getTimeMs();
    int last = -1;
    int retry = initial + 5;
    location.connect();
    speed.connect();
    for (;;) {
        SDK::MessageBase* message = nullptr;
        bool received = kernel.comm.getMessage(message, demo ? 100 : 500);
        const int now = initial + static_cast<int>((kernel.sys.getTimeMs()-start)/1000);
        bool dirty = last != now;
        last = now;
        if (received) {
            switch (message->getType()) {
            case SDK::MessageType::COMMAND_APP_STOP:
            case SDK::MessageType::COMMAND_APP_NOTIF_GUI_STOP:
                kernel.comm.releaseMessage(message);
                location.disconnect();
                speed.disconnect();
                return;
            case SDK::MessageType::COMMAND_APP_NOTIF_GUI_RUN:
                visible = dirty = report = true;
                break;
            case SDK::MessageType::EVENT_SENSOR_LAYER_DATA: {
                auto* event = static_cast<SDK::Message::Sensor::EventData*>(message);
                if (!demo && event->count > 0) {
                    SDK::Sensor::DataBatch data(event->data, event->count, event->stride);
                    sensor(event->handle, data, now);
                    dirty = dirty || location.matchesDriver(event->handle);
                }
                break;
            }
            case ActionId:
                action(*static_cast<Walk::Action*>(message), settings, now);
                dirty = true;
                break;
            default: break;
            }
            kernel.comm.releaseMessage(message);
        }
        if (demo) {
            const int before = guide.position();
            const int target = guide.target(kernel.sys.getTimeMs() - demoStart);
            while (guide.position() < target && trip.view().leg != Leg::Home)
                alert(guide.advance(trip));
            if (received && before == guide.position())
                alert(trip.tick(trip.view().now));
            dirty = dirty || guide.position() != before;
        } else if (dirty) {
            alert(trip.tick(now));
            record(now);
        }
        if (!demo) {
            if (trip.view().leg == Leg::Home) {
                if (location.isConnected()) location.disconnect();
                if (speed.isConnected()) speed.disconnect();
            } else if (now >= retry) {
                // The first subscription can time out during a cold start.
                if (!location.isConnected()) location.connect();
                if (!speed.isConnected()) speed.connect();
                retry = now + 5;
            }
        }
        if (dirty && visible) post();
    }
}

void Service::sensor(uint16_t handle, const SDK::Sensor::DataBatch& data, int now)
{
    const uint32_t ms = kernel.sys.getTimeMs();
    if (speed.matchesDriver(handle)) {
        SDK::SensorDataParser::GpsSpeed s(data[data.size()-1]);
        speedMps = s.isSpeedValid() && ms - data[data.size()-1].getTimestamp() <= 3000
                 ? s.getSpeed() : -1;
        speedAt = now;
    } else if (location.matchesDriver(handle)) {
        for (uint16_t i=0; i<data.size(); ++i) {
            SDK::SensorDataParser::GpsLocation p(data[i]);
            if (p.isDataValid() && p.isCoordinatesValid() && ms - p.getTimestamp() <= 5000)
                trip.fix(now, {p.getLatitude(), p.getLongitude(),
                              now-speedAt <= 3 ? speedMps : -1.f, p.getPrecision(),p.getAltitude()});
            else trip.lose();
        }
    }
}

void Service::action(const Walk::Action& request, Settings& settings, int now)
{
    switch (request.task) {
    case Task::Start:
        if (trip.start(now, request.deadline)) {
            motion.start(now);
            fitSaved = false;
            if (prefs.fit && !fit.begin()) notice = Notice::FitFailed;
            logged = false;
            tracking = true;
            historyIndex = 0;
        } else
            notice = trip.view().signal != Signal::Good ? Notice::NoFix : Notice::TooSoon;
        break;
    case Task::Turn:
        if (trip.view().leg == Leg::Out && !trip.turn(demo ? trip.view().now : now))
            notice = trip.view().signal != Signal::Good ? Notice::NoFix : Notice::TooNear;
        break;
    case Task::ConnectGap:
        if (!trip.connectGap(now)) notice = Notice::NoFix;
        else LOG_INFO("Connected gap with user confirmation\n");
        break;
    case Task::Reset:
        fit.discard();
        tracking = logged = false;
        trip.reset(prefs);
        speedAt = -100;
        demo = false;
        if (!location.isConnected()) location.connect();
        if (!speed.isConnected()) speed.connect();
        break;
    case Task::Save:
        if (trip.view().leg != Leg::Ready) break;
        prefs = request.prefs;
        saved = settings.write(prefs);
        if (!saved) notice = Notice::SaveFailed;
        trip.configure(prefs);
        break;
    case Task::Demo:
        if (trip.view().leg != Leg::Ready) break;
        location.disconnect();
        speed.disconnect();
        demo = true;
        demoStart = kernel.sys.getTimeMs();
        guide.begin(trip,prefs.buzz);
        break;
    case Task::Browse:
        historyIndex = request.deadline;
        report = true;
        break;
    case Task::FinishHere:
        if (!demo && !trip.finishHere(now)) notice = Notice::TooNear;
        break;
    case Task::Sync: report = true; break;
    }
}

void Service::record(int now)
{
    const auto& v = trip.view();
    if (now%60 == 0 || v.leg == Leg::Home) {
        const int day = civilDay(dateNow());
        if (day != today) { today = day; report = true; }
    }
    if (!tracking) return;
    // A clock tick can arrive before this second's GPS event. Do not
    // integrate last second's speed a second time while waiting for it.
    if (trip.freshPosition() || v.signal != Signal::Good)
        motion.sample(v,trip.position().speed);
    fit.sample(trip);
    if (v.leg != Leg::Home) return;
    tracking = false;
    auto e = motion.result(v,dateNow(),!v.endedEarly);
    e.climbed = static_cast<int>(trip.ascentOut()+trip.descentOut()-v.climb+0.5f);
    if (prefs.fit) {
        fitSaved = fit.finish(trip);
        e.fitSaved = fitSaved;
        if (!fitSaved) notice = Notice::FitFailed;
    }
    logged = history.add(e);
    report = true;
    historyIndex = 0;
    LOG_INFO("outing saved=%d elapsed=%d run=%d walk=%d margin=%d\n",
             int(logged),e.elapsed,e.runMetres,e.walkMetres,e.margin);
}

void Service::alert(Cue cue)
{
    if (cue == Cue::None) return;
    LOG_INFO("cue=%d remaining=%d runFirst=%d\n", int(cue), trip.view().remaining, trip.view().forecast.runFirst);
    if (!prefs.buzz) return;
    using Buzz = SDK::Message::RequestVibroPlay;
    auto message = SDK::make_msg<Buzz>(kernel);
    if (!message) return;
    auto effect = Buzz::Effect::STRONG_CLICK_100;
    switch (cue) {
    case Cue::WalkTurn: effect = Buzz::Effect::STRONG_BUZZ_100; break;
    case Cue::RunTurn: effect = Buzz::Effect::ALERT_1000MS_100; break;
    case Cue::WalkNow: effect = Buzz::Effect::DOUBLE_CLICK_100; break;
    case Cue::RunAgain: effect = Buzz::Effect::ALERT_750MS_100; break;
    case Cue::Arrived: effect = Buzz::Effect::PULSING_MEDIUM_1_100; break;
    case Cue::Lost:
    case Cue::OffPath: effect = Buzz::Effect::LONG_DOUBLE_SHARP_CLICK_STRONG_1_100; break;
    default: break;
    }
    message->notesCount = 1;
    message->notes[0].effect = effect;
    message.send();
}

void Service::post()
{
    if (report) {
        auto summary = SDK::make_msg<Report>(kernel);
        if (summary) {
            summary->data = history.get(today,historyIndex);
            if (summary.send()) report = false;
        }
    }
    auto message = SDK::make_msg<Update>(kernel);
    if (!message) return;
    message->view = trip.view();
    message->view.demo = demo;
    message->view.saved = saved;
    message->view.logged = logged;
    message->view.fitSaved = fitSaved;
    message->notice = notice;
    if (message.send()) notice = Notice::None;
}
