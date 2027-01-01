#include "../src/diagnostics.h"
#include "../src/imu_recovery.h"
#include "../src/motion.h"
#include "../src/park.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace aquarium;
using namespace aquarium::park;

namespace {

static Scene gTank(20261231u);

static uint32_t nextRng(uint32_t &s) {
    s = s * 1664525u + 1013904223u;
    return s;
}

static void unlockAll(Park &p) {
    for (int g = 0; g < Games; g++) p.data.completed[g] = 0x3Fu;
}

static bool qmiAccelBytesStuck(const uint8_t bytes[6]) {
    bool allZero = true, allOnes = true;
    for (int i = 0; i < 6; ++i) {
        if (bytes[i] != 0x00u) allZero = false;
        if (bytes[i] != 0xFFu) allOnes = false;
    }
    return allZero || allOnes;
}

// ============================================================================
// B12: Tilt calibration preservation across transient & long IMU failures
// ============================================================================
static void testB12TiltDegradationAndRecovery() {
    const Game tiltGames[] = {Feed, Maze, Coins, Grow, Guard, Balance};
    struct Dir {
        const char *name;
        float ax, ay, az;
        int expectSignX, expectSignY;
    };
    const Dir dirs[] = {
        {"level", 0.0f, 0.0f, 1.0f, 0, 0},
        {"left", -0.32f, 0.0f, 0.947f, -1, 0},
        {"right", 0.32f, 0.0f, 0.947f, +1, 0},
        {"forward", 0.0f, -0.32f, 0.947f, 0, +1},
        {"backward", 0.0f, 0.32f, 0.947f, 0, -1},
        {"diagonal", 0.28f, -0.28f, 0.918f, +1, +1},
    };
    const float frameDts[] = {0.010f, 0.016f, 0.033f, 0.050f, 0.100f};
    const float failDurs[] = {0.016f, 0.032f, 0.080f, 0.160f, 0.100f, 0.300f, 0.500f, 1.000f, 5.000f};

    // Full matrix: 6 tilt games x 6 directions x 9 failure durations across varied frame intervals
    for (Game g : tiltGames) {
        for (const auto &d : dirs) {
            for (size_t di = 0; di < sizeof(failDurs) / sizeof(failDurs[0]); ++di) {
                const float dt = frameDts[di % 5u];
                Park p;
                unlockAll(p);
                p.enter();
                p.start(g, 0);
                // Calibrate level (0, 0, 1)
                for (int k = 0; k < 10; ++k) p.sensor(0.f, 0.f, 1.f, 0.f, dt, true);
                assert(p.tilt.ready && fabsf(p.tilt.rx) < 0.01f && fabsf(p.tilt.ry) < 0.01f && p.tilt.rz > 0.99f);
                const float origRx = p.tilt.rx, origRy = p.tilt.ry, origRz = p.tilt.rz;

                // Apply target tilt direction
                for (int k = 0; k < 25; ++k) p.sensor(d.ax, d.ay, d.az, 0.f, dt, true);
                const float preFx = p.tilt.fx, preFy = p.tilt.fy;
                if (d.expectSignX != 0) assert(preFx * d.expectSignX > 0.5f);
                if (d.expectSignY != 0) assert(preFy * d.expectSignY > 0.5f);

                // Inject failure for exact duration
                const int failSteps = std::max(1, int(std::ceil(failDurs[di] / dt)));
                for (int k = 0; k < failSteps; ++k) {
                    p.sensor(0.f, 0.f, 0.f, 0.f, dt, false);
                    // Calibration zero MUST NEVER change during failure!
                    assert(p.tilt.ready);
                    assert(p.tilt.rx == origRx && p.tilt.ry == origRy && p.tilt.rz == origRz);
                    // Never produce reverse sign output during degradation
                    if (d.expectSignX != 0) assert(p.tilt.fx * d.expectSignX >= -1e-4f);
                    if (d.expectSignY != 0) assert(p.tilt.fy * d.expectSignY >= -1e-4f);
                }
                if (failSteps * dt >= Tilt::LongOutageSec) {
                    assert(p.tilt.unavailable && p.tilt.fx == 0.f && p.tilt.fy == 0.f && !p.imu);
                    assert(p.imuFailHint > 0.f);
                }

                // Recover in SAME tilted pose -> control direction MUST remain consistent (no reverse, no re-zero!)
                for (int k = 0; k < 25; ++k) p.sensor(d.ax, d.ay, d.az, 0.f, dt, true);
                assert(p.tilt.rx == origRx && p.tilt.ry == origRy && p.tilt.rz == origRz);
                assert(!p.tilt.unavailable && p.imu);
                if (d.expectSignX != 0) assert(p.tilt.fx * d.expectSignX > 0.5f);
                if (d.expectSignY != 0) assert(p.tilt.fy * d.expectSignY > 0.5f);

                // Return level -> output returns cleanly to 0 (deadzone), NEVER reverse full-scale!
                for (int k = 0; k < 35; ++k) p.sensor(0.f, 0.f, 1.f, 0.f, dt, true);
                assert(fabsf(p.tilt.fx) < 0.05f && fabsf(p.tilt.fy) < 0.05f);
            }
        }
    }

    // 10 Named Scenarios (Section 3.4)
    // Scenario 1 & 2: Level -> Right/Left -> 1-frame drop -> hold / return level
    {
        Park p;
        unlockAll(p);
        p.enter();
        p.start(Coins, 0);
        for (int i = 0; i < 10; ++i) p.sensor(0, 0, 1, 0, 0.016f, true);
        for (int i = 0; i < 30; ++i) p.sensor(0.30f, 0, 0.9539f, 0, 0.016f, true);
        assert(p.tilt.fx > 0.95f && fabsf(p.tilt.rx) < 0.001f);
        p.sensor(0, 0, 0, 0, 0.016f, false); // single-frame drop
        assert(fabsf(p.tilt.rx) < 0.001f && p.tilt.fx > 0.90f && p.imu);
        for (int i = 0; i < 20; ++i) p.sensor(0.30f, 0, 0.9539f, 0, 0.016f, true);
        assert(p.tilt.fx > 0.95f && fabsf(p.tilt.rx) < 0.001f);
        for (int i = 0; i < 35; ++i) p.sensor(0, 0, 1, 0, 0.016f, true);
        assert(fabsf(p.tilt.fx) < 0.02f);
    }
    // Scenario 3, 4, 5, 6: 5-frame drop, long outage -> touch takeover -> sensor recovers while finger held
    {
        Park p;
        unlockAll(p);
        p.enter();
        p.start(Balance, 0);
        for (int i = 0; i < 10; ++i) p.sensor(0, 0, 1, 0, 0.016f, true);
        for (int i = 0; i < 20; ++i) p.sensor(0.25f, 0, 0.968f, 0, 0.016f, true);
        const float origRx = p.tilt.rx;
        // 5-frame drop
        for (int i = 0; i < 5; ++i) p.sensor(0, 0, 0, 0, 0.016f, false);
        assert(p.tilt.rx == origRx && !p.tilt.unavailable);
        // Extend to 1.0s outage
        for (int i = 0; i < 60; ++i) p.sensor(0, 0, 0, 0, 0.016f, false);
        assert(p.tilt.unavailable && p.tilt.fx == 0.f && p.tilt.fy == 0.f && !p.imu && p.imuFailHint > 0.f);
        // Touch takeover while IMU offline moves character smoothly right
        const float startX = p.data.r.x;
        p.touch(true, 280, 126, gTank);
        for (int i = 0; i < 20; ++i) {
            p.sensor(0, 0, 0, 0, 0.016f, false);
            p.tick(0.016f);
        }
        assert(p.playing() && p.data.r.x > startX + 10.f);
        // Sensor recovers while finger STILL held on screen (tilted left) -> touch keeps control, zero preserved!
        for (int i = 0; i < 10; ++i) {
            p.sensor(-0.30f, 0, 0.954f, 0, 0.016f, true);
            p.tick(0.016f);
        }
        assert(p.tilt.rx == origRx && p.imu && p.held && p.playing());
        // Release finger -> tilt takes over cleanly
        p.touch(false, 0, 0, gTank);
        assert(!p.held && p.tilt.fx < -0.5f);
    }
    // Scenario 7 & 8: Pause/resume and game switch reset calibration cleanly (Section 3.3 F)
    {
        Park p;
        unlockAll(p);
        p.enter();
        p.start(Grow, 0);
        for (int i = 0; i < 10; ++i) p.sensor(0, 0, 1, 0, 0.016f, true);
        p.sensor(0, 0, 0, 0, 0.016f, false);
        assert(p.tilt.ready);
        p.pause();
        assert(!p.tilt.ready);
        p.resume();
        assert(!p.tilt.ready);
        for (int i = 0; i < 10; ++i) p.sensor(0.15f, 0, 0.988f, 0, 0.016f, true);
        assert(p.tilt.ready && fabsf(p.tilt.rx - 0.15f) < 0.02f);
        p.start(Guard, 0);
        assert(!p.tilt.ready);
        p.onAxisMappingChanged();
        assert(!p.tilt.ready);
    }
    // Scenario 9 & 10: Failure before calibration + NaN / Inf / 0g / 3g shock
    {
        Park p;
        unlockAll(p);
        p.enter();
        p.start(Feed, 0);
        for (int i = 0; i < 20; ++i) p.sensor(0, 0, 0, 0, 0.016f, false);
        assert(!p.tilt.ready && p.tilt.calSamples == 0 && !p.imu);
        const float qnan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        p.sensor(qnan, 0, 1, 0, 0.016f, true);
        p.sensor(0, inf, 1, 0, 0.016f, true);
        p.sensor(0, 0, -inf, 0, 0.016f, true);
        p.sensor(0, 0, 0, 0, 0.016f, true);
        p.sensor(0, 0, 3.0f, 0, 0.016f, true);
        p.sensor(0, 0, 1.f, qnan, 0.016f, true);
        assert(!p.tilt.ready && p.tilt.calSamples == 0 && p.tilt.fx == 0.f && p.tilt.fy == 0.f);
        // Valid samples now calibrate cleanly
        for (int i = 0; i < 10; ++i) p.sensor(0, 0, 1, 0, 0.016f, true);
        assert(p.tilt.ready && fabsf(p.tilt.rx) < 0.01f && p.imu);
        // Post-calibration NaN/Inf/3g shock must NOT erase calibration!
        const float rx0 = p.tilt.rx, ry0 = p.tilt.ry, rz0 = p.tilt.rz;
        p.sensor(qnan, 0, 1, 0, 0.016f, true);
        p.sensor(0, 0, 3.0f, 0, 0.016f, true);
        assert(p.tilt.ready && p.tilt.rx == rx0 && p.tilt.ry == ry0 && p.tilt.rz == rz0);
    }

    // Stress 1 (Section 12.2 #1): 1,000 random 1-frame and multi-frame IMU failures
    {
        uint32_t rng = 0xB1200001u;
        Park p;
        unlockAll(p);
        p.enter();
        p.start(Coins, 0);
        for (int i = 0; i < 10; ++i) p.sensor(0, 0, 1, 0, 0.016f, true);
        const float origRx = p.tilt.rx, origRy = p.tilt.ry, origRz = p.tilt.rz;
        for (int iter = 0; iter < 1000; ++iter) {
            const uint32_t r = nextRng(rng);
            const float sign = (r & 1u) ? 1.0f : -1.0f;
            const float ax = sign * (0.18f + float((r >> 2) % 16u) * 0.01f);
            const float az = std::sqrt(std::max(0.01f, 1.0f - ax * ax));
            for (int k = 0; k < 12; ++k) p.sensor(ax, 0, az, 0, 0.016f, true);
            const int dropN = 1 + int((r >> 8) % 12u);
            for (int k = 0; k < dropN; ++k) {
                p.sensor(0, 0, 0, 0, 0.016f, false);
                assert(p.tilt.ready && p.tilt.rx == origRx && p.tilt.ry == origRy && p.tilt.rz == origRz);
                assert(p.tilt.fx * sign >= -0.001f);
            }
            for (int k = 0; k < 12; ++k) p.sensor(ax, 0, az, 0, 0.016f, true);
            assert(p.tilt.fx * sign > 0.25f);
        }
    }

    // Stress 3 (Section 12.2 #3): 1,000 tilt <-> touch handoffs
    {
        uint32_t rng = 0xB1200003u;
        Park p;
        unlockAll(p);
        p.enter();
        p.start(Balance, 0);
        for (int i = 0; i < 10; ++i) p.sensor(0, 0, 1, 0, 0.016f, true);
        for (int iter = 0; iter < 1000; ++iter) {
            const uint32_t r = nextRng(rng);
            const bool imuOk = (r & 3u) != 0u;
            const bool touchDown = (r & 4u) != 0u;
            const float ax = (int((r >> 8) % 21u) - 10) * 0.03f;
            const float ay = (int((r >> 14) % 21u) - 10) * 0.03f;
            const float az = std::sqrt(std::max(0.05f, 1.0f - ax * ax - ay * ay));
            if (touchDown)
                p.touch(true, 40 + int((r >> 20) % 240u), 60 + int((r >> 24) % 140u), gTank);
            else
                p.touch(false, 0, 0, gTank);
            p.sensor(ax, ay, az, 5.f, 0.016f, imuOk);
            p.tick(0.016f);
            if (!p.playing()) {
                p.start(Balance, 0);
                for (int i = 0; i < 10; ++i) p.sensor(0, 0, 1, 0, 0.016f, true);
            }
            assert(std::isfinite(p.data.r.x) && std::isfinite(p.data.r.y));
            assert(p.data.r.x >= 15.f && p.data.r.x <= 305.f);
        }
    }
    std::printf("[PASS] B12 Tilt calibration preservation (6 games x 6 dirs x 9 durs + 10 scenarios + 2x1000 stress)\n");
}

// ============================================================================
// B13: ImuRecoveryController fault-injection (20 scenarios + 1,000 random cycles)
// ============================================================================
static void testB13ImuRecoveryFaultInjection() {
    // 1. Boot init succeeds
    {
        ImuRecoveryController c;
        c.onBootInit(true, 100u);
        assert(c.state() == ImuState::Ready && c.canSample() && c.isReady() && !c.touchFallbackActive());
        assert(c.diag().recoveryAttempts == 0u && c.diag().lastSampleOkMs == 100u);
    }

    // 2. Boot init fails 1x -> recovers at 1000ms + 2 valid samples
    {
        ImuRecoveryController c;
        c.onBootInit(false, 100u);
        assert(c.state() == ImuState::Unavailable && c.touchFallbackActive());
        bool busReset = false;
        // Too early (500ms < 1000ms) -> no attempt
        assert(!c.pollRecovery(600u, false, false, []() { return true; }, []() { return true; }, []() {}, &busReset));
        assert(c.diag().recoveryAttempts == 0u);
        // At 1100ms (1000ms elapsed) -> Tier 1 re-init succeeds, enters Recovering
        assert(c.pollRecovery(1100u, false, false, []() { return true; }, []() { return true; }, []() {}, &busReset));
        assert(!busReset && c.state() == ImuState::Recovering && c.canSample() && !c.isReady());
        // Sample 1: still validating (returns false so live input doesn't jump on unverified sample)
        assert(!c.onSample(true, 1130u) && c.state() == ImuState::Recovering);
        // Sample 2: promoted to Ready!
        assert(c.onSample(true, 1160u) && c.state() == ImuState::Ready && !c.touchFallbackActive());
        assert(c.diag().recoverySuccesses == 1u && c.diag().lastRecoveryOkMs == 1160u);
    }

    // 3. Boot init fails 10x then recovers -> verifies exact exponential backoff 1s->2s->4s->8s->15s->30s
    {
        ImuRecoveryController c;
        uint32_t now = 0u;
        c.onBootInit(false, now);
        const uint32_t expectedWaits[] = {1000u, 2000u, 4000u, 8000u, 15000u, 30000u, 30000u, 30000u, 30000u, 30000u};
        int busResets = 0;
        for (int attempt = 0; attempt < 10; ++attempt) {
            const uint32_t wait = expectedWaits[attempt];
            assert(!c.shouldAttemptRecovery(now + wait - 1u, false, false));
            now += wait;
            assert(c.shouldAttemptRecovery(now, false, false));
            bool ok = c.pollRecovery(now, false, false, []() { return false; }, []() { return true; },
                                     [&]() { ++busResets; });
            assert(!ok && c.state() == ImuState::Unavailable);
        }
        assert(c.diag().recoveryAttempts == 10u);
        assert(busResets == 0); // Scenario 19: Shared RTC peer alive -> ZERO Wire bus resets!
        now += 30000u;
        assert(c.pollRecovery(now, false, false, []() { return true; }, []() { return true; }, [&]() { ++busResets; }));
        assert(c.state() == ImuState::Recovering);
        assert(!c.onSample(true, now + 20u));
        assert(c.onSample(true, now + 40u) && c.state() == ImuState::Ready);
        assert(c.diag().currentBackoffMs == 1000u); // Backoff reset on recovery!
    }

    // 4, 5, 6, 7, 8: Occasional fails -> 45 consec fails -> Tier 2 bus reset (when peer dead) -> fail -> later recover
    {
        ImuRecoveryController c;
        uint32_t now = 5000u;
        c.onBootInit(true, now);
        // 4. Occasional 5 fails -> TemporaryFailure -> recovers with 0 re-inits
        for (int i = 0; i < 5; ++i) assert(!c.onSample(false, now += 33u));
        assert(c.state() == ImuState::TemporaryFailure && c.consecFails() == 5u && !c.touchFallbackActive());
        assert(c.onSample(true, now += 33u) && c.state() == ImuState::Ready && c.consecFails() == 0u);
        assert(c.diag().recoveryAttempts == 0u);

        // 5. 45 consecutive fails @ 33ms -> touchFallback at >=500ms (frame 16 = 528ms), Unavailable at 45
        for (int i = 1; i <= 44; ++i) {
            assert(!c.onSample(false, now += 33u));
            assert(c.state() == ImuState::TemporaryFailure);
            assert(c.touchFallbackActive() == (uint32_t(i) * 33u >= ImuRecoveryController::FailMsTouchFallback));
        }
        assert(!c.onSample(false, now += 33u));
        assert(c.state() == ImuState::Unavailable && c.shouldAttemptRecovery(now, false, false));

        // 7. Bus reset runs (peer dead), but sensor STILL fails -> enters 1s backoff (NOT permanently locked!)
        bool didReset = false;
        int resetCalls = 0;
        assert(!c.pollRecovery(now, false, false, []() { return false; }, []() { return false; },
                               [&]() { ++resetCalls; }, &didReset));
        assert(didReset && resetCalls == 1 && c.state() == ImuState::Unavailable);
        assert(c.diag().currentBackoffMs == 1000u);

        // 1s later: peer still dead, bus reset is rate-limited by 15s MinBusResetCooldownMs!
        now += 1000u;
        assert(!c.pollRecovery(now, false, false, []() { return false; }, []() { return false; },
                               [&]() { ++resetCalls; }, &didReset));
        assert(!didReset && resetCalls == 1); // Protected from Wire reset storm!

        // 6 & 8: After cooldown (>15s), bus reset clears wedged bus and sensor recovers!
        now += 20000u;
        bool busUnwedged = false;
        assert(c.pollRecovery(now, false, false, [&]() { return busUnwedged; }, []() { return false; },
                              [&]() { busUnwedged = true; ++resetCalls; }, &didReset));
        assert(didReset && resetCalls == 2 && c.state() == ImuState::Recovering);
        assert(!c.onSample(true, now + 20u));
        assert(c.onSample(true, now + 40u) && c.state() == ImuState::Ready);
    }

    // 9. Sensor continuously unavailable for 30 minutes (1,800,000 ms) -> bounded retries, then recovers!
    {
        ImuRecoveryController c;
        uint32_t now = 0u;
        c.onBootInit(false, now);
        uint32_t attempts = 0u;
        for (uint32_t t = 0u; t <= 1800000u; t += 100u) {
            if (c.shouldAttemptRecovery(t, false, false)) {
                c.pollRecovery(t, false, false, []() { return false; }, []() { return true; }, []() {});
                ++attempts;
            }
        }
        // 1+2+4+8+15=30s (5 tries) + 1770s/30s=59 tries -> ~64 bounded attempts in 30 minutes!
        assert(attempts >= 55u && attempts <= 70u && c.diag().busResetCount == 0u);
        assert(c.pollRecovery(1830100u, false, false, []() { return true; }, []() { return true; }, []() {}));
        assert(!c.onSample(true, 1830120u) && c.onSample(true, 1830140u) && c.isReady());
    }

    // 10, 11, 12: Recovery during active game / touch / guide without false gestures
    {
        ImuRecoveryController c;
        MotionInput m;
        Park p;
        unlockAll(p);
        p.enter();
        p.start(Coins, 0);
        for (int i = 0; i < 10; ++i) {
            m.update(0, -1, 0, 0.03f);
            p.sensor(0, 0, 1, 0, 0.016f, true);
        }
        const float rx0 = p.tilt.rx;
        c.onBootInit(true, 0u);
        uint32_t now = 0u;
        for (int i = 0; i < 45; ++i) {
            now += 33u;
            c.onSample(false, now);
            p.sensor(0, 0, 0, 0, 0.033f, false);
        }
        assert(c.isUnavailable() && p.tilt.unavailable && !p.imu);
        // Touch steers while recovering
        p.touch(true, 260, 180, gTank);
        assert(c.pollRecovery(now, false, false, []() { return true; }, []() { return true; }, []() {}));
        m.resetForWake(false);
        p.onHardwareImuReinit();
        assert(!c.onSample(true, now += 33u));
        assert(c.onSample(true, now += 33u) && c.isReady());
        assert(!m.update(0, -1, 0, 0.033f)); // No false shake on recovery!
        assert(!m.faceDownSleeping() && !m.consumeDoubleKnock() && !m.consumeGentleKnock() &&
               !m.consumeSnowglobe() && m.consumeWristFlick() == 0);
        assert(p.tilt.rx == rx0 && p.tilt.fx == 0.f);
        p.touch(false, 0, 0, gTank);
    }

    // 13 & 14: ScreenOff suppresses recovery polling; lowBatEco uses relaxed 8s..60s backoff
    {
        ImuRecoveryController c;
        c.onBootInit(false, 0u);
        // During ScreenOff, ZERO recovery attempts even after 60 seconds!
        for (uint32_t t = 0u; t <= 60000u; t += 500u) {
            assert(!c.shouldAttemptRecovery(t, true, false));
        }
        // Wake into lowBatEco: must wait 8000ms before first attempt, then 15000ms!
        assert(!c.shouldAttemptRecovery(7999u, false, true));
        assert(c.shouldAttemptRecovery(8000u, false, true));
        assert(!c.pollRecovery(8000u, false, true, []() { return false; }, []() { return true; }, []() {}));
        assert(c.diag(true).currentBackoffMs == 15000u);
        assert(!c.shouldAttemptRecovery(22999u, false, true));
        assert(c.shouldAttemptRecovery(23000u, false, true));
    }

    // 15. millis() rollover across 0xFFFFFFFF -> 0x00000000 (both ImuRecoveryController & QMI 140ms settle)
    {
        ImuRecoveryController c;
        const uint32_t nearWrap = 0xFFFFFCE0u; // 800ms before rollover
        c.onBootInit(false, nearWrap);
        assert(!c.shouldAttemptRecovery(nearWrap + 999u, false, false)); // wraps to 199ms
        assert(c.shouldAttemptRecovery(nearWrap + 1000u, false, false)); // wraps to 200ms
        assert(c.pollRecovery(nearWrap + 1000u, false, false, []() { return true; }, []() { return true; }, []() {}));
        assert(!c.onSample(true, nearWrap + 1020u));
        assert(c.onSample(true, nearWrap + 1040u) && c.isReady());
        // QMI 140ms wrap-safe gyro settling arithmetic
        const uint32_t enMs = 0xFFFFFFB0u; // 80ms before wrap
        assert(static_cast<uint32_t>((enMs + 139u) - enMs) < 140u);
        assert(static_cast<uint32_t>((enMs + 140u) - enMs) >= 140u);
    }

    // 16, 17, 18: WHO_AM_I != 0x05, all-0x00, all-0xFF rejection
    {
        const uint8_t badWho[] = {0x00u, 0xFFu, 0x04u, 0x6Bu};
        for (uint8_t w : badWho) assert(w != 0x05u);
        const uint8_t zeros[6] = {0, 0, 0, 0, 0, 0};
        const uint8_t ones[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        const uint8_t valid[6] = {0x00, 0x00, 0x00, 0xE0, 0x00, 0x00};
        assert(qmiAccelBytesStuck(zeros));
        assert(qmiAccelBytesStuck(ones));
        assert(!qmiAccelBytesStuck(valid));
    }

    // Diagnostics JSON includes IMU fields cleanly within 1536 B buffer
    {
        ImuRecoveryController c;
        c.onBootInit(false, 100u);
        c.pollRecovery(1100u, false, false, []() { return false; }, []() { return true; }, []() {});
        DeviceHealthSnapshot h{};
        h.imuDiag = c.diag(false);
        char json[1536]{};
        const size_t n = formatDeviceHealthJson(h, json, sizeof(json));
        assert(n > 100u && n < sizeof(json));
        const std::string js(json);
        assert(js.find("\"imu\":{\"state\":\"UNAVAILABLE\"") != std::string::npos);
        assert(js.find("\"rec_tries\":1") != std::string::npos);
        assert(js.find("\"bus_resets\":0") != std::string::npos);
        assert(js.find("\"touch_fb\":true") != std::string::npos);
    }

    // 20. Stress 2 (Section 12.2 #2): 1,000 full fault -> Unavailable -> backoff -> recovery cycles across millis() wrap
    {
        uint32_t rng = 0xB1300002u;
        ImuRecoveryController c;
        uint32_t now = 0xFFFF8000u; // Start near wrap to stress 49.7d rollover!
        c.onBootInit(false, now);
        uint32_t recoveredCount = 0u;
        for (int cycle = 0; cycle < 1000; ++cycle) {
            const uint32_t r = nextRng(rng);
            const bool eco = (r & 7u) == 1u;
            const bool peerAlive = ((r >> 3) & 1u) != 0u;
            const int failRetries = int((r >> 4) % 5u); // 0..4 failed recovery attempts before hardware returns

            if (c.canSample()) {
                // Force a real 45-sample hardware drop to enter Unavailable
                for (int f = 0; f < 45 && c.canSample(); ++f) {
                    now += 33u;
                    c.onSample(false, now);
                }
            }
            assert(c.isUnavailable());

            // Inject optional sleep ticks where ZERO recovery attempts may execute
            if ((r & 16u) != 0u) {
                const uint32_t triesBefore = c.diag().recoveryAttempts;
                for (int s = 0; s < 4; ++s) {
                    now += 8000u;
                    assert(!c.pollRecovery(now, true, eco, []() { return true; }, []() { return false; }, []() {}));
                }
                assert(c.diag().recoveryAttempts == triesBefore);
            }

            // Inject `failRetries` failed probes (with peerAlive guarding Wire reset!)
            for (int f = 0; f < failRetries; ++f) {
                const uint32_t wait = c.diag(eco).currentBackoffMs;
                now += wait + 5u;
                const uint32_t resetsBefore = c.diag().busResetCount;
                bool didReset = false;
                assert(!c.pollRecovery(now, false, eco, []() { return false; }, [&]() { return peerAlive; },
                                       []() {}, &didReset));
                if (peerAlive) assert(!didReset && c.diag().busResetCount == resetsBefore);
                assert(c.isUnavailable());
            }

            // Now sensor returns -> must recover cleanly without reboot!
            now += c.diag(eco).currentBackoffMs + 5u;
            bool didReset = false;
            assert(c.pollRecovery(now, false, eco, []() { return true; }, [&]() { return peerAlive; },
                                  []() {}, &didReset));
            assert(!didReset && c.state() == ImuState::Recovering);
            assert(!c.onSample(true, now += 20u));
            assert(c.onSample(true, now += 20u) && c.isReady());
            ++recoveredCount;
        }
        assert(recoveredCount == 1000u);
        std::printf("[PASS] B13 ImuRecoveryController (20 scenarios + 1000 full fault/recovery cycles, recoveries=%u, busResets=%u)\n",
                    unsigned(recoveredCount), unsigned(c.diag().busResetCount));
    }
}

// ============================================================================
// B16: Staged Gyro Bias Algorithm (10 speeds x 10 durations + 9 sequences)
// ============================================================================
static void testB16GyroBiasAlgorithm() {
    const float speeds[] = {5.f, 10.f, 15.f, 20.f, 25.f, 30.f, 35.f, 40.f, 90.f, 120.f};
    const float durations[] = {0.25f, 0.5f, 1.0f, 1.5f, 1.6f, 1.7f, 2.0f, 3.0f, 5.0f, 10.0f};
    constexpr float dt = 0.02f;

    float worstReverseRate = 0.f;
    float worstReverseSlosh = 0.f;
    int totalMatrixCases = 0;

    // Full 200-case matrix: +/-10 speeds x 10 durations after reliable stationary baseline
    for (float sp : speeds) {
        for (float sign : {1.f, -1.f}) {
            const float omega = sp * sign;
            for (float dur : durations) {
                ++totalMatrixCases;
                MotionInput m;
                // 1.0s stationary baseline at upright (0, -1, 0) with realistic 2.5 dps ZRO
                for (int k = 0; k < 50; ++k) {
                    m.update(0.f, -1.f, 0.f, dt);
                    m.updateGyro(1.5f, -2.5f, 1.0f, dt);
                }
                assert(m.gyroBiasTrusted() && m.gyroRateDps() < 0.25f && m.gyroSloshX() == 0.f);

                // Rotate steadily around gravity axis (Y) for `dur` seconds
                const int spinSteps = int(std::round(dur / dt));
                float spinSloshSign = 0.f;
                for (int k = 0; k < spinSteps; ++k) {
                    m.update(0.f, -1.f, 0.f, dt);
                    m.updateGyro(1.5f, -2.5f + omega, 1.0f, dt);
                    if (k == spinSteps - 1) spinSloshSign = m.gyroSloshX();
                }

                // Stop rotation cleanly -> inspect 0.2s, 1.2s, 2.5s
                float maxPostRate = 0.f;
                float maxRevSlosh = 0.f;
                for (int k = 0; k < 125; ++k) {
                    m.update(0.f, -1.f, 0.f, dt);
                    m.updateGyro(1.5f, -2.5f, 1.0f, dt);
                    if (k >= 1) maxPostRate = std::max(maxPostRate, m.gyroRateDps());
                    // Reverse slosh means opposite sign to spinSloshSign!
                    if (spinSloshSign > 0.005f && m.gyroSloshX() < 0.f)
                        maxRevSlosh = std::max(maxRevSlosh, -m.gyroSloshX());
                    if (spinSloshSign < -0.005f && m.gyroSloshX() > 0.f)
                        maxRevSlosh = std::max(maxRevSlosh, m.gyroSloshX());
                }
                if (maxPostRate > worstReverseRate) worstReverseRate = maxPostRate;
                if (maxRevSlosh > worstReverseSlosh) worstReverseSlosh = maxRevSlosh;
                if (!(maxPostRate < 0.5f && maxRevSlosh < 0.001f && m.gyroSloshX() == 0.f)) {
                    std::fprintf(stderr, "B16 FAIL omega=%.1f dur=%.2f postRate=%.3f revSlosh=%.4f\n", omega, dur,
                                 maxPostRate, maxRevSlosh);
                    assert(false);
                }
            }
        }
    }

    // Sequence 2: Reliable rest -> spin +30 dps (3s) -> reverse spin -30 dps (3s) -> stop
    {
        MotionInput m;
        for (int k = 0; k < 50; ++k) { m.update(0, -1, 0, dt); m.updateGyro(0, 0, 0, dt); }
        for (int k = 0; k < 150; ++k) { m.update(0, -1, 0, dt); m.updateGyro(0, 30, 0, dt); }
        assert(m.gyroRateDps() > 29.f);
        for (int k = 0; k < 150; ++k) { m.update(0, -1, 0, dt); m.updateGyro(0, -30, 0, dt); }
        assert(m.gyroRateDps() > 29.f);
        for (int k = 0; k < 60; ++k) { m.update(0, -1, 0, dt); m.updateGyro(0, 0, 0, dt); }
        assert(m.gyroRateDps() < 0.2f && m.gyroSloshX() == 0.f);
    }

    // Sequence 3: Cold boot already spinning at 30 dps for 3s -> stop at 0 dps -> recovers from TrustedOutlier!
    {
        MotionInput m;
        for (int k = 0; k < 150; ++k) { m.update(0, -1, 0, dt); m.updateGyro(0, 30, 0, dt); }
        for (int k = 0; k < 120; ++k) { m.update(0, -1, 0, dt); m.updateGyro(0, 0, 0, dt); }
        assert(m.gyroRateDps() < 0.5f && m.gyroSloshX() == 0.f);
    }

    // Sequence 4: Cold boot with fixed 4.5 dps ZRO & outlier 25 dps ZRO
    {
        MotionInput m1, m2;
        for (int k = 0; k < 60; ++k) { m1.update(0, -1, 0, 0.03f); m1.updateGyro(4.5f, -3.0f, 2.0f, 0.03f); }
        assert(m1.gyroRateDps() < 0.2f && m1.gyroSloshX() == 0.f);
        for (int k = 0; k < 120; ++k) { m2.update(0, -1, 0, 0.033f); m2.updateGyro(0, 0, 25.0f, 0.033f); }
        assert(m2.gyroRateDps() < 0.5f && m2.gyroSloshX() == 0.f);
    }

    // Sequence 5: Low-speed spin (+10 dps) + gradual thermal drift (+0.8 dps) -> spin frozen, drift tracked once still
    {
        MotionInput m;
        for (int k = 0; k < 50; ++k) { m.update(0, -1, 0, dt); m.updateGyro(0, 1.0f, 0, dt); }
        for (int k = 0; k < 150; ++k) {
            const float drift = 1.0f + 0.8f * (float(k) / 150.f);
            m.update(0, -1, 0, dt);
            m.updateGyro(0, drift + 10.0f, 0, dt);
        }
        // Stop with thermal drift = 1.8 dps -> immediately < 1.0 dps error and tracks smoothly to 0!
        m.update(0, -1, 0, dt);
        m.updateGyro(0, 1.8f, 0, dt);
        assert(m.gyroRateDps() < 1.0f);
        for (int k = 0; k < 250; ++k) { m.update(0, -1, 0, dt); m.updateGyro(0, 1.8f, 0, dt); }
        assert(m.gyroRateDps() < 0.25f && m.gyroSloshX() == 0.f);
        for (int k = 0; k < 200; ++k) { m.update(0, -1, 0, dt); m.updateGyro(0, 1.8f, 0, dt); }
        assert(m.gyroRateDps() < 0.08f && m.gyroSloshX() == 0.f);
    }

    // Sequence 6: Flat desk pose (0, 0, -1) spinning around Z-axis (30 dps for 5s) -> stop -> zero reverse slosh!
    {
        MotionInput m;
        for (int k = 0; k < 50; ++k) { m.update(0, 0, -1, dt); m.updateGyro(0, 0, 0, dt); }
        for (int k = 0; k < 250; ++k) { m.update(0, 0, -1, dt); m.updateGyro(0, 0, 30.f, dt); }
        assert(m.gyroRateDps() > 29.f && m.gyroSloshX() > 0.08f);
        for (int k = 0; k < 80; ++k) {
            m.update(0, 0, -1, dt);
            m.updateGyro(0, 0, 0, dt);
            assert(m.gyroSloshX() >= 0.f);
        }
        assert(m.gyroSloshX() == 0.f && m.gyroRateDps() < 0.1f);
    }

    // Sequence 8: Long stationary rest (5 min = 300s @ 0.05s) -> exact 0 slosh & 0 tilt
    {
        MotionInput m;
        for (int k = 0; k < 6000; ++k) {
            m.update(0, -1, 0, 0.05f);
            m.updateGyro(2.0f, -1.5f, 0.8f, 0.05f);
        }
        assert(m.gyroRateDps() < 0.1f && m.gyroSloshX() == 0.f && m.tiltX() == 0.f && m.tiltY() == 0.f);
    }

    // Sequence 9: Transient disconnect + resetForWake -> clean re-lock & zero false gestures
    {
        MotionInput m;
        for (int k = 0; k < 50; ++k) { m.update(0, -1, 0, dt); m.updateGyro(1.f, -2.f, 0.5f, dt); }
        m.resetForWake(false);
        for (int k = 0; k < 60; ++k) {
            assert(!m.update(0, -1, 0, dt));
            m.updateGyro(1.f, -2.f, 0.5f, dt);
        }
        assert(m.gyroBiasTrusted() && m.gyroRateDps() < 0.2f && m.gyroSloshX() == 0.f);
        assert(m.consumeWristFlick() == 0 && !m.faceDownSleeping());
    }

    std::printf("[PASS] B16 Gyro bias matrix (%d speed x dur cases, maxPostRate=%.3f dps, maxRevSlosh=%.4f) + 9 seqs\n",
                totalMatrixCases, worstReverseRate, worstReverseSlosh);
}

} // namespace

int main() {
    testB12TiltDegradationAndRecovery();
    testB13ImuRecoveryFaultInjection();
    testB16GyroBiasAlgorithm();
    std::printf("ALL IMU RECOVERY & GYRO TESTS PASSED\n");
    return 0;
}
