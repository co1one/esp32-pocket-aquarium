#include <cassert>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <string>
#include "../src/concurrency_guard.h"
#include "../src/persistence_guard.h"
#include "../src/diagnostics.h"

using namespace aquarium;

namespace {

// Deterministic mock mutex for verifying B07 lock/unlock/timeout/null-handle invariants!
class MockMutex {
public:
    bool isValid = true;
    bool held = false;
    bool forceFailNextLock = false;
    int lockAttempts = 0;
    int lockSuccesses = 0;
    int unlockCalls = 0;
    int illegalUnlockCalls = 0;

    bool valid() const { return isValid; }
    bool tryLock(uint32_t timeoutMs) {
        (void)timeoutMs;
        ++lockAttempts;
        if (!isValid || held || forceFailNextLock) {
            forceFailNextLock = false;
            return false;
        }
        held = true;
        ++lockSuccesses;
        return true;
    }
    void unlock() {
        ++unlockCalls;
        if (!held) {
            ++illegalUnlockCalls;
        } else {
            held = false;
        }
    }
};

void testConcurrencyGuardsAndBoundedWait() {
    // 1. Normal acquire & RAII release
    {
        MockMutex mx;
        {
            ScopedLock<MockMutex> lk(&mx, 100u);
            assert(lk.ownsLock() && bool(lk) && mx.held);
        }
        assert(!mx.held && mx.lockSuccesses == 1 && mx.unlockCalls == 1 && mx.illegalUnlockCalls == 0);
    }
    // 2. Lock timeout / contention -> NEVER executes critical section, NEVER calls unlock!
    {
        MockMutex mx;
        mx.forceFailNextLock = true;
        int criticalEntered = 0;
        {
            ScopedLock<MockMutex> lk(&mx, 100u);
            assert(!lk.ownsLock() && !bool(lk));
            if (lk) ++criticalEntered;
        }
        assert(criticalEntered == 0);
        assert(mx.unlockCalls == 0 && mx.illegalUnlockCalls == 0);
    }
    // 3. Invalid / failed-to-create mutex -> safe degradation, zero unlock calls!
    {
        MockMutex mx;
        mx.isValid = false;
        {
            ScopedLock<MockMutex> lk(&mx, 100u);
            assert(!lk.ownsLock());
        }
        assert(mx.lockAttempts == 0 && mx.unlockCalls == 0 && mx.illegalUnlockCalls == 0);
    }
    // 4. Null pointer mutex -> safe no-op!
    {
        ScopedLock<MockMutex> lk(nullptr, 100u);
        assert(!lk.ownsLock());
    }
    // 5. Early release does NOT double-unlock in destructor!
    {
        MockMutex mx;
        {
            ScopedLock<MockMutex> lk(&mx, 100u);
            assert(lk.ownsLock());
            lk.releaseEarly();
            assert(!lk.ownsLock() && !mx.held);
        }
        assert(mx.unlockCalls == 1 && mx.illegalUnlockCalls == 0);
    }
    // 6. Bounded atomic flag wait (succeeds across wrap, and times out cleanly without hanging!)
    {
        std::atomic<bool> bgRunning{true};
        uint32_t simMs = 0xFFFFFFE0u;
        int yields = 0;
        const bool ok = waitForAtomicFlagClear(
            bgRunning, 500u,
            [&]() { return simMs; },
            [&]() {
                simMs += 20u;
                if (++yields >= 5) bgRunning.store(false, std::memory_order_release);
            });
        assert(ok && yields == 5 && !bgRunning.load());

        // Stuck task times out cleanly after 200ms without infinite spin!
        bgRunning.store(true, std::memory_order_release);
        simMs = 1000u;
        yields = 0;
        const bool ok2 = waitForAtomicFlagClear(
            bgRunning, 200u,
            [&]() { return simMs; },
            [&]() { simMs += 25u; ++yields; });
        assert(!ok2 && yields == 8);
    }
}

void testNvsPersistenceDirtyRetentionAndBackoff() {
    NvsPersistenceTracker tr;
    constexpr uint32_t BitA = 1u << 0;
    constexpr uint32_t BitB = 1u << 1;
    constexpr uint32_t BitC = 1u << 2;

    // 1. Debounce wait
    tr.markSettingDirty(BitA | BitB | BitC, 1000u);
    assert(!tr.shouldFlushSettings(1400u, 600u));
    assert(tr.shouldFlushSettings(1600u, 600u));

    // 2. Partial failure: BitA succeeds, BitB fails, BitC succeeds -> ONLY BitB remains dirty!
    assert(tr.recordSettingWrite(BitA, true, "bright"));
    assert(!tr.recordSettingWrite(BitB, false, "vol_mute"));
    assert(tr.recordSettingWrite(BitC, true, "theme"));
    tr.noteFlushOutcome(false, 1600u, 2ULL, "vol_mute");

    assert(tr.pendingSettingsMask() == BitB); // BitB preserved, BitA & BitC cleared!
    assert(tr.stats().saveFailCount == 1u);
    assert(tr.stats().consecutiveFails == 1u);
    assert(std::strcmp(tr.stats().lastFailKey, "vol_mute") == 0);
    assert(!tr.stats().hasLastSaveOk);

    // 3. Exponential backoff prevents hammering Flash every frame! (1st fail = 10s backoff)
    assert(tr.isInBackoff(1600u));
    assert(!tr.shouldFlushSettings(11599u, 600u));
    assert(tr.shouldFlushSettings(11600u, 600u));

    // 2nd consecutive fail -> 20s backoff!
    tr.noteFlushOutcome(false, 11600u, 12ULL, "vol_mute");
    assert(tr.stats().consecutiveFails == 2u);
    assert(!tr.shouldFlushSettings(31599u, 600u));
    assert(tr.shouldFlushSettings(31600u, 600u));

    // 3rd consecutive fail -> 40s backoff; 4th -> 60s cap!
    tr.noteFlushOutcome(false, 31600u, 32ULL, "vol_mute");
    assert(!tr.shouldFlushSettings(71599u, 600u));
    tr.noteFlushOutcome(false, 71600u, 72ULL, "vol_mute");
    assert(!tr.shouldFlushSettings(131599u, 600u));
    assert(tr.shouldFlushSettings(131600u, 600u));

    // 4. Recovery succeeds -> clears BitB, resets backoff & consecutiveFails, records lastSaveOk!
    assert(tr.recordSettingWrite(BitB, true, "vol_mute"));
    tr.noteFlushOutcome(true, 131600u, 132ULL);
    assert(tr.pendingSettingsMask() == 0u);
    assert(!tr.isInBackoff(131600u));
    assert(tr.stats().hasLastSaveOk && tr.stats().lastSaveOkUptimeSec == 132ULL);
    assert(tr.stats().saveSuccessCount == 1u && tr.stats().consecutiveFails == 0u);

    // 5. Bounded shutdown budget (critical battery = 450ms, normal = 1500ms), wrap-safe!
    assert(NvsPersistenceTracker::withinShutdownBudget(0xFFFFFF00u, 0x000000A0u, true));  // 416ms < 450ms
    assert(!NvsPersistenceTracker::withinShutdownBudget(0xFFFFFF00u, 0x00000100u, true)); // 512ms >= 450ms
    assert(NvsPersistenceTracker::withinShutdownBudget(0xFFFFFF00u, 0x00000400u, false)); // 1280ms < 1500ms
    assert(!NvsPersistenceTracker::withinShutdownBudget(0xFFFFFF00u, 0x00000500u, false)); // 1536ms >= 1500ms
}

void testDeviceHealthDiagnosticsAndZeroSecrets() {
    PerfStatsTracker pt;
    assert(!pt.valid());
    pt.recordSample(35.0f);
    pt.recordSample(28.5f);
    pt.recordSample(33.0f);
    assert(pt.valid());
    assert(pt.minimum() <= 28.6f && pt.current() >= 32.9f);

    // 1. Populated snapshot JSON covers all 9 categories & sanitizes fail key
    DeviceHealthSnapshot s{};
    s.firmwareVersion = FirmwareVersion;
    s.uptimeSec = 98765ULL;
    s.resetReason = resetReasonName(1); // POWERON
    s.perfValid = true;
    s.fpsCur = pt.current();
    s.fpsAvg = pt.average();
    s.fpsMin = pt.minimum();
    s.memValid = true;
    s.freeSramBytes = 148u * 1024u;
    s.minFreeSramBytes = 112u * 1024u;
    s.freePsramBytes = 5120u * 1024u;
    s.storageState = StorageState::Ready;
    s.fsSpaceValid = true;
    s.fsReadable = true;
    s.fsWritable = true;
    s.fsCanDelete = true;
    s.fsTotalKb = 9800u;
    s.fsUsedKb = 1500u;
    s.fsFreeKb = 8300u;
    s.validPhotos = 7u;
    s.corruptPhotos = 0u;
    s.galleryHealth = GalleryIndexHealth::Ok;
    s.hasLastNvsSave = true;
    s.lastNvsSaveUptimeSec = 98700ULL;
    s.nvsSaveFails = 1u;
    std::strcpy(s.nvsLastFailKey, "bad\"key\\x");
    s.batteryValid = true;
    s.batteryVoltage = 4.08f;
    s.batteryPercent = 91;
    s.usbPowered = false;
    s.wakePolicy = WakePolicy::Balanced;
    s.lastWakeCause = WakeCause::FlipFaceUp;
    s.customBgmMask = 0b101u;
    s.customAlarm = true;
    s.audioPackReady = true;

    char json[1536]{};
    const size_t n = formatDeviceHealthJson(s, json, sizeof(json));
    assert(n > 100u && n < sizeof(json));
    const std::string js(json);
    assert(js.find("\"fw\":\"V43.9.4\"") != std::string::npos);
    assert(js.find("\"reset\":\"POWERON\"") != std::string::npos);
    assert(js.find("\"min\":28.5") != std::string::npos);
    assert(js.find("\"min_sram_kb\":112") != std::string::npos);
    assert(js.find("\"state\":\"READY\"") != std::string::npos);
    assert(js.find("\"valid\":7") != std::string::npos);
    assert(js.find("\"last_ok_s\":98700") != std::string::npos);
    assert(js.find("\"last_err\":\"bad_key_x\"") != std::string::npos); // Sanitized!
    assert(js.find("\"last_wake\":\"FLIP_UP\"") != std::string::npos);
    assert(js.find("\"bgm1\":true") != std::string::npos);
    assert(js.find("\"bgm2\":false") != std::string::npos);
    assert(js.find("\"bgm3\":true") != std::string::npos);
    // Strict security invariant: NEVER contains wifi password fields!
    assert(js.find("pass") == std::string::npos);
    assert(js.find("ssid") == std::string::npos);

    // 2. Missing/unknown data emits explicit nulls / -1 instead of fabricated numbers!
    DeviceHealthSnapshot empty{};
    char json2[1536]{};
    formatDeviceHealthJson(empty, json2, sizeof(json2));
    const std::string js2(json2);
    assert(js2.find("\"cur\":null") != std::string::npos);
    assert(js2.find("\"free_sram_kb\":null") != std::string::npos);
    assert(js2.find("\"total_kb\":null,\"used_kb\":null,\"free_kb\":null") != std::string::npos);
    assert(js2.find("\"last_ok_s\":null") != std::string::npos);
    assert(js2.find("\"vbat\":null,\"pct\":-1") != std::string::npos);
}

} // namespace

int main() {
    testConcurrencyGuardsAndBoundedWait();
    testNvsPersistenceDirtyRetentionAndBackoff();
    testDeviceHealthDiagnosticsAndZeroSecrets();
    std::printf("persistence_test: ALL PASS (B07 RAII mutex & bounded wait, B09 NVS dirty/backoff/budget, Section 8 diagnostics)\n");
    return 0;
}
