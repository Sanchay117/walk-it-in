#include "History.hpp"
#include "KernelTestDoubles.hpp"
#include <gtest/gtest.h>
using namespace Walk;
using SDK::TestSupport::KernelFixture;

namespace {
Outing trip(int day, int spare = 30) {
    Outing e;
    e.day = day;
    e.elapsed = 901;
    e.runMetres = 1000;
    e.walkMetres = 500;
    e.returned = 1;
    e.margin = spare;
    return e;
}
}

TEST(History, LateDaysAndRepeatedDays)
{
    KernelFixture k;
    History h(k.fileSystem);
    h.load();
    EXPECT_EQ(h.get(4).total,0);
    ASSERT_TRUE(h.add(trip(4)));
    ASSERT_TRUE(h.add(trip(4)));
    ASSERT_TRUE(h.add(trip(5,-30)));
    const auto p = h.get(6);
    EXPECT_EQ(p.week.days,3);
    EXPECT_EQ(p.current,2);
    EXPECT_EQ(p.week.count,3);
    EXPECT_EQ(p.week.onTime,2);
    EXPECT_EQ(p.week.runMetres,3000);
    EXPECT_EQ(p.week.walkMetres,1500);
    EXPECT_EQ(h.get(7).current,0);
    EXPECT_EQ(h.get(7).best,2);
    EXPECT_EQ(h.get(11).week.count,0);
    ASSERT_TRUE(h.add(trip(11)));
    EXPECT_EQ(h.get(11).current,1);
    EXPECT_EQ(h.get(11).best,2);
}

TEST(History, EndingHereCountsAsActivityButDoesNotEarnOnTimeCredit)
{
    KernelFixture k;
    History h(k.fileSystem);
    auto e = trip(4);
    e.returned = 0;
    ASSERT_TRUE(h.add(e));
    const auto row = h.get(4);
    EXPECT_EQ(row.week.count,1);
    EXPECT_EQ(row.week.days,1);
    EXPECT_EQ(row.week.onTime,0);
    EXPECT_EQ(row.current,1);
}

TEST(History, SundayToMondayAndNewYear)
{
    KernelFixture k;
    History h(k.fileSystem);
    ASSERT_TRUE(h.add(trip(10)));
    ASSERT_TRUE(h.add(trip(11,0)));
    auto p = h.get(11);
    EXPECT_EQ(p.current,2);
    EXPECT_EQ(p.week.count,1);
    EXPECT_EQ(p.week.days,1);
    EXPECT_EQ(p.week.onTime,1);
    std::tm a{},b{};
    a.tm_year=124; a.tm_yday=365;
    b.tm_year=125;
    EXPECT_EQ(civilDay(b)-civilDay(a),1);
}

TEST(History, PersistsAndSurvivesATornWrite)
{
    KernelFixture k;
    History h(k.fileSystem);
    ASSERT_TRUE(h.add(trip(4)));
    ASSERT_TRUE(h.add(trip(5)));
    k.fileSystem.failWritesAfterBytes=10;
    EXPECT_FALSE(h.add(trip(6)));
    History loaded(k.fileSystem);
    loaded.load();
    EXPECT_EQ(loaded.get(6).total,2);
    EXPECT_EQ(loaded.get(6).outing.day,5);
    EXPECT_EQ(loaded.get(6,1).outing.day,4);
}

TEST(History, CapacityDoesNotCapStreak)
{
    KernelFixture k;
    History h(k.fileSystem);
    for (int n=1;n<=60;++n) ASSERT_TRUE(h.add(trip(n)));
    EXPECT_EQ(h.get(60).total,History::Capacity);
    EXPECT_EQ(h.get(60).current,60);
    EXPECT_EQ(h.get(60,1000).outing.day,60-History::Capacity+1);
}

TEST(History, RunningWalkingAndStops)
{
    Motion motion;
    motion.start(5);
    View v;
    v.started=5;
    v.signal=Signal::Good;
    for(int t=6;t<=35;++t) {
        v.now=t;
        float speed=t<=15 ? 3 : t<=25 ? 1 : 0;
        v.covered+=int(speed);
        motion.sample(v,speed);
    }
    auto e = motion.result(v,{},true);
    EXPECT_EQ(e.elapsed,30);
    EXPECT_EQ(e.runMetres,30);
    EXPECT_EQ(e.walkMetres,10);
    EXPECT_EQ(e.runSeconds,10);
    EXPECT_EQ(e.walkSeconds,10);
}
