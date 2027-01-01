#include "../src/imu_recovery.h"
#include "../src/park.h"
#include "../src/rtc_clock_sync.h"
#include <cassert>
#include <cstdio>
#include <vector>

using namespace aquarium;
using namespace aquarium::park;

static uint8_t toBcd(unsigned v) { return uint8_t(((v / 10u) << 4) | (v % 10u)); }

static void encodePcfRegs(uint16_t y, uint8_t mo, uint8_t d, uint8_t hh, uint8_t mm, uint8_t ss, uint8_t out[7]) {
    out[0] = toBcd(ss);
    out[1] = toBcd(mm);
    out[2] = toBcd(hh);
    out[3] = toBcd(d);
    out[4] = 1u;
    out[5] = toBcd(mo);
    out[6] = toBcd(y % 100u);
}

static void claim(Park &p, uint32_t date, TimeSource src, bool expectDaily) {
    p.setDate(date, src);
    p.start(p.daily(), 0);
    p.finish(true);
    assert(p.goalDaily == expectDaily);
    uint8_t wire[MaxEncodedSaveBytes]{};
    const size_t n = encodeSave(p.data, wire, sizeof(wire));
    assert(n >= IdleEncodedSaveBytes && n <= MaxEncodedSaveBytes);
    Save copy{};
    assert(decodeSave(wire, n, &copy));
    assert(copy.coreValid());
    p = Park{};
    p.data = copy;
}

static void testRtcSleepDriftTolerance() {
    // 1. Overnight 8h light sleep with 1% and 4.5% ESP32-S3 internal RC millis() drift stays NetworkTrusted.
    {
        ClockSyncController cs;
        assert(cs.onExplicitDateTimeSync(TimeSource::NetworkTrusted, 2026, 6, 1, 22, 0, 0, 1000u, true));
        uint8_t regs[7]{};
        encodePcfRegs(2026, 6, 2, 6, 0, 0, regs); // Exact +28800s on quartz PCF85063A
        // -1% RC drift on millis(): 28512s elapsed
        const auto r1 = cs.onRtcPoll(true, 0x00, regs, 1000u + 28512000u);
        assert(!r1.rtcJumpDowngraded);
        assert(cs.effectiveTimeSource() == TimeSource::NetworkTrusted);
        assert(cs.date.year == 2026 && cs.date.month == 6 && cs.date.day == 2);

        // Next 8h sleep with +4.5% RC drift: 30096s elapsed on millis(), exact +28800s on PCF85063A
        encodePcfRegs(2026, 6, 2, 14, 0, 0, regs);
        const auto r2 = cs.onRtcPoll(true, 0x00, regs, 1000u + 28512000u + 30096000u);
        assert(!r2.rtcJumpDowngraded);
        assert(cs.effectiveTimeSource() == TimeSource::NetworkTrusted);

        // Genuine +2h jump after 8h sleep (7200s > 1920s allowance) MUST still downgrade!
        encodePcfRegs(2026, 6, 3, 0, 0, 0, regs); // +10h on RTC while only +8h elapsed on millis()
        const auto r3 = cs.onRtcPoll(true, 0x00, regs, 1000u + 28512000u + 30096000u + 28800000u);
        assert(r3.rtcJumpDowngraded);
        assert(cs.effectiveTimeSource() == TimeSource::RtcUncalibrated);
    }

    // 2. Short-interval active poll still enforces strict 120s threshold.
    {
        ClockSyncController cs;
        assert(cs.onExplicitDateTimeSync(TimeSource::NetworkTrusted, 2026, 6, 1, 12, 0, 0, 5000u, true));
        uint8_t regs[7]{};
        encodePcfRegs(2026, 6, 1, 12, 2, 45, regs); // +165s after only 15s elapsed (delta = 150s > 120s)
        const auto r = cs.onRtcPoll(true, 0x00, regs, 20000u);
        assert(r.rtcJumpDowngraded);
        assert(cs.effectiveTimeSource() == TimeSource::RtcUncalibrated);
    }

    // 3. Wrap-safe 32-bit millis() rollover during 8h sleep with 1% drift stays NetworkTrusted.
    {
        ClockSyncController cs;
        const uint32_t t0 = 0xFFFFF000u;
        assert(cs.onExplicitDateTimeSync(TimeSource::NetworkTrusted, 2026, 6, 1, 22, 0, 0, t0, true));
        uint8_t regs[7]{};
        encodePcfRegs(2026, 6, 2, 6, 0, 0, regs);
        const uint32_t t1 = uint32_t(t0 + 28512000u);
        const auto r = cs.onRtcPoll(true, 0x00, regs, t1);
        assert(!r.rtcJumpDowngraded);
        assert(cs.effectiveTimeSource() == TimeSource::NetworkTrusted);
    }
}

static void testCalendarIntervalMergeAndIsolation() {
    // A1: Merging small Track O interval [Feb1..Feb2] onto Track U [Apr1..Apr1]+Jul1 must NOT seal [Feb3..Mar31].
    {
        Park p;
        claim(p, 20260101, TimeSource::NetworkTrusted, true);
        claim(p, 20260401, TimeSource::RtcUncalibrated, true);
        claim(p, 20260701, TimeSource::RtcUncalibrated, true);
        p.setDate(20260102, TimeSource::NetworkTrusted);
        claim(p, 20260201, TimeSource::RtcUncalibrated, true);
        claim(p, 20260202, TimeSource::RtcUncalibrated, true);
        claim(p, 20260501, TimeSource::RtcUncalibrated, true);
        p.setDate(20260103, TimeSource::NetworkTrusted);
        assert(p.data.coreValid());
        uint8_t wire[MaxEncodedSaveBytes]{};
        const size_t n = encodeSave(p.data, wire, sizeof(wire));
        assert(n == IdleEncodedSaveBytes);
        Save copy{};
        assert(decodeSave(wire, n, &copy));
        p.data = copy;

        // Every previously claimed date remains protected.
        for (uint32_t claimed : {20260101u, 20260201u, 20260202u, 20260401u, 20260501u, 20260701u}) {
            p.setDate(claimed, TimeSource::NetworkTrusted);
            assert(p.isDailyClaimed(claimed));
            assert(!p.dailyAvailable());
        }
        // Unplayed gap days stay completely available on NetworkTrusted!
        for (uint32_t open : {20260203u, 20260301u, 20260331u}) {
            Park check = p;
            check.setDate(open, TimeSource::NetworkTrusted);
            assert(!check.isDailyClaimed(open));
            assert(check.dailyAvailable());
        }
    }

    // A2: Track U with cutJ==0 (Apr22 + Jun1) merging Track O [May10..May11]+Aug1 must NOT seal [Apr23..May9].
    {
        Park p;
        claim(p, 20260101, TimeSource::NetworkTrusted, true);
        claim(p, 20260422, TimeSource::RtcUncalibrated, true);
        claim(p, 20260601, TimeSource::RtcUncalibrated, true);
        p.setDate(20260102, TimeSource::NetworkTrusted);
        claim(p, 20260510, TimeSource::RtcUncalibrated, true);
        claim(p, 20260511, TimeSource::RtcUncalibrated, true);
        claim(p, 20260801, TimeSource::RtcUncalibrated, true);
        p.setDate(20260103, TimeSource::NetworkTrusted);
        assert(p.data.coreValid());
        uint8_t wire[MaxEncodedSaveBytes]{};
        assert(encodeSave(p.data, wire, sizeof(wire)) == IdleEncodedSaveBytes);

        for (uint32_t claimed : {20260101u, 20260422u, 20260510u, 20260511u, 20260601u, 20260801u}) {
            Park check = p;
            check.setDate(claimed, TimeSource::NetworkTrusted);
            assert(check.isDailyClaimed(claimed));
        }
        for (uint32_t open : {20260423u, 20260501u, 20260509u}) {
            Park check = p;
            check.setDate(open, TimeSource::NetworkTrusted);
            assert(!check.isDailyClaimed(open));
            assert(check.dailyAvailable());
        }
    }

    // A3: Track U reclaims 1 isolated slot into idle point-cutoff & Track O minimizes sealed span on overflow.
    {
        Park p;
        claim(p, 20260101, TimeSource::RtcUncalibrated, true);
        claim(p, 20260401, TimeSource::RtcUncalibrated, true);
        claim(p, 20260701, TimeSource::RtcUncalibrated, true);
        claim(p, 20261001, TimeSource::RtcUncalibrated, true);
        claim(p, 20260102, TimeSource::NetworkTrusted, true);
        // Track U reclaimed Apr1 into point cutoff, freeing 1 isolated slot!
        assert(p.data.dailyUntrustedMinJdn == dateCodeToJdn(20260401) &&
               p.data.dailyUntrustedCutoffJdn == dateCodeToJdn(20260401));
        assert(!p.data.isolated[0] || !p.data.isolated[1]);

        const uint32_t offlineDays[] = {20260103u, 20260128u, 20260222u, 20260319u, 20260413u, 20260508u};
        for (uint32_t d : offlineDays) claim(p, d, TimeSource::RtcUncalibrated, true);
        p.setDate(20260201, TimeSource::NetworkTrusted);
        assert(p.data.coreValid());

        // Unplayed Feb 10 stays available on NetworkTrusted!
        {
            Park check = p;
            check.setDate(20260210, TimeSource::NetworkTrusted);
            assert(!check.isDailyClaimed(20260210));
            assert(check.dailyAvailable());
        }
        // Zero duplicate rewards across every historical claim.
        for (uint32_t claimed : {20260101u, 20260102u, 20260103u, 20260128u, 20260222u,
                                 20260319u, 20260401u, 20260413u, 20260508u, 20260701u, 20261001u}) {
            Park check = p;
            check.setDate(claimed, TimeSource::NetworkTrusted);
            assert(check.isDailyClaimed(claimed));
            assert(!check.dailyAvailable());
        }
    }

    // Large interval (>4d) merging into cutJ==0 Track U must NOT swallow earlier window bit Apr22.
    {
        Park p;
        claim(p, 20260101, TimeSource::NetworkTrusted, true);
        claim(p, 20260422, TimeSource::RtcUncalibrated, true);
        claim(p, 20260601, TimeSource::RtcUncalibrated, true);
        p.setDate(20260102, TimeSource::NetworkTrusted);
        // Contiguous 8-day offline block Jun 5..Jun 12 then Sep 1 -> Track O cutoff = [Jun5..Jun12]
        for (uint32_t d = 20260605u; d <= 20260612u; ++d) claim(p, d, TimeSource::RtcUncalibrated, true);
        claim(p, 20260901, TimeSource::RtcUncalibrated, true);
        p.setDate(20260103, TimeSource::NetworkTrusted);
        assert(p.data.coreValid());
        uint8_t wire[MaxEncodedSaveBytes]{};
        assert(encodeSave(p.data, wire, sizeof(wire)) == IdleEncodedSaveBytes);

        // Apr22 and Jun5..Jun12 and Sep1 all claimed; unplayed May1 stays open!
        p.setDate(20260501, TimeSource::NetworkTrusted);
        assert(!p.isDailyClaimed(20260501) && p.dailyAvailable());
        assert(p.isDailyClaimed(20260422));
        for (uint32_t d = 20260605u; d <= 20260612u; ++d) assert(p.isDailyClaimed(d));
        assert(p.isDailyClaimed(20260901));
    }
}

static void testTiltTouchStartupAndBootOutage() {
    // 1. Holding screen at game start never fakes imu=true and never pops false imuFailHint after 0.85s.
    {
        Park p;
        p.start(Coins, 0);
        p.held = true;
        for (int i = 0; i < 60; ++i) {
            p.sensor(0.f, 0.f, 1.f, 0.f, 0.02f, true);
            assert(!p.imu);
            assert(!p.tilt.ready);
            assert(!p.tilt.unavailable);
            assert(p.imuFailHint == 0.f);
        }
        // Release touch -> 4 still frames stay calibrating (imu=false), 5th frame becomes ready & imu=true!
        p.held = false;
        for (int i = 0; i < 4; ++i) {
            p.sensor(0.f, 0.f, 1.f, 0.f, 0.02f, true);
            assert(!p.tilt.ready && !p.imu && !p.tilt.unavailable);
        }
        p.sensor(0.f, 0.f, 1.f, 0.f, 0.02f, true);
        assert(p.tilt.ready && p.imu && p.imuFailHint == 0.f);
    }

    // 2. Active motion/shaking without touch for >= 0.85s still transitions cleanly into fallback & hint.
    {
        Park p;
        p.start(Coins, 0);
        for (int i = 0; i < 20; ++i) p.sensor(0.3f, 0.f, -0.954f, 55.f, 0.06f, true);
        assert(!p.tilt.ready && !p.imu && p.tilt.unavailable && p.imuFailHint > 0.f);
    }

    // 3. Boot-failed IMU keeps diag failElapsedMs==0 while effectiveOutageMs immediately trips Frame-1 fallback.
    {
        ImuRecoveryController rec;
        rec.onBootInit(false, 100u);
        assert(rec.isUnavailable());
        assert(rec.failElapsedMs() == 0u);
        assert(rec.effectiveOutageMs() >= ImuRecoveryController::FailMsTouchFallback);
        Park p;
        p.start(Coins, 0);
        p.sensor(0.f, 0.f, 0.f, 0.f, 0.02f, false, rec.effectiveOutageMs());
        assert(p.tilt.unavailable && !p.imu);
    }
}

static void testParkToastInterception() {
    Scene scene(88);
    auto tap = [&](Park &p, int x, int y) {
        p.touch(true, x, y, scene);
        p.touch(false, x, y, scene);
    };

    // Lobby NoticeUnlockGames & NoticePartialRecovery must not click through to underlying game tiles!
    for (NoticeKind nk : {NoticeUnlockGames, NoticePartialRecovery}) {
        Park p;
        p.enter();
        p.showNotice(nk, 2.0f);
        tap(p, 160, 115); // Center of toast over game tiles
        assert(p.page == Lobby);
        assert(p.notice == 0.f && p.noticeKind == NoticeNone);
    }

    // NoticeReadOnly on Lobby or Levels must not click through!
    {
        Park p;
        p.enter();
        p.saveReadOnly = true;
        p.showNotice(NoticeReadOnly, 2.0f);
        tap(p, 160, 115);
        assert(p.page == Lobby);
        assert(p.notice == 0.f && p.noticeKind == NoticeNone);
    }

    // NoticeRecalibrated on Pause keeps existing Round 8 non-passthrough behavior.
    {
        Park p;
        p.start(Coins, 0);
        p.pause();
        p.showNotice(NoticeRecalibrated, 1.4f);
        tap(p, 200, 120);
        assert(p.page == Pause);
    }
}

int main() {
    testRtcSleepDriftTolerance();
    testCalendarIntervalMergeAndIsolation();
    testTiltTouchStartupAndBootOutage();
    testParkToastInterception();
    std::puts("PASS round 9 RTC sleep drift, calendar interval merge, Tilt touch startup and toast guards");
    return 0;
}
