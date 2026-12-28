#include "Journey.hpp"
#include <algorithm>
#include <cmath>

namespace Walk {
namespace {
constexpr float MetresPerDegree = 111195.f;
int rounded(float metres) { return static_cast<int>(metres + 0.5f); }
float clamp(float x, float low, float high) { return std::max(low, std::min(x, high)); }
}

Forecast predict(int now, int deadline, int reserve, float metres,
                 int walkPace, int runPace, bool returning, Finish finish, int climbSeconds)
{
    Forecast f;
    const int cutoff = deadline - reserve * 60 - climbSeconds;
    f.walkAt = now + climbSeconds + static_cast<int>(std::ceil(metres * walkPace / 1000.f));
    f.runAt  = now + climbSeconds + static_cast<int>(std::ceil(metres * runPace / 1000.f));
    f.walkSlack = deadline - reserve*60 - f.walkAt;
    f.runSlack = deadline - reserve*60 - f.runAt;
    // An extra metre before turning costs one metre outbound AND one home.
    // Until the requested cooldown fits, that extra trip home is walked.
    const float wanted = finish == Finish::LastKm ? 1000.f :
                         finish == Finish::FiveMinutes ? 300000.f / walkPace :
                         finish == Finish::MaxRun ? 0.f : 1e9f;
    const float walk = std::min(metres,wanted);
    const float planned = (metres-walk)*runPace + walk*walkPace;
    f.planSlack = cutoff-now-static_cast<int>(std::ceil(planned/1000.f));
    const float spare = std::max(0.f,(cutoff-now)*1000.f-planned);
    const float extension = std::min(wanted-walk,spare/(runPace+walkPace));
    const float rest = std::max(0.f,spare-extension*(runPace+walkPace));
    const float extra = extension + rest/(2*runPace);
    f.extraMetres = static_cast<int>(extra);
    f.extraSeconds = static_cast<int>(extra*runPace/1000.f);
    f.runFirst = static_cast<int>(std::ceil(metres-walk));
    // Each km run instead of walked buys (walkPace - runPace) seconds.
    // Use the unrounded travel time so rounding up an ETA doesn't add a metre.
    if (f.walkSlack < 0 && walkPace > runPace) {
        float needed = (metres * walkPace - (cutoff - now) * 1000.f) / (walkPace - runPace);
        f.runFirst = std::max(f.runFirst,static_cast<int>(std::ceil(clamp(needed, 0, metres))));
    }
    if (f.runAt > deadline) f.advice = Advice::Late;
    else if (f.runSlack < 0) f.advice = Advice::Tight;
    else if (returning) f.advice = f.runFirst == 0 ? Advice::Walk : Advice::Run;
    else if (f.runSlack <= 20) f.advice = Advice::Turn;
    else if (f.planSlack < 0) f.advice = Advice::RunOnly;
    else if (f.planSlack <= 30 && finish != Finish::MaxRun) f.advice = Advice::LastWalk;
    else f.advice = Advice::Open;
    return f;
}

void Journey::reset(Preferences prefs)
{
    // Reuse the fixed storage. A route must never be copied onto the stack.
    v = View{};
    v.prefs = prefs;
    v.runPace = prefs.run;
    count = samples = 0;
    spacing = 6;
    progress = runningSpeed = 0;
    lastSpeed = lastFix = lastGood = -100;
    walkAlert = runAlert = walkReady = arrived = false;
    previous = Signal::Searching;
    current = {};
    elevationReady = false;
    trend = 0;
    ascent = descent = anchorStation = 0;
}

Journey::Point Journey::toLocal(Fix p) const
{
    float delta = p.lon - originLon;
    if (delta > 180) delta -= 360;
    if (delta < -180) delta += 360;
    return {delta * lonScale, (p.lat - originLat) * MetresPerDegree, 0};
}

float Journey::distance(Point a, Point b)
{
    const float dx = a.x - b.x, dy = a.y - b.y;
    return std::sqrt(dx*dx + dy*dy);
}

bool Journey::start(int now, int deadline)
{
    if (v.leg != Leg::Ready || v.signal != Signal::Good || now - lastFix > 5 ||
        deadline <= now + v.prefs.reserve * 60) return false;
    originLat = latest.lat;
    originLon = latest.lon;
    lonScale = MetresPerDegree * std::cos(originLat * 0.01745329252f);
    route[0] = current = {};
    elevationReady = latest.hasAltitude();
    filtered = anchorHeight = latest.altitude;
    count = 1;
    lastGood = v.started = now;
    v.deadline = deadline;
    v.leg = Leg::Out;
    previous = Signal::Good;
    sketch();
    return true;
}

void Journey::profile(Point& pos, Fix fix)
{
    // Store cumulative outbound descent, not net height. A valley still
    // requires an uphill return even when its two rims are level.
    pos.climb = descent;
    const float step = distance(pos,current);
    if (step < 1 || (fix.speed >= 0 && fix.speed < 0.45f)) return;
    const float station = progress + distance(pos,route[count-1]);
    if (!fix.hasAltitude() || fix.accuracy > 15) {
        elevationReady = false;
        trend = 0;
        return;
    }
    if (!elevationReady) {
        filtered = anchorHeight = fix.altitude;
        anchorStation = station;
        elevationReady = true;
        return;
    }
    if (std::fabs(fix.altitude-filtered) > 9.f + 0.5f*step) return;
    filtered += (fix.altitude-filtered)*0.35f;
    const float span = station-anchorStation;
    const float change = filtered-anchorHeight;
    // Require a sustained slope before changing direction, then follow its
    // extrema. Quantizing each new interval would lose both ends of a valley.
    if (change*trend <= 0 && (span < 25 || std::fabs(change) < 4)) return;
    if (std::fabs(change) <= span*0.45f) {
        trend = change > 0 ? 1 : -1;
        if (change < 0) descent -= change;
        else ascent += change;
    } else trend = 0;
    anchorStation = station;
    anchorHeight = filtered;
    pos.climb = descent;
}

void Journey::append(Point p)
{
    p.station = route[count-1].station + distance(route[count-1], p);
    if (count == Capacity) {
        // Retain cumulative arc length and the two endpoints during thinning.
        int kept = 1;
        for (int i = 2; i < count; i += 2) route[kept++] = route[i];
        route[kept++] = route[count-1];
        count = kept;
        spacing *= 2;
    }
    route[count++] = p;
    progress = p.station;
}

bool Journey::turn(int now)
{
    if (v.leg != Leg::Out || v.signal != Signal::Good || now - lastGood > 5) return false;
    const float tail = distance(current, route[count-1]);
    if (progress + tail < 25) return false;
    if (tail > 0) append(current);
    v.leg = Leg::Back;
    walkReady = false;
    lastGood = now;
    sketch();
    return true;
}

// Search locally in path order. Selecting the closest point on the entire
// track would skip a loop at a crossing or jump home across a river bend.
bool Journey::match(Point p, int now)
{
    const float reach = std::min(300.f, 24.f + 7.f * (now - lastGood));
    float best = 1e9f, candidate = progress, climb = 0;
    for (int i = count - 1; i > 0; --i) {
        const Point& a = route[i-1];
        const Point& b = route[i];
        if (a.station > progress + reach) continue;
        if (b.station < progress - reach) break;
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float len2 = dx*dx + dy*dy;
        const float t = len2 > 0 ? clamp(((p.x-a.x)*dx + (p.y-a.y)*dy) / len2, 0, 1) : 0;
        const float s = a.station + t * (b.station - a.station);
        const float d = distance(p, {a.x+t*dx, a.y+t*dy, 0});
        if (d < best - 1.f || (std::fabs(d-best) <= 1.f &&
            std::fabs(s-progress) < std::fabs(candidate-progress))) {
            best = d;
            candidate = s;
            climb = a.climb + t*(b.climb-a.climb);
        }
    }
    v.deviation = rounded(best);
    if (best > 22.f || (v.signal == Signal::OffPath && best > 14.f)) return false;
    progress = candidate;
    v.climb = rounded(climb);
    if (progress <= 13 && distance(p, route[0]) <= 13) {
        progress = 0;
        v.climb = 0;
        v.leg = Leg::Home;
        v.now = now;
    }
    return true;
}

void Journey::updateSpeed(int now, float speed)
{
    // Only moving running samples update the running projection. Waiting at
    // lights still spends real time. Walking has an independent target pace.
    if (now == lastSpeed || !(speed >= 2.0f && speed <= 6.7f) ||
        speed < 1100.f / v.prefs.walk) return;
    lastSpeed = now;
    ++samples;
    const int n = std::min(samples, 30);
    runningSpeed += (speed - runningSpeed) / n;
    if (samples >= 10) {
        v.runPace = std::min(v.prefs.walk - 30, rounded(1000.f / runningSpeed));
        v.learned = true;
    }
}

void Journey::lose()
{
    if (v.leg != Leg::Home)
        v.signal = v.leg == Leg::Ready ? Signal::Searching : Signal::Lost;
}

void Journey::fix(int now, Fix p)
{
    if (v.leg == Leg::Home) return;
    if (!(p.lat >= -90 && p.lat <= 90 && p.lon >= -180 && p.lon <= 180 &&
          p.accuracy >= 0 && p.accuracy <= 30)) {
        lose();
        return;
    }
    lastFix = now;
    latest = p;
    if (v.leg == Leg::Ready) { v.signal = Signal::Good; return; }
    Point pos = toLocal(p);
    if (v.leg == Leg::Out) {
        // Never bridge a GPS outage with a fictitious straight-line shortcut.
        const float gap = distance(pos, current);
        const float limit = std::min(35.f, 12.f + 8.f * (now-lastGood));
        if (gap > limit) {
            v.signal = Signal::Gap;
            v.deviation = rounded(gap);
            return;
        }
        profile(pos,p);
        v.climb = rounded(pos.climb);
        // Preserve a sharp corner between spaced samples. Otherwise a turn
        // halfway between breadcrumbs silently cuts metres from each leg.
        const Point& anchor = route[count-1];
        const float before = distance(anchor,current);
        const float dot = (current.x-anchor.x)*(pos.x-current.x)
                        + (current.y-anchor.y)*(pos.y-current.y);
        if (before >= spacing*0.5f && gap >= 2 && p.speed >= 1 &&
            dot < 0.5f*before*gap) append(current);
        const float delta = distance(route[count-1], pos);
        if (delta >= spacing && !(p.speed >= 0 && p.speed < 0.45f && delta < 12))
            append(pos);
    } else if (!match(pos, now)) {
        v.signal = Signal::OffPath;
        current = pos;
        sketch();
        return;
    }
    v.signal = Signal::Good;
    v.stopped = p.speed >= 0 && p.speed < 0.45f;
    lastGood = now;
    current = pos;
    updateSpeed(now, p.speed);
    sketch();
}

void Journey::sketch()
{
    if (!count) return;
    float left = current.x, right = current.x, top = current.y, bottom = current.y;
    for (int i = 0; i < count; ++i) {
        left = std::min(left, route[i].x);
        right = std::max(right, route[i].x);
        bottom = std::min(bottom, route[i].y);
        top = std::max(top, route[i].y);
    }
    const float scale = std::min(134.f / std::max(30.f, right-left), 92.f / std::max(30.f, top-bottom));
    auto plot = [&](Point p) -> MapPoint {
        return {static_cast<int8_t>((p.x-(left+right)/2)*scale),
                static_cast<int8_t>(((top+bottom)/2-p.y)*scale)};
    };
    v.points = std::min(static_cast<int>(sizeof(v.map)/sizeof(v.map[0])), count);
    for (int i = 0; i < v.points; ++i)
        v.map[i] = plot(route[i * (count-1) / std::max(1, v.points-1)]);
    v.here = plot(current);
}

bool Journey::finishHere(int now)
{
    if ((v.leg != Leg::Out && v.leg != Leg::Back) || v.covered < 25) return false;
    v.leg = Leg::Home;
    v.now = now;
    v.forecast = {};
    v.endedEarly = true;
    return true;
}

Cue Journey::tick(int now)
{
    if (v.endedEarly) return Cue::None;
    if (v.leg != Leg::Home) v.now = now;
    if (now - lastFix > 5) lose();
    if (v.leg == Leg::Ready) return Cue::None;
    const float length = route[count-1].station;
    const float tail = v.leg == Leg::Out ? distance(current, route[count-1]) : 0;
    const float remaining = progress + tail;
    v.covered = rounded(v.leg == Leg::Out ? remaining : 2*length-progress);
    v.remaining = rounded(remaining);
    if (v.leg == Leg::Home) {
        v.forecast = {};
        if (arrived) return Cue::None;
        arrived = true;
        return Cue::Arrived;
    }
    const Signal was = previous;
    previous = v.signal;
    if (v.signal != Signal::Good) {
        v.forecast = {};
        if (was != Signal::Good) return Cue::None;
        return v.signal == Signal::Lost ? Cue::Lost : Cue::OffPath;
    }
    v.forecast = predict(now, v.deadline, v.prefs.reserve, remaining,
                         v.prefs.walk, v.runPace, v.leg == Leg::Back, v.prefs.finish,
                         v.climb*ClimbCost);
    const Forecast& f = v.forecast;
    if (v.leg == Leg::Out && !runAlert && f.runSlack <= 20) {
        walkAlert = runAlert = true;
        return Cue::RunTurn;
    }
    if (v.leg == Leg::Out && !walkAlert && f.planSlack <= 30 && v.prefs.finish != Finish::MaxRun) {
        walkAlert = true;
        return Cue::WalkTurn;
    }
    if (v.leg == Leg::Back) {
        if (walkReady && f.walkSlack < -15) walkReady = false;
        if (!walkReady && f.advice == Advice::Walk) {
            walkReady = true;
            return Cue::WalkNow;
        }
    }
    return Cue::None;
}
} // namespace Walk
