#include "../src/rtc_clock_sync.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

using namespace aquarium;
using namespace aquarium::park;

namespace {

static void fillRtcRegs(uint8_t dt[7], uint16_t year, uint8_t month, uint8_t day,
                        uint8_t hour, uint8_t minute, uint8_t second, bool osFlag = false) {
    dt[0] = uint8_t(encodeBcd(second) | (osFlag ? 0x80u : 0x00u));
    dt[1] = encodeBcd(minute);
    dt[2] = encodeBcd(hour);
    dt[3] = encodeBcd(day);
    dt[4] = 0x00u; // weekday
    dt[5] = encodeBcd(month);
    dt[6] = encodeBcd(uint8_t(year >= 2000u ? (year - 2000u) : 0u));
}

static void syncPark(Park &p, const ClockSyncController &cs) {
    p.setDate(cs.date.code(), cs.effectiveTimeSource());
}

// ============================================================================
// P2-B21: Atomic PCF85063A snapshot validation & ClockSyncController tests
// ============================================================================
static void testRtcAtomicValidationAndRecovery() {
    // 1. Boot RTC unavailable (I2C read fails) -> Invalid, daily bonus blocked, normal game works
    {
        ClockSyncController cs;
        Park p;
        uint8_t dt[7]{};
        const auto r = cs.onRtcPoll(false, 0x00u, dt, 1000u);
        assert(r.outcome == RtcPollOutcome::Unavailable && !r.snapshotValid);
        assert(!cs.date.valid() && cs.minutes == -1 && cs.effectiveTimeSource() == TimeSource::Invalid);
        syncPark(p, cs);
        assert(!p.dailyAvailable());
        // Normal play & first-clear reward still work cleanly without valid clock!
        p.start(Feed, 0);
        p.finish(true);
        assert(p.won && !p.goalDaily && p.reward == 6);
    }

    // 2. 100 consecutive polls with OS=1 (exact rtc.cpp reproducer!) -> NEVER opens daily!
    {
        ClockSyncController cs;
        Park p;
        uint8_t dt[7]{};
        fillRtcRegs(dt, 2026, 1, 1, 0, 0, 0, /*osFlag=*/true);
        for (int i = 0; i < 100; ++i) {
            const auto r = cs.onRtcPoll(true, 0x00u, dt, uint32_t(i * 15000u));
            assert(r.outcome == RtcPollOutcome::Unavailable && !r.snapshotValid);
            assert(cs.date.code() == 0u && cs.minutes == -1);
            assert(cs.effectiveTimeSource() == TimeSource::Invalid);
            syncPark(p, cs);
            assert(!p.dailyAvailable());
        }
        // 3. OS clears -> atomic recovery to RtcUncalibrated -> daily opens once (no repeat)!
        dt[0] &= 0x7fu;
        const auto rec = cs.onRtcPoll(true, 0x00u, dt, 1600000u);
        assert(rec.outcome == RtcPollOutcome::HardwareApplied && rec.snapshotValid);
        assert(cs.date.code() == 20260101u && cs.minutes == 0);
        assert(cs.effectiveTimeSource() == TimeSource::RtcUncalibrated);
        syncPark(p, cs);
        assert(p.dailyAvailable());
        p.start(p.daily(), 0);
        p.finish(true);
        assert(p.goalDaily && !p.dailyAvailable());
    }

    // 4. Control_1 STOP (0x20), 12h mode (0x02), EXT_TEST (0x80) rejected atomically
    {
        uint8_t dt[7]{};
        fillRtcRegs(dt, 2026, 6, 15, 12, 30, 0, false);
        for (uint8_t ctrl : {uint8_t(0x20u), uint8_t(0x02u), uint8_t(0x22u), uint8_t(0x80u)}) {
            const auto s = decodePcf85063Snapshot(true, ctrl, dt);
            assert(!s.valid);
        }
        assert(decodePcf85063Snapshot(true, 0x00u, dt).valid);
        assert(decodePcf85063Snapshot(true, 0x01u, dt).valid); // CAP_SEL bit0 is valid
    }

    // 5..8. Invalid second, minute, hour, day, month, year BCD & non-leap Gregorian dates
    {
        uint8_t base[7]{};
        fillRtcRegs(base, 2026, 5, 15, 10, 20, 30, false);
        assert(decodePcf85063Snapshot(true, 0, base).valid);

        auto checkBad = [&](int idx, uint8_t val) {
            uint8_t d[7];
            std::memcpy(d, base, 7);
            d[idx] = val;
            assert(!decodePcf85063Snapshot(true, 0, d).valid);
        };
        // Seconds invalid: 60, low-nibble A, OS=1
        checkBad(0, 0x60u); checkBad(0, 0x0Au); checkBad(0, 0x80u); checkBad(0, 0xFFu);
        // Minutes invalid: 60, 0x1F, 0x70 (bit7 of PCF85063A reg 0x05 is unused/undefined per datasheet)
        checkBad(1, 0x60u); checkBad(1, 0x1Fu); checkBad(1, 0x70u);
        // Hours invalid: 24, 0x2A, 0x39
        checkBad(2, 0x24u); checkBad(2, 0x2Au); checkBad(2, 0x39u);
        // Day invalid: 0, 32, 0x1A
        checkBad(3, 0x00u); checkBad(3, 0x32u); checkBad(3, 0x1Au);
        // Month invalid: 0, 13, 0x1A
        checkBad(5, 0x00u); checkBad(5, 0x13u); checkBad(5, 0x1Au);
        // Year invalid: 2023 (<2024), 0x2A, 0xA0
        checkBad(6, 0x23u); checkBad(6, 0x2Au); checkBad(6, 0xA0u);

        // Gregorian leap-year & days-in-month checks
        uint8_t d[7]{};
        fillRtcRegs(d, 2026, 2, 29, 8, 0, 0); assert(!decodePcf85063Snapshot(true, 0, d).valid); // 2026 non-leap
        fillRtcRegs(d, 2028, 2, 29, 8, 0, 0); assert(decodePcf85063Snapshot(true, 0, d).valid);  // 2028 leap OK
        fillRtcRegs(d, 2026, 4, 31, 8, 0, 0); assert(!decodePcf85063Snapshot(true, 0, d).valid); // Apr has 30d
        fillRtcRegs(d, 2026, 6, 31, 8, 0, 0); assert(!decodePcf85063Snapshot(true, 0, d).valid); // Jun has 30d
        fillRtcRegs(d, 2026, 12, 31, 23, 59, 59); assert(decodePcf85063Snapshot(true, 0, d).valid);
    }

    // 9 & 10. Valid date + invalid time, and valid time + invalid date -> NEVER partial commit!
    {
        ClockSyncController cs;
        Park p;
        uint8_t dt[7]{};
        fillRtcRegs(dt, 2026, 3, 10, 25, 0, 0); // invalid hour 25, valid date
        assert(cs.onRtcPoll(true, 0, dt, 1000u).outcome == RtcPollOutcome::Unavailable);
        assert(cs.date.code() == 0u && cs.minutes == -1);
        syncPark(p, cs);
        assert(!p.dailyAvailable());

        fillRtcRegs(dt, 2026, 3, 0, 9, 30, 0); // invalid day 0, valid time
        assert(cs.onRtcPoll(true, 0, dt, 2000u).outcome == RtcPollOutcome::Unavailable);
        assert(cs.date.code() == 0u && cs.minutes == -1);
        syncPark(p, cs);
        assert(!p.dailyAvailable());
    }

    // 11. Midnight rollover with single invalid field (exact rtc.cpp second half!) -> NO date/time tearing!
    {
        ClockSyncController cs;
        uint8_t dt[7]{};
        fillRtcRegs(dt, 2026, 1, 1, 23, 59, 0, false);
        assert(cs.onRtcPoll(true, 0, dt, 10000u).outcome == RtcPollOutcome::HardwareApplied);
        assert(cs.date.code() == 20260101u && cs.minutes == 23 * 60 + 59);

        // 60s later across midnight: hardware RTC returns 00:00 with invalid day=0x00!
        dt[1] = 0x00u; dt[2] = 0x00u; dt[3] = 0x00u;
        const auto res = cs.onRtcPoll(true, 0, dt, 70000u);
        assert(res.outcome == RtcPollOutcome::FallbackApplied && !res.snapshotValid);
        // Must advance atomically to 2026-01-02 00:00 — NEVER torn 2026-01-01 00:00!
        assert(cs.date.code() == 20260102u && cs.minutes == 0);
    }

    // 12 & 13. Software fallback sustains multi-day RTC outage, then recovers cleanly when HW returns
    {
        ClockSyncController cs;
        Park p;
        uint8_t dt[7]{};
        fillRtcRegs(dt, 2026, 5, 10, 23, 0, 0);
        assert(cs.onRtcPoll(true, 0, dt, 0u).outcome == RtcPollOutcome::HardwareApplied);
        syncPark(p, cs);
        assert(p.dailyAvailable());
        p.start(p.daily(), 0); p.finish(true); assert(p.goalDaily);

        // HW RTC goes offline for 2 hours across midnight (7,200,000 ms)
        uint32_t now = 0u;
        for (int h = 0; h < 2; ++h) {
            now += 3600000u;
            const auto fb = cs.onRtcPoll(false, 0, dt, now);
            assert(fb.outcome == RtcPollOutcome::FallbackApplied);
        }
        assert(cs.date.code() == 20260511u && cs.minutes == 60);
        syncPark(p, cs);
        assert(p.dailyAvailable()); // New day via fallback clock!

        // HW returns cleanly on 2026-05-11 01:05
        fillRtcRegs(dt, 2026, 5, 11, 1, 5, 0);
        const auto hw = cs.onRtcPoll(true, 0, dt, now + 300000u);
        assert(hw.outcome == RtcPollOutcome::HardwareApplied && cs.date.code() == 20260511u && cs.minutes == 65);
    }

    // 14. NTP succeeds while writeRtcDateTime() FAILS -> stale HW RTC MUST NOT overwrite fresh NTP!
    {
        ClockSyncController cs;
        Park p;
        // Boot with stale HW RTC 2025-06-01
        uint8_t stale[7]{};
        fillRtcRegs(stale, 2025, 6, 1, 10, 0, 0);
        assert(cs.onRtcPoll(true, 0, stale, 1000u).outcome == RtcPollOutcome::HardwareApplied);
        assert(cs.date.code() == 20250601u && cs.effectiveTimeSource() == TimeSource::RtcUncalibrated);

        // NTP sync arrives (2026-12-31 14:30:00), but writeRtcDateTime() FAILED (hwRtcWriteOk=false)!
        assert(cs.onExplicitDateTimeSync(TimeSource::NetworkTrusted, 2026, 12, 31, 14, 30, 0, 5000u, false));
        assert(cs.needsHwRtcSync() && cs.date.code() == 20261231u && cs.minutes == 14 * 60 + 30);
        assert(cs.effectiveTimeSource() == TimeSource::NetworkTrusted);

        // Next 5 polls still see stale 2025-06-01 on HW RTC -> MUST remain protected on 2026-12-31 NetworkTrusted!
        for (int k = 1; k <= 5; ++k) {
            const auto res = cs.onRtcPoll(true, 0, stale, 5000u + uint32_t(k * 15000u));
            assert(res.outcome == RtcPollOutcome::HardwareStaleProtected);
            assert(cs.date.code() == 20261231u && cs.effectiveTimeSource() == TimeSource::NetworkTrusted);
        }
        syncPark(p, cs);
        assert(p.timeSource == TimeSource::NetworkTrusted && p.dailyAvailable());
        p.start(p.daily(), 0); p.finish(true); assert(p.goalDaily);

        // Deferred HW write-back succeeds -> HW RTC now reports 2026-12-31 14:32:00 -> seamlessly clears dirty flag!
        uint8_t synced[7]{};
        fillRtcRegs(synced, 2026, 12, 31, 14, 32, 0);
        const auto res = cs.onRtcPoll(true, 0, synced, 125000u);
        assert(res.outcome == RtcPollOutcome::HardwareApplied && !cs.needsHwRtcSync());
        assert(cs.date.code() == 20261231u && cs.effectiveTimeSource() == TimeSource::NetworkTrusted);
    }

    // 15. millis() 49.7-day wraparound with FallbackEpochClock + ClockSyncController
    {
        ClockSyncController cs;
        const uint32_t t0 = 0xFFFF8AD0u; // 30s before 32-bit wrap
        assert(cs.onExplicitDateTimeSync(TimeSource::NetworkTrusted, 2026, 12, 31, 23, 59, 40, t0, false));
        uint8_t bad[7]{};
        fillRtcRegs(bad, 2025, 1, 1, 0, 0, 0, true);
        // Step 60s across BOTH millis() 32-bit rollover AND New Year midnight!
        const uint32_t t1 = t0 + 60000u; // wraps to ~30000ms
        const auto res = cs.onRtcPoll(true, 0, bad, t1);
        assert(res.outcome == RtcPollOutcome::HardwareStaleProtected);
        assert(cs.date.code() == 20270101u && cs.minutes == 0 && cs.second == 40);
        assert(cs.effectiveTimeSource() == TimeSource::NetworkTrusted);
    }

    // 16. Network sync (HW write OK) followed by sudden HW RTC jump -> downgrades to RtcUncalibrated & Park defers >365d!
    {
        ClockSyncController cs;
        Park p;
        assert(cs.onExplicitDateTimeSync(TimeSource::NetworkTrusted, 2026, 12, 31, 12, 0, 0, 1000u, true));
        syncPark(p, cs);
        p.start(p.daily(), 0); p.finish(true); assert(p.goalDaily);

        uint8_t jumped[7]{};
        fillRtcRegs(jumped, 2029, 6, 15, 12, 1, 0, false);
        const auto res = cs.onRtcPoll(true, 0, jumped, 16000u);
        assert(res.outcome == RtcPollOutcome::HardwareApplied && res.rtcJumpDowngraded);
        assert(cs.effectiveTimeSource() == TimeSource::RtcUncalibrated);
        syncPark(p, cs);
        assert(!p.dailyAvailable() && p.dailyDeferredByFutureJump());
    }

    // 17. Manual time-only edit while RTC is broken (OS=1) preserves display minutes without opening daily bonus
    {
        ClockSyncController cs;
        Park p;
        uint8_t osDt[7]{};
        fillRtcRegs(osDt, 2026, 1, 1, 0, 0, 0, true);
        assert(cs.onRtcPoll(true, 0, osDt, 1000u).outcome == RtcPollOutcome::Unavailable);
        assert(cs.onManualTimeOnly(15, 45, 0, 2000u, false));
        assert(cs.minutes == 15 * 60 + 45 && !cs.date.valid() && cs.effectiveTimeSource() == TimeSource::Invalid);
        // Subsequent poll with OS=1 keeps display minutes while date & TimeSource remain Invalid!
        assert(cs.onRtcPoll(true, 0, osDt, 17000u).outcome == RtcPollOutcome::Unavailable);
        assert(cs.minutes == 15 * 60 + 45 && !cs.date.valid() && cs.effectiveTimeSource() == TimeSource::Invalid);
        syncPark(p, cs);
        assert(!p.dailyAvailable());
    }

    std::printf("[PASS] P2-B21 Atomic RTC snapshot validation & ClockSyncController (17 integration scenarios)\n");
}

} // namespace

int main() {
    testRtcAtomicValidationAndRecovery();
    std::printf("ALL RTC INTEGRATION TESTS PASSED\n");
    return 0;
}
