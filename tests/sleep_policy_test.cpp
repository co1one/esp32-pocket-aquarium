#include <cassert>
#include <cstdio>
#include <random>
#include "../src/sleep_policy.h"
#include "../src/power_logic.h"
#include "../src/motion.h"
#include "../src/fish_guide.h"

using namespace aquarium;

namespace {

void testManualAndAutoIdleNeverWakeByFlip() {
    for (ScreenOffReason r : {ScreenOffReason::ManualKey, ScreenOffReason::ManualTouch, ScreenOffReason::AutoIdle}) {
        SleepWakeController ctrl;
        ctrl.enterScreenOff(r, 1000u);
        assert(ctrl.isScreenOff());
        assert(!ctrl.canWakeByFlip());
        assert(!ctrl.onLightSleepTimerImuSample(50000u, -0.2f, true));
        assert(!ctrl.isPostureObserving());
        assert(!ctrl.updatePostureObservation(50100u, -0.2f, true));
    }
}

void testFaceDownFlipWakeAfterLightSleep45s() {
    SleepWakeController ctrl;
    ctrl.setWakePolicy(WakePolicy::Balanced);
    ctrl.enterScreenOff(ScreenOffReason::FaceDown, 1000u);
    assert(ctrl.canWakeByFlip());
    assert(!ctrl.canWakeByDoubleKnock(false));
    assert(!ctrl.canWakeByTouchDoubleTap(false));

    // Before 45s -> must NOT enter Light Sleep!
    assert(!ctrl.shouldEnterLightSleep(45999u, false, false, false, false, false, true));
    // At 45s -> enters Light Sleep cleanly!
    assert(ctrl.shouldEnterLightSleep(46000u, false, false, false, false, false, true));

    // Simulate 8s Light Sleep -> timer wakeup at 54000ms, still face-down (az = 0.94g)
    assert(!ctrl.onLightSleepTimerImuSample(54000u, 0.94f, true));
    assert(!ctrl.isPostureObserving());
    assert(ctrl.shouldEnterLightSleep(54025u, false, false, false, false, false, true));

    // Simulate another 8s Light Sleep -> user flips screen face-up during sleep!
    // Timer wakeup at 62000ms probes az = -0.15g (< 0.55g) -> opens short observation window & defers Light Sleep!
    assert(ctrl.onLightSleepTimerImuSample(62000u, -0.15f, true));
    assert(ctrl.isPostureObserving());
    assert(!ctrl.shouldEnterLightSleep(62010u, false, false, false, false, false, true));

    // Must NOT wake on 1 sample or pretend 8s sleep interval counted as 280ms!
    assert(!ctrl.updatePostureObservation(62025u, -0.15f, true));
    assert(!ctrl.updatePostureObservation(62050u, -0.15f, true));

    // Feed real 25ms IMU samples -> MUST confirm within < 500ms (around ~300ms)!
    bool woke = false;
    uint32_t wakeTimeMs = 0;
    for (uint32_t t = 62075u; t <= 62500u; t += 25u) {
        if (ctrl.updatePostureObservation(t, -0.12f, true)) {
            woke = true;
            wakeTimeMs = t;
            break;
        }
    }
    assert(woke);
    assert(wakeTimeMs - 62000u >= 280u && wakeTimeMs - 62000u <= 400u);
    assert(!ctrl.isPostureObserving());
    ctrl.noteWake(WakeCause::FlipFaceUp);
    assert(!ctrl.isScreenOff() && ctrl.lastWakeCause() == WakeCause::FlipFaceUp);
}

void testFalseBumpRejectionReturnsToLightSleep() {
    SleepWakeController ctrl;
    ctrl.setWakePolicy(WakePolicy::Balanced);
    ctrl.enterScreenOff(ScreenOffReason::FaceDown, 1000u);
    assert(ctrl.shouldEnterLightSleep(47000u, false, false, false, false, false, true));

    // Brief desk bump during timer wake causes 2 samples < 0.55, then settles back to face-down (0.92g)!
    assert(ctrl.onLightSleepTimerImuSample(55000u, 0.35f, true));
    assert(ctrl.isPostureObserving());
    assert(!ctrl.updatePostureObservation(55025u, 0.38f, true));
    assert(!ctrl.updatePostureObservation(55050u, 0.92f, true)); // Back face-down -> streak reset!
    for (uint32_t t = 55075u; t <= 55840u; t += 25u) {
        assert(!ctrl.updatePostureObservation(t, 0.91f, true));
    }
    // After 850ms window expires -> observation ends cleanly & Light Sleep resumes!
    assert(!ctrl.updatePostureObservation(55900u, 0.91f, true));
    assert(!ctrl.isPostureObserving());
    assert(ctrl.shouldEnterLightSleep(56000u, false, false, false, false, false, true));
}

void testThreeWakePoliciesAndHonestLatencies() {
    // 1. Sensitive: never enters Light Sleep, keeps double-knock live, fast ~350ms flip wake
    {
        SleepWakeController ctrl;
        ctrl.setWakePolicy(WakePolicy::Sensitive);
        ctrl.enterScreenOff(ScreenOffReason::AutoIdle, 0u);
        assert(!wakePolicyAllowsLightSleep(WakePolicy::Sensitive));
        assert(wakePolicyWorstCaseFlipLatencyMs(WakePolicy::Sensitive) == 350u);
        assert(ctrl.canWakeByDoubleKnock(false));
        assert(!ctrl.shouldEnterLightSleep(600000u, false, false, false, false, false, true));
    }
    // 2. Balanced (default): 45s double-knock window, then Light Sleep (8s poll + confirmation <= 8.5s)
    {
        SleepWakeController ctrl;
        assert(ctrl.wakePolicy() == WakePolicy::Balanced);
        ctrl.enterScreenOff(ScreenOffReason::ManualKey, 0u);
        assert(ctrl.canWakeByDoubleKnock(false));
        assert(!ctrl.canWakeByDoubleKnock(true)); // Honestly false inside Light Sleep (no QMI INT GPIO)
        assert(wakePolicyWorstCaseFlipLatencyMs(WakePolicy::Balanced) == 8450u);
        assert(!ctrl.shouldEnterLightSleep(44999u, false, false, false, false, false, true));
        assert(ctrl.shouldEnterLightSleep(45000u, false, false, false, false, false, true));
    }
    // 3. UltraEco: 10s Light Sleep entry, disables sleep double-knock
    {
        SleepWakeController ctrl;
        ctrl.setWakePolicy(WakePolicy::UltraEco);
        ctrl.enterScreenOff(ScreenOffReason::ManualKey, 0u);
        assert(!ctrl.canWakeByDoubleKnock(false));
        assert(ctrl.canWakeByTouchDoubleTap(false));
        assert(!ctrl.shouldEnterLightSleep(9999u, false, false, false, false, false, true));
        assert(ctrl.shouldEnterLightSleep(10000u, false, false, false, false, false, true));
    }
    // Policy cycle & sanitizer
    {
        SleepWakeController ctrl;
        assert(sanitizeWakePolicy(99) == WakePolicy::Balanced);
        ctrl.setWakePolicy(WakePolicy::Sensitive);
        assert(ctrl.cycleWakePolicy() == WakePolicy::Balanced);
        assert(ctrl.cycleWakePolicy() == WakePolicy::UltraEco);
        assert(ctrl.cycleWakePolicy() == WakePolicy::Sensitive);
    }
}

void testGuardsUsbLowBatAlarmAndTouchDoubleTap() {
    SleepWakeController ctrl;
    ctrl.setWakePolicy(WakePolicy::Balanced);
    ctrl.enterScreenOff(ScreenOffReason::ManualKey, 1000u);

    // USB / JTAG / criticalBattery / bgNetBusy / touchWaiting / pinsBusy all block Light Sleep!
    assert(!ctrl.shouldEnterLightSleep(60000u, true,  false, false, false, false, true));  // USB
    assert(!ctrl.shouldEnterLightSleep(60000u, false, true,  false, false, false, true));  // JTAG
    assert(!ctrl.shouldEnterLightSleep(60000u, false, false, true,  false, false, true));  // criticalBattery
    assert(!ctrl.shouldEnterLightSleep(60000u, false, false, false, true,  false, true));  // bgNetBusy
    assert(!ctrl.shouldEnterLightSleep(60000u, false, false, false, false, true,  true));  // waiting 2nd tap
    assert(!ctrl.shouldEnterLightSleep(60000u, false, false, false, false, false, false)); // pin held
    assert(ctrl.shouldEnterLightSleep(60000u,  false, false, false, false, false, true));  // all clear!

    // Low-battery overrides touch double-tap & alarm wake!
    assert(!ctrl.canWakeByTouchDoubleTap(true));
    assert(!ctrl.canWakeByAlarm(true));
    assert(ctrl.canWakeByAlarm(false));

    // GPIO wake defers Light Sleep cleanly
    ctrl.onGpioWakeFromLightSleep(60000u);
    assert(!ctrl.shouldEnterLightSleep(61000u, false, false, false, false, false, true));
    assert(ctrl.shouldEnterLightSleep(61500u, false, false, false, false, false, true));

    // Settings Tab 0 Wake Policy hitbox test (x=275, y=76)
    FishGuide g;
    TouchPoint openSet{49, 18};
    g.sample(&openSet, 100);
    for (int i = 0; i < 3; ++i) g.sample(nullptr, 120 + i * 10);
    assert(g.settingsOpened() && g.settingsTab() == 0);
    TouchPoint wkPill{275, 76};
    g.sample(&wkPill, 200);
    FishGuide::Action act = FishGuide::Action::None;
    for (int i = 0; i < 3; ++i) act = g.sample(nullptr, 220 + i * 10);
    assert(act == FishGuide::Action::CycleWakePolicy);
}

void testDoubleKnockAndTouchDoubleTapIntegration() {
    MotionInput mi;
    // Stabilize gravity upright (0, -1, 0)
    for (int i = 0; i < 40; ++i) mi.update(0.0f, -1.0f, 0.0f, 0.025f);
    // Tap 1 (0.20g impulse), quiet 140ms, Tap 2 (0.20g impulse) -> triggers double-knock!
    mi.update(0.0f, -1.0f, 0.20f, 0.025f);
    for (int i = 0; i < 6; ++i) mi.update(0.0f, -1.0f, 0.0f, 0.025f);
    mi.update(0.0f, -1.0f, 0.20f, 0.025f);
    assert(mi.consumeDoubleKnock());

    TouchDoubleTapWake tw;
    assert(!tw.update(true, 160, 120, 5000u, true, false));
    assert(!tw.update(false, 160, 120, 5030u, true, false));
    assert(tw.waitingSecondTap(5150u));
    assert(tw.update(true, 175, 130, 5220u, true, false)); // Valid 2nd tap wakes!
}

void testStress10000SleepWakeCycles() {
    // Section 10.4 Stress: 10,000 randomized sleep/wake/timer/policy/wrap cycles (fixed seed)!
    std::mt19937 rng(0x51EE439u);
    SleepWakeController ctrl;
    uint32_t now = 0xFFFF0000u; // Start near 32-bit millis() wrap!

    for (int cycle = 0; cycle < 10000; ++cycle) {
        const WakePolicy pol = static_cast<WakePolicy>(rng() % 3u);
        ctrl.setWakePolicy(pol);
        const ScreenOffReason reasons[5] = {
            ScreenOffReason::ManualKey,
            ScreenOffReason::ManualTouch,
            ScreenOffReason::AutoIdle,
            ScreenOffReason::FaceDown,
            ScreenOffReason::LowBattery
        };
        const ScreenOffReason r = reasons[rng() % 5u];
        ctrl.enterScreenOff(r, now);

        // Advance random sleep duration (500ms .. 90s)
        const uint32_t waitMs = 500u + (rng() % 90000u);
        now += waitMs;
        const bool usb = (rng() % 5u) == 0u;
        const bool crit = (r == ScreenOffReason::LowBattery);
        const bool enteredLS = ctrl.shouldEnterLightSleep(now, usb, false, crit, false, false, true);

        if (usb || crit || pol == WakePolicy::Sensitive) {
            assert(!enteredLS);
        } else if (waitMs >= wakePolicyLightSleepDelayMs(pol)) {
            assert(enteredLS);
        }

        if (enteredLS && r == ScreenOffReason::FaceDown) {
            now += 8000u; // Timer wakeup
            const bool realFlip = (rng() & 1u) != 0u;
            if (realFlip) {
                assert(ctrl.onLightSleepTimerImuSample(now, -0.1f, true));
                bool woke = false;
                for (int s = 0; s < 16; ++s) {
                    now += 25u;
                    if (ctrl.updatePostureObservation(now, -0.1f, true)) { woke = true; break; }
                }
                assert(woke);
                ctrl.noteWake(WakeCause::FlipFaceUp);
            } else {
                // False bump or still face-down -> must NEVER wake!
                if (ctrl.onLightSleepTimerImuSample(now, 0.48f, true)) {
                    for (int s = 0; s < 40; ++s) {
                        now += 25u;
                        assert(!ctrl.updatePostureObservation(now, 0.90f, true));
                    }
                    assert(!ctrl.isPostureObserving());
                }
                ctrl.noteWake(WakeCause::PowerKey);
            }
        } else {
            // Non-FaceDown sleep must NEVER wake on flip!
            if (r != ScreenOffReason::FaceDown) {
                assert(!ctrl.onLightSleepTimerImuSample(now, -0.2f, true));
            }
            ctrl.noteWake(WakeCause::PowerKey);
        }
        assert(!ctrl.isScreenOff());
        now += 100u + (rng() % 2000u);
    }
}

} // namespace

int main() {
    testManualAndAutoIdleNeverWakeByFlip();
    testFaceDownFlipWakeAfterLightSleep45s();
    testFalseBumpRejectionReturnsToLightSleep();
    testThreeWakePoliciesAndHonestLatencies();
    testGuardsUsbLowBatAlarmAndTouchDoubleTap();
    testDoubleKnockAndTouchDoubleTapIntegration();
    testStress10000SleepWakeCycles();
    std::printf("sleep_policy_test: ALL PASS (B04 flip-wake, B05 3 wake modes, guards, 10k stress cycles)\n");
    return 0;
}
