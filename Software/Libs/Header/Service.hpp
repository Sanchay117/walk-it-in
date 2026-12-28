#pragma once

#include "Commands.hpp"
#include "Demo.hpp"
#include "Recording.hpp"
#include "AppConfigFields.hpp"
#include "SDK/Kernel/KernelProviderService.hpp"
#include "SDK/SensorLayer/SensorConnection.hpp"
#include "SDK/SensorLayer/SensorDataBatch.hpp"

class Service {
public:
    explicit Service(SDK::Kernel& kernel);
    void run();

private:
    SDK::Kernel& kernel;
    SDK::Sensor::Connection location, speed;
    Walk::Journey trip;
    Walk::History history;
    Walk::Motion motion;
    Walk::Recording fit;
    bool fitSaved = false;
    int today = -1, historyIndex = 0;
    bool report = true, tracking = false, logged = false;
    Walk::Demo guide;
    Walk::Preferences prefs{};
    Walk::Notice notice = Walk::Notice::None;
    bool demo = false, visible = false, saved = true;
    int speedAt = -100;
    float speedMps = -1;
    uint32_t demoStart = 0;

    void action(const Walk::Action& request, Walk::Settings& settings, int now);
    void sensor(uint16_t handle, const SDK::Sensor::DataBatch& data, int now);
    void post();
    void record(int now);
    void alert(Walk::Cue cue);
};
