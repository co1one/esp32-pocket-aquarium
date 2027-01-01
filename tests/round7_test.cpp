#include "../src/imu_recovery.h"
#include "../src/motion.h"
#include "../src/rtc_clock_sync.h"
#include <cassert>
#include <cstdio>

using namespace aquarium;
using namespace aquarium::park;

static void reload(Park &p) {
    uint8_t buf[600]{};
    const auto len = encodeSave(p.data, buf, sizeof buf);
    p = Park{};
    assert(len && decodeSave(buf, len, &p.data));
}

static void win(Park &p, uint32_t date, bool trusted) {
    p.setDate(date, trusted);
    p.start(p.daily(), 0);
    p.finish(true);
    assert(p.goalDaily);
    reload(p);
}

static void calendar() {
    for (bool prior : {false, true}) {
        for (uint32_t date : {20260101u, 20260102u}) {
            Park p;
            if (prior) win(p, 20260101, true);
            win(p, 20260501, false);
            const auto earned = p.data.earned;
            p.setDate(date, true);
            assert(p.dirty && !p.active() && p.data.day == 20260501);
            assert(p.dailyAvailable() == !(prior && date == 20260101));
            reload(p);
            p.setDate(date, true);
            assert(!p.dirty && p.data.earned == earned);
            assert(p.dailyAvailable() == !(prior && date == 20260101));
            win(p, date + 1, false);
            p.setDate(20260501, false);
            assert(!p.dailyAvailable());
        }
    }
    ClockSyncController c;
    assert(c.onExplicitDateTimeSync(TimeSource::NetworkTrusted, 2026,12,31,23,59,55,0,true));
    uint8_t regs[]{0x10,0,0,1,5,1,0x27};
    assert(!c.onRtcPoll(true,0,regs,15000).rtcJumpDowngraded);
    assert(c.effectiveTimeSource() == TimeSource::NetworkTrusted);
    regs[3] = 3;
    assert(c.onRtcPoll(true,0,regs,30000).rtcJumpDowngraded);
    assert(c.effectiveTimeSource() == TimeSource::RtcUncalibrated);
}

static void catTimers() {
    Scene s(88);
    s.applyClockMinutes(690);
    assert(s.spawnBubbleCat(1));
    for (int i=0; i<90; ++i) s.step(1.f/30);
    float x,y;
    s.bubbleCatPosition(x,y);
    assert(s.interact(x,y) && s.bubbleCatPokeCount() == 1);
    s.setPureView(PureViewMode::Nightlight);
    s.shake();
    for (int i=0; i<600; ++i) s.step(.1f);
    assert(s.bubbleCatActive() && !s.bubbleCatPopped() && !s.bubbleCatShaking());
    assert(!s.tapBubbleCat(x,y) && s.bubbleCatPokeCount() == 1);
    s.setPureView(PureViewMode::Off);
    for (int i=0; i<600; ++i) s.step(.1f);
    assert(!s.bubbleCatActive());
    for (int gap : {5, 25, 40}) {
        Scene tank(88);
        MotionInput motion;
        assert(tank.spawnBubbleCat(1));
        int shakes = 0;
        for (int i=-150; i<=gap; ++i) {
            if (motion.update(i == 0 || i == gap ? 1.f : 0.f,-1,0,.02f)) {
                tank.shake();
                ++shakes;
            }
            if (motion.repeatShake()) tank.onRepeatShake();
            tank.step(.02f);
        }
        assert(shakes == 1 && tank.bubbleCatPrePopping());
    }
}

static void failures() {
    for (unsigned ms : {100u,66u,50u,33u,20u,16u}) {
        ImuRecoveryController c;
        Park p;
        p.start(Coins,0);
        c.onBootInit(true,0);
        for (unsigned i=1; i<=50; ++i) {
            const bool ok = i<=10;
            c.onSample(ok,i*ms);
            p.sensor(0,0,1,0,ms*.001f,ok,c.failElapsedMs());
            assert(c.touchFallbackActive() == p.tilt.unavailable);
        }
    }
    ImuRecoveryController c;
    c.onBootInit(true,0);
    for (unsigned i=1;i<=45;i++) c.onSample(false,i*20);
    int tries=0;
    auto probe=[&](){ return ++tries==2; };
    assert(!c.pollSleepRecovery(60899,true,probe));
    assert(!c.pollSleepRecovery(60900,false,probe));
    assert(!c.pollSleepRecovery(60900,true,probe));
    assert(!c.pollSleepRecovery(60901,true,probe));
    assert(c.pollSleepRecovery(120900,true,probe));
    assert(tries==2 && c.isRecovering() && !c.onSample(true,120925));
    assert(c.onSample(true,120950) && c.isReady() && c.diag().busResetCount == 0);
}

int main() {
    calendar();
    catTimers();
    failures();
    std::puts("PASS round 7 calendar, RTC, cat interactions, IMU timing and sleep recovery");
}
