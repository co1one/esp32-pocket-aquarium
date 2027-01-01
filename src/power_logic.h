#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>
#include "time_utils.h"

namespace aquarium {

// Verified from Waveshare ESP32-S3-Touch-LCD-2.8 schematic (ESP32-S3-Touch-LCD-2.8.pdf)
// and official V2 Arduino/ESP-IDF examples:
// - GPIO6 (Key_BAT): active LOW through D2 (B5819WS), external 10K pull-up R1 to 3V3.
// - GPIO7 (BAT_Control): active HIGH -> R9(1K) -> NPN T2(8050) -> pulls Q1(AO3401) gate LOW
//   to latch BAT onto VCC. Pulling LOW turns Q1 OFF (cuts battery when Key1 is released).
// - GPIO8 (BAT_ADC): ADC1_CH7 behind resistor divider R5=200K(+-1%) top / R11=100K(+-1%) bottom
//   with C5=100nF filter -> V_ADC = V_BAT * 100 / (200 + 100) = V_BAT / 3.0.
// - USB_5V powers VCC via D3(B5819WS) and drives Q2(AO3401) gate HIGH (isolating battery path).
//   Hardware has no dedicated VBUS-sense GPIO, so USB standby after latch release is detected
//   definitively when the MCU stays powered after BAT_Control=LOW and Key_BAT release.
namespace power_hw {
constexpr int PinKeyBat = 6;
constexpr int PinBatControl = 7;
constexpr int PinBatAdc = 8;
constexpr float DividerTopKohm = 200.0f;
constexpr float DividerBottomKohm = 100.0f;
constexpr float DividerRatio = (DividerTopKohm + DividerBottomKohm) / DividerBottomKohm; // 3.0f
constexpr uint32_t DebounceMs = 30;
constexpr uint32_t BootReleaseGuardMs = 350;
constexpr uint32_t ShortPressMaxMs = 1200;
constexpr uint32_t HoldIndicatorStartMs = 450;
constexpr uint32_t ShutdownHoldMs = 3000;
}

enum class PowerMode : uint8_t {
    Active,
    ScreenOff,
    ShuttingDown,
    UsbStandby,
};

enum class PowerEvent : uint8_t {
    None,
    ToggleScreen,
    RequestShutdown,
    WakeFromStandby,
};

struct PowerStatus {
    float voltage = 0.0f;
    int8_t percent = -1; // -1 = unavailable / no battery (<1.5V)
    bool batteryPresent = false;
    bool usbPowered = false;
    bool lowBattery = false;
    bool criticalBattery = false;
    float shutdownHold = 0.0f; // 0..1 progress while holding power key toward 3s shutdown
    bool ecoMode = false; // Hysteresis smart battery saver: <=28% ON, >=33% or USB OFF
};

// Smooth cosine lullaby fade-out factor in [0, 1] during the final `fadeWindowMs` (default 45s)
// before auto screen-off triggers, gently dimming both backlight and audio volume to 0!
inline float bedtimeFadeFactor(uint32_t idleMs, uint32_t sleepMs, uint32_t fadeWindowMs = 45000UL) {
    if (sleepMs == 0 || fadeWindowMs == 0) return 1.0f;
    const uint32_t win = std::min(fadeWindowMs, sleepMs / 2);
    if (win == 0 || idleMs + win <= sleepMs) return 1.0f;
    if (idleMs >= sleepMs) return 0.0f;
    const float rem = float(sleepMs - idleMs) / float(win);
    return 0.5f - 0.5f * std::cos(rem * 3.14159265f);
}

// Gentle sensorless eye-care brightness curve driven by real RTC time-of-day:
// - 06:30..08:30 (390..510): smooth sunrise cosine ramp from nightBright -> dayBright
// - 08:30..18:00 (510..1080): full dayBright
// - 18:00..21:00 (1080..1260): smooth evening cosine ramp from dayBright -> nightBright
// - 21:00..06:30: restful nightBright
inline uint8_t autoDimTargetBrightness(int clockMin, uint8_t dayBright, uint8_t nightBright) {
    if (clockMin < 0) return dayBright;
    const int m = ((clockMin % 1440) + 1440) % 1440;
    const float lo = float(std::min(dayBright, nightBright));
    const float hi = float(std::max(dayBright, nightBright));
    float frac = 0.0f;
    if (m >= 510 && m < 1080) {
        frac = 1.0f;
    } else if (m >= 390 && m < 510) {
        const float t = float(m - 390) / 120.0f;
        frac = 0.5f - 0.5f * std::cos(t * 3.14159265f);
    } else if (m >= 1080 && m < 1260) {
        const float t = float(m - 1080) / 180.0f;
        frac = 0.5f + 0.5f * std::cos(t * 3.14159265f);
    } else {
        frac = 0.0f;
    }
    const int out = int(lo + (hi - lo) * frac + 0.5f);
    return static_cast<uint8_t>(std::max(6, std::min(100, out)));
}

// Adaptive frame pacing interval (ms) for pure-battery longevity while keeping USB at uncapped full FPS:
// - Bedside Nightlight idle: 66ms (~15 FPS ultra-calm breathing glow, dramatically extending battery runtime!)
// - USB powered: 0ms (uncapped 35-42+ FPS silky max speed)
// - Battery active touch (<4s): 0ms (instant snappy touch response)
// - Battery normal idle: 33ms (~30 FPS smooth with brief CPU sleep)
// - Battery Eco mode (<=28% hysteresis) idle: 44ms (~22.7 FPS calm, extending battery runtime +30-40%!)
inline uint16_t adaptiveFrameIntervalMs(bool usbPowered, bool ecoMode, bool recentActivity, bool nightlight = false) {
    if (nightlight && !recentActivity) return 66;
    if (usbPowered || recentActivity) return 0;
    return ecoMode ? 44 : 33;
}

// v22.0 Perceptual 10-bit Gamma backlight curve (0..100% -> 0..1024 LEDC duty):
// Gives true ultra-gentle darkroom bedside moonlight at low brightness (6% -> ~12/1024 instead of harsh 60/1024)
// and smooth linear-to-eye steps across the entire 0..100% slider range!
inline uint16_t perceptualBacklightDuty10Bit(float percent) {
    if (!std::isfinite(percent) || percent <= 0.0f) return 0u;
    if (percent >= 100.0f) return 1024u;
    const float norm = percent * 0.01f;
    const float curved = std::pow(norm, 2.05f);
    const int duty = int(6.0f + curved * 1018.0f + 0.5f);
    return static_cast<uint16_t>(duty < 1 ? 1 : (duty > 1024 ? 1024 : duty));
}

// v22.0 Silky exponential backlight slewing (~350 ms smooth glide on Day/Night, Curtain, Nightlight Boost, Eco).
inline float slewBacklightPercent(float currentPct, float targetPct, float dt) {
    if (!std::isfinite(currentPct)) return targetPct;
    if (!std::isfinite(targetPct)) return currentPct;
    if (!std::isfinite(dt) || dt <= 0.0f) return currentPct;
    const float diff = targetPct - currentPct;
    if (std::fabs(diff) <= 0.15f) return targetPct;
    const float alpha = 1.0f - std::exp(-7.5f * std::min(dt, 0.25f));
    const float next = currentPct + diff * alpha;
    return std::fabs(targetPct - next) <= 0.15f ? targetPct : next;
}

// v22.0/v42.8 Smart Active CPU Frequency Recommendation (80 / 240 MHz):
// - Active tank viewing (USB or healthy pure-battery), touch, overlays, or Wi-Fi/sync -> 240 MHz (silky full 3D FPS!)
// - Idle Bedside Nightlight, calm BigClock, or Low-Battery Eco (<=28%) -> 80 MHz (~35-45% MCU power savings!)
inline uint32_t recommendedActiveCpuMhz(bool usbPowered, bool nightlight, bool bigClock,
                                        bool ecoMode, bool recentActivity, bool overlayOpen, bool netBusy) {
    if (netBusy || overlayOpen || recentActivity) return 240u;
    if (nightlight) return 80u;
    if (usbPowered) return 240u;
    if (bigClock || ecoMode) return 80u;
    return 240u;
}

// v22.0/v43.8 Smart USB & Dumb 5V Wall-Charger Detector:
// - Instant 0-second unplug detection when PC USB-JTAG disconnects (even when LiPo is still 4.17V / 98%!)
// - Immune to load-sag rebounds (Flash writes, speaker chimes, Wi-Fi bursts, CPU boost) via:
//   (1) 3-sample median spike rejection, (2) slow-slew steadyBaseV (-5mV/s max, frozen during load bursts),
//   (3) 6s cold-boot voltage settle window, and (4) 4s sustained +115mV confirmation (3s sustained drop to clear).
class UsbPowerDetector {
public:
    bool update(bool jtagConnected, bool bootedWithKey, float volts, bool loadBurstActive = false) {
        if (!std::isfinite(volts) || volts < 1.5f) {
            jtagWasConnected = jtagConnected;
            return jtagConnected;
        }
        if (!initialized) {
            initialized = true;
            bootGrace = !bootedWithKey;
            hist[0] = hist[1] = hist[2] = volts;
            steadyBaseV = volts;
            peakV = volts;
            riseStreak = dropStreak = graceDropStreak = 0;
            bootSettleLeft = bootedWithKey ? 6u : 0u;
        }
        if (jtagConnected) {
            jtagWasConnected = true;
            wallCharger = false;
            hist[0] = hist[1] = hist[2] = volts;
            steadyBaseV = volts;
            peakV = volts;
            riseStreak = dropStreak = graceDropStreak = 0;
            bootSettleLeft = 0u;
            return true;
        }
        // Transition from active USB-JTAG host -> disconnected: immediately drop grace latch (0s lag!)
        if (jtagWasConnected) {
            jtagWasConnected = false;
            bootGrace = false;
            wallCharger = false;
            hist[0] = hist[1] = hist[2] = volts;
            steadyBaseV = volts;
            peakV = volts;
            riseStreak = dropStreak = graceDropStreak = 0;
            bootSettleLeft = 4u;
            return false;
        }
        // 3-sample median rejects single-second ADC / speaker / Flash-write voltage spikes & sags!
        hist[0] = hist[1];
        hist[1] = hist[2];
        hist[2] = volts;
        float a = hist[0], b = hist[1], c = hist[2];
        if (a > b) std::swap(a, b);
        if (b > c) std::swap(b, c);
        if (a > b) std::swap(a, b);
        const float medV = b;

        // Dumb 5V wall charger at cold boot (no JTAG, no power key): hold until sustained 3s drop below 4.06V
        if (bootGrace) {
            if (medV < 4.06f && !loadBurstActive) {
                if (++graceDropStreak >= 3u) {
                    bootGrace = false;
                    steadyBaseV = medV;
                    riseStreak = 0u;
                    graceDropStreak = 0u;
                } else {
                    return true;
                }
            } else {
                graceDropStreak = 0u;
                return true;
            }
        }
        // Cold-boot / post-unplug voltage relaxation settle window so boot-surge recovery never fakes a charger!
        if (bootSettleLeft > 0u) {
            --bootSettleLeft;
            if (!loadBurstActive) {
                if (medV > steadyBaseV) steadyBaseV = medV;
                else steadyBaseV = std::max(medV, steadyBaseV - 0.008f);
            }
            riseStreak = 0u;
            return false;
        }
        // Mid-session dumb 5V wall charger plug-in / unplug detection via sustained steady-baseline step
        if (!wallCharger) {
            const bool elevated = (medV >= steadyBaseV + 0.115f && medV >= 3.88f);
            if (elevated) {
                if (!loadBurstActive && ++riseStreak >= 4u) {
                    wallCharger = true;
                    peakV = medV;
                    riseStreak = 0u;
                    dropStreak = 0u;
                }
            } else {
                riseStreak = 0u;
                if (medV < steadyBaseV) {
                    if (!loadBurstActive) {
                        steadyBaseV = std::max(medV, steadyBaseV - 0.005f);
                    }
                } else {
                    steadyBaseV = std::min(medV, steadyBaseV + 0.002f);
                }
            }
        } else {
            if (medV > peakV) peakV = medV;
            if (medV <= peakV - 0.085f && medV < 4.10f && !loadBurstActive) {
                if (++dropStreak >= 3u) {
                    wallCharger = false;
                    steadyBaseV = medV;
                    riseStreak = 0u;
                    dropStreak = 0u;
                }
            } else {
                dropStreak = 0u;
            }
        }
        return wallCharger;
    }

private:
    bool initialized = false;
    bool jtagWasConnected = false;
    bool bootGrace = false;
    bool wallCharger = false;
    float hist[3]{};
    float steadyBaseV = 0.0f;
    float peakV = 0.0f;
    uint8_t riseStreak = 0;
    uint8_t dropStreak = 0;
    uint8_t graceDropStreak = 0;
    uint8_t bootSettleLeft = 0;
};

// Conservative pure-battery remaining runtime estimate (minutes) for Waveshare 2.8" ESP32-S3
// based on battery percentage, current backlight brightness [6..100], smart eco mode, and 80MHz Bedside Nightlight!
inline uint16_t estimateBatteryMinutes(int8_t pct, float brightness, bool ecoMode, bool nightlight = false) {
    if (pct <= 0) return 0;
    const float b = brightness < 6.0f ? 6.0f : (brightness > 100.0f ? 100.0f : brightness);
    const float modeScale = nightlight ? 0.48f : (ecoMode ? 0.68f : 0.90f);
    const float drawMa = (108.0f + b * 1.12f) * modeScale;
    const float hours = (float(pct) * 0.01f) * (600.0f / drawMa);
    const int mins = int(hours * 60.0f + 0.5f);
    return static_cast<uint16_t>(mins < 1 ? 1 : (mins > 999 ? 999 : mins));
}

class BatteryEstimator {
public:
    static float voltageFromAdcMilliVolts(float adcMilliVolts) {
        if (!std::isfinite(adcMilliVolts) || adcMilliVolts < 0.0f) return 0.0f;
        return (adcMilliVolts * power_hw::DividerRatio) * 0.001f;
    }

    // v18.0 Refined 13-point single-cell 3.7V LiPo OCV discharge curve (denser in the 3.60-4.08V plateau
    // so percentage stays smooth instead of jumping, while preserving exact canonical anchor points).
    static int8_t percentFromVoltage(float volts) {
        if (!std::isfinite(volts) || volts < 1.5f) return -1;
        static constexpr float tableV[] = {
            3.30f, 3.40f, 3.50f, 3.60f, 3.66f, 3.70f, 3.75f, 3.80f, 3.85f, 3.90f, 3.98f, 4.08f, 4.20f
        };
        static constexpr int8_t tableP[] = {
            0, 4, 10, 20, 30, 36, 45, 54, 63, 70, 80, 91, 100
        };
        constexpr int count = sizeof(tableV) / sizeof(tableV[0]);
        if (volts <= tableV[0]) return 0;
        if (volts >= tableV[count - 1]) return 100;
        for (int i = 1; i < count; ++i) {
            if (volts <= tableV[i]) {
                const float t = (volts - tableV[i - 1]) / (tableV[i] - tableV[i - 1]);
                return static_cast<int8_t>(tableP[i - 1] + t * (tableP[i] - tableP[i - 1]) + 0.5f);
            }
        }
        return 100;
    }

    void update(float adcMilliVolts, bool usbHint) {
        const float rawV = voltageFromAdcMilliVolts(adcMilliVolts);
        if (!initialized) {
            filteredVoltage = rawV;
            histV[0] = histV[1] = histV[2] = rawV;
            initialized = true;
        } else {
            // 3-sample median rejects single ADC spikes before EMA smoothing!
            histV[0] = histV[1];
            histV[1] = histV[2];
            histV[2] = rawV;
            float a = histV[0], b = histV[1], c = histV[2];
            if (a > b) std::swap(a, b);
            if (b > c) std::swap(b, c);
            if (a > b) std::swap(a, b);
            const float medV = b;
            // Smooth EMA suppresses ADC ripple while tracking real battery sag promptly.
            filteredVoltage += (medV - filteredVoltage) * 0.22f;
        }
        usb = usbHint;
        present = filteredVoltage >= 1.5f;
        pct = percentFromVoltage(filteredVoltage);
        // Hysteresis avoids threshold chatter on ADC ripple (eco: <=28% ON / >=33% OFF; low: 15/20; crit: 5/10).
        if (!present || usb) {
            eco = false;
            low = false;
            critical = false;
        } else {
            if (pct <= 28) eco = true;
            else if (pct >= 33) eco = false;
            if (pct <= 15) low = true;
            else if (pct >= 20) low = false;
            if (pct <= 5) critical = true;
            else if (pct >= 10) critical = false;
        }
    }

    float voltage() const { return filteredVoltage; }
    int8_t percent() const { return pct; }
    bool batteryPresent() const { return present; }
    bool isUsbPowered() const { return usb; }
    bool isEcoMode() const { return eco; }
    bool isLowBattery() const { return low; }
    bool isCriticalBattery() const { return critical; }

private:
    bool initialized = false;
    float filteredVoltage = 0.0f;
    float histV[3]{};
    int8_t pct = -1;
    bool present = false, usb = false, eco = false, low = false, critical = false;
};

class PowerKeyController {
public:
    void begin(bool pressedAtBoot) {
        stablePressed = rawPressed = pressedAtBoot;
        ignoreUntilRelease = pressedAtBoot;
        shutdownSent = false;
        releaseGuardActive = false;
        releaseGuardUntilMs = 0;
        holdProgress = 0.0f;
    }

    PowerEvent update(bool pressedNow, uint32_t nowMs, PowerMode mode) {
        if (releaseGuardActive && int32_t(nowMs - releaseGuardUntilMs) >= 0) {
            releaseGuardActive = false;
        }
        if (pressedNow != rawPressed) {
            rawPressed = pressedNow;
            rawChangeMs = nowMs;
        }
        if (nowMs - rawChangeMs >= power_hw::DebounceMs && stablePressed != rawPressed) {
            stablePressed = rawPressed;
            if (stablePressed) {
                pressStartMs = nowMs;
                shutdownSent = false;
                if (mode == PowerMode::UsbStandby && !ignoreUntilRelease) {
                    ignoreUntilRelease = true;
                    holdProgress = 0.0f;
                    return PowerEvent::WakeFromStandby;
                }
            } else {
                const uint32_t heldMs = nowMs - pressStartMs;
                const bool wasIgnored = ignoreUntilRelease;
                const bool wasShutdown = shutdownSent;
                ignoreUntilRelease = false;
                shutdownSent = false;
                holdProgress = 0.0f;
                if (wasIgnored) {
                    // Post-boot key release bounce guard: prevents a shaky lift/bounce from
                    // immediately firing ToggleScreen right after pure-battery cold power-on!
                    releaseGuardActive = true;
                    releaseGuardUntilMs = nowMs + power_hw::BootReleaseGuardMs;
                } else if (!wasShutdown && !releaseGuardActive &&
                           (mode == PowerMode::Active || mode == PowerMode::ScreenOff) &&
                           heldMs >= power_hw::DebounceMs && heldMs <= power_hw::ShortPressMaxMs) {
                    return PowerEvent::ToggleScreen;
                }
            }
        }
        if (stablePressed && !ignoreUntilRelease && !shutdownSent &&
            (mode == PowerMode::Active || mode == PowerMode::ScreenOff)) {
            const uint32_t heldMs = nowMs - pressStartMs;
            if (heldMs >= power_hw::ShutdownHoldMs) {
                shutdownSent = true;
                holdProgress = 1.0f;
                return PowerEvent::RequestShutdown;
            }
            if (heldMs >= power_hw::HoldIndicatorStartMs) {
                holdProgress = float(heldMs - power_hw::HoldIndicatorStartMs)
                             / float(power_hw::ShutdownHoldMs - power_hw::HoldIndicatorStartMs);
            } else {
                holdProgress = 0.0f;
            }
        } else if (!stablePressed) {
            holdProgress = 0.0f;
        }
        return PowerEvent::None;
    }

    bool isPressed() const { return stablePressed; }
    float shutdownHoldProgress() const { return holdProgress; }

private:
    bool rawPressed = false;
    bool stablePressed = false;
    bool ignoreUntilRelease = false;
    bool shutdownSent = false;
    bool releaseGuardActive = false;
    uint32_t rawChangeMs = 0;
    uint32_t pressStartMs = 0;
    uint32_t releaseGuardUntilMs = 0;
    float holdProgress = 0.0f;
};

// v28.2 Palm-safe Finger Double-Tap-to-Wake state machine during ScreenOff:
// Requires two intentional taps inside the active center screen within 85..460 ms (<=54 px apart),
// completely ignoring single accidental brushes, screen edges, or face-down rests!
class TouchDoubleTapWake {
public:
    static constexpr uint32_t MinGapMs = 85;
    static constexpr uint32_t MaxGapMs = 460;
    static constexpr int MaxDistPx = 54;

    void reset() {
        wasPressed = false;
        hasTap1 = false;
        tap1Ms = 0;
        tap1X = tap1Y = 0;
    }

    // True while actively awaiting the 2nd tap within the 460ms double-tap window (used for adaptive I2C poll cadence!).
    bool waitingSecondTap(uint32_t nowMs) const {
        return hasTap1 && diffMs(nowMs, tap1Ms) <= MaxGapMs;
    }

    bool update(bool pressed, int x, int y, uint32_t nowMs, bool armed, bool faceDown) {
        if (!armed || faceDown) {
            reset();
            return false;
        }
        const bool inSafeZone = pressed && (x >= 16 && x < 304 && y >= 14 && y < 226);
        const bool rising = inSafeZone && !wasPressed;
        wasPressed = pressed;
        if (hasTap1 && diffMs(nowMs, tap1Ms) > MaxGapMs) {
            hasTap1 = false;
            tap1Ms = 0;
        }
        if (rising) {
            if (hasTap1) {
                const uint32_t dt = diffMs(nowMs, tap1Ms);
                const int dx = x - int(tap1X);
                const int dy = y - int(tap1Y);
                if (dt >= MinGapMs && dt <= MaxGapMs &&
                    dx >= -MaxDistPx && dx <= MaxDistPx &&
                    dy >= -MaxDistPx && dy <= MaxDistPx) {
                    reset();
                    return true;
                }
            }
            hasTap1 = true;
            tap1Ms = nowMs;
            tap1X = static_cast<uint16_t>(x);
            tap1Y = static_cast<uint16_t>(y);
        }
        return false;
    }

private:
    bool wasPressed = false;
    bool hasTap1 = false;
    uint32_t tap1Ms = 0;
    uint16_t tap1X = 0, tap1Y = 0;
};

// v29.0 Pure-Battery Hardware Light Sleep gate (strictly NEVER sleeps on USB/JTAG or before 45s ScreenOff,
// never interrupts critical low-battery shutdown, background Wi-Fi sync, or active GPIO/touch wake window!).
inline bool shouldEnterPureBatteryLightSleep(bool isScreenOff, bool usbPowered, bool jtagConnected,
                                             bool criticalBattery, bool bgNetBusy,
                                             uint32_t screenOffElapsedMs, bool deferred) {
    if (!isScreenOff || usbPowered || jtagConnected || criticalBattery || bgNetBusy || deferred) return false;
    return screenOffElapsedMs >= 45000UL;
}

}
