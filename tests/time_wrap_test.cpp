#include <cassert>
#include <cmath>
#include <cstdio>
#include "../src/time_utils.h"
#include "../src/power_logic.h"
#include "../src/sleep_policy.h"
#include "../src/fish_guide.h"
#include "../src/grass_drag.h"
#include "../src/scene.h"

using namespace aquarium;

namespace {

void testCoreWrapHelpersAtExactBoundaries() {
    // Explicit required boundary values: 0xFFFFFF00, 0xFFFFFFF0, 0xFFFFFFFF, 0x00000000, 0x00000010, 0x00000100
    assert(diffMs(0x00000000u, 0xFFFFFF00u) == 0x100u);
    assert(diffMs(0x00000010u, 0xFFFFFFF0u) == 0x20u);
    assert(diffMs(0x00000100u, 0xFFFFFFFFu) == 0x101u);
    assert(diffUs(0x00000010u, 0xFFFFFFF0u) == 0x20u);

    assert(elapsedMs(0x00000000u, 0xFFFFFF00u, 256u));
    assert(!elapsedMs(0xFFFFFFFFu, 0xFFFFFF00u, 256u));
    assert(elapsedMs(0x00000100u, 0xFFFFFF00u, 512u));
    assert(elapsedUs(0x00000010u, 0xFFFFFFF0u, 32u));

    // Deadline starts before wrap (0xFFFFFFF0 + 32 = 0x00000010)
    const uint32_t dl = 0xFFFFFFF0u + 32u;
    assert(dl == 0x00000010u);
    assert(isBeforeDeadlineMs(0xFFFFFFF0u, dl));
    assert(isBeforeDeadlineMs(0xFFFFFFFFu, dl));
    assert(isBeforeDeadlineMs(0x00000000u, dl));
    assert(!deadlineReachedMs(0x00000000u, dl));
    assert(deadlineRemainingMs(0x00000000u, dl) == 16u);
    assert(deadlineReachedMs(0x00000010u, dl));
    assert(deadlineReachedMs(0x00000100u, dl));
    assert(deadlineRemainingMs(0x00000100u, dl) == 0u);
}

void testZeroIsNeverSentinel() {
    // ArmedTimestampMs armed at EXACTLY millis() == 0
    ArmedTimestampMs ts;
    assert(!ts.isArmed());
    ts.arm(0x00000000u);
    assert(ts.isArmed());
    assert(ts.elapsed(0x00000000u) == 0u);
    assert(ts.elapsed(0x00000010u) == 16u);
    assert(ts.hasElapsed(0x00000100u, 256u));
    ts.clear();
    assert(!ts.isArmed());

    // ArmedDeadlineMs whose target lands on EXACTLY 0x00000000u!
    ArmedDeadlineMs dl;
    dl.setAfter(0xFFFFFF00u, 0x100u);
    assert(dl.deadline == 0x00000000u);
    assert(dl.isActive(0xFFFFFF00u));
    assert(dl.isActive(0xFFFFFFF0u));
    assert(dl.isActive(0xFFFFFFFFu));
    assert(dl.remaining(0xFFFFFFFFu) == 1u);
    assert(!dl.isActive(0x00000000u)); // Expired cleanly at 0 and auto-disarmed!
    assert(!dl.armed);
}

void testMonotonicClock64AndMultiMonthFallbackClock() {
    // Step MonotonicClock64 across 3 full 49.7-day rollovers (150 days!)
    MonotonicClock64 mc;
    uint32_t hw = 0xFFFF0000u;
    mc.reset(hw);
    uint64_t expectedMs = 0;
    // Step in 10-day chunks (864,000,000 ms < 2^31) across 150 days!
    constexpr uint32_t TenDaysMs = 864000000u;
    for (int i = 0; i < 15; ++i) {
        hw += TenDaysMs;
        expectedMs += TenDaysMs;
        assert(mc.updateMs(hw) == expectedMs);
    }
    assert(mc.uptimeSec(hw) == expectedMs / 1000ULL);

    // FallbackEpochClock across 60 days (> 49.7d rollover!) with hourly queries
    FallbackEpochClock clk;
    const int64_t startEpoch = 1767000000LL;
    uint32_t m = 0xFFFFFF00u;
    clk.setAnchor(startEpoch, m);
    int64_t expectedEpoch = startEpoch;
    for (int hr = 0; hr < 60 * 24; ++hr) {
        m += 3600000u; // 1 hour
        expectedEpoch += 3600LL;
        assert(clk.currentEpochSec(m) == expectedEpoch);
    }
}

void testTouchDoubleTapAndPowerKeyAcrossWrap() {
    // TouchDoubleTapWake: Tap 1 at 0x00000000u (exact zero!) -> Tap 2 at 200ms!
    {
        TouchDoubleTapWake tw;
        assert(!tw.update(true, 160, 120, 0x00000000u, true, false));
        assert(tw.waitingSecondTap(0x00000010u));
        assert(!tw.update(false, 160, 120, 0x00000020u, true, false));
        assert(tw.update(true, 165, 125, 0x000000C8u, true, false));
    }
    // TouchDoubleTapWake: Tap 1 at 0xFFFFFF80u -> Tap 2 at 0x00000040u (dt = 0xC0 = 192ms)!
    {
        TouchDoubleTapWake tw;
        assert(!tw.update(true, 160, 120, 0xFFFFFF80u, true, false));
        assert(!tw.update(false, 160, 120, 0xFFFFFFA0u, true, false));
        assert(tw.waitingSecondTap(0x00000000u));
        assert(tw.waitingSecondTap(0x00000010u));
        assert(tw.update(true, 160, 120, 0x00000040u, true, false));
    }
    // PowerKeyController: short press crossing 0xFFFFFFF0 -> 0x00000100
    {
        PowerKeyController pk;
        pk.begin(false);
        assert(pk.update(true, 0xFFFFFFE0u, PowerMode::Active) == PowerEvent::None);
        assert(pk.update(true, 0x00000000u, PowerMode::Active) == PowerEvent::None); // Debounced pressed (32ms)
        assert(pk.isPressed());
        assert(pk.update(false, 0x00000080u, PowerMode::Active) == PowerEvent::None);
        assert(pk.update(false, 0x000000B0u, PowerMode::Active) == PowerEvent::ToggleScreen);
    }
    // PowerKeyController: 3s shutdown hold crossing 0xFFFFFA00 -> 0x00000600
    {
        PowerKeyController pk;
        pk.begin(false);
        pk.update(true, 0xFFFFFA00u, PowerMode::Active);
        pk.update(true, 0xFFFFFA25u, PowerMode::Active); // Debounced press at 0xFFFFFA25
        assert(pk.update(true, 0x00000000u, PowerMode::Active) == PowerEvent::None);
        assert(pk.shutdownHoldProgress() > 0.2f && pk.shutdownHoldProgress() < 0.8f);
        assert(pk.update(true, 0xFFFFFA25u + 3010u, PowerMode::Active) == PowerEvent::RequestShutdown);
    }
}

void testFishGuideAndSleepControllerAcrossWrap() {
    // FishGuide pinch charge & touch shutdown across 0xFFFFFF00 -> 0x00000100
    FishGuide g;
    TouchPoint waterPt{160, 140};
    assert(g.sample(&waterPt, 0xFFFFFF80u) == FishGuide::Action::None);
    assert(g.sample(&waterPt, 0x00000050u) == FishGuide::Action::None); // 208ms elapsed
    assert(g.pinchChargeProgress() > 0.35f && g.pinchChargeProgress() < 0.50f);
    assert(g.sample(&waterPt, 0x000000E0u) == FishGuide::Action::Pinch); // 352ms elapsed!
    g.cancel();

    // SleepWakeController light-sleep defer crossing 0xFFFFFF00 -> 0x00000600
    SleepWakeController ctrl;
    ctrl.setWakePolicy(WakePolicy::Balanced);
    ctrl.enterScreenOff(ScreenOffReason::FaceDown, 0xFFFF4000u); // 49152ms before 0
    assert(ctrl.shouldEnterLightSleep(0xFFFFFF00u, false, false, false, false, false, true));
    ctrl.onGpioWakeFromLightSleep(0xFFFFFF00u); // Defers 1400ms -> deadline 0x00000478
    assert(!ctrl.shouldEnterLightSleep(0xFFFFFFF0u, false, false, false, false, false, true));
    assert(!ctrl.shouldEnterLightSleep(0x00000000u, false, false, false, false, false, true));
    assert(!ctrl.shouldEnterLightSleep(0x00000100u, false, false, false, false, false, true));
    assert(ctrl.shouldEnterLightSleep(0x00000500u, false, false, false, false, false, true));
    // AquariumDragGesture long-press across 0xFFFFFF00 -> 0x00000000 -> 0x00000180 (exact 0 must NOT block!)
    {
        Scene s(42u);
        s.setPropMask(Scene::AllSeabedPropsMask, false);
        for (int i = 0; i < int(s.fishCount()); ++i) { s.fish[i].x = 40.0f; s.fish[i].y = 60.0f; }
        AquariumDragGesture dg;
        const TouchPoint cavePt{s.cavePositionX(), s.cavePositionY() - 10};
        assert(dg.sample(s, &cavePt, true, 0xFFFFFE80u)); // 384ms before 0
        assert(dg.sample(s, &cavePt, true, 0x00000000u)); // 384ms elapsed at exact 0 -> not yet 520ms
        assert(!dg.consumeCaveLongPress());
        assert(dg.sample(s, &cavePt, true, 0x000000A0u)); // 544ms elapsed -> triggers cave long-press!
        assert(dg.consumeCaveLongPress());
        dg.cancel(s);
        // Also press at exact t=0 and hold 530ms
        assert(dg.sample(s, &cavePt, true, 0u));
        assert(dg.sample(s, &cavePt, true, 530u));
        assert(dg.consumeCaveLongPress());
    }
}

void testLongRunFloatAnimationRebase() {
    // Verify 30 virtual days of Scene::time rebasing keeps float animation precision tight!
    Scene s(12345u);
    for (int day = 0; day < 30; ++day) {
        s.time = 86399.95f;
        s.step(0.10f);  // Advances time to 86400.05f
        s.step(0.033f); // Entry check time >= 86400.0f triggers rebaseTimeClock(86400.0f)
        assert(std::isfinite(s.time));
        assert(s.clockRebaseCount() == uint32_t(day + 1));
        assert(s.time >= 0.0f && s.time < 1.0f);
        // Step 15 normal frames and ensure fish phases advance, all fish stay finite/in-bounds,
        // and swimming fish keep moving smoothly (some fish may rest in cave/grass with shifted wakeTime).
        float x0[aquarium::N]{};
        float ph0[aquarium::N]{};
        for (int i = 0; i < int(s.fishCount()); ++i) {
            x0[i] = s.fish[i].x;
            ph0[i] = s.fish[i].phase;
        }
        for (int f = 0; f < 15; ++f) s.step(0.033f);
        int movedCount = 0;
        int phaseAdvanced = 0;
        for (int i = 0; i < int(s.fishCount()); ++i) {
            assert(std::isfinite(s.fish[i].x) && std::isfinite(s.fish[i].y));
            assert(std::isfinite(s.fish[i].phase));
            assert(s.fish[i].x >= 10.0f && s.fish[i].x <= 310.0f);
            assert(s.fish[i].y >= 20.0f && s.fish[i].y <= 220.0f);
            if (std::fabs(s.fish[i].x - x0[i]) > 1e-4f) ++movedCount;
            if (std::fabs(s.fish[i].phase - ph0[i]) > 1e-4f) ++phaseAdvanced;
        }
        assert(movedCount > 0 && phaseAdvanced > 0);
    }
}

} // namespace

int main() {
    testCoreWrapHelpersAtExactBoundaries();
    testZeroIsNeverSentinel();
    testMonotonicClock64AndMultiMonthFallbackClock();
    testTouchDoubleTapAndPowerKeyAcrossWrap();
    testFishGuideAndSleepControllerAcrossWrap();
    testLongRunFloatAnimationRebase();
    std::printf("time_wrap_test: ALL PASS (0xFFFFFF00..0x00000100 wrap, 0-sentinel, 150d clock, 30d rebase)\n");
    return 0;
}
