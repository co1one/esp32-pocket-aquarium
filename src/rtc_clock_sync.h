#pragma once
#include "daylight.h"
#include "park.h"
#include "time_utils.h"
#include "wifi_weather.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace aquarium {

enum class RtcPollOutcome : uint8_t {
    HardwareApplied = 0,
    FallbackApplied,
    HardwareStaleProtected,
    Unavailable
};

struct RtcPollResult {
    RtcPollOutcome outcome = RtcPollOutcome::Unavailable;
    bool rtcJumpDowngraded = false;
    bool snapshotValid = false;
};

// B21: Shared atomic RTC + FallbackEpochClock + RtcTimeSourceTracker coordinator used identically
// by aquarium.ino and host integration tests.
// Guarantees:
// 1. Hardware RTC date and time are validated and committed ATOMICALLY as one snapshot (never
//    combining a stale date with fresh minutes or trusting a date while OS/STOP is set).
// 2. When hardware RTC is invalid, falls back atomically to FallbackEpochClock if previously anchored;
//    otherwise clears both date and minutes and holds TimeSource::Invalid (blocking daily bonus).
// 3. When explicit sync (NTP / Phone / Manual) succeeds in memory but hardware RTC I2C write fails,
//    subsequent polls protect the valid FallbackEpochClock and TimeSource against stale hardware RTC
//    values until hardware RTC matches or a retry write succeeds.
class ClockSyncController {
public:
    CalendarDate date{};
    int minutes = -1;
    uint8_t second = 0;
    FallbackEpochClock fallbackClock{};
    park::RtcTimeSourceTracker tracker{};

    bool needsHwRtcSync() const { return hwRtcWriteDirty_ && fallbackClock.isValid(); }
    void markHwRtcSynced() { hwRtcWriteDirty_ = false; }

    park::TimeSource effectiveTimeSource() const { return tracker.effectiveForDate(date); }

    bool currentCivilForHwWrite(uint32_t nowMs, uint16_t &yy, uint8_t &mo, uint8_t &dd,
                                uint8_t &hh, uint8_t &mm, uint8_t &ss) {
        if (!fallbackClock.isValid()) return false;
        const int64_t nowSec = fallbackClock.currentEpochSec(nowMs);
        return civilFromUnixEpoch(nowSec, yy, mo, dd, hh, mm, ss);
    }

    // Apply an explicit full date+time sync (NTP, PhoneAutoSync, Manual full date+time).
    // Returns true iff the supplied civil date+time was valid and applied.
    bool onExplicitDateTimeSync(park::TimeSource src, uint16_t year, uint8_t month, uint8_t day,
                                uint8_t hour, uint8_t minute, uint8_t sec,
                                uint32_t nowMs, bool hwRtcWriteOk) {
        if (!isValidCivilDate(year, month, day) || hour > 23u || minute > 59u || sec > 59u) return false;
        const int64_t ep = unixEpochFromCivil(year, month, day, hour, minute, sec);
        if (ep < MinValidUnixEpoch) return false;
        date = {year, month, day};
        minutes = int(hour) * 60 + int(minute);
        second = sec;
        fallbackClock.setAnchor(ep, nowMs);
        tracker.onExplicitTimeSync(src, date, nowMs);
        hwRtcWriteDirty_ = !hwRtcWriteOk;
        hasManualTimeOnly_ = false;
        return true;
    }

    // Apply a time-only manual edit (e.g. Settings HH:MM or Serial "T HH:MM").
    // If a valid date already exists, updates fallbackClock + tracker atomically; otherwise updates
    // display minutes ONLY without fabricating a valid date or TimeSource!
    bool onManualTimeOnly(uint8_t hour, uint8_t minute, uint8_t sec, uint32_t nowMs, bool hwRtcWriteOk) {
        if (hour > 23u || minute > 59u || sec > 59u) return false;
        if (date.valid()) {
            return onExplicitDateTimeSync(park::TimeSource::ManualUser, date.year, date.month, date.day,
                                          hour, minute, sec, nowMs, hwRtcWriteOk);
        }
        minutes = int(hour) * 60 + int(minute);
        second = sec;
        hasManualTimeOnly_ = true;
        tracker.onClockUnavailable();
        return true;
    }

    // Process one raw PCF85063A hardware poll atomically.
    RtcPollResult onRtcPoll(bool i2cReadOk, uint8_t control1, const uint8_t dt[7], uint32_t nowMs) {
        RtcPollResult res{};
        const RtcSnapshot snap = decodePcf85063Snapshot(i2cReadOk, control1, dt);
        res.snapshotValid = snap.valid;

        // Protect freshly synced clock (e.g. NTP succeeded while writeRtcDateTime() failed) from being
        // overwritten by an older/stale hardware RTC until hardware RTC agrees within 120 seconds.
        if (hwRtcWriteDirty_ && fallbackClock.isValid()) {
            const int64_t fbSec = fallbackClock.currentEpochSec(nowMs);
            bool hwMatchesFallback = false;
            if (snap.valid) {
                const int64_t hwSec =
                    unixEpochFromCivil(snap.date.year, snap.date.month, snap.date.day,
                                       snap.hour, snap.minute, snap.second);
                const int64_t delta = hwSec >= fbSec ? (hwSec - fbSec) : (fbSec - hwSec);
                hwMatchesFallback = (delta <= 120LL);
            }
            if (!hwMatchesFallback) {
                if (applyFallbackAt(fbSec, nowMs)) {
                    res.outcome = RtcPollOutcome::HardwareStaleProtected;
                    return res;
                }
            } else {
                hwRtcWriteDirty_ = false;
            }
        }

        if (snap.valid) {
            const int64_t ep =
                unixEpochFromCivil(snap.date.year, snap.date.month, snap.date.day,
                                   snap.hour, snap.minute, snap.second);
            if (ep >= MinValidUnixEpoch) {
                // Compare whole snapshots before rebasing. A legitimate midnight rollover
                // differs by seconds, even when its calendar date differs by one day.
                // Scale tolerance with elapsed time since the last external anchor (120s up to
                // 3600s at 1/15 ~= 6.7%) so overnight ESP32-S3 Light Sleep RC drift (~1-5% on
                // internal 150kHz RC when alarm polling is disabled) does not falsely revoke
                // NetworkTrusted while real clock jumps (>120s active or >1h overnight) still downgrade.
                bool unexpected = false;
                if (fallbackClock.isValid()) {
                    const int64_t fbSec = fallbackClock.currentEpochSec(nowMs);
                    const int64_t elapsedSec = fallbackClock.elapsedSinceAnchorSec(nowMs);
                    const int64_t driftAllowance =
                        std::max<int64_t>(120LL, std::min<int64_t>(3600LL, elapsedSec / 15LL));
                    unexpected = std::llabs(ep - fbSec) > driftAllowance;
                }
                res.rtcJumpDowngraded = tracker.onRtcDateRead(snap.date, nowMs);
                if (unexpected && park::isTrustedAuthority(tracker.source)) {
                    tracker.source = park::TimeSource::RtcUncalibrated;
                    res.rtcJumpDowngraded = true;
                }
                date = snap.date;
                minutes = snap.minutes;
                second = snap.second;
                fallbackClock.setAnchor(ep, nowMs);
                hasManualTimeOnly_ = false;
                res.outcome = RtcPollOutcome::HardwareApplied;
                return res;
            }
        }

        // Snapshot invalid (I2C fail, STOP=1, OS=1, bad BCD, bad Gregorian date, etc.):
        // NEVER partially update date or mix stale date with fresh minutes!
        if (fallbackClock.isValid()) {
            const int64_t fbSec = fallbackClock.currentEpochSec(nowMs);
            if (applyFallbackAt(fbSec, nowMs)) {
                res.outcome = RtcPollOutcome::FallbackApplied;
                return res;
            }
        }

        // Neither valid hardware RTC nor valid software fallback clock -> hold Invalid cleanly.
        date = {};
        if (!hasManualTimeOnly_) {
            minutes = -1;
            second = 0;
        }
        tracker.onClockUnavailable();
        res.outcome = RtcPollOutcome::Unavailable;
        return res;
    }

private:
    bool hwRtcWriteDirty_ = false;
    bool hasManualTimeOnly_ = false;

    bool applyFallbackAt(int64_t epochSec, uint32_t nowMs) {
        uint16_t yy = 0;
        uint8_t mo = 0, dd = 0, hh = 0, mm = 0, ss = 0;
        if (!civilFromUnixEpoch(epochSec, yy, mo, dd, hh, mm, ss)) return false;
        date = {yy, mo, dd};
        minutes = int(hh) * 60 + int(mm);
        second = ss;
        tracker.onFallbackDateRead(date, nowMs);
        return true;
    }
};

struct SerialClockCommand {
    bool hasDate = false;
    uint16_t year = 0;
    uint8_t month = 0;
    uint8_t day = 0;
    uint8_t hour = 0;
    uint8_t minute = 0;
    uint8_t second = 0;
};

// Strict parser for serial RTC sync payloads after leading 'T'/'C':
//   "YYYY-MM-DD HH:MM" / "YYYY-MM-DD HH:MM:SS" / "HH:MM" / "HH:MM:SS"
inline bool parseSerialClockCommand(const char *buf, SerialClockCommand &out) {
    out = {};
    if (!buf) return false;
    auto skipWs = [](const char *&p) {
        while (*p == ' ' || *p == '\t') ++p;
    };
    auto parseUInt = [](const char *&p, int minDigits, int maxDigits, int &val) -> bool {
        val = 0;
        int n = 0;
        while (*p >= '0' && *p <= '9' && n < maxDigits) {
            val = val * 10 + (*p - '0');
            ++p;
            ++n;
        }
        return n >= minDigits && (*p < '0' || *p > '9');
    };
    const char *p = buf;
    skipWs(p);
    int a = 0, b = 0, c = 0, hh = 0, mm = 0, ss = 0;
    const char *q = p;
    if (parseUInt(q, 4, 4, a) && *q == '-' &&
        (++q, parseUInt(q, 1, 2, b)) && *q == '-' &&
        (++q, parseUInt(q, 1, 2, c)) && (*q == ' ' || *q == 'T')) {
        ++q;
        skipWs(q);
        if (!parseUInt(q, 1, 2, hh) || *q != ':' || (++q, !parseUInt(q, 1, 2, mm))) return false;
        if (*q == ':') {
            ++q;
            if (!parseUInt(q, 1, 2, ss)) return false;
        }
        skipWs(q);
        if (*q != '\0') return false;
        if (!isValidCivilDate(uint16_t(a), uint8_t(b), uint8_t(c)) ||
            hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 59) {
            return false;
        }
        out.hasDate = true;
        out.year = uint16_t(a);
        out.month = uint8_t(b);
        out.day = uint8_t(c);
        out.hour = uint8_t(hh);
        out.minute = uint8_t(mm);
        out.second = uint8_t(ss);
        return true;
    }
    q = p;
    if (parseUInt(q, 1, 2, hh) && *q == ':' && (++q, parseUInt(q, 1, 2, mm))) {
        if (*q == ':') {
            ++q;
            if (!parseUInt(q, 1, 2, ss)) return false;
        }
        skipWs(q);
        if (*q != '\0') return false;
        if (hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 59) return false;
        out.hasDate = false;
        out.hour = uint8_t(hh);
        out.minute = uint8_t(mm);
        out.second = uint8_t(ss);
        return true;
    }
    return false;
}

} // namespace aquarium
