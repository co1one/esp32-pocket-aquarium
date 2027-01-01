#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>
#include "time_utils.h"

namespace aquarium {

// v43.9 Unified Screen-Off / Wake Policy & Light Sleep Flip-Wake Controller (B04 + B05).
// Hardware verification note (Waveshare ESP32-S3-Touch-LCD-2.8 V2):
// - QMI8658C is wired to MCU via I2C only (GPIO11 SDA / GPIO10 SCL); INT1/INT2 are NOT routed to MCU GPIOs.
// - Therefore true hardware IMU-interrupt wake from ESP32-S3 Light Sleep is unavailable on this board.
// - Scheme B exposes three persistent wake policies with honest latency & battery trade-offs:
//     * Sensitive (0): keeps low-rate continuous IMU polling (no Light Sleep) -> instant double-knock & ~0.35s flip wake.
//     * Balanced  (1, default): 45s continuous window (supports double-knock & flip), then 8s-poll Light Sleep
//       (power key, touch double-tap, alarm, and <=8.5s worst-case flip-upright via short posture confirmation window).
//     * UltraEco  (2): enters Light Sleep after 10s, prioritizes power key & touch double-tap (disables sleep double-knock).

enum class ScreenOffReason : uint8_t {
    None = 0,
    ManualKey,
    ManualTouch,
    AutoIdle,
    FaceDown,
    LowBattery,
    Shutdown
};

enum class WakePolicy : uint8_t {
    Sensitive = 0, // 灵敏唤醒：保持低频连续 IMU 采样，全程支持双敲与快速翻面唤醒
    Balanced  = 1, // 均衡模式：息屏前 45 秒支持双敲，之后进入 Light Sleep（按键/触摸双击/周期翻面确认）
    UltraEco  = 2  // 极致省电：息屏 10 秒后尽快进入 Light Sleep，优先按键与触摸双击唤醒
};

enum class WakeCause : uint8_t {
    None = 0,
    ColdBoot,
    PowerKey,
    TouchDoubleTap,
    DoubleKnock,
    FlipFaceUp,
    Alarm,
    UsbOrSerial,
    LowBatteryExit
};

inline WakePolicy sanitizeWakePolicy(uint8_t raw) {
    return raw <= 2u ? static_cast<WakePolicy>(raw) : WakePolicy::Balanced;
}

inline const char *wakePolicyAscii(WakePolicy p) {
    switch (p) {
        case WakePolicy::Sensitive: return "SENS";
        case WakePolicy::Balanced:  return "BAL";
        case WakePolicy::UltraEco:  return "ECO";
        default:                    return "BAL";
    }
}

inline const char *wakePolicyZh(WakePolicy p) {
    switch (p) {
        case WakePolicy::Sensitive: return "灵敏唤醒";
        case WakePolicy::Balanced:  return "均衡模式";
        case WakePolicy::UltraEco:  return "极致省电";
        default:                    return "均衡模式";
    }
}

inline const char *screenOffReasonAscii(ScreenOffReason r) {
    switch (r) {
        case ScreenOffReason::None:        return "NONE";
        case ScreenOffReason::ManualKey:   return "MANUAL_KEY";
        case ScreenOffReason::ManualTouch: return "MANUAL_TOUCH";
        case ScreenOffReason::AutoIdle:    return "AUTO_IDLE";
        case ScreenOffReason::FaceDown:    return "FACE_DOWN";
        case ScreenOffReason::LowBattery:  return "LOW_BAT";
        case ScreenOffReason::Shutdown:    return "SHUTDOWN";
        default:                           return "UNKNOWN";
    }
}

inline const char *wakeCauseAscii(WakeCause c) {
    switch (c) {
        case WakeCause::None:           return "NONE";
        case WakeCause::ColdBoot:       return "COLD_BOOT";
        case WakeCause::PowerKey:       return "POWER_KEY";
        case WakeCause::TouchDoubleTap: return "TOUCH_DTAP";
        case WakeCause::DoubleKnock:    return "DOUBLE_KNOCK";
        case WakeCause::FlipFaceUp:     return "FLIP_UP";
        case WakeCause::Alarm:          return "ALARM";
        case WakeCause::UsbOrSerial:    return "USB_SERIAL";
        case WakeCause::LowBatteryExit: return "LOW_BAT_EXIT";
        default:                        return "UNKNOWN";
    }
}

inline bool wakePolicyAllowsLightSleep(WakePolicy p) {
    return p != WakePolicy::Sensitive;
}

inline uint32_t wakePolicyLightSleepDelayMs(WakePolicy p) {
    switch (p) {
        case WakePolicy::Sensitive: return 0xFFFFFFFFu; // Never enters Light Sleep; keeps IMU double-knock active
        case WakePolicy::Balanced:  return 45000u;
        case WakePolicy::UltraEco:  return 10000u;
        default:                    return 45000u;
    }
}

inline uint32_t wakePolicyLightSleepPollMs(WakePolicy p) {
    return (p == WakePolicy::UltraEco) ? 8000u : 8000u;
}

inline uint32_t wakePolicyWorstCaseFlipLatencyMs(WakePolicy p) {
    return wakePolicyAllowsLightSleep(p) ? (wakePolicyLightSleepPollMs(p) + 450u) : 350u;
}

class SleepWakeController {
public:
    static constexpr float    FlipCandidateMaxAz      = 0.55f; // Raw accel Z threshold to enter observation window
    static constexpr float    FlipConfirmMaxAz        = 0.42f; // Confirmed face-up / upright threshold
    static constexpr float    FlipRejectMinAz         = 0.58f; // Clearly still face-down -> reset upright streak
    static constexpr uint32_t PostureWindowMs         = 850u;  // Short observation window after Light Sleep timer wake
    static constexpr uint32_t PostureConfirmMs        = 280u;  // Real consecutive upright sample duration required
    static constexpr uint8_t  PostureMinSamples       = 4u;    // Minimum distinct valid IMU samples required
    static constexpr uint32_t PostureMaxSampleDtMs    = 100u;  // Cap dt so an 8s sleep gap NEVER counts as confirmation!
    static constexpr uint32_t GpioWakeDeferMs         = 1400u; // Stay awake briefly after GPIO wake for 2nd tap/key release

    void setWakePolicy(WakePolicy next) { policy = next; }
    WakePolicy wakePolicy() const { return policy; }
    WakePolicy cycleWakePolicy() {
        policy = static_cast<WakePolicy>((static_cast<uint8_t>(policy) + 1u) % 3u);
        return policy;
    }

    void enterScreenOff(ScreenOffReason reason, uint32_t nowMs) {
        sleeping = true;
        offReason = reason;
        screenOffSince.arm(nowMs);
        lightSleepDefer.clear();
        clearPostureObservation();
    }

    void noteWake(WakeCause cause) {
        sleeping = false;
        offReason = ScreenOffReason::None;
        lastWake = cause;
        screenOffSince.clear();
        lightSleepDefer.clear();
        clearPostureObservation();
    }

    void deferLightSleep(uint32_t nowMs, uint32_t durationMs) {
        lightSleepDefer.armAfter(nowMs, durationMs);
    }

    void onGpioWakeFromLightSleep(uint32_t nowMs) {
        deferLightSleep(nowMs, GpioWakeDeferMs);
    }

    // B04: Called right after an 8s Light Sleep timer wakeup with one fresh raw IMU accel-Z reading.
    // If device slept because of FaceDown and accel-Z suggests it may have been flipped upright,
    // opens a short (850 ms) real-time posture observation window instead of sleeping immediately!
    bool onLightSleepTimerImuSample(uint32_t nowMs, float rawAz, bool imuOk) {
        if (!sleeping || !canWakeByFlip() || !imuOk || !std::isfinite(rawAz)) {
            return false;
        }
        if (rawAz < FlipCandidateMaxAz) {
            postureObserving = true;
            postureWindowDeadline.setAfter(nowMs, PostureWindowMs);
            postureUprightAccumMs = 0u;
            postureUprightSamples = (rawAz < FlipConfirmMaxAz) ? 1u : 0u;
            postureLastSampleMs = nowMs;
            postureHasLastSample = true;
            deferLightSleep(nowMs, PostureWindowMs + 120u);
            return true;
        }
        return false;
    }

    // B04: Polled at ~25ms cadence while `isPostureObserving()` is true.
    // Returns true ONLY after >=280ms & >=4 real consecutive samples confirm face-up/upright!
    // Never counts the 8-second sleep interval toward confirmation; rejects transient desk bumps cleanly.
    bool updatePostureObservation(uint32_t nowMs, float rawAz, bool imuOk) {
        if (!sleeping || !postureObserving) return false;
        if (!canWakeByFlip()) {
            clearPostureObservation();
            return false;
        }
        if (postureWindowDeadline.isExpired(nowMs)) {
            clearPostureObservation();
            return false;
        }
        if (!imuOk || !std::isfinite(rawAz)) {
            return false;
        }
        const uint32_t rawDt = postureHasLastSample ? diffMs(nowMs, postureLastSampleMs) : 0u;
        const uint32_t dt = std::min<uint32_t>(rawDt, PostureMaxSampleDtMs);
        postureLastSampleMs = nowMs;
        postureHasLastSample = true;

        if (rawAz < FlipConfirmMaxAz) {
            postureUprightAccumMs += dt;
            if (postureUprightSamples < 255u) ++postureUprightSamples;
            if (postureUprightAccumMs >= PostureConfirmMs && postureUprightSamples >= PostureMinSamples) {
                clearPostureObservation();
                return true;
            }
        } else if (rawAz >= FlipRejectMinAz) {
            postureUprightAccumMs = 0u;
            postureUprightSamples = 0u;
        }
        return false;
    }

    bool canWakeByFlip() const {
        return sleeping && offReason == ScreenOffReason::FaceDown;
    }

    bool canWakeByDoubleKnock(bool inLightSleep) const {
        if (!sleeping || inLightSleep) return false;
        if (offReason == ScreenOffReason::FaceDown ||
            offReason == ScreenOffReason::LowBattery ||
            offReason == ScreenOffReason::Shutdown) {
            return false;
        }
        return policy != WakePolicy::UltraEco;
    }

    bool canWakeByTouchDoubleTap(bool criticalBattery) const {
        if (!sleeping || criticalBattery) return false;
        if (offReason == ScreenOffReason::FaceDown ||
            offReason == ScreenOffReason::LowBattery ||
            offReason == ScreenOffReason::Shutdown) {
            return false;
        }
        return true;
    }

    bool canWakeByAlarm(bool criticalBattery) const {
        if (!sleeping || criticalBattery) return false;
        return offReason != ScreenOffReason::LowBattery && offReason != ScreenOffReason::Shutdown;
    }

    // True only when ScreenOff actively needs accelerometer sampling (flip-wake or double-knock wake).
    // False for UltraEco non-face-down sleep, LowBattery, and Shutdown -> QMI8658C can enter CTRL7=0x00!
    bool needsImuInScreenOff() const {
        return sleeping && (canWakeByFlip() || canWakeByDoubleKnock(false));
    }

    bool shouldEnterLightSleep(uint32_t nowMs, bool usbPowered, bool jtagConnected,
                               bool criticalBattery, bool bgNetBusy,
                               bool touchWaitingSecondTap, bool wakePinsIdle) {
        if (!sleeping || usbPowered || jtagConnected || criticalBattery || bgNetBusy) return false;
        if (!wakePinsIdle || touchWaitingSecondTap || postureObserving) return false;
        if (offReason == ScreenOffReason::LowBattery || offReason == ScreenOffReason::Shutdown) return false;
        if (!wakePolicyAllowsLightSleep(policy)) return false;
        if (lightSleepDefer.isActive(nowMs)) return false;
        return screenOffSince.hasElapsed(nowMs, wakePolicyLightSleepDelayMs(policy));
    }

    bool isScreenOff() const { return sleeping; }
    ScreenOffReason screenOffReason() const { return offReason; }
    WakeCause lastWakeCause() const { return lastWake; }
    bool isPostureObserving() const { return postureObserving; }
    uint32_t screenOffElapsedMs(uint32_t nowMs) const { return screenOffSince.elapsed(nowMs); }
    bool isLightSleepDeferred(uint32_t nowMs) const { return lightSleepDefer.isActiveConst(nowMs); }

    void clearPostureObservation() {
        postureObserving = false;
        postureWindowDeadline.clear();
        postureUprightAccumMs = 0u;
        postureUprightSamples = 0u;
        postureLastSampleMs = 0u;
        postureHasLastSample = false;
    }

private:
    bool sleeping = false;
    ScreenOffReason offReason = ScreenOffReason::None;
    WakePolicy policy = WakePolicy::Balanced;
    WakeCause lastWake = WakeCause::ColdBoot;
    ArmedTimestampMs screenOffSince{};
    ArmedDeadlineMs lightSleepDefer{};
    bool postureObserving = false;
    ArmedDeadlineMs postureWindowDeadline{};
    uint32_t postureUprightAccumMs = 0u;
    uint8_t postureUprightSamples = 0u;
    uint32_t postureLastSampleMs = 0u;
    bool postureHasLastSample = false;
};

} // namespace aquarium
