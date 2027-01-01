#pragma once
#include <cstdint>
#include <algorithm>

namespace aquarium {

// v43.9 Wrap-safe 32-bit monotonic millisecond & microsecond timing helpers.
// Safe across millis() 49.7-day rollover and micros() 71.6-minute rollover.
// Deadline helpers are valid for horizons strictly less than 2^31 (~24.85 days for ms).

inline uint32_t diffMs(uint32_t now, uint32_t start) {
    return static_cast<uint32_t>(now - start);
}

inline uint32_t diffUs(uint32_t now, uint32_t start) {
    return static_cast<uint32_t>(now - start);
}

inline bool elapsedMs(uint32_t now, uint32_t start, uint32_t duration) {
    return static_cast<uint32_t>(now - start) >= duration;
}

inline bool elapsedUs(uint32_t now, uint32_t start, uint32_t duration) {
    return static_cast<uint32_t>(now - start) >= duration;
}

inline bool deadlineReachedMs(uint32_t now, uint32_t deadline) {
    return static_cast<int32_t>(now - deadline) >= 0;
}

inline bool isBeforeDeadlineMs(uint32_t now, uint32_t deadline) {
    return static_cast<int32_t>(now - deadline) < 0;
}

inline uint32_t deadlineRemainingMs(uint32_t now, uint32_t deadline) {
    const int32_t rem = static_cast<int32_t>(deadline - now);
    return rem > 0 ? static_cast<uint32_t>(rem) : 0u;
}

// Explicit armed timestamp (never uses 0 as a sentinel, so millis() == 0 on 49.7d wrap never misfires!).
struct ArmedTimestampMs {
    bool armed = false;
    uint32_t start = 0;

    void arm(uint32_t nowMs) {
        armed = true;
        start = nowMs;
    }
    void clear() {
        armed = false;
        start = 0;
    }
    bool isArmed() const { return armed; }
    uint32_t elapsed(uint32_t nowMs) const {
        return armed ? diffMs(nowMs, start) : 0u;
    }
    bool hasElapsed(uint32_t nowMs, uint32_t durationMs) const {
        return armed && elapsedMs(nowMs, start, durationMs);
    }
};

// Explicit armed future deadline (valid for horizons < 2^31 ms ~ 24.85 days).
struct ArmedDeadlineMs {
    bool armed = false;
    uint32_t deadline = 0;

    void armAfter(uint32_t nowMs, uint32_t durationMs) {
        const uint32_t target = nowMs + durationMs;
        if (!armed || static_cast<int32_t>(target - deadline) > 0) {
            deadline = target;
            armed = true;
        }
    }
    void setAfter(uint32_t nowMs, uint32_t durationMs) {
        deadline = nowMs + durationMs;
        armed = true;
    }
    void clear() {
        armed = false;
        deadline = 0;
    }
    bool isActive(uint32_t nowMs) {
        if (!armed) return false;
        if (deadlineReachedMs(nowMs, deadline)) {
            armed = false;
            return false;
        }
        return true;
    }
    bool isActiveConst(uint32_t nowMs) const {
        return armed && isBeforeDeadlineMs(nowMs, deadline);
    }
    bool isExpired(uint32_t nowMs) const {
        return armed && deadlineReachedMs(nowMs, deadline);
    }
    uint32_t remaining(uint32_t nowMs) const {
        return armed ? deadlineRemainingMs(nowMs, deadline) : 0u;
    }
};

// 64-bit monotonic uptime accumulator fed periodically by 32-bit millis() (immune to 49.7-day wrap!).
class MonotonicClock64 {
public:
    void reset(uint32_t nowMs = 0) {
        initialized = true;
        lastMs = nowMs;
        totalMs = 0;
    }
    uint64_t updateMs(uint32_t nowMs) {
        if (!initialized) {
            initialized = true;
            lastMs = nowMs;
            return totalMs;
        }
        totalMs += static_cast<uint64_t>(diffMs(nowMs, lastMs));
        lastMs = nowMs;
        return totalMs;
    }
    uint64_t uptimeMs(uint32_t nowMs) const {
        if (!initialized) return 0;
        return totalMs + static_cast<uint64_t>(diffMs(nowMs, lastMs));
    }
    uint64_t uptimeSec(uint32_t nowMs) const {
        return uptimeMs(nowMs) / 1000ULL;
    }

private:
    bool initialized = false;
    uint32_t lastMs = 0;
    uint64_t totalMs = 0;
};

// Wrap-safe software fallback clock anchored from NTP/RTC/Phone sync.
// Periodically rebases its anchor every >= 3600s so 32-bit millis() rollover never corrupts wall time!
class FallbackEpochClock {
public:
    void setAnchor(int64_t epochSec, uint32_t nowMs) {
        baseEpochSec = epochSec;
        lastAnchoredEpochSec = epochSec;
        anchorMs = nowMs;
        valid = true;
    }
    void clear() {
        baseEpochSec = 0;
        lastAnchoredEpochSec = 0;
        anchorMs = 0;
        valid = false;
    }
    bool isValid() const { return valid; }

    int64_t elapsedSinceAnchorSec(uint32_t nowMs) {
        if (!valid) return 0;
        const int64_t nowSec = currentEpochSec(nowMs);
        return nowSec > lastAnchoredEpochSec ? (nowSec - lastAnchoredEpochSec) : 0;
    }

    int64_t currentEpochSec(uint32_t nowMs) {
        if (!valid) return 0;
        const uint32_t dtMs = diffMs(nowMs, anchorMs);
        const uint32_t wholeSec = dtMs / 1000u;
        if (wholeSec >= 3600u) {
            baseEpochSec += static_cast<int64_t>(wholeSec);
            anchorMs += wholeSec * 1000u;
            return baseEpochSec;
        }
        return baseEpochSec + static_cast<int64_t>(wholeSec);
    }

private:
    bool valid = false;
    int64_t baseEpochSec = 0;
    int64_t lastAnchoredEpochSec = 0;
    uint32_t anchorMs = 0;
};

} // namespace aquarium
