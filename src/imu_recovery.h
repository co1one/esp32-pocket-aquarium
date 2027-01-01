#pragma once
#include "time_utils.h"
#include <algorithm>
#include <cstdint>

namespace aquarium {

enum class ImuState : uint8_t {
    Initializing = 0,
    Ready,
    TemporaryFailure,
    Recovering,
    Unavailable
};

inline const char *imuStateAscii(ImuState s) {
    switch (s) {
    case ImuState::Initializing: return "INIT";
    case ImuState::Ready: return "READY";
    case ImuState::TemporaryFailure: return "TEMP_FAIL";
    case ImuState::Recovering: return "RECOVERING";
    case ImuState::Unavailable: return "UNAVAILABLE";
    }
    return "UNKNOWN";
}

enum class GameCalState : uint8_t {
    Inactive = 0,
    Calibrating,
    Ready,
    FallbackTouch
};

inline const char *gameCalStateAscii(GameCalState s) {
    switch (s) {
    case GameCalState::Inactive: return "INACTIVE";
    case GameCalState::Calibrating: return "CALIBRATING";
    case GameCalState::Ready: return "READY";
    case GameCalState::FallbackTouch: return "FALLBACK_TOUCH";
    }
    return "UNKNOWN";
}

struct ImuRecoveryDiag {
    ImuState state = ImuState::Initializing;
    uint16_t consecFails = 0;
    uint32_t failElapsedMs = 0;
    uint32_t recoveryAttempts = 0;
    uint32_t recoverySuccesses = 0;
    uint32_t busResetCount = 0;
    uint32_t lastSampleOkMs = 0;
    uint32_t lastRecoveryOkMs = 0;
    uint32_t currentBackoffMs = 1000u;
    bool hardwareInitialized = false;
    bool canSample = false;
    bool hasEverSucceeded = false;
    bool hasRecovered = false;
    bool touchFallbackActive = false;
    // B25: Separate business-level game motion input diagnostics (never conflated with hardware state!)
    bool gameMotionGameActive = false;
    bool gameMotionAvailable = false;
    bool gameTouchFallbackActive = false;
    GameCalState gameCalState = GameCalState::Inactive;
};

// Shared non-blocking IMU health & tiered recovery scheduler (used identically by
// aquarium.ino and host fault-injection tests; wrap-safe across 49.7d millis() rollover).
//
// Tiered recovery protects shared Wire peripherals (PCF85063A RTC on 0x51):
//   1) Sensor-only probe + QmiMotion::begin() first (zero Wire teardown).
//   2) Controlled, rate-limited Wire reset ONLY if sensor-only re-init fails AND the
//      shared Wire peer probe also fails (indicating a genuinely wedged I2C bus).
class ImuRecoveryController {
public:
    static constexpr uint16_t FailThresholdToRecover = 45u;
    // B25: Real elapsed-time business degradation threshold matching Park::Tilt::LongOutageSec (500ms).
    static constexpr uint32_t FailMsTouchFallback = 500u;
    static constexpr uint32_t MaxFailStepMs = 100u; // Clamp per-frame dt against stalls (matches Tilt::invalidateSample)
    static constexpr uint32_t DefaultFirstFailStepMs = 20u;
    static constexpr uint8_t PostInitStableSamplesNeeded = 2u;
    static constexpr uint32_t MinBusResetCooldownMs = 15000u;

    static uint32_t backoffMsForStep(uint8_t step, bool lowBatEco) {
        static constexpr uint32_t kNormal[6] = {1000u, 2000u, 4000u, 8000u, 15000u, 30000u};
        static constexpr uint32_t kEco[6] = {8000u, 15000u, 30000u, 45000u, 60000u, 60000u};
        const uint8_t idx = step < 6u ? step : 5u;
        return lowBatEco ? kEco[idx] : kNormal[idx];
    }

    void onBootInit(bool ok, uint32_t nowMs) {
        consecFails_ = 0u;
        failElapsedMs_ = 0u;
        postInitStable_ = 0u;
        backoffStep_ = 0u;
        immediateRetry_ = false;
        lastSampleAt_.arm(nowMs);
        lastFailAt_.clear();
        lastAttemptAt_.arm(nowMs);
        if (ok) {
            state_ = ImuState::Ready;
            hwInitialized_ = true;
            lastSampleOkMs_ = nowMs;
            hasEverSucceeded_ = true;
            touchFallback_ = false;
        } else {
            state_ = ImuState::Unavailable;
            hwInitialized_ = false;
            touchFallback_ = true;
        }
    }

    // B23: Explicitly separate hardware-initialized, sampling-eligible, sleep-sampling-eligible,
    // and business-usable semantics (never conflate into a single overloaded `imuReady` boolean!).
    bool isHardwareInitialized() const { return hwInitialized_; }
    bool canSample() const {
        return state_ == ImuState::Ready || state_ == ImuState::TemporaryFailure ||
               state_ == ImuState::Recovering;
    }
    bool canSampleInSleep() const { return canSample(); }
    bool isUsable() const { return state_ == ImuState::Ready || state_ == ImuState::TemporaryFailure; }
    bool isReady() const { return state_ == ImuState::Ready; }
    bool isRecovering() const { return state_ == ImuState::Recovering; }
    bool isUnavailable() const { return state_ == ImuState::Unavailable; }
    ImuState state() const { return state_; }
    uint16_t consecFails() const { return consecFails_; }
    uint32_t failElapsedMs() const { return failElapsedMs_; }
    // Effective outage duration for Park::Tilt::invalidateSample(): when hardware is already
    // Unavailable (e.g. failed at boot with failElapsedMs_ == 0), immediately report at least
    // FailMsTouchFallback so motion games enter touch fallback on Frame 1 without waiting 500ms.
    uint32_t effectiveOutageMs() const {
        if (state_ == ImuState::Unavailable && failElapsedMs_ < FailMsTouchFallback) {
            return FailMsTouchFallback;
        }
        return failElapsedMs_;
    }
    bool touchFallbackActive() const { return touchFallback_; }

    // Records the outcome of a single sample6/sample attempt.
    // Returns true when sample is accepted as live usable data (Ready state); during
    // Recovering, requires consecutive valid samples before promoting back to Ready.
    bool onSample(bool ok, uint32_t nowMs) {
        if (ok) {
            consecFails_ = 0u;
            failElapsedMs_ = 0u;
            lastFailAt_.clear();
            lastSampleAt_.arm(nowMs);
            lastSampleOkMs_ = nowMs;
            hasEverSucceeded_ = true;
            hwInitialized_ = true;
            if (state_ == ImuState::Recovering) {
                if (++postInitStable_ >= PostInitStableSamplesNeeded) {
                    state_ = ImuState::Ready;
                    backoffStep_ = 0u;
                    touchFallback_ = false;
                    lastRecoveryOkMs_ = nowMs;
                    hasRecovered_ = true;
                    ++recoverySuccesses_;
                    return true;
                }
                return false;
            }
            state_ = ImuState::Ready;
            touchFallback_ = false;
            return true;
        }

        // B25: Accumulate real elapsed failure ms clamped to MaxFailStepMs (100ms) so FPS variations
        // (10..60 FPS) and slow/stalled frames stay strictly aligned with Park::Tilt::LongOutageSec.
        uint32_t stepMs = DefaultFirstFailStepMs;
        if (lastFailAt_.isArmed()) {
            const uint32_t d = lastFailAt_.elapsed(nowMs);
            stepMs = (d == 0u) ? 1u : (d > MaxFailStepMs ? MaxFailStepMs : d);
        } else if (lastSampleAt_.isArmed()) {
            const uint32_t d = lastSampleAt_.elapsed(nowMs);
            if (d > 0u && d <= MaxFailStepMs) stepMs = d;
        }
        lastFailAt_.arm(nowMs);
        lastSampleAt_.arm(nowMs);
        if (failElapsedMs_ <= 600000u - stepMs) failElapsedMs_ += stepMs;
        else failElapsedMs_ = 600000u;

        if (consecFails_ < 65535u) ++consecFails_;
        postInitStable_ = 0u;
        if (state_ == ImuState::Recovering) {
            // Re-initialized sensor failed before stabilizing -> enter Unavailable with backoff.
            state_ = ImuState::Unavailable;
            hwInitialized_ = false;
            touchFallback_ = true;
            immediateRetry_ = false;
            lastAttemptAt_.arm(nowMs);
            if (backoffStep_ < 5u) ++backoffStep_;
            return false;
        }
        if (failElapsedMs_ >= FailMsTouchFallback) {
            touchFallback_ = true;
        }
        if (consecFails_ >= FailThresholdToRecover) {
            state_ = ImuState::Unavailable;
            hwInitialized_ = false;
            touchFallback_ = true;
            lastAttemptAt_.arm(nowMs);
            immediateRetry_ = true;
            return false;
        }
        state_ = ImuState::TemporaryFailure;
        return false;
    }

    bool shouldAttemptRecovery(uint32_t nowMs, bool screenOff, bool lowBatEco) const {
        if (screenOff || state_ != ImuState::Unavailable) return false;
        if (immediateRetry_) return true;
        if (!lastAttemptAt_.isArmed()) return true;
        const uint32_t interval = backoffMsForStep(backoffStep_, lowBatEco);
        return lastAttemptAt_.hasElapsed(nowMs, interval);
    }

    // Sleep permits a sensor-only retry at most once per minute. Never reset shared Wire.
    template <class SensorReinitFn>
    bool pollSleepRecovery(uint32_t nowMs, bool allowed, SensorReinitFn sensorReinit) {
        if (!allowed || !isUnavailable() || !lastAttemptAt_.hasElapsed(nowMs, 60000u)) return false;
        lastAttemptAt_.arm(nowMs);
        immediateRetry_ = false;
        ++recoveryAttempts_;
        if (!sensorReinit()) return false;
        state_ = ImuState::Recovering;
        hwInitialized_ = true;
        consecFails_ = 0u;
        failElapsedMs_ = 0u;
        lastFailAt_.clear();
        lastSampleAt_.arm(nowMs);
        postInitStable_ = 0u;
        return true;
    }

    // Executes one non-blocking recovery attempt if due.
    // Returns true iff sensor hardware re-initialized successfully (state becomes Recovering).
    template <class SensorReinitFn, class PeerAliveFn, class BusResetFn>
    bool pollRecovery(uint32_t nowMs, bool screenOff, bool lowBatEco,
                      SensorReinitFn &&sensorReinit, PeerAliveFn &&sharedPeerAlive,
                      BusResetFn &&busReset, bool *didBusResetOut = nullptr) {
        if (didBusResetOut) *didBusResetOut = false;
        if (!shouldAttemptRecovery(nowMs, screenOff, lowBatEco)) return false;

        const bool wasImmediate = immediateRetry_;
        immediateRetry_ = false;
        lastAttemptAt_.arm(nowMs);
        ++recoveryAttempts_;

        // Tier 1: Non-destructive sensor-only probe & re-init (zero disruption to shared Wire RTC).
        if (sensorReinit()) {
            state_ = ImuState::Recovering;
            hwInitialized_ = true;
            consecFails_ = 0u;
            failElapsedMs_ = 0u;
            lastFailAt_.clear();
            lastSampleAt_.arm(nowMs);
            postInitStable_ = 0u;
            return true;
        }

        // Tier 2: Check shared I2C peer health before considering a controlled Wire reset.
        // If PCF85063A RTC answers normally on Wire, the bus itself is healthy — do NOT reset Wire!
        const bool peerOk = sharedPeerAlive();
        const bool busCooldownOk =
            !lastBusResetAt_.isArmed() || lastBusResetAt_.hasElapsed(nowMs, MinBusResetCooldownMs);
        if (!peerOk && busCooldownOk) {
            lastBusResetAt_.arm(nowMs);
            ++busResetCount_;
            if (didBusResetOut) *didBusResetOut = true;
            busReset();
            if (sensorReinit()) {
                state_ = ImuState::Recovering;
                hwInitialized_ = true;
                consecFails_ = 0u;
                failElapsedMs_ = 0u;
                lastFailAt_.clear();
                lastSampleAt_.arm(nowMs);
                postInitStable_ = 0u;
                return true;
            }
        }

        // Failed: remain Unavailable and advance exponential backoff (1s -> 2s -> 4s -> 8s -> 15s -> 30s).
        // When recovering immediately on fail #45, keep step 0 (1s) for the first timed retry.
        state_ = ImuState::Unavailable;
        hwInitialized_ = false;
        touchFallback_ = true;
        if (!wasImmediate && backoffStep_ < 5u) ++backoffStep_;
        return false;
    }

    ImuRecoveryDiag diag(bool lowBatEco = false) const {
        ImuRecoveryDiag d{};
        d.state = state_;
        d.consecFails = consecFails_;
        d.failElapsedMs = failElapsedMs_;
        d.recoveryAttempts = recoveryAttempts_;
        d.recoverySuccesses = recoverySuccesses_;
        d.busResetCount = busResetCount_;
        d.lastSampleOkMs = lastSampleOkMs_;
        d.lastRecoveryOkMs = lastRecoveryOkMs_;
        d.currentBackoffMs = backoffMsForStep(backoffStep_, lowBatEco);
        d.hardwareInitialized = hwInitialized_;
        d.canSample = canSample();
        d.hasEverSucceeded = hasEverSucceeded_;
        d.hasRecovered = hasRecovered_;
        d.touchFallbackActive = touchFallback_;
        return d;
    }

    // Populate business-level game motion diagnostics from Park state without conflating with hardware state.
    static void populateGameMotionDiag(ImuRecoveryDiag &d, bool motionGameActive, bool parkImuActive,
                                       bool tiltReady, bool tiltUnavailable) {
        d.gameMotionGameActive = motionGameActive;
        if (!motionGameActive) {
            d.gameMotionAvailable = false;
            d.gameTouchFallbackActive = false;
            d.gameCalState = GameCalState::Inactive;
            return;
        }
        d.gameMotionAvailable = parkImuActive && !tiltUnavailable;
        d.gameTouchFallbackActive = tiltUnavailable || (!parkImuActive && d.state == ImuState::Unavailable);
        if (d.gameTouchFallbackActive) {
            d.gameCalState = GameCalState::FallbackTouch;
        } else if (tiltReady && parkImuActive) {
            d.gameCalState = GameCalState::Ready;
        } else {
            d.gameCalState = GameCalState::Calibrating;
        }
    }

private:
    ImuState state_ = ImuState::Initializing;
    uint16_t consecFails_ = 0u;
    uint32_t failElapsedMs_ = 0u;
    uint8_t postInitStable_ = 0u;
    uint8_t backoffStep_ = 0u;
    bool hwInitialized_ = false;
    bool immediateRetry_ = false;
    bool hasEverSucceeded_ = false;
    bool hasRecovered_ = false;
    bool touchFallback_ = false;
    uint32_t recoveryAttempts_ = 0u;
    uint32_t recoverySuccesses_ = 0u;
    uint32_t busResetCount_ = 0u;
    uint32_t lastSampleOkMs_ = 0u;
    uint32_t lastRecoveryOkMs_ = 0u;
    ArmedTimestampMs lastSampleAt_{};
    ArmedTimestampMs lastFailAt_{};
    ArmedTimestampMs lastAttemptAt_{};
    ArmedTimestampMs lastBusResetAt_{};
};

// B23: Shared ScreenOff IMU sampling & wake-gating decision helper used identically by
// aquarium.ino::serviceScreenOffMode() and host integration tests!
struct ScreenOffImuResult {
    bool sampled = false;
    bool rawOk = false;
    bool sampleAccepted = false;
    bool promotedFromRecovery = false;
    bool postureWake = false;
    bool flipWake = false;
    bool knockWake = false;
};

template <class SampleFn, class SleepCtrlT, class MotionT>
inline ScreenOffImuResult stepScreenOffImu(ImuRecoveryController &imuRecovery,
                                           SleepCtrlT &sleepCtrl,
                                           MotionT &motion,
                                           ArmedTimestampMs &lastSleepImuAt,
                                           uint32_t nowMs,
                                           float &axOut, float &ayOut, float &azOut,
                                           SampleFn &&sampleFn) {
    ScreenOffImuResult res{};
    if (!imuRecovery.canSampleInSleep()) return res;
    res.sampled = true;
    const auto prevState = imuRecovery.state();
    const uint16_t prevFails = imuRecovery.consecFails();
    float sx = 0.0f, sy = 0.0f, sz = 0.0f;
    res.rawOk = sampleFn(sx, sy, sz);
    res.sampleAccepted = imuRecovery.onSample(res.rawOk, nowMs);
    if (!res.rawOk || !res.sampleAccepted) {
        return res;
    }
    axOut = sx;
    ayOut = sy;
    azOut = sz;
    const float sleepImuDt = lastSleepImuAt.isArmed()
        ? std::max(0.01f, std::min(0.10f, float(lastSleepImuAt.elapsed(nowMs)) * 0.001f))
        : 0.025f;
    lastSleepImuAt.arm(nowMs);

    // Prevent false knock/shake/flip spikes on the first sample after a hardware recovery or extended drop.
    const bool suppressFirstRecoveryWake =
        (prevState == ImuState::Recovering) ||
        (prevState == ImuState::TemporaryFailure && prevFails >= 6u);
    res.promotedFromRecovery = (prevState == ImuState::Recovering);
    if (suppressFirstRecoveryWake) {
        motion.clearTransientGestureEdges();
    }

    if (sleepCtrl.isPostureObserving() && !suppressFirstRecoveryWake) {
        if (sleepCtrl.updatePostureObservation(nowMs, azOut, true)) {
            res.postureWake = true;
            return res;
        }
    }
    motion.update(axOut, ayOut, azOut, sleepImuDt, false);
    motion.consumeGentleKnock();
    motion.consumeSnowglobe();
    if (suppressFirstRecoveryWake) {
        motion.consumeDoubleKnock();
        return res;
    }
    res.flipWake = sleepCtrl.canWakeByFlip() && !motion.faceDownSleeping();
    res.knockWake = sleepCtrl.canWakeByDoubleKnock(false) &&
                    !motion.faceDownSleeping() &&
                    (sleepCtrl.screenOffElapsedMs(nowMs) >= 1200UL) &&
                    motion.consumeDoubleKnock();
    return res;
}

// B23: Shared post-Light-Sleep timer-wake flip probe helper (never skips TemporaryFailure / Recovering!).
template <class SampleFn, class SleepCtrlT>
inline bool stepLightSleepTimerFlipProbe(ImuRecoveryController &imuRecovery,
                                         SleepCtrlT &sleepCtrl,
                                         uint32_t wakeNowMs,
                                         float &axOut, float &ayOut, float &azOut,
                                         SampleFn &&sampleFn) {
    if (!sleepCtrl.canWakeByFlip() || !imuRecovery.canSampleInSleep()) return false;
    float sx = 0.0f, sy = 0.0f, sz = 0.0f;
    const bool rawOk = sampleFn(sx, sy, sz);
    const bool accepted = imuRecovery.onSample(rawOk, wakeNowMs);
    if (!rawOk || !accepted) return false;
    axOut = sx;
    ayOut = sy;
    azOut = sz;
    sleepCtrl.onLightSleepTimerImuSample(wakeNowMs, azOut, true);
    return true;
}

} // namespace aquarium
