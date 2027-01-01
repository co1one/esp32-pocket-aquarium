#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <algorithm>
#include "time_utils.h"

namespace aquarium {

// v43.9 Reliable NVS Persistence Tracker & Mockable Writer Interface (B09).
// Guarantees:
// - Every Preferences put* write return value is verified.
// - Failed bits stay dirty instead of being silently cleared.
// - Exponential backoff (10s -> 20s -> 40s -> 60s) prevents per-frame NVS flash hammering on failure.
// - Tracks last successful save time, failure count, and last failing key for diagnostics.
// - Bounded shutdown time budget ensures critical-battery power-off never stalls indefinitely.

class INvsWriter {
public:
    virtual ~INvsWriter() = default;
    virtual bool open(const char *ns, bool readOnly) = 0;
    virtual void close() = 0;
    virtual bool putUChar(const char *key, uint8_t v) = 0;
    virtual bool putUShort(const char *key, uint16_t v) = 0;
    virtual bool putUInt(const char *key, uint32_t v) = 0;
    virtual bool putInt(const char *key, int32_t v) = 0;
    virtual bool putFloat(const char *key, float v) = 0;
    virtual bool putBool(const char *key, bool v) = 0;
    virtual bool putString(const char *key, const char *v) = 0;
    virtual bool putBytes(const char *key, const void *buf, size_t len) = 0;
};

struct NvsHealthStats {
    bool hasLastSaveOk = false;
    uint32_t lastSaveOkMs = 0;
    uint64_t lastSaveOkUptimeSec = 0;
    uint32_t saveSuccessCount = 0;
    uint32_t saveFailCount = 0;
    uint8_t consecutiveFails = 0;
    uint32_t pendingSettingsMask = 0;
    bool progressDirty = false;
    bool hatsDirty = false;
    bool bottlesDirty = false;
    bool nicknamesDirty = false;
    char lastFailKey[24]{};
};

class NvsPersistenceTracker {
public:
    static constexpr uint32_t DefaultSettingsDebounceMs = 600u;
    static constexpr uint32_t BaseRetryBackoffMs        = 10000u;
    static constexpr uint32_t MaxRetryBackoffMs         = 60000u;
    static constexpr uint32_t NormalShutdownBudgetMs    = 1500u;
    static constexpr uint32_t CriticalShutdownBudgetMs  = 450u;

    void markSettingDirty(uint32_t bitMask, uint32_t nowMs) {
        if (bitMask == 0u) return;
        pendingMask |= bitMask;
        settingsDirtySince.arm(nowMs);
    }

    void markProgressDirty(uint32_t nowMs) {
        progressDirty = true;
        if (!progressDirtySince.isArmed()) progressDirtySince.arm(nowMs);
    }

    void markHatsDirty() { hatsDirty = true; }
    void markBottlesDirty() { bottlesDirty = true; }
    void markNicknamesDirty() { nicknamesDirty = true; }

    void clearProgressDirty() {
        progressDirty = false;
        progressDirtySince.clear();
    }
    void clearHatsDirty() { hatsDirty = false; }
    void clearBottlesDirty() { bottlesDirty = false; }
    void clearNicknamesDirty() { nicknamesDirty = false; }

    bool hasAnyDirty() const {
        return pendingMask != 0u || progressDirty || hatsDirty || bottlesDirty || nicknamesDirty;
    }

    uint32_t pendingSettingsMask() const { return pendingMask; }
    bool isProgressDirty() const { return progressDirty; }
    bool isHatsDirty() const { return hatsDirty; }
    bool isBottlesDirty() const { return bottlesDirty; }
    bool isNicknamesDirty() const { return nicknamesDirty; }

    bool isInBackoff(uint32_t nowMs) const {
        return retryBackoff.isActiveConst(nowMs);
    }

    bool shouldFlushSettings(uint32_t nowMs, uint32_t debounceMs = DefaultSettingsDebounceMs) const {
        if (pendingMask == 0u) return false;
        if (retryBackoff.isActiveConst(nowMs)) return false;
        return settingsDirtySince.hasElapsed(nowMs, debounceMs);
    }

    bool shouldRetryRecord(bool dirty, uint32_t nowMs) const {
        return dirty && !retryBackoff.isActiveConst(nowMs);
    }

    // Called per-bit during settings flush: ONLY clears the dirty bit when the write genuinely succeeded!
    bool recordSettingWrite(uint32_t bit, bool ok, const char *keyName) {
        if (ok) {
            pendingMask &= ~bit;
            return true;
        }
        setLastFailKey(keyName);
        return false;
    }

    void noteFlushOutcome(bool ok, uint32_t nowMs, uint64_t uptimeSec, const char *failKey = nullptr) {
        if (ok) {
            hasLastSaveOk = true;
            lastSaveOkMs = nowMs;
            lastSaveOkUptimeSec = uptimeSec;
            ++saveSuccessCount;
            consecutiveFails = 0u;
            retryBackoff.clear();
            if (pendingMask == 0u) settingsDirtySince.clear();
        } else {
            ++saveFailCount;
            if (consecutiveFails < 8u) ++consecutiveFails;
            if (failKey && failKey[0]) setLastFailKey(failKey);
            const uint8_t shift = consecutiveFails > 1u ? std::min<uint8_t>(uint8_t(consecutiveFails - 1u), 3u) : 0u;
            const uint32_t backoffMs = std::min<uint32_t>(MaxRetryBackoffMs, BaseRetryBackoffMs << shift);
            retryBackoff.setAfter(nowMs, backoffMs);
        }
    }

    static bool withinShutdownBudget(uint32_t startMs, uint32_t nowMs, bool criticalBattery) {
        const uint32_t budget = criticalBattery ? CriticalShutdownBudgetMs : NormalShutdownBudgetMs;
        return !elapsedMs(nowMs, startMs, budget);
    }

    NvsHealthStats stats() const {
        NvsHealthStats s{};
        s.hasLastSaveOk = hasLastSaveOk;
        s.lastSaveOkMs = lastSaveOkMs;
        s.lastSaveOkUptimeSec = lastSaveOkUptimeSec;
        s.saveSuccessCount = saveSuccessCount;
        s.saveFailCount = saveFailCount;
        s.consecutiveFails = consecutiveFails;
        s.pendingSettingsMask = pendingMask;
        s.progressDirty = progressDirty;
        s.hatsDirty = hatsDirty;
        s.bottlesDirty = bottlesDirty;
        s.nicknamesDirty = nicknamesDirty;
        std::memcpy(s.lastFailKey, lastFailKey, sizeof(lastFailKey));
        return s;
    }

private:
    void setLastFailKey(const char *keyName) {
        if (!keyName || !keyName[0]) return;
        std::strncpy(lastFailKey, keyName, sizeof(lastFailKey) - 1u);
        lastFailKey[sizeof(lastFailKey) - 1u] = '\0';
    }

    uint32_t pendingMask = 0u;
    ArmedTimestampMs settingsDirtySince{};
    ArmedTimestampMs progressDirtySince{};
    ArmedDeadlineMs retryBackoff{};
    bool progressDirty = false;
    bool hatsDirty = false;
    bool bottlesDirty = false;
    bool nicknamesDirty = false;
    bool hasLastSaveOk = false;
    uint32_t lastSaveOkMs = 0u;
    uint64_t lastSaveOkUptimeSec = 0ULL;
    uint32_t saveSuccessCount = 0u;
    uint32_t saveFailCount = 0u;
    uint8_t consecutiveFails = 0u;
    char lastFailKey[24]{};
};

} // namespace aquarium
