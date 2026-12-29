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
    uint8_t goal = 3;
    bool fit = false;
    bool guideSeen = false;
};

enum class Leg : uint8_t { Ready, Out, Back, Home };
enum class Signal : uint8_t { Good, Searching, Lost, Gap, OffPath };
enum class Cue : uint8_t { None, WalkTurn, RunTurn, WalkNow, Arrived, Lost, OffPath, RunAgain };
enum class Advice : uint8_t { Open, LastWalk, RunOnly, Turn, Walk, Run, Tight, Late };
enum class PaceSource : uint8_t { Set, Learning, Live, Recent, NoSpeed };

// Use the same rule for ETA calibration and workout splits.
bool runningSample(const Preferences& prefs, float speed);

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
                 Finish finish = Finish::WalkHome, int climbSeconds = 0);

// Conservative time allowance per metre of ascent on the recorded return.
constexpr int ClimbCost = 4;

struct MapPoint { int8_t x, y; };
struct View {
    int now = 0, deadline = 0, started = 0;
    Preferences prefs;
    Forecast forecast;
    int runPace = 0, walkPace = 0;
    int remaining = 0, covered = 0, deviation = 0, climb = 0;
    Leg leg = Leg::Ready;
    Signal signal = Signal::Searching;
    PaceSource runSource = PaceSource::Set, walkSource = PaceSource::Set;
    uint8_t direction = 0; // compass sector, clockwise from north
    bool canConnect = false, estimated = false;
    bool learned = false, demo = false, saved = true, stopped = false;
    bool endedEarly = false, logged = false, fitSaved = false;
    uint8_t points = 0;
    MapPoint map[40]{};
    MapPoint here{}, anchor{};
};

struct Fix {
    float lat, lon;
    float speed; // m/s, negative if unavailable
    float accuracy;
    float altitude = -9999.f;
    bool hasAltitude() const { return altitude >= -500 && altitude <= 9000; }
};

class Journey {
public:
    void reset(Preferences prefs);
    void configure(Preferences prefs);
    void fix(int now, Fix position);
    void lose();
    bool start(int now, int deadline);
    bool turn(int now);
    bool connectGap(int now);
    bool finishHere(int now);
    Cue tick(int now);
    const View& view() const { return v; }
    const Fix& position() const { return latest; }
    bool freshPosition() const {
        return lastFix == v.now && (v.signal == Signal::Good || v.signal == Signal::OffPath);
    }
    float ascentOut() const { return ascent; }
    float descentOut() const { return descent; }

private:
    struct Point { float x, y, station; float climb = 0; };
    static constexpr int Capacity = 2048;
    Point route[Capacity]{};
    Point current{};
    View v{};
    Fix latest{};
    float lonScale = 0, spacing = 6, progress = 0;
    float runningSpeed = 0, anchorAccuracy = 0;
    int samples = 0, count = 0, lastFix = -100, lastGood = -100;
    int lastSpeed = -100;
    float walkWindow[5]{}, walkingSpeed = 0;
    int walkSamples = 0, lastWalk = -100, walkIndex = 0;
    bool usedWalk = false, usedRun = false;
    bool gapOpen = false, hadOutage = false;
    int stableFixes = 0, candidateAt = -1;
    Point candidatePoint{};
    bool walkAlert = false, runAlert = false, walkReady = false, arrived = false;
    int changeSince = -1;
    bool runAgain = false;
    Signal previous = Signal::Searching;
    float originLat = 0, originLon = 0;
    float filtered = 0, anchorHeight = 0, anchorStation = 0, ascent = 0, descent = 0;
    bool elevationReady = false;
    int trend = 0;
    void profile(Point& pos, Fix fix);
    Point toLocal(Fix p) const;
    static float distance(Point a, Point b);
    void append(Point p);
    bool match(Point p, int now);
    void sketch();
    void updateSpeed(int now, float speed);
    void updateWalk(int now, float speed);
};

} // namespace Walk
