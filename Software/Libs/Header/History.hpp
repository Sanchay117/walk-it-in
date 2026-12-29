#pragma once

#include "Journey.hpp"
#include "SDK/Interfaces/IFileSystem.hpp"
#include <ctime>

namespace Walk {

// Serial local calendar days. No UTC offset or fixed-length day assumption
// is needed to compare dates in different months or on either side of DST.
int civilDay(const std::tm& local);

struct Outing {
    int32_t day = 0, month = 0, date = 0, time = 0;
    int32_t elapsed = 0, margin = 0;
    int32_t runMetres = 0, walkMetres = 0, runSeconds = 0, walkSeconds = 0;
    int32_t climbed = 0, returned = 0, fitSaved = 0;
    int metres() const { return runMetres + walkMetres; }
};

struct Week {
    int32_t days = 0, count = 0, onTime = 0, runMetres = 0, walkMetres = 0;
};

struct Progress {
    Week week;
    Outing outing;
    int current = 0, best = 0, total = 0, index = 0, weekday = 0;
};

class Motion {
public:
    void start(int now);
    void sample(const View& v, float speed);
    Outing result(const View& v, const std::tm& local, bool returned) const;
private:
    int lastTime = 0, lastDistance = 0, pendingSeconds = 0;
    float run = 0, walk = 0;
    int runTime = 0, walkTime = 0;
};

class History {
public:
    static constexpr int Capacity = 32;
    explicit History(SDK::Interface::IFileSystem& filesystem) : fs(filesystem) {}
    void load();
    bool add(const Outing& entry);
    Progress get(int today, int index = 0) const;

private:
    // Fixed-size, versioned disk format. Keep both copies in the service's
    // static storage. No GPS coordinates are stored here.
    struct Book {
        uint32_t version = 1, sequence = 0;
        int32_t count = 0, lastDay = 0, current = 0, best = 0;
        Week week;
        Outing entries[Capacity];
        uint32_t check = 0;
    };
    SDK::Interface::IFileSystem& fs;
    Book books[2]{};
    unsigned active = 0;
    bool read(unsigned slot);
    static uint32_t checksum(const Book& book);
};
} // namespace Walk
