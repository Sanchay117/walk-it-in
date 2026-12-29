#include "History.hpp"
#include <algorithm>
#include <cstddef>
#include <cmath>

namespace Walk {
namespace {
const char* const files[] = {"history-a.bin","history-b.bin"};
int weekday(int day) { return (day+3)%7; } // 1970-01-01 was Thursday
int monday(int day) { return day-weekday(day); }
int leaps(int year) { return year/4 - year/100 + year/400; }
}

int civilDay(const std::tm& local)
{
    const int year = 1900+local.tm_year;
    return 365*(year-1970)+leaps(year-1)-leaps(1969)+local.tm_yday;
}

void Motion::start(int now)
{
    *this = {};
    lastTime = now;
}

void Motion::sample(const View& v, float speed)
{
    int dt = v.now-lastTime;
    if (dt <= 0) return;
    const int delta = std::max(0,v.covered-lastDistance);
    lastDistance = v.covered;
    lastTime = v.now;
    if (dt > 5 || v.signal != Signal::Good) {
        pendingSeconds = 0;
        return;
    }
    if (speed < 0 || speed > 8 || !std::isfinite(speed)) {
        // The route can hold several uncertain fixes before accepting movement.
        // Use the whole interval so a slow walk never looks like a sprint.
        pendingSeconds += dt;
        if (!delta) return;
        dt = std::min(pendingSeconds,std::max(1,static_cast<int>(delta/0.45f)));
        speed = std::min(8.f,static_cast<float>(delta)/dt);
    }
    pendingSeconds = 0;
    if (runningSample(v.prefs,speed)) {
        run += speed*dt;
        runTime += dt;
    } else if (speed >= 0.45f) {
        walk += speed*dt;
        walkTime += dt;
    }
}

Outing Motion::result(const View& v, const std::tm& local, bool returned) const
{
    Outing e;
    e.day = civilDay(local);
    e.month = local.tm_mon+1;
    e.date = local.tm_mday;
    e.time = v.now%86400;
    e.elapsed = v.now-v.started;
    e.margin = v.deadline-v.now;
    e.returned = returned;
    e.runSeconds = runTime;
    e.walkSeconds = walkTime;
    // Apportion route metres by the integrated speed of each gait. Route
    // matching and Doppler speed are independent and can disagree slightly.
    const int metres = run+walk > 0 ? std::max(0,v.covered) : 0;
    e.runMetres = run+walk > 0 ? static_cast<int>(metres*run/(run+walk)+0.5f) : 0;
    e.walkMetres = metres-e.runMetres;
    return e;
}

uint32_t History::checksum(const Book& book)
{
    // Detect a torn flash write before trusting its counters.
    const auto* bytes = reinterpret_cast<const unsigned char*>(&book);
    uint32_t value = 2166136261u;
    for (size_t i=0;i<offsetof(Book,check);++i) value = (value^bytes[i])*16777619u;
    return value;
}

bool History::read(unsigned slot)
{
    auto& data = books[slot];
    auto file = fs.file(files[slot]);
    if (!file || !file->exist() || !file->open()) return false;
    size_t n = 0;
    bool ok = file->size() == sizeof(data) &&
              file->read(reinterpret_cast<char*>(&data),sizeof(data),n);
    file->close();
    return ok && n == sizeof(data) && data.version == 1 && data.count >= 1 &&
           data.count <= Capacity && checksum(data) == data.check;
}

void History::load()
{
    bool a = read(0), b = read(1);
    active = b && (!a || books[1].sequence > books[0].sequence) ? 1 : 0;
    if (!a && !b) books[0] = Book{};
}

bool History::add(const Outing& e)
{
    if (e.day < 0 || e.metres() < 25 || e.elapsed <= 0) return false;
    const unsigned target = 1-active;
    auto& data = books[target];
    data = books[active];
    if (data.count == 0 || monday(e.day) != monday(data.lastDay)) data.week = {};
    if (data.count == 0 || e.day != data.lastDay)
        data.current = data.count && e.day == data.lastDay+1 ? data.current+1 : 1;
    data.best = std::max(data.current,data.best);
    data.lastDay = e.day;
    data.week.days |= 1<<weekday(e.day);
    ++data.week.count;
    if (e.returned && e.margin >= 0) ++data.week.onTime;
    data.week.runMetres += e.runMetres;
    data.week.walkMetres += e.walkMetres;
    data.count = std::min<int>(Capacity,data.count+1);
    for (int i=data.count-1;i>0;--i) data.entries[i] = data.entries[i-1];
    data.entries[0] = e;
    ++data.sequence;
    data.check = checksum(data);

    auto file = fs.file(files[target]);
    if (!file || !file->open(true,true)) return false;
    size_t n = 0;
    bool ok = file->write(reinterpret_cast<const char*>(&data),sizeof(data),n) &&
              n == sizeof(data) && file->flush();
    if (!file->close() || !ok) return false;
    active = target;
    return true;
}

Progress History::get(int today, int index) const
{
    Progress p;
    const auto& data = books[active];
    p.weekday = weekday(today);
    p.total = data.count;
    if (!p.total) return p;
    p.index = std::max(0,std::min(index,p.total-1));
    p.outing = data.entries[p.index];
    p.best = data.best;
    if (today == data.lastDay || today == data.lastDay+1) p.current = data.current;
    if (monday(today) == monday(data.lastDay)) p.week = data.week;
    return p;
}
} // namespace Walk
