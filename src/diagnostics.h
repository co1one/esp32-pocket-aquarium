#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>
#include "polaroid_store.h"
#include "storage_manager.h"
#include "gallery_index.h"
#include "audio_diagnostics.h"
#include "sleep_policy.h"
#include "imu_recovery.h"

namespace aquarium {

// v43.9.1 Lightweight Device Health Diagnostics & Storage Maintenance Snapshot (Section 8, B20).
// - Zero per-frame FS scans or expensive heap traversals (populated on demand or at <=0.5s telemetry ticks).
// - NEVER accepts or emits Wi-Fi passwords or private user text!
// - Explicitly marks unavailable/unmeasured metrics as null / -1 / "UNKNOWN" (never fabricates zeros!).

inline const char *resetReasonName(int espResetReason) {
    // Matches esp_reset_reason_t numeric values across ESP-IDF 5.x / Arduino-ESP32 3.0.x.
    switch (espResetReason) {
        case 1:  return "POWERON";
        case 2:  return "EXT";
        case 3:  return "SW";
        case 4:  return "PANIC";
        case 5:  return "INT_WDT";
        case 6:  return "TASK_WDT";
        case 7:  return "WDT";
        case 8:  return "DEEPSLEEP";
        case 9:  return "BROWNOUT";
        case 10: return "SDIO";
        case 11: return "USB";
        case 12: return "JTAG";
        default: return "UNKNOWN";
    }
}

class PerfStatsTracker {
public:
    void reset() {
        curFps = 0.0f;
        avgFps = 0.0f;
        minFps = 0.0f;
        samples = 0u;
    }

    void recordSample(float fps) {
        if (!std::isfinite(fps) || fps <= 0.1f || fps > 240.0f) return;
        curFps = fps;
        if (samples == 0u) {
            avgFps = fps;
            minFps = fps;
        } else {
            avgFps += (fps - avgFps) * 0.12f;
            if (fps < minFps) minFps = fps;
        }
        if (samples < 0xFFFFFFFFu) ++samples;
    }

    bool valid() const { return samples > 0u; }
    float current() const { return curFps; }
    float average() const { return avgFps; }
    float minimum() const { return minFps; }

private:
    float curFps = 0.0f;
    float avgFps = 0.0f;
    float minFps = 0.0f;
    uint32_t samples = 0u;
};

struct DeviceHealthSnapshot {
    // 1. System
    const char *firmwareVersion = FirmwareVersion;
    uint64_t uptimeSec = 0ULL;
    const char *resetReason = "UNKNOWN";
    // 2. Performance
    bool perfValid = false;
    float fpsCur = 0.0f;
    float fpsAvg = 0.0f;
    float fpsMin = 0.0f;
    // 3. Memory
    bool memValid = false;
    uint32_t freeSramBytes = 0u;
    uint32_t minFreeSramBytes = 0u;
    uint32_t freePsramBytes = 0u;
    // 4. Filesystem (FFat) — v43.9.1 expanded for B16/B17/B19/B20
    bool fsSpaceValid = false;
    StorageState storageState = StorageState::Uninitialized;
    bool fsReadable = false;
    bool fsWritable = false;
    bool fsCanDelete = false;
    uint32_t fsTotalKb = 0u;
    uint32_t fsUsedKb = 0u;
    uint32_t fsFreeKb = 0u;
    const char *fsLastErr = "NONE";
    StorageInitOutcome fsLastRecovery = StorageInitOutcome::None;
    // 5. Gallery — v43.9.3 expanded for B12-B14, B20-B21, B24-B29
    GalleryState galleryState = GalleryState::Uninitialized;
    uint8_t validPhotos = 0u;
    uint8_t corruptPhotos = 0u;
    uint8_t uncertainPhotos = 0u;
    uint8_t orphanPhotos = 0u;
    uint8_t indeterminateTx = 0u;
    uint32_t photoReadFails = 0u;
    uint32_t photoTransientFails = 0u;
    uint16_t galleryDeletePendingMask = 0u;
    GalleryIndexHealth galleryHealth = GalleryIndexHealth::Empty;
    GalleryFailReason galleryFailReason = GalleryFailReason::None;
    const char *gallerySaveStage = "NONE";
    // 6. NVS Persistence
    bool hasLastNvsSave = false;
    uint64_t lastNvsSaveUptimeSec = 0ULL;
    uint32_t nvsSaveFails = 0u;
    char nvsLastFailKey[24]{};
    // 7. Power
    bool batteryValid = false;
    float batteryVoltage = 0.0f;
    int8_t batteryPercent = -1;
    bool usbPowered = false;
    // 8. Sleep & Wake
    WakePolicy wakePolicy = WakePolicy::Balanced;
    WakeCause lastWakeCause = WakeCause::ColdBoot;
    // 9. Audio — v43.9.3 live per-slot diagnostics & historical counters (B23, B30)
    uint8_t customBgmMask = 0u; // bit0..2 = bgm1..3
    bool customAlarm = false;
    bool customGreet = false;
    bool audioPackReady = false;
    bool audioBakerRunning = false;
    uint8_t audioPendingMask = 0u;        // bit0..4 = current pending recovery slots
    uint8_t audioPendingCleanupMask = 0u; // bit0..4 = current pending cleanup slots
    uint8_t audioCorruptMask = 0u;        // bit0..4 = current corrupt slots
    bool audioHadIoErr = false;
    AudioSlotState audioSlotStates[5]{
        AudioSlotState::Empty, AudioSlotState::Empty, AudioSlotState::Empty,
        AudioSlotState::Empty, AudioSlotState::Empty
    };
    uint32_t audioUploadFails = 0u;
    uint32_t audioDeleteFails = 0u;
    uint32_t audioRecoveryRuns = 0u;
    // 10. IMU health & recovery diagnostics (B13)
    ImuRecoveryDiag imuDiag{};
};

// Formats lightweight DeviceHealthSnapshot into a compact, zero-heap JSON string.
// Guaranteed zero Wi-Fi passwords or private user data!
inline size_t formatDeviceHealthJson(const DeviceHealthSnapshot &s, char *out, size_t outCap) {
    if (!out || outCap < 32u) return 0u;
    auto sanitizeAscii = [](const char *in, char *dst, size_t cap, const char *fallback) {
        if (!in || !in[0]) {
            std::snprintf(dst, cap, "%s", fallback);
            return;
        }
        size_t i = 0u;
        for (; i + 1u < cap && in[i]; ++i) {
            const char c = in[i];
            dst[i] = ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                      (c >= '0' && c <= '9') || c == '_' || c == '-') ? c : '_';
        }
        dst[i] = '\0';
    };

    const char *fw = (s.firmwareVersion && s.firmwareVersion[0]) ? s.firmwareVersion : "UNKNOWN";
    const char *rr = (s.resetReason && s.resetReason[0]) ? s.resetReason : "UNKNOWN";
    char failKeySafe[24]{};
    sanitizeAscii(s.nvsLastFailKey, failKeySafe, sizeof(failKeySafe), "none");
    char fsErrSafe[24]{};
    sanitizeAscii(s.fsLastErr, fsErrSafe, sizeof(fsErrSafe), "NONE");

    char perfBuf[96];
    if (s.perfValid) {
        std::snprintf(perfBuf, sizeof(perfBuf), "{\"cur\":%.1f,\"avg\":%.1f,\"min\":%.1f}",
                      double(s.fpsCur), double(s.fpsAvg), double(s.fpsMin));
    } else {
        std::snprintf(perfBuf, sizeof(perfBuf), "{\"cur\":null,\"avg\":null,\"min\":null}");
    }
    char memBuf[112];
    if (s.memValid) {
        std::snprintf(memBuf, sizeof(memBuf), "{\"free_sram_kb\":%u,\"min_sram_kb\":%u,\"free_psram_kb\":%u}",
                      unsigned(s.freeSramBytes / 1024u), unsigned(s.minFreeSramBytes / 1024u),
                      unsigned(s.freePsramBytes / 1024u));
    } else {
        std::snprintf(memBuf, sizeof(memBuf), "{\"free_sram_kb\":null,\"min_sram_kb\":null,\"free_psram_kb\":null}");
    }
    char fsSpaceBuf[96];
    if (s.fsSpaceValid || s.fsTotalKb > 0u) {
        std::snprintf(fsSpaceBuf, sizeof(fsSpaceBuf), "\"total_kb\":%u,\"used_kb\":%u,\"free_kb\":%u",
                      unsigned(s.fsTotalKb), unsigned(s.fsUsedKb), unsigned(s.fsFreeKb));
    } else {
        std::snprintf(fsSpaceBuf, sizeof(fsSpaceBuf), "\"total_kb\":null,\"used_kb\":null,\"free_kb\":null");
    }
    char nvsSaveBuf[32];
    if (s.hasLastNvsSave) std::snprintf(nvsSaveBuf, sizeof(nvsSaveBuf), "%llu", static_cast<unsigned long long>(s.lastNvsSaveUptimeSec));
    else std::snprintf(nvsSaveBuf, sizeof(nvsSaveBuf), "null");

    char pwrBuf[96];
    if (s.batteryValid) {
        std::snprintf(pwrBuf, sizeof(pwrBuf), "{\"vbat\":%.2f,\"pct\":%d,\"usb\":%s}",
                      double(s.batteryVoltage), int(s.batteryPercent), s.usbPowered ? "true" : "false");
    } else {
        std::snprintf(pwrBuf, sizeof(pwrBuf), "{\"vbat\":null,\"pct\":-1,\"usb\":%s}",
                      s.usbPowered ? "true" : "false");
    }

    uint8_t audioPendingCnt = 0u;
    uint8_t audioCleanupCnt = 0u;
    for (uint8_t b = 0u; b < 5u; ++b) {
        if ((s.audioPendingMask & (1u << b)) != 0u) ++audioPendingCnt;
        if ((s.audioPendingCleanupMask & (1u << b)) != 0u) ++audioCleanupCnt;
    }

    const int n = std::snprintf(
        out, outCap,
        "{\"sys\":{\"fw\":\"%s\",\"uptime_s\":%llu,\"reset\":\"%s\"},"
        "\"perf\":%s,"
        "\"mem\":%s,"
        "\"fs\":{\"state\":\"%s\",\"state_zh\":\"%s\",\"readable\":%s,\"writable\":%s,\"can_del\":%s,%s,"
        "\"last_err\":\"%s\",\"last_rec\":\"%s\",\"last_rec_zh\":\"%s\"},"
        "\"gallery\":{\"state\":\"%s\",\"state_zh\":\"%s\",\"valid\":%u,\"corrupt\":%u,\"orphan\":%u,\"indet\":%u,"
        "\"index\":\"%s\",\"index_zh\":\"%s\",\"fail_reason\":\"%s\",\"save_stage\":\"%s\","
        "\"uncertain\":%u,\"read_fails\":%lu,\"transient_fails\":%lu,\"del_pending\":%u},"
        "\"nvs\":{\"last_ok_s\":%s,\"fails\":%u,\"last_err\":\"%s\"},"
        "\"power\":%s,"
        "\"sleep\":{\"policy\":%u,\"policy_code\":\"%s\",\"policy_zh\":\"%s\",\"last_wake\":\"%s\",\"flip_worst_ms\":%u},"
        "\"audio\":{\"bgm1\":%s,\"bgm2\":%s,\"bgm3\":%s,\"alarm\":%s,\"greet\":%s,\"pack\":%s,\"baking\":%s,"
        "\"pending\":%u,\"corrupt_mask\":%u,\"io_err\":%s,\"pending_cleanup\":%u,"
        "\"slots\":[\"%s\",\"%s\",\"%s\",\"%s\",\"%s\"],\"up_fails\":%lu,\"del_fails\":%lu,\"rec_runs\":%lu},"
        "\"imu\":{\"state\":\"%s\",\"fails\":%u,\"fail_ms\":%lu,\"last_ok_ms\":%lu,"
        "\"rec_tries\":%lu,\"rec_ok\":%lu,\"bus_resets\":%lu,\"backoff_ms\":%lu,"
        "\"touch_fb\":%s,\"game_motion\":%s,\"game_touch_fb\":%s,\"game_cal\":\"%s\"}}",
        fw, static_cast<unsigned long long>(s.uptimeSec), rr,
        perfBuf,
        memBuf,
        storageStateAscii(s.storageState), storageStateZh(s.storageState),
        s.fsReadable ? "true" : "false", s.fsWritable ? "true" : "false", s.fsCanDelete ? "true" : "false",
        fsSpaceBuf, fsErrSafe, storageInitOutcomeAscii(s.fsLastRecovery), storageInitOutcomeZh(s.fsLastRecovery),
        galleryStateAscii(s.galleryState), galleryStateZh(s.galleryState),
        unsigned(s.validPhotos), unsigned(s.corruptPhotos), unsigned(s.orphanPhotos), unsigned(s.indeterminateTx),
        galleryHealthAscii(s.galleryHealth), galleryHealthZh(s.galleryHealth),
        galleryFailReasonAscii(s.galleryFailReason),
        (s.gallerySaveStage && s.gallerySaveStage[0]) ? s.gallerySaveStage : "NONE",
        unsigned(s.uncertainPhotos), static_cast<unsigned long>(s.photoReadFails),
        static_cast<unsigned long>(s.photoTransientFails), unsigned(galleryPopcount16(s.galleryDeletePendingMask)),
        nvsSaveBuf, unsigned(s.nvsSaveFails), failKeySafe,
        pwrBuf,
        unsigned(static_cast<uint8_t>(s.wakePolicy)), wakePolicyAscii(s.wakePolicy), wakePolicyZh(s.wakePolicy),
        wakeCauseAscii(s.lastWakeCause), unsigned(wakePolicyWorstCaseFlipLatencyMs(s.wakePolicy)),
        (s.customBgmMask & 1u) ? "true" : "false",
        (s.customBgmMask & 2u) ? "true" : "false",
        (s.customBgmMask & 4u) ? "true" : "false",
        s.customAlarm ? "true" : "false",
        s.customGreet ? "true" : "false",
        s.audioPackReady ? "true" : "false",
        s.audioBakerRunning ? "true" : "false",
        unsigned(audioPendingCnt), unsigned(s.audioCorruptMask), s.audioHadIoErr ? "true" : "false", unsigned(audioCleanupCnt),
        audioSlotStateAscii(s.audioSlotStates[0]), audioSlotStateAscii(s.audioSlotStates[1]),
        audioSlotStateAscii(s.audioSlotStates[2]), audioSlotStateAscii(s.audioSlotStates[3]),
        audioSlotStateAscii(s.audioSlotStates[4]),
        static_cast<unsigned long>(s.audioUploadFails),
        static_cast<unsigned long>(s.audioDeleteFails),
        static_cast<unsigned long>(s.audioRecoveryRuns),
        imuStateAscii(s.imuDiag.state),
        unsigned(s.imuDiag.consecFails),
        static_cast<unsigned long>(s.imuDiag.failElapsedMs),
        static_cast<unsigned long>(s.imuDiag.lastSampleOkMs),
        static_cast<unsigned long>(s.imuDiag.recoveryAttempts),
        static_cast<unsigned long>(s.imuDiag.recoverySuccesses),
        static_cast<unsigned long>(s.imuDiag.busResetCount),
        static_cast<unsigned long>(s.imuDiag.currentBackoffMs),
        s.imuDiag.touchFallbackActive ? "true" : "false",
        s.imuDiag.gameMotionAvailable ? "true" : "false",
        s.imuDiag.gameTouchFallbackActive ? "true" : "false",
        gameCalStateAscii(s.imuDiag.gameCalState));
    if (n <= 0) return 0u;
    return static_cast<size_t>(n) >= outCap ? (outCap - 1u) : static_cast<size_t>(n);
}

} // namespace aquarium
