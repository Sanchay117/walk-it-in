#include "Demo.hpp"
#include "Journey.hpp"
#include "AppConfigFields.hpp"
#include "KernelTestDoubles.hpp"
#include <gtest/gtest.h>
#include <cmath>
using namespace Walk;
using SDK::TestSupport::KernelFixture;

TEST(Forecast, TwoWaysHomeAndCoffeeStop)
{
    int target = 8 * 3600;
    auto f = predict(target - 1200, target, 2, 1500, 720, 360, false);
    EXPECT_EQ(f.runAt, target - 660);
    EXPECT_EQ(f.walkAt, target - 120);
    EXPECT_EQ(f.walkSlack, 0);
    EXPECT_EQ(f.advice, Advice::LastWalk);
    f = predict(target - 1020, target, 2, 1500, 720, 360, true);
    EXPECT_EQ(f.runFirst, 500);
    EXPECT_EQ(f.advice, Advice::Run);
    EXPECT_EQ(predict(target - 840, target, 2, 1000, 720, 360, true).advice, Advice::Walk);
}

TEST(Forecast, MidnightBufferAndLateAreDistinct)
{
    auto f = predict(86220, 86700, 0, 600, 720, 360, true);
    EXPECT_EQ(f.walkAt, 86652);
    EXPECT_EQ(f.advice, Advice::Walk);
    EXPECT_EQ(predict(0, 400, 2, 1000, 720, 360, true).advice, Advice::Tight);
    EXPECT_EQ(predict(0, 359, 0, 1000, 720, 360, false).advice, Advice::Late);
}

struct Run : testing::Test {
    Journey j;
    void pos(int sec, float east, float north = 0, float speed = 2.8f)
    {
        j.fix(sec, {north/111195.f, east/111195.f, speed, 3});
    }
    void SetUp() override {
        j.reset({});
        EXPECT_FALSE(j.start(0, 600));
        pos(0, 0);
        EXPECT_FALSE(j.start(0, 120));
        ASSERT_TRUE(j.start(0, 600));
    }
};

TEST_F(Run, RecordingIgnoresOldOrRejectedGps)
{
    j.tick(0);
    EXPECT_TRUE(j.freshPosition());
    j.tick(1);
    EXPECT_FALSE(j.freshPosition());
    pos(1,3);
    EXPECT_TRUE(j.freshPosition());
    j.lose();
    EXPECT_FALSE(j.freshPosition());
    pos(2,200);
    j.tick(2);
    EXPECT_EQ(j.view().signal,Signal::Gap);
    EXPECT_FALSE(j.freshPosition());
}

TEST_F(Run, FollowsBendsRatherThanTheChord)
{
    for (int i = 1; i <= 25; ++i) pos(i, 4*i);
    for (int i = 26; i <= 50; ++i) pos(i, 100, (i-25)*4);
    ASSERT_TRUE(j.turn(50));
    j.tick(50);
    EXPECT_NEAR(j.view().remaining, 200, 3);
    for (int i = 51; i <= 75; ++i) pos(i, 100, (75-i)*4);
    j.tick(75);
    EXPECT_NEAR(j.view().remaining, 100, 3);
    for (int i = 76; i < 97; ++i) pos(i, (100-i)*4);
    pos(97, 12);
    EXPECT_EQ(j.tick(97), Cue::Arrived);
    EXPECT_EQ(j.view().leg, Leg::Home);
    EXPECT_EQ(j.tick(120), Cue::None);
    EXPECT_EQ(j.view().now, 97);
}

TEST_F(Run, StopSpendsTimeAndAlertsOnlyOnce)
{
    EXPECT_FALSE(j.turn(0));
    for (int i=1; i<=100; ++i) pos(i, i*4, 0, 4);
    j.tick(100);
    EXPECT_TRUE(j.view().learned);
    EXPECT_EQ(j.view().runPace, 250);
    pos(165, 400, 0, 0);
    EXPECT_EQ(j.tick(165), Cue::WalkTurn);
    pos(172, 400, 0, 0);
    EXPECT_EQ(j.tick(172), Cue::None);
    EXPECT_EQ(j.view().runPace, 250);
    pos(365, 400, 0, 0);
    EXPECT_EQ(j.tick(365), Cue::RunTurn);
    EXPECT_EQ(j.tick(366), Cue::None);
}

TEST_F(Run, LostFixAndBadJumpsHideEstimates)
{
    for (int i=1; i<=20; ++i) pos(i, i*3);
    j.tick(20);
    EXPECT_EQ(j.tick(26), Cue::Lost);
    EXPECT_EQ(j.view().forecast.walkAt, 0);
    EXPECT_FALSE(j.turn(26));
    pos(27, 700);
    j.tick(27);
    EXPECT_EQ(j.view().signal, Signal::Gap);
    pos(28, 65);
    ASSERT_TRUE(j.turn(28));
    pos(35, 66, 35);
    j.tick(35);
    EXPECT_EQ(j.view().signal, Signal::OffPath);
    EXPECT_EQ(j.view().forecast.runAt, 0);
    pos(40, 56, 3);
    j.tick(40);
    EXPECT_EQ(j.view().signal, Signal::Good);
    EXPECT_NEAR(j.view().remaining, 56, 1);
}

TEST_F(Run, WalkCueWhenRunningBuysEnoughTime)
{
    for (int i=1; i<=200; ++i) pos(i, 3*i);
    ASSERT_TRUE(j.turn(200));
    j.tick(200);
    EXPECT_EQ(j.view().forecast.advice, Advice::Run);
    int cues=0;
    for (int t=201; t<=365; ++t) {
        pos(t, 600-(t-200)*3);
        if (j.tick(t)==Cue::WalkNow) ++cues;
    }
    EXPECT_EQ(cues, 1);
    EXPECT_EQ(j.view().forecast.advice, Advice::Walk);
}

TEST_F(Run, CompactionPreservesDistance)
{
    for (int i=1; i<=5000; ++i) pos(i, i*4);
    ASSERT_TRUE(j.turn(5000));
    j.tick(5000);
    EXPECT_NEAR(j.view().remaining, 20000, 3);
    EXPECT_LE(j.view().points, 48);
}

TEST(Settings, DefaultsAndCustomValues)
{
    KernelFixture fixture;
    Settings save(fixture.kernel);
    EXPECT_EQ(save.read().walk, 720);
    EXPECT_TRUE(save.write({840, 300, 4, false}));
    auto loaded = Settings(fixture.kernel).read();
    EXPECT_EQ(loaded.reserve, 4);
    EXPECT_EQ(loaded.run, 300);
    EXPECT_EQ(loaded.walk, 840);
    EXPECT_FALSE(loaded.buzz);
}

TEST(Settings, FirstUsePreservesExistingPacesAndGpsLock)
{
    KernelFixture fixture;
    fixture.fileSystem.seedFile("preferences.json",
        R"({"schema":1,"values":{"walk":825,"run":390,"reserve":3,"buzz":false,"finish":2,"goal":5,"fit":true}})");
    Settings settings(fixture.kernel);
    auto p=settings.read();
    ASSERT_FALSE(p.guideSeen);
    ASSERT_EQ(p.walk,825);
    Journey j;
    j.reset(p);
    j.fix(1,{0,0,0,5});
    p.guideSeen=true;
    ASSERT_TRUE(settings.write(p));
    auto loaded=Settings(fixture.kernel).read();
    EXPECT_TRUE(loaded.guideSeen);
    EXPECT_EQ(loaded.walk,825);
    EXPECT_EQ(loaded.run,390);
    EXPECT_TRUE(loaded.fit);
    EXPECT_FALSE(loaded.buzz);
    j.configure(loaded);
    EXPECT_TRUE(j.start(2,1000));
}

TEST(Settings, MissingOrCorruptIsRecoverable)
{
    KernelFixture fixture;
    fixture.fileSystem.seedFile("preferences.json", "{bad}");
    Settings s(fixture.kernel);
    EXPECT_EQ(s.read().reserve, 2);
    fixture.fileSystem.failWritesAfterBytes = 0;
    EXPECT_FALSE(s.write({900, 340, 1, true}));
}

TEST(Demo, FullTripThroughTheCrossing)
{
    Demo d;
    Journey j;
    d.begin(j,true);
    EXPECT_EQ(d.target(20000),568);
    EXPECT_EQ(d.target(30000),751);
    int turns = 0, walks = 0, arrivals = 0;
    for (int i = 1; i <= d.target(71000) && j.view().leg != Leg::Home; ++i) {
        const Cue c = d.advance(j);
        ASSERT_EQ(j.view().signal,Signal::Good);
        if (c == Cue::WalkTurn) ++turns;
        if (c == Cue::WalkNow) ++walks;
        if (c == Cue::Arrived) ++arrivals;
        EXPECT_NE(c,Cue::RunTurn);
        const auto& v = j.view();
        if (i == 568) {
            EXPECT_TRUE(v.stopped);
            EXPECT_EQ(v.forecast.advice,Advice::LastWalk);
            EXPECT_NEAR(v.remaining,1500,1);
        }
        if (i == 751) {
            EXPECT_EQ(v.leg,Leg::Back);
            EXPECT_NEAR(v.forecast.runFirst,497,2);
            EXPECT_EQ(v.forecast.advice,Advice::Run);
        }
    }
    EXPECT_EQ(turns,1);
    EXPECT_EQ(walks,1);
    EXPECT_EQ(arrivals,1);
    EXPECT_EQ(j.view().leg,Leg::Home);
    EXPECT_NEAR(j.view().covered,3000,2);
    EXPECT_GE(j.view().deadline-j.view().now,120);
}

TEST(Demo, CanTurnEarly)
{
    Demo d;
    Journey j;
    d.begin(j,false);
    for (int t=0; t<90; ++t) d.advance(j);
    ASSERT_TRUE(j.turn(j.view().now));
    EXPECT_EQ(j.tick(j.view().now),Cue::WalkNow);
    while (d.position() < 400 && j.view().leg != Leg::Home) d.advance(j);
    EXPECT_EQ(j.view().leg, Leg::Home);
    EXPECT_NEAR(j.view().covered,500,2);
    EXPECT_FALSE(j.view().prefs.buzz);
}

TEST_F(Run, CrossingDoesNotJumpHome)
{
    for (int t=1; t<=25; ++t) pos(t,4*t);
    for (int t=26; t<=50; ++t) pos(t,100,4*(t-25));
    for (int t=51; t<=75; ++t) pos(t,4*(75-t),100);
    for (int t=76; t<=100; ++t) pos(t,0,4*(100-t));
    for (int t=101; t<=125; ++t) pos(t,0,-4*(t-100));
    ASSERT_TRUE(j.turn(125));
    for (int t=126; t<=150; ++t) pos(t,0,-4*(150-t));
    j.tick(150);
    EXPECT_EQ(j.view().leg, Leg::Back);
    EXPECT_NEAR(j.view().remaining,400,3);
}

TEST_F(Run, AccuracyAndInvalidCoordinates)
{
    j.fix(1,{0,0,3,45});
    EXPECT_EQ(j.tick(1),Cue::Lost);
    j.fix(2,{NAN,0,3,4});
    EXPECT_EQ(j.tick(2),Cue::None);
    EXPECT_EQ(j.view().signal,Signal::Lost);
    pos(3,10);
    j.tick(3);
    EXPECT_EQ(j.view().signal,Signal::Good);
    EXPECT_NEAR(j.view().remaining,10,1);
}

TEST_F(Run, ShortReturnDoesNotTriggerAnOutboundAlarm)
{
    for (int i=1; i<=20; ++i) pos(i,i*3);
    ASSERT_TRUE(j.turn(20));
    pos(450,58);
    EXPECT_EQ(j.tick(450),Cue::None);
    EXPECT_EQ(j.view().forecast.advice,Advice::Run);
}

TEST_F(Run, FailedTurnDoesNotAddStationaryDistance)
{
    for (int t=1;t<=50;++t) {
        pos(t,t%2 == 0 ? 0 : 4,0,0);
        EXPECT_FALSE(j.turn(t));
    }
    j.tick(50);
    EXPECT_EQ(j.view().remaining,0);
}

TEST(Plans, OutboundIncludesEveryExtraMetreOnTheWayBack)
{
    auto f = predict(0,1380,2,1500,720,360,false);
    EXPECT_EQ(f.planSlack,180);
    EXPECT_EQ(f.extraSeconds,60);
    EXPECT_EQ(f.extraMetres,166);
    EXPECT_EQ(predict(60,1380,2,1500,720,360,false).extraSeconds,40);
    auto max = predict(0,1380,2,1500,720,360,false,Finish::MaxRun);
    EXPECT_EQ(max.extraSeconds,360);
    EXPECT_EQ(max.extraMetres,1000);
}

TEST(Plans, WalkTargetsAreLimitedByDistanceAndDeadline)
{
    auto last = predict(0,2000,0,1600,750,360,true,Finish::LastKm);
    EXPECT_EQ(last.runFirst,600);
    EXPECT_EQ(last.advice,Advice::Run);
    auto five = predict(0,2000,0,1600,750,360,true,Finish::FiveMinutes);
    EXPECT_EQ(five.runFirst,1200);
    EXPECT_EQ(predict(0,2000,0,399,750,360,true,Finish::FiveMinutes).advice,Advice::Walk);
    EXPECT_EQ(predict(0,576,0,1600,750,360,true,Finish::LastKm).runFirst,1600);
    EXPECT_EQ(predict(0,2000,0,400,750,360,true,Finish::MaxRun).runFirst,400);
    // Outbound extension spends 108 s to reach 1 km and 72 s on another 100 m.
    auto cross = predict(0,828,0,900,720,360,false,Finish::LastKm);
    EXPECT_EQ(cross.extraMetres,200);
    EXPECT_EQ(cross.extraSeconds,72);
}

TEST(Settings, CooldownPersists)
{
    KernelFixture fixture;
    Preferences p;
    p.finish = Finish::LastKm;
    ASSERT_TRUE(Settings(fixture.kernel).write(p));
    EXPECT_EQ(Settings(fixture.kernel).read().finish,Finish::LastKm);
}

TEST(Elevation, ValleyKeepsClimbAndRetracingSpendsIt)
{
    Journey j;
    j.reset({});
    auto point = [&](int t,int m) {
        j.fix(t,{0,m/111195.f,4,3,100.f-0.15f*std::min(m,400-m)});
        j.tick(t);
    };
    point(0,0);
    ASSERT_TRUE(j.start(0,1200));
    for (int t=1; t<=100; ++t) point(t,t*4);
    int climb = j.view().climb;
    EXPECT_NEAR(climb,30,5);
    EXPECT_NEAR(j.ascentOut(),30,6);
    const auto& p = j.view().forecast;
    EXPECT_EQ(p.walkAt,100+288+climb*ClimbCost);
    EXPECT_LT(p.extraSeconds,predict(100,1200,2,400,720,250,false).extraSeconds);
    ASSERT_TRUE(j.turn(100));
    for (int t=101;t<=175;++t) point(t,(200-t)*4);
    EXPECT_GT(j.view().climb,0);
    EXPECT_LT(j.view().climb,climb);
    for (int t=176;t<=200;++t) point(t,(200-t)*4);
    EXPECT_EQ(j.view().climb,0);
}

TEST(Elevation, FlatJitterInvalidAndIsolatedSpikesDoNotChargeTime)
{
    Journey j;
    j.reset({});
    j.fix(0,{0,0,3,5,30});
    ASSERT_TRUE(j.start(0,1200));
    for (int t=1; t<=100; ++t) {
        float alt = t==60 ? NAN : t==80 ? -140.f : t%2 ? 31.f : 29.f;
        j.fix(t,{0,3*t/111195.f,3,5,alt});
    }
    j.tick(100);
    EXPECT_EQ(j.view().climb,0);
    auto f = predict(0,1200,2,1500,720,360,true,Finish::WalkHome,180);
    EXPECT_EQ(f.runFirst,500);
    EXPECT_EQ(f.planSlack,-180);
}
