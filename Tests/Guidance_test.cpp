#include "Journey.hpp"
#include "History.hpp"
#include "AppConfigFields.hpp"
#include "KernelTestDoubles.hpp"
#include <gtest/gtest.h>
using namespace Walk;
using SDK::TestSupport::KernelFixture;

namespace {
void fix(Journey& j, int t, float distance, float speed, float accuracy=3)
{
    j.fix(t, {0,distance/111195.f,speed,accuracy,30});
}
}

TEST(Calibration, TurnInTimeAtSlowAndFastPaces)
{
    for (float speed : {1.2f, 1.5f, 1.8f, 2.f, 2.8f, 4.f, 5.f}) {
        SCOPED_TRACE(speed);
        Journey j;
        Preferences p;
        p.finish=Finish::MaxRun;
        j.reset(p);
        fix(j,0,0,speed);
        ASSERT_TRUE(j.start(0,2400));
        int turn=0;
        for (int t=1; t<2400; ++t) {
            fix(j,t,speed*t,speed);
            if (j.tick(t)==Cue::RunTurn) { turn=t; break; }
        }
        ASSERT_GT(turn,0);
        EXPECT_EQ(j.view().runSource,PaceSource::Live);
        EXPECT_EQ(j.view().walkSource,PaceSource::Set);
        EXPECT_EQ(j.view().walkPace,p.walk);
        EXPECT_NEAR(j.view().runPace,1000.f/speed,1);
        const int expected=j.view().forecast.runAt;
        ASSERT_TRUE(j.turn(turn));
        for (int t=turn+1; t<=2*turn; ++t) {
            fix(j,t,speed*(2*turn-t),speed);
            j.tick(t);
            if (j.view().leg==Leg::Home) break;
        }
        ASSERT_EQ(j.view().leg,Leg::Home);
        EXPECT_NEAR(j.view().now,expected,14);
        EXPECT_LE(j.view().now,2400-120);
    }
}

TEST(Calibration, MixedTripLearnsSlowJogAndIgnoresWalkingOrPoorFixes)
{
    Journey j;
    j.reset({});
    fix(j,0,0,0);
    ASSERT_TRUE(j.start(0,2000));
    for(int t=1;t<=12;++t) { fix(j,t,t*1.2f,1.2f); j.tick(t); }
    EXPECT_EQ(j.view().runSource,PaceSource::Set);
    for(int t=13;t<=24;++t) { fix(j,t,14.4f+(t-12)*1.8f,1.8f); j.tick(t); }
    EXPECT_EQ(j.view().runSource,PaceSource::Live);
    EXPECT_EQ(j.view().runPace,556);
    for(int t=25;t<=45;++t) { fix(j,t,36+(t-24)*3.f,3.f,25); j.tick(t); }
    EXPECT_EQ(j.view().runSource,PaceSource::Recent);
    EXPECT_EQ(j.view().runPace,556);
    fix(j,46,102,3);
    j.tick(46);
    EXPECT_EQ(j.view().runSource,PaceSource::Learning);
    EXPECT_EQ(j.view().runPace,556);
    Motion m;
    m.start(0);
    View v;
    v.signal=Signal::Good;
    for(int t=1;t<=10;++t) {
        v.now=t;
        v.covered=int(1.8f*t);
        m.sample(v,1.8f);
    }
    EXPECT_EQ(m.result(v,{},true).runMetres,18);
}

TEST(Walking, AdaptsAtSeveralPacesAndKeepsTheSavedTarget)
{
    for (float speed : {0.6f,0.8f,1.f,1.2f,1.4f,1.6f}) {
        SCOPED_TRACE(speed);
        Journey j;
        j.reset({});
        fix(j,0,0,0);
        ASSERT_TRUE(j.start(0,3600));
        const int pace = int(1000.f/speed+0.5f);
        for (int t=1;t<=100;++t) {
            fix(j,t,t*speed,speed);
            j.tick(t);
            if (t<5 || (pace<720 && t<10)) EXPECT_EQ(j.view().walkPace,720);
            if (t==5 && pace>720) EXPECT_EQ(j.view().walkPace,pace);
        }
        const auto& v=j.view();
        EXPECT_EQ(v.walkSource,PaceSource::Live);
        EXPECT_EQ(v.walkPace,pace);
        EXPECT_NEAR(v.forecast.walkAt,200,1);
        EXPECT_EQ(v.runPace,360);
        EXPECT_EQ(v.runSource,PaceSource::Set);
        EXPECT_EQ(v.prefs.walk,720);
        j.reset({});
        EXPECT_EQ(j.view().walkPace,720);
        EXPECT_EQ(j.view().walkSource,PaceSource::Set);
    }
}

TEST(Walking, BriefMovementAndDuplicateFixesDoNotCreateALastPace)
{
    Journey j;
    j.reset({});
    fix(j,0,0,0);
    ASSERT_TRUE(j.start(0,2400));
    for (int t=1;t<=4;++t) {
        for (int i=0;i<5;++i) fix(j,t,t,1);
        j.tick(t);
    }
    EXPECT_EQ(j.view().walkSource,PaceSource::Learning);
    EXPECT_EQ(j.view().walkPace,720);
    for (int t=5;t<=12;++t) { fix(j,t,4,0); j.tick(t); }
    EXPECT_EQ(j.view().walkSource,PaceSource::Set);
    for (int t=13;t<=16;++t) { fix(j,t,t-8,1); j.tick(t); }
    EXPECT_EQ(j.view().walkPace,720);
    fix(j,17,9,1);
    j.tick(17);
    EXPECT_EQ(j.view().walkPace,1000);
}

TEST(Walking, SlowReturnTightensForecastAndProducesOneRunWarning)
{
    Journey j;
    j.reset({});
    fix(j,0,0,0);
    ASSERT_TRUE(j.start(0,1260));
    for (int t=1;t<=360;++t) { fix(j,t,t*1000.f/360,1000.f/360); j.tick(t); }
    ASSERT_TRUE(j.turn(360));
    EXPECT_EQ(j.tick(360),Cue::WalkNow);
    EXPECT_NEAR(j.view().forecast.walkAt,1080,1);
    int warnings=0;
    for (int t=361;t<=390;++t) {
        fix(j,t,1360-t,1);
        if (j.tick(t)==Cue::RunAgain) ++warnings;
    }
    const auto& v=j.view();
    EXPECT_EQ(v.walkPace,1000);
    EXPECT_EQ(v.runPace,360);
    EXPECT_NEAR(v.forecast.walkAt,1360,2);
    EXPECT_NEAR(v.forecast.runFirst,344,2);
    EXPECT_EQ(v.forecast.advice,Advice::Run);
    EXPECT_EQ(warnings,1);
}

TEST(Walking, NoisyTransitionsAndStopsCannotContaminateTheOtherPace)
{
    Journey j;
    j.reset({});
    fix(j,0,0,0);
    ASSERT_TRUE(j.start(0,2400));
    for(int t=1;t<=20;++t) {
        fix(j,t,t, t==8 || t==15 ? 0.5f : 1.f);
        j.tick(t);
    }
    EXPECT_EQ(j.view().walkPace,1000);
    for(int t=21;t<=40;++t) {
        fix(j,t,20,0);
        j.tick(t);
    }
    EXPECT_EQ(j.view().walkSource,PaceSource::Recent);
    EXPECT_EQ(j.view().walkPace,1000);
    fix(j,41,21,-1);
    j.tick(41);
    EXPECT_EQ(j.view().walkSource,PaceSource::NoSpeed);
    for (int t=42;t<=53;++t) { fix(j,t,21+t-41,1.5f,22); j.tick(t); }
    EXPECT_EQ(j.view().walkPace,1000);
    for (int t=54;t<=68;++t) { fix(j,t,33+(t-53)*4,4); j.tick(t); }
    EXPECT_EQ(j.view().runPace,250);
    EXPECT_EQ(j.view().walkPace,1000);
    for(int t=69;t<=80;++t) { fix(j,t,93+(t-68)*1.5f,1.5f); j.tick(t); }
    EXPECT_EQ(j.view().walkPace,667);
    EXPECT_EQ(j.view().runPace,250);
}

TEST(Walking, CooldownUsesLearnedWalkForFiveMinutesAndOutboundBudget)
{
    Journey j;
    Preferences prefs;
    prefs.finish=Finish::FiveMinutes;
    j.reset(prefs);
    fix(j,0,0,0);
    ASSERT_TRUE(j.start(0,2400));
    for(int t=1;t<=600;++t) { fix(j,t,t,1); j.tick(t); }
    auto expected=predict(600,2400,2,600,1000,360,false,Finish::FiveMinutes);
    EXPECT_NEAR(j.view().forecast.extraSeconds,expected.extraSeconds,1);
    EXPECT_NEAR(j.view().forecast.planSlack,expected.planSlack,1);
    ASSERT_TRUE(j.turn(600));
    j.tick(600);
    EXPECT_NEAR(j.view().forecast.runFirst,300,1);
}

TEST(Calibration, SlowPaceCanBeSavedWithoutReversingWalkAndRun)
{
    KernelFixture k;
    Preferences p;
    p.run=555;
    ASSERT_TRUE(Settings(k.kernel).write(p));
    EXPECT_EQ(Settings(k.kernel).read().run,555);
    p.run=p.walk;
    EXPECT_FALSE(Settings(k.kernel).write(p));
    EXPECT_EQ(Settings(k.kernel).read().run,555);
}

TEST(GpsRecovery, ShortGapNeedsFreshStableFixesAndExplicitConsent)
{
    Journey j;
    j.reset({});
    fix(j,0,0,0);
    ASSERT_TRUE(j.start(0,1800));
    for (int t=1;t<=12;++t) { fix(j,t,t*3,3); j.tick(t); }
    ASSERT_EQ(j.tick(18),Cue::Lost);
    for (int t=25;t<=27;++t) {
        fix(j,t,80,0);
        j.tick(t);
        EXPECT_EQ(j.view().signal,Signal::Gap);
        EXPECT_EQ(j.view().direction,6);
        EXPECT_EQ(j.view().deviation,44);
        EXPECT_EQ(j.view().remaining,36);
        EXPECT_EQ(j.view().forecast.runAt,0);
        EXPECT_EQ(j.view().canConnect,t==27);
        EXPECT_FALSE(j.turn(t));
        if (t<27) EXPECT_FALSE(j.connectGap(t));
    }
    ASSERT_TRUE(j.connectGap(27));
    j.tick(27);
    EXPECT_FALSE(j.connectGap(27));
    EXPECT_TRUE(j.view().estimated);
    EXPECT_EQ(j.view().remaining,80);
    EXPECT_EQ(j.view().signal,Signal::Good);
    EXPECT_GT(j.view().forecast.walkAt,27);
    ASSERT_TRUE(j.turn(27));
    for(int t=28;t<=47;++t) { fix(j,t,80-(t-27)*4,4); j.tick(t); }
    EXPECT_EQ(j.view().leg,Leg::Home);
    EXPECT_EQ(j.view().covered,160);
}

TEST(GpsRecovery, LongGapsDriftAndStaleFixesCannotConnect)
{
    Journey j;
    j.reset({});
    fix(j,0,0,0);
    ASSERT_TRUE(j.start(0,1800));
    for(int t=1;t<=10;++t) { fix(j,t,t*3,3); j.tick(t); }
    j.lose();
    for(int t=35;t<=40;++t) { fix(j,t,190,3); j.tick(t); }
    EXPECT_FALSE(j.connectGap(40));
    for(int t=41;t<=45;++t) { fix(j,t,95,0,25); j.tick(t); }
    EXPECT_FALSE(j.connectGap(45));
    for(int t=46;t<=49;++t) { fix(j,t,90,0); j.tick(t); }
    EXPECT_TRUE(j.view().canConnect);
    EXPECT_FALSE(j.connectGap(52));
    fix(j,53,34,0);
    j.tick(53);
    EXPECT_EQ(j.view().signal,Signal::Good);
    EXPECT_FALSE(j.view().estimated);
    EXPECT_EQ(j.view().covered,30);
    // An isolated jump without a real loss must not offer a connector.
    for(int t=54;t<70;++t) { fix(j,t,100,4); j.tick(t); }
    EXPECT_FALSE(j.view().canConnect);
    EXPECT_EQ(j.view().signal,Signal::Gap);
}

TEST(Drift, StationaryPositionDoesNotGrantDistanceOrActivity)
{
    Journey j;
    Motion motion;
    motion.start(0);
    j.reset({});
    fix(j,0,0,0);
    ASSERT_TRUE(j.start(0,1800));
    for(int t=1;t<=60;++t) {
        int k=t%20;
        fix(j,t,(k<=10?k:20-k)*1.4f,0,15);
        j.tick(t);
        motion.sample(j.view(),0);
        EXPECT_EQ(j.view().covered,0);
    }
    EXPECT_FALSE(j.turn(60));
    EXPECT_FALSE(j.finishHere(60));
    View bogus=j.view();
    bogus.covered=52;
    auto result=motion.result(bogus,{},false);
    EXPECT_EQ(result.metres(),0);
    KernelFixture k;
    History h(k.fileSystem);
    EXPECT_FALSE(h.add(result));
    EXPECT_EQ(h.get(0).current,0);
    for(int t=61;t<=110;++t) { fix(j,t,(t-60)*0.8f,0.8f); j.tick(t); }
    EXPECT_NEAR(j.view().covered,40,1);
    ASSERT_TRUE(j.turn(110));
    fix(j,111,27,0);
    j.tick(111);
    EXPECT_NEAR(j.view().remaining,40,1);
}

TEST(Drift, MissingSpeedInsideAccuracyDoesNotCreateMovement)
{
    Journey j;
    j.reset({});
    fix(j,0,0,-1,15);
    ASSERT_TRUE(j.start(0,1800));
    Motion m;
    m.start(0);
    for(int t=1;t<=60;++t) {
        const int phase=t%20;
        fix(j,t,1.4f*(phase<=10 ? phase : 20-phase),-1,15);
        j.tick(t);
        m.sample(j.view(),-1);
        ASSERT_EQ(j.view().covered,0);
        ASSERT_EQ(j.view().runSource,PaceSource::NoSpeed);
    }
    EXPECT_FALSE(j.turn(60));
    EXPECT_FALSE(j.finishHere(60));
    EXPECT_EQ(m.result(j.view(),{},false).metres(),0);
    EXPECT_EQ(j.view().signal,Signal::Good);
}

TEST(Drift, PositionOnlyWalkingAccumulatesAcrossUncertainFixes)
{
    for(float accuracy : {3.f,15.f,25.f}) {
        SCOPED_TRACE(accuracy);
        Journey j;
        j.reset({});
        fix(j,0,0,-1,accuracy);
        ASSERT_TRUE(j.start(0,1800));
        Motion m;
        m.start(0);
        for(int t=1;t<=160;++t) {
            fix(j,t,t*0.8f,-1,accuracy);
            j.tick(t);
            m.sample(j.view(),-1);
            ASSERT_EQ(j.view().signal,Signal::Good);
        }
        const auto e=m.result(j.view(),{},false);
        EXPECT_NEAR(e.walkMetres,128,std::max(6.f,accuracy));
        EXPECT_EQ(e.runMetres,0);
        EXPECT_GE(e.walkSeconds,120);
        ASSERT_TRUE(j.turn(160));
        for(int t=161;t<=320 && j.view().leg==Leg::Back;++t) {
            fix(j,t,(320-t)*0.8f,-1,accuracy);
            j.tick(t);
        }
        EXPECT_EQ(j.view().leg,Leg::Home);
    }
}

TEST(Cues, WarnOnceAfterAStopAndRearmAfterSustainedRecovery)
{
    Journey j;
    j.reset({});
    fix(j,0,0,0);
    ASSERT_TRUE(j.start(0,1210));
    for(int t=1;t<=360;++t) { fix(j,t,t*1000.f/360,1000.f/360); j.tick(t); }
    ASSERT_TRUE(j.turn(360));
    ASSERT_EQ(j.tick(360),Cue::WalkNow);
    int warnings=0;
    for(int t=361;t<=540;++t) {
        fix(j,t,1000,0);
        auto c=j.tick(t);
        if (c==Cue::RunAgain) ++warnings;
        if (t<=373) EXPECT_EQ(c,Cue::None);
        EXPECT_EQ(j.tick(t),Cue::None);
    }
    EXPECT_EQ(warnings,1);
    EXPECT_EQ(j.view().forecast.runFirst,473);
    int walks=0;
    for(int t=541;t<=710;++t) {
        fix(j,t,1000-(t-540)*4,4);
        if (j.tick(t)==Cue::WalkNow) ++walks;
    }
    EXPECT_EQ(walks,1);
}
