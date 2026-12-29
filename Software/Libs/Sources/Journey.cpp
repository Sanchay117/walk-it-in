#include "Journey.hpp"
#include <algorithm>
#include <cmath>

namespace Walk {
namespace {
constexpr float MetresPerDegree = 111195.f;
int rounded(float metres) { return static_cast<int>(metres + 0.5f); }
float clamp(float x, float low, float high) { return std::max(low, std::min(x, high)); }
uint8_t sector(float east, float north)
{
    if (std::fabs(east) <= 0.414214f*std::fabs(north)) return north>=0 ? 0 : 4;
    if (std::fabs(north) <= 0.414214f*std::fabs(east)) return east>=0 ? 2 : 6;
    return east>=0 ? (north>=0 ? 1 : 3) : (north>=0 ? 7 : 5);
}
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
    configure(prefs);
    count = samples = 0;
    spacing = 6;
    progress = runningSpeed = 0;
    walkSamples = walkIndex = 0;
    walkingSpeed = 0;
    usedWalk = usedRun = false;
    lastWalk = -100;
    lastSpeed = lastFix = lastGood = -100;
    walkAlert = runAlert = walkReady = arrived = runAgain = false;
    changeSince = -1;
    gapOpen = hadOutage = false;
    stableFixes = 0;
    candidateAt = -1;
    previous = Signal::Searching;
    current = {};
    elevationReady = false;
    trend = 0;
    ascent = descent = anchorStation = 0;
}

void Journey::configure(Preferences prefs)
{
    // Editing settings before departure must preserve a fresh GPS lock.
    if (v.leg != Leg::Ready) return;
    v.prefs = prefs;
    v.runPace = prefs.run;
    v.walkPace = prefs.walk;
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
    anchorAccuracy = latest.accuracy;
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

bool Journey::connectGap(int now)
{
    // The user must explicitly confirm that the missed section was straight.
    if (v.leg != Leg::Out || v.signal != Signal::Gap || !v.canConnect ||
        now-lastFix>2 || now-lastGood>120) return false;
    if (distance(current,route[count-1])>0) append(current);
    current = toLocal(latest);
    anchorAccuracy = latest.accuracy;
    current.climb = descent;
    append(current);
    elevationReady = false;
    trend = 0;
    lastGood = now;
    v.signal = Signal::Good;
    v.deviation = 0;
    v.stopped = latest.speed>=0 && latest.speed<0.45f;
    v.estimated = true;
    gapOpen = hadOutage = v.canConnect = false;
    stableFixes = 0;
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
            v.direction = sector(a.x+t*dx-p.x,a.y+t*dy-p.y);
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

bool runningSample(const Preferences& prefs, float speed)
{
    // Max run is an explicit intention to run the entire route. For mixed
    // outings allow slow jogs above walking speed, including close manual paces.
    if (prefs.finish == Finish::MaxRun) return speed >= 0.6f;
    // The configured speeds remain the reference between gaits. A learned
    // pace must not move the boundary and start training the other gait.
    const float midway = 0.5f*(1000.f/prefs.walk + 1000.f/prefs.run);
    return speed >= std::min(1.75f,midway);
}

void Journey::updateWalk(int now, float speed)
{
    if (now==lastWalk || v.prefs.finish==Finish::MaxRun || speed<0.45f) return;
    if (now-lastWalk>5 || lastSpeed>lastWalk) {
        walkSamples = walkIndex = 0;
    }
    lastWalk = now;
    walkWindow[walkIndex] = speed;
    walkIndex = (walkIndex+1)%5;
    walkSamples = std::min(10,walkSamples+1);
    if (walkSamples<5) return;

    // A single sluggish fix at a crossing should not trigger a run alert.
    // Smooth the median of the last five qualifying walking readings.
    float ordered[5];
    std::copy_n(walkWindow,5,ordered);
    std::sort(ordered,ordered+5);
    walkingSpeed = walkSamples==5 ? ordered[2] : walkingSpeed+0.25f*(ordered[2]-walkingSpeed);
    const int measured = std::max(v.runPace+15,rounded(1000.f/walkingSpeed));
    if (measured>v.walkPace || walkSamples>=10) {
        v.walkPace = measured;
        usedWalk = true;
    }
}

void Journey::updateSpeed(int now, float speed)
{
    if (now==lastSpeed || now==lastWalk || latest.accuracy>15 ||
        !(speed>=0.45f && speed<=6.7f)) return;
    if (!runningSample(v.prefs,speed)) {
        updateWalk(now,speed);
        return;
    }
    // Recalibrate after a long pause. Retain the previous estimate until
    // enough new samples arrive, and identify its source on the watch.
    if (now - lastSpeed > 15) samples = 0;
    lastSpeed = now;
    samples = std::min(10, samples+1);
    runningSpeed += (speed - runningSpeed) / samples;
    const int measured = rounded(1000.f / runningSpeed);
    // Accept slower estimates early. Avoid promising extra time on a sprint
    // or a single bad sample. A full ten seconds unlocks faster estimates.
    if (samples >= 10 || (samples >= 3 && measured > v.runPace)) {
        v.runPace = measured;
        usedRun = true;
    }
    if (v.prefs.finish!=Finish::MaxRun) v.walkPace = std::max(v.walkPace,v.runPace+15);
    v.learned = samples >= 10;
}

void Journey::lose()
{
    v.canConnect = false;
    stableFixes = 0;
    if (v.leg == Leg::Out) hadOutage = true;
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
    if (v.leg == Leg::Out && now-lastFix>5) hadOutage = true;
    lastFix = now;
    latest = p;
    if (v.leg == Leg::Ready) { v.signal = Signal::Good; return; }
    Point pos = toLocal(p);
    const bool missing = !(p.speed >= 0 && p.speed <= 8.f);
    const bool stopped = !missing && p.speed < 0.45f;
    // With no speed reading the best evidence of motion is displacement
    // beyond both fixes' uncertainty. Keep the anchor fixed so real, slow
    // progress accumulates instead of being discarded one sample at a time.
    const float uncertainty = std::max(6.f,std::max(anchorAccuracy,p.accuracy));
    const float displacement = distance(pos,current);
    const bool uncertain = missing && displacement <= uncertainty;
    // Freeze both legs while stationary. Use new fixes for signal status,
    // but don't move the route's tail, match progress or trigger arrival.
    if ((stopped || uncertain) && !gapOpen && v.signal != Signal::OffPath &&
        displacement <= (hadOutage ? 12.f : 35.f)) {
        v.stopped = stopped;
        v.signal = Signal::Good;
        hadOutage = false;
        lastGood = now;
        return;
    }
    if (v.leg == Leg::Out) {
        // Keep the last trusted position fixed until the runner returns or
        // confirms a plausible short, straight segment after an outage.
        const float gap = displacement;
        const float limit = gapOpen || hadOutage ? 12.f :
                            std::min(35.f, (missing ? std::max(12.f,uncertainty) : 12.f)
                                          + 8.f * (now-lastGood));
        if (gap > limit) {
            gapOpen = true;
            v.signal = Signal::Gap;
            v.deviation = rounded(gap);
            v.direction = sector(current.x-pos.x,current.y-pos.y);
            const int elapsed = now-lastGood;
            if (!hadOutage || elapsed<5 || elapsed>120 || gap>150 ||
                gap > 8.f*elapsed+5 || p.accuracy>15) {
                stableFixes = 0;
            } else if (candidateAt != now) {
                if (now-candidateAt>2 || distance(candidatePoint,pos)>12.f)
                    stableFixes = 0;
                ++stableFixes;
                candidateAt = now;
                candidatePoint = pos;
            }
            v.canConnect = stableFixes >= 3;
            sketch();
            return;
        }
        gapOpen = hadOutage = v.canConnect = false;
        stableFixes = 0;
        v.deviation = 0;
        if (stopped || uncertain) pos = current;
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
        if (delta >= spacing) append(pos);
    } else if (!match(pos, now)) {
        v.signal = Signal::OffPath;
        current = pos;
        sketch();
        return;
    }
    v.signal = Signal::Good;
    v.stopped = stopped;
    lastGood = now;
    current = pos;
    anchorAccuracy = p.accuracy;
    updateSpeed(now, p.speed);
    sketch();
}

void Journey::sketch()
{
    if (!count) return;
    const Point location = v.signal == Signal::Gap ? toLocal(latest) : current;
    float left = std::min(current.x,location.x), right = std::max(current.x,location.x);
    float top = std::max(current.y,location.y), bottom = std::min(current.y,location.y);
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
    v.here = plot(location);
    v.anchor = plot(current);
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
    if (now-lastFix>2 || now-lastGood>120) v.canConnect = false;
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
    const bool noSpeed = !(latest.speed >= 0 && latest.speed <= 8.f);
    v.walkSource = noSpeed ? PaceSource::NoSpeed :
                   !walkSamples ? PaceSource::Set :
                   now-lastWalk > 5 ? (usedWalk ? PaceSource::Recent : PaceSource::Set) :
                   walkSamples>=10 ? PaceSource::Live : PaceSource::Learning;
    v.runSource = noSpeed ? PaceSource::NoSpeed :
                  !samples ? PaceSource::Set :
                  now-lastSpeed > 5 ? (usedRun ? PaceSource::Recent : PaceSource::Set) :
                  v.learned ? PaceSource::Live : PaceSource::Learning;
    if (v.signal != Signal::Good) {
        v.forecast = {};
        changeSince = -1;
        if (was != Signal::Good) return Cue::None;
        return v.signal == Signal::Lost ? Cue::Lost : Cue::OffPath;
    }
    v.forecast = predict(now, v.deadline, v.prefs.reserve, remaining,
                         v.walkPace, v.runPace, v.leg == Leg::Back, v.prefs.finish,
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
        // The return plan can change after a stop. Require a sustained
        // reversal and a meaningful deficit before interrupting the walker.
        const bool walking = f.advice == Advice::Walk;
        if (walking == walkReady) {
            changeSince = -1;
            return Cue::None;
        }
        if (changeSince < 0) changeSince = now;
        if (walking && (!runAgain || now-changeSince >= 5)) {
            walkReady = true;
            changeSince = -1;
            return Cue::WalkNow;
        }
        if (!walking && now-changeSince >= 3 && (f.walkSlack <= -5 || f.runFirst >= 15)) {
            walkReady = false;
            runAgain = true;
            changeSince = -1;
            return Cue::RunAgain;
        }
    }
    return Cue::None;
}
} // namespace Walk
