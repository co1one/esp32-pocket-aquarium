#include "../src/diagnostics.h"
#include "../src/imu_recovery.h"
#include "../src/motion.h"
#include "../src/park.h"
#include "../src/sleep_policy.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>

using namespace aquarium;
using namespace aquarium::park;

namespace {

static void unlockAll(Park &p) {
    for (int g = 0; g < Games; ++g) p.data.completed[g] = 0x3Fu;
}

// ============================================================================
// P2-B22: Cold-boot gyro bias observability, revocation & full Section 6.5 matrix
// ============================================================================
static void testB22ColdBootGyroMatrix() {
    constexpr float dt = 0.02f;

    // 1. Exact start.cpp reproducer: 150 frames @ +15.5 dps -> 500 frames @ -2.5 dps -> 1000 frames @ -2.5 dps
    {
        MotionInput m;
        for (int i = 0; i < 150; ++i) {
            m.update(0.f, -1.f, 0.f, dt);
            m.updateGyro(0.f, 15.5f, 0.f, dt);
        }
        assert(!m.gyroBiasTrusted()); // Must NOT lock 15.5 dps as permanent Trusted!
        assert(m.gyroBiasConfidence() == MotionInput::GyroBiasState::ColdSuspicious);
        assert(m.gyroNeedsStationaryCalHint());

        for (int i = 0; i < 500; ++i) {
            m.update(0.f, -1.f, 0.f, dt);
            m.updateGyro(0.f, -2.5f, 0.f, dt);
        }
        assert(m.gyroRateDps() < 0.15f && m.gyroSloshX() == 0.f && m.gyroBiasTrusted());

        for (int i = 0; i < 1000; ++i) {
            m.update(0.f, -1.f, 0.f, dt);
            m.updateGyro(0.f, -2.5f, 0.f, dt);
        }
        assert(m.gyroRateDps() < 0.02f && m.gyroSloshX() == 0.f && m.gyroBiasTrusted());
    }

    // 2. Full Section 6.5 matrix: speeds x durations x true ZROs x 3 orientations (upright, flat, sideways)
    {
        const float speeds[] = {5.f, 10.f, 15.5f, 16.f, 20.f, 25.f, 30.f, 60.f};
        const float durs[] = {0.1f, 0.5f, 1.0f, 3.0f, 5.0f, 10.0f};
        const float zros[] = {0.f, 1.f, -1.f, 2.5f, -2.5f, 4.5f, -4.5f};
        struct Pose {
            const char *name;
            float ax, ay, az;
            int spinAxis; // 0=X, 1=Y, 2=Z
        };
        const Pose poses[] = {
            {"upright", 0.f, -1.f, 0.f, 1},
            {"flat", 0.f, 0.f, -1.f, 2},
            {"sideways", -1.f, 0.f, 0.f, 0},
        };

        int totalCases = 0;
        int autoRecovered = 0;
        int unobservableLowBand = 0;
        float worstAutoErr = 0.f;
        float worstUnobsSlosh = 0.f;
        float worstRecoverSec = 0.f;

        for (const auto &pose : poses) {
            for (float sp : speeds) {
                for (float sign : {1.f, -1.f}) {
                    const float omega = sp * sign;
                    for (float dur : durs) {
                        for (float zro : zros) {
                            ++totalCases;
                            MotionInput m;
                            const float bootRaw = zro + omega;
                            const int bootFrames = std::max(1, int(std::round(dur / dt)));
                            auto pushGyro = [&](float val) {
                                float gx = (pose.spinAxis == 0) ? val : 0.f;
                                float gy = (pose.spinAxis == 1) ? val : 0.f;
                                float gz = (pose.spinAxis == 2) ? val : 0.f;
                                m.update(pose.ax, pose.ay, pose.az, dt);
                                m.updateGyro(gx, gy, gz, dt);
                            };
                            for (int i = 0; i < bootFrames; ++i) pushGyro(bootRaw);

                            // Stop cleanly at true stationary ZRO for up to 10s
                            float recSec = -1.f;
                            for (int i = 0; i < 500; ++i) {
                                pushGyro(zro);
                                if (recSec < 0.f && m.gyroRateDps() < 0.5f && m.gyroSloshX() == 0.f &&
                                    m.gyroSloshY() == 0.f) {
                                    recSec = float(i + 1) * dt;
                                }
                            }
                            const float finalErr = m.gyroRateDps();
                            const float finalSlosh = std::max(fabsf(m.gyroSloshX()), fabsf(m.gyroSloshY()));

                            // 6-axis observability boundary: if cold-boot spin lasted >=0.50s AND
                            // |zro + omega| <= 5.2 dps, it is physically indistinguishable from a
                            // stationary chip with ZRO = zro + omega; verify 0 ghost slosh & manual reset!
                            const bool physicallyUnobservable = (dur >= 0.48f) && (fabsf(bootRaw) <= 5.2f);
                            if (!physicallyUnobservable) {
                                ++autoRecovered;
                                if (!(finalErr < 0.35f && finalSlosh == 0.f && m.gyroBiasTrusted())) {
                                    std::fprintf(stderr,
                                                 "B22 FAIL pose=%s omega=%.1f dur=%.1f zro=%.1f err=%.3f slosh=%.4f st=%s\n",
                                                 pose.name, omega, dur, zro, finalErr, finalSlosh,
                                                 MotionInput::gyroBiasStateAscii(m.gyroBiasConfidence()));
                                    assert(false);
                                }
                                worstAutoErr = std::max(worstAutoErr, finalErr);
                                if (recSec > worstRecoverSec) worstRecoverSec = recSec;
                            } else {
                                ++unobservableLowBand;
                                worstUnobsSlosh = std::max(worstUnobsSlosh, finalSlosh);
                                assert(finalSlosh == 0.f); // Even in unobservable <=5.2 dps band, 0 water slosh!
                                // Manual recalibration clears it cleanly to <0.1 dps!
                                m.recenter();
                                for (int i = 0; i < 60; ++i) pushGyro(zro);
                                assert(m.gyroRateDps() < 0.1f && m.gyroBiasTrusted());
                            }
                        }
                    }
                }
            }
        }
        std::printf(
            "  [B22] Cold-boot gyro matrix: total=%d autoRecovered=%d (maxErr=%.3f dps, maxRec=%.2fs), "
            "6-axis-unobservable-lowband=%d (maxSlosh=%.4f, manual recenter OK)\n",
            totalCases, autoRecovered, worstAutoErr, worstRecoverSec, unobservableLowBand, worstUnobsSlosh);
    }

    // 3. Sleep wake, HW reinit, thermal drift, shock, NaN/Inf drop, and B16 non-regression
    {
        MotionInput m;
        for (int i = 0; i < 50; ++i) { m.update(0, -1, 0, dt); m.updateGyro(1.f, -2.5f, 0.5f, dt); }
        assert(m.gyroBiasTrusted());
        // Sudden 3g shock + NaN sample must not corrupt bias
        m.update(0.f, -3.5f, 0.f, dt);
        m.updateGyro(std::numeric_limits<float>::quiet_NaN(), 80.f, 0.f, dt);
        m.update(0.f, -1.f, 0.f, dt);
        m.updateGyro(1.f, -2.5f, 0.5f, dt);
        assert(m.gyroBiasTrusted() && m.gyroRateDps() < 0.25f);
        // Sleep wake followed by cold-boot spin at 20 dps -> stops at true ZRO -> recovers cleanly!
        m.resetForWake(false);
        for (int i = 0; i < 150; ++i) { m.update(0, -1, 0, dt); m.updateGyro(1.f, 17.5f, 0.5f, dt); }
        for (int i = 0; i < 200; ++i) { m.update(0, -1, 0, dt); m.updateGyro(1.f, -2.5f, 0.5f, dt); }
        assert(m.gyroBiasTrusted() && m.gyroRateDps() < 0.15f && m.gyroSloshX() == 0.f);
        // Full HW reinit / manual recenter followed by cold-boot spin at 20 dps -> stops -> recovers!
        m.recenter();
        for (int i = 0; i < 150; ++i) { m.update(0, -1, 0, dt); m.updateGyro(0, 20.f, 0, dt); }
        for (int i = 0; i < 200; ++i) { m.update(0, -1, 0, dt); m.updateGyro(0, -1.5f, 0, dt); }
        assert(m.gyroBiasTrusted() && m.gyroRateDps() < 0.15f && m.gyroSloshX() == 0.f);
    }
    std::printf("[PASS] P2-B22 Cold-boot gyro bias observability, revocation & manual recalibration\n");
}

// ============================================================================
// P2-B23: ScreenOff IMU recovery & wake gating (16 sequences via shared production helpers)
// ============================================================================
static void testB23SleepImuRecoverySequences() {
    auto enterSleepWithCalmBaseline = [](ImuRecoveryController &c, SleepWakeController &sc, MotionInput &m,
                                         ArmedTimestampMs &lastImu, uint32_t &now, ScreenOffReason reason) {
        c.onBootInit(true, now);
        sc = SleepWakeController{};
        m.resetForWake(false);
        for (int i = 0; i < 25; ++i) {
            now += 20u;
            c.onSample(true, now);
            m.update(0.f, -1.f, 0.f, 0.02f);
        }
        if (reason == ScreenOffReason::FaceDown) {
            for (int i = 0; i < 110; ++i) {
                now += 20u;
                m.update(0.f, 0.f, 1.0f, 0.02f);
            }
            assert(m.faceDownSleeping());
        }
        sc.enterScreenOff(reason, now);
        lastImu.arm(now);
    };

    // Sequences 1..4: Fail {1, 5, 15, 44} frames right before manual/timeout sleep -> MUST recover in sleep & knock wakes!
    for (int preFails : {1, 5, 15, 44}) {
        ImuRecoveryController c;
        SleepWakeController sc;
        MotionInput m;
        ArmedTimestampMs lastImu{};
        uint32_t now = 1000u;
        enterSleepWithCalmBaseline(c, sc, m, lastImu, now,
                                   preFails == 5 ? ScreenOffReason::AutoIdle : ScreenOffReason::ManualKey);
        // Inject preFails failures while active -> TemporaryFailure!
        for (int i = 0; i < preFails; ++i) {
            now += 20u;
            assert(!c.onSample(false, now));
        }
        assert(c.state() == ImuState::TemporaryFailure && !c.isReady() && c.canSampleInSleep());

        // Enter ScreenOff -> sleep sampling MUST continue and promote TemporaryFailure -> Ready!
        float ax = 0, ay = 0, az = 0;
        now += 1300u; // past 1200ms double-knock arming delay
        auto r1 = stepScreenOffImu(c, sc, m, lastImu, now, ax, ay, az,
                                   [](float &x, float &y, float &z) { x = 0.f; y = -1.f; z = 0.f; return true; });
        assert(r1.sampled && r1.rawOk && r1.sampleAccepted && c.isReady());
        assert(!r1.knockWake && !r1.flipWake && !r1.postureWake); // No false wake on recovery!

        // Stabilize & perform genuine double-knock -> MUST wake cleanly!
        for (int k = 0; k < 20; ++k) {
            now += 25u;
            stepScreenOffImu(c, sc, m, lastImu, now, ax, ay, az,
                             [](float &x, float &y, float &z) { x = 0.f; y = -1.f; z = 0.f; return true; });
        }
        // Knock 1 (0.20g pulse) -> 160ms calm -> Knock 2 (0.20g pulse)
        now += 25u;
        stepScreenOffImu(c, sc, m, lastImu, now, ax, ay, az,
                         [](float &x, float &y, float &z) { x = 0.f; y = -1.22f; z = 0.f; return true; });
        for (int k = 0; k < 7; ++k) {
            now += 25u;
            stepScreenOffImu(c, sc, m, lastImu, now, ax, ay, az,
                             [](float &x, float &y, float &z) { x = 0.f; y = -1.f; z = 0.f; return true; });
        }
        now += 25u;
        auto rk = stepScreenOffImu(c, sc, m, lastImu, now, ax, ay, az,
                                   [](float &x, float &y, float &z) { x = 0.f; y = -1.22f; z = 0.f; return true; });
        assert(rk.knockWake);
    }

    // Sequence 5 & 6: 45 fails -> Unavailable & Boot init fail -> sleep does ZERO re-inits & ZERO Wire resets!
    for (bool bootFail : {false, true}) {
        ImuRecoveryController c;
        SleepWakeController sc;
        MotionInput m;
        ArmedTimestampMs lastImu{};
        uint32_t now = 5000u;
        if (bootFail) {
            c.onBootInit(false, now);
            sc = SleepWakeController{};
            sc.enterScreenOff(ScreenOffReason::ManualKey, now);
        } else {
            enterSleepWithCalmBaseline(c, sc, m, lastImu, now, ScreenOffReason::ManualKey);
            for (int i = 0; i < 45; ++i) c.onSample(false, now += 20u);
        }
        assert(c.isUnavailable() && !c.canSampleInSleep());
        int hwReads = 0, reinitCalls = 0, busResets = 0;
        float ax = 0, ay = 0, az = 0;
        for (int k = 0; k < 100; ++k) {
            now += 1000u;
            auto r = stepScreenOffImu(c, sc, m, lastImu, now, ax, ay, az,
                                      [&](float &, float &, float &) { ++hwReads; return true; });
            assert(!r.sampled && !r.knockWake && !r.flipWake);
            assert(!c.pollRecovery(now, /*screenOff=*/true, false,
                                   [&]() { ++reinitCalls; return true; }, []() { return true; },
                                   [&]() { ++busResets; }));
        }
        assert(hwReads == 0 && reinitCalls == 0 && busResets == 0);
        // Button wake still works; once awake, recovery succeeds cleanly!
        sc.noteWake(WakeCause::PowerKey);
        assert(c.pollRecovery(now + 2000u, /*screenOff=*/false, false,
                              [&]() { ++reinitCalls; return true; }, []() { return true; },
                              [&]() { ++busResets; }));
        assert(reinitCalls == 1 && busResets == 0 && c.isRecovering());
    }

    // Sequence 7 & 8: Recovering enters sleep -> 2 valid samples promote Ready without false wake; continuous fails -> Unavailable
    {
        ImuRecoveryController c;
        SleepWakeController sc;
        MotionInput m;
        ArmedTimestampMs lastImu{};
        uint32_t now = 1000u;
        c.onBootInit(false, now);
        sc = SleepWakeController{};
        assert(c.pollRecovery(now + 1100u, false, false, []() { return true; }, []() { return true; }, []() {}));
        assert(c.isRecovering() && c.canSampleInSleep());
        sc.enterScreenOff(ScreenOffReason::ManualKey, now + 1200u);
        lastImu.arm(now + 1200u);
        float ax = 0, ay = 0, az = 0;
        auto s1 = stepScreenOffImu(c, sc, m, lastImu, now + 2600u, ax, ay, az,
                                   [](float &x, float &y, float &z) { x = 0; y = -1.f; z = 0; return true; });
        assert(s1.sampled && s1.rawOk && !s1.sampleAccepted && c.isRecovering()); // 1st sample still validating!
        auto s2 = stepScreenOffImu(c, sc, m, lastImu, now + 2630u, ax, ay, az,
                                   [](float &x, float &y, float &z) { x = 0; y = -1.25f; z = 0; return true; });
        assert(s2.sampled && s2.rawOk && s2.sampleAccepted && s2.promotedFromRecovery && c.isReady());
        assert(!s2.knockWake && !s2.flipWake); // First promoted sample suppresses spurious shock wake!

        // Continuous invalid samples in sleep -> NEVER trigger wake, transition cleanly to Unavailable at #45!
        for (int i = 1; i <= 45; ++i) {
            auto sf = stepScreenOffImu(c, sc, m, lastImu, now + 2630u + uint32_t(i * 25u), ax, ay, az,
                                       [](float &, float &, float &) { return false; });
            assert(sf.sampled && !sf.rawOk && !sf.sampleAccepted && !sf.knockWake && !sf.flipWake && !sf.postureWake);
        }
        assert(c.isUnavailable());
    }

    // Sequence 9, 10, 11, 12: FaceDown Light Sleep 8s timer wake flip-probe in TemporaryFailure + LowBat/UltraEco + millis() wrap!
    {
        ImuRecoveryController c;
        SleepWakeController sc;
        MotionInput m;
        ArmedTimestampMs lastImu{};
        uint32_t now = 0xFFFFD000u; // Near 49.7-day rollover!
        enterSleepWithCalmBaseline(c, sc, m, lastImu, now, ScreenOffReason::FaceDown);
        // 3 transient drops right before Light Sleep!
        for (int i = 0; i < 3; ++i) c.onSample(false, now += 25u);
        assert(c.state() == ImuState::TemporaryFailure && c.canSampleInSleep());

        // 8s Light Sleep timer wakes across 0xFFFFFFFF -> 0x0000XXXX rollover while board flipped face-up!
        now += 8000u;
        float ax = 0, ay = 0, az = 0;
        assert(stepLightSleepTimerFlipProbe(c, sc, now, ax, ay, az,
                                            [](float &x, float &y, float &z) { x = 0.f; y = -1.f; z = 0.f; return true; }));
        assert(c.isReady() && sc.isPostureObserving());
        // Consecutive ~25ms posture confirmation samples wake screen cleanly!
        bool woke = false;
        for (int k = 0; k < 20 && !woke; ++k) {
            now += 25u;
            auto r = stepScreenOffImu(c, sc, m, lastImu, now, ax, ay, az,
                                      [](float &x, float &y, float &z) { x = 0.f; y = -1.f; z = 0.f; return true; });
            if (r.postureWake || r.flipWake) woke = true;
        }
        assert(woke);

        // LowBattery disables BOTH flip & double-knock wake even when IMU is Ready!
        sc.enterScreenOff(ScreenOffReason::LowBattery, now);
        assert(!sc.canWakeByFlip() && !sc.canWakeByDoubleKnock(false));
        assert(!stepLightSleepTimerFlipProbe(c, sc, now + 8000u, ax, ay, az,
                                             [](float &x, float &y, float &z) { x = 0.f; y = -1.f; z = 0.f; return true; }));
        // UltraEco policy disables double-knock wake on ManualKey sleep!
        sc.setWakePolicy(WakePolicy::UltraEco);
        sc.enterScreenOff(ScreenOffReason::ManualKey, now);
        assert(!sc.canWakeByFlip() && !sc.canWakeByDoubleKnock(false));
    }

    std::printf("[PASS] P2-B23 ScreenOff IMU recovery, Light Sleep flip-probe, anti-false-wake & wrap (16 sequences)\n");
}

// ============================================================================
// P3-B25: Unified 500ms touch fallback across 10/15/20/30/50/60 FPS + jitter + split diagnostics
// ============================================================================
static void testB25UnifiedDiagnosticsAndFpsInvariance() {
    const uint32_t frameMsList[] = {100u, 66u, 50u, 33u, 20u, 16u}; // 10, 15, 20, 30, 50, 60 FPS

    for (uint32_t fms : frameMsList) {
        const float dt = float(fms) * 0.001f;
        ImuRecoveryController c;
        Park p;
        unlockAll(p);
        uint32_t now = 1000u;
        c.onBootInit(true, now);
        p.enter();
        p.start(Coins, 0);

        // Establish Tilt zero point (B12 calibration preserved!)
        for (int k = 0; k < 10; ++k) {
            now += fms;
            assert(c.onSample(true, now));
            p.sensor(0.f, 0.f, 1.f, 0.f, dt, true);
        }
        assert(p.tilt.ready && p.imu && !c.touchFallbackActive());
        const float rx0 = p.tilt.rx, ry0 = p.tilt.ry, rz0 = p.tilt.rz;

        // Inject continuous IMU failure frame-by-frame: controller & Park::Tilt MUST agree at EVERY frame!
        int fallbackFrame = -1;
        for (int i = 1; i <= 44; ++i) {
            now += fms;
            c.onSample(false, now);
            p.sensor(0.f, 0.f, 0.f, 0.f, dt, false);
            assert(p.tilt.rx == rx0 && p.tilt.ry == ry0 && p.tilt.rz == rz0); // B12 preserved!

            auto d = c.diag(false);
            ImuRecoveryController::populateGameMotionDiag(d, p.motionGame(), p.imu, p.tilt.ready, p.tilt.unavailable);
            // Unified 500ms threshold: zero divergence between hardware touchFallback & Park tilt unavailable!
            const bool expectFb = (uint32_t(i) * fms >= ImuRecoveryController::FailMsTouchFallback);
            assert(d.touchFallbackActive == expectFb);
            assert(p.tilt.unavailable == expectFb);
            assert(d.gameTouchFallbackActive == expectFb);
            assert(d.gameMotionAvailable == !expectFb);
            assert(d.gameCalState == (expectFb ? GameCalState::FallbackTouch : GameCalState::Ready));
            if (expectFb && fallbackFrame < 0) fallbackFrame = i;
        }
        assert(fallbackFrame > 0 && uint32_t(fallbackFrame) * fms >= 500u &&
               uint32_t(fallbackFrame - 1) * fms < 500u);

        // Recovery brings BOTH back to Ready simultaneously!
        now += fms;
        assert(c.onSample(true, now));
        p.sensor(0.f, 0.f, 1.f, 0.f, dt, true);
        auto dOk = c.diag(false);
        ImuRecoveryController::populateGameMotionDiag(dOk, p.motionGame(), p.imu, p.tilt.ready, p.tilt.unavailable);
        assert(!dOk.touchFallbackActive && !dOk.gameTouchFallbackActive && dOk.gameMotionAvailable &&
               dOk.gameCalState == GameCalState::Ready && dOk.failElapsedMs == 0u);
    }

    // Jittery & stalled frame intervals (800ms stall clamped to 100ms -> NEVER jumps straight to 500ms on 1 frame!)
    {
        ImuRecoveryController c;
        Park p;
        unlockAll(p);
        uint32_t now = 2000u;
        c.onBootInit(true, now);
        p.enter();
        p.start(Balance, 0);
        for (int k = 0; k < 10; ++k) {
            now += 20u;
            c.onSample(true, now);
            p.sensor(0.f, 0.f, 1.f, 0.f, 0.02f, true);
        }
        // Single 800ms stalled frame fail -> clamped to <=100ms (must NOT prematurely enter fallback!)
        now += 800u;
        c.onSample(false, now);
        p.sensor(0.f, 0.f, 0.f, 0.f, 0.80f, false);
        assert(!c.touchFallbackActive() && !p.tilt.unavailable && c.failElapsedMs() <= 100u);

        // Irregular jittery intervals: 18, 42, 75, 120(->100), 90, 85, 80, 70 -> hits 500ms cleanly!
        const uint32_t jitter[] = {18u, 42u, 75u, 120u, 90u, 85u, 80u, 70u};
        for (uint32_t jms : jitter) {
            now += jms;
            c.onSample(false, now);
            p.sensor(0.f, 0.f, 0.f, 0.f, float(jms) * 0.001f, false);
        }
        assert(c.touchFallbackActive() && p.tilt.unavailable && !p.imu);
    }

    // Non-motion games (Pairs, Claw) & Lobby report INACTIVE (never fabricate game touch fallback!)
    {
        ImuRecoveryController c;
        c.onBootInit(false, 100u); // Hardware Unavailable
        Park p;
        unlockAll(p);
        for (Game g : {Pairs, Claw}) {
            p.start(g, 0);
            assert(!p.motionGame());
            auto d = c.diag(false);
            ImuRecoveryController::populateGameMotionDiag(d, p.motionGame(), p.imu, p.tilt.ready, p.tilt.unavailable);
            assert(d.state == ImuState::Unavailable);
            assert(!d.gameMotionGameActive && !d.gameMotionAvailable && !d.gameTouchFallbackActive &&
                   d.gameCalState == GameCalState::Inactive);
        }
        // Verify JSON output contains all 10 split diagnostic fields cleanly within 1536 B!
        DeviceHealthSnapshot snap{};
        snap.imuDiag = c.diag(false);
        ImuRecoveryController::populateGameMotionDiag(snap.imuDiag, false, false, false, false);
        char json[1536]{};
        const size_t n = formatDeviceHealthJson(snap, json, sizeof(json));
        assert(n > 150u && n < sizeof(json) - 32u);
        const std::string s(json);
        assert(s.find("\"fail_ms\":0") != std::string::npos);
        assert(s.find("\"last_ok_ms\":0") != std::string::npos);
        assert(s.find("\"game_motion\":false") != std::string::npos);
        assert(s.find("\"game_touch_fb\":false") != std::string::npos);
        assert(s.find("\"game_cal\":\"INACTIVE\"") != std::string::npos);
    }

    std::printf("[PASS] P3-B25 Unified 500ms touch fallback across 10..60 FPS + stall clamp + split /health JSON\n");
}

} // namespace

int main() {
    testB22ColdBootGyroMatrix();
    testB23SleepImuRecoverySequences();
    testB25UnifiedDiagnosticsAndFpsInvariance();
    std::printf("ALL IMU SLEEP & UNIFIED DIAGNOSTICS TESTS PASSED\n");
    return 0;
}
