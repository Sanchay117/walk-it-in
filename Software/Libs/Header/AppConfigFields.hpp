#pragma once
#include "Journey.hpp"
#include "SDK/AppConfig/AppConfig.hpp"

namespace Walk {
struct Settings {
    explicit Settings(const SDK::Kernel& kernel);
    Preferences read() const;
    bool write(Preferences preferences);
    SDK::AppConfig config;
};
} // namespace Walk
