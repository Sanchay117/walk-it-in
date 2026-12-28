#pragma once

#include <cstdint>

namespace Walk {

enum class Finish : uint8_t { WalkHome, FiveMinutes, LastKm, MaxRun };

struct Preferences {
    int walk = 720;    // seconds per km
    int run = 360;
    int reserve = 2;   // minutes
    bool buzz = true;
    Finish finish = Finish::WalkHome;
};

enum class Leg : uint8_t { Ready, Out, Back, Home };
enum class Signal : uint8_t { Good, Searching, Lost, Gap, OffPath };
enum class Cue : uint8_t { None, WalkTurn, RunTurn, WalkNow, Arrived, Lost, OffPath };
enum class Advice : uint8_t { Open, LastWalk, RunOnly, Turn, Walk, Run, Tight, Late };

// All timestamps are seconds from the local midnight at launch. Never wrap
// an internal deadline at midnight. Only the renderer folds times to 24h.
struct Forecast {
    int walkAt = 0;
    int runAt = 0;
    int walkSlack = 0;
    int runSlack = 0;
    int runFirst = 0;  // metres to run before walking the rest
    int planSlack = 0; // seconds left for a stop with the chosen finish
    int extraSeconds = 0, extraMetres = 0;
    Advice advice = Advice::Open;
};

Forecast predict(int now, int deadline, int reserve, float metres,
                 int walkPace, int runPace, bool returning,
                 Finish finish = Finish::WalkHome);

struct MapPoint { int8_t x, y; };
struct View {
    int now = 0, deadline = 0, started = 0;
    Preferences prefs;
    Forecast forecast;
    int runPace = 0;
    int remaining = 0, covered = 0, deviation = 0;
    Leg leg = Leg::Ready;
    Signal signal = Signal::Searching;
    bool learned = false, demo = false, saved = true, stopped = false;
    uint8_t points = 0;
    MapPoint map[40]{};
    MapPoint here{};
};

struct Fix {
    float lat, lon;
    float speed; // m/s, negative if unavailable
    float accuracy;
};

class Journey {
public:
    void reset(Preferences prefs);
    void fix(int now, Fix position);
    void lose();
    bool start(int now, int deadline);
    bool turn(int now);
    Cue tick(int now);
    const View& view() const { return v; }

private:
    struct Point { float x, y, station; };
    static constexpr int Capacity = 2048;
    Point route[Capacity]{};
    Point current{};
    View v{};
    Fix latest{};
    float lonScale = 0, spacing = 6, progress = 0;
    float runningSpeed = 0;
    int samples = 0, count = 0, lastFix = -100, lastGood = -100;
    int lastSpeed = -100;
    bool walkAlert = false, runAlert = false, walkReady = false, arrived = false;
    Signal previous = Signal::Searching;
    float originLat = 0, originLon = 0;
    Point toLocal(Fix p) const;
    static float distance(Point a, Point b);
    void append(Point p);
    bool match(Point p, int now);
    void sketch();
    void updateSpeed(int now, float speed);
};

} // namespace Walk
