#include "AppConfigFields.hpp"
namespace Walk {
using SDK::AppConfig;
namespace {
const AppConfig::Field fields[] = {
    AppConfig::intField("walk", 720, 600, 1200),
    AppConfig::intField("run", 360, 180, 1185),
    AppConfig::intField("reserve", 2, 0, 15),
    AppConfig::boolField("buzz", true),
    AppConfig::intField("finish", 0, 0, 3),
    AppConfig::intField("goal", 3, 1, 7),
    AppConfig::boolField("fit",false),
    AppConfig::boolField("guideSeen",false),
};
}
Settings::Settings(const SDK::Kernel& kernel) : config(kernel, "preferences.json", fields) {}
Preferences Settings::read() const
{
    const int walk = config.getInt("walk");
    const int run = config.getInt("run");
    return {walk, run < walk ? run : walk-15, config.getInt("reserve"),
            config.getBool("buzz"), static_cast<Finish>(config.getInt("finish")),
            static_cast<uint8_t>(config.getInt("goal")),config.getBool("fit"),
            config.getBool("guideSeen")};
}
bool Settings::write(Preferences p)
{
    return p.run < p.walk && config.setInt("walk", p.walk) && config.setInt("run", p.run) &&
           config.setInt("reserve", p.reserve) && config.setBool("buzz", p.buzz) &&
           config.setInt("finish", static_cast<int>(p.finish)) &&
           config.setInt("goal",p.goal) && config.setBool("fit",p.fit) &&
           config.setBool("guideSeen",p.guideSeen) && config.save();
}
} // namespace Walk
