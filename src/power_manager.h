#pragma once
#include <Arduino.h>
#include <driver/usb_serial_jtag.h>
#include <algorithm>
#include "power_logic.h"

namespace aquarium {

// Hardware PowerManager for Waveshare ESP32-S3-Touch-LCD-2.8 V2.
// Encapsulates battery latch (GPIO7), debounced power key (GPIO6),
// calibrated battery ADC (GPIO8, R5=200K/R11=100K divider), and
// pure-battery vs USB-powered shutdown behavior.
class PowerManager {
public:
    // Call as the VERY FIRST line of setup() so releasing Key_BAT on pure
    // battery boot never cuts power before initialization completes.
    void latchEarly() {
        pinMode(power_hw::PinKeyBat, INPUT);
        digitalWrite(power_hw::PinBatControl, HIGH);
        pinMode(power_hw::PinBatControl, OUTPUT);
        digitalWrite(power_hw::PinBatControl, HIGH);
        // Sample Key_BAT briefly (3 reads over 2ms) so a 1us contact bounce never misses bootedWithKey.
        int lowCount = 0;
        for (int i = 0; i < 3; ++i) {
            if (digitalRead(power_hw::PinKeyBat) == LOW) ++lowCount;
            if (i < 2) delay(1);
        }
        bootedWithKey = (lowCount >= 1);
        latched = true;
    }

    void begin() {
        if (!latched) latchEarly();
        analogReadResolution(12);
        analogSetPinAttenuation(power_hw::PinBatAdc, ADC_11db);
        key.begin(bootedWithKey);
        mode = PowerMode::Active;
        sampleBatteryNow();
        lastAdcMs = millis();
    }

    PowerEvent update(uint32_t nowMs) {
        const bool pressed = (digitalRead(power_hw::PinKeyBat) == LOW);
        const PowerEvent ev = key.update(pressed, nowMs, mode);
        if (elapsedMs(nowMs, lastAdcMs, 1000u)) {
            lastAdcMs = nowMs;
            sampleBatteryAt(nowMs);
        }
        return ev;
    }

    void noteLoadBurst(uint32_t nowMs, uint32_t durationMs = 4000UL) {
        loadBurstDeadline.armAfter(nowMs, durationMs);
    }

    void sampleBatteryNow() {
        sampleBatteryAt(millis());
    }

    void sampleBatteryAt(uint32_t nowMs) {
        // 8-sample trimmed mean (drop min & max) using ESP32-S3 factory eFuse ADC calibration.
        uint32_t samples[8];
        for (int i = 0; i < 8; ++i) samples[i] = analogReadMilliVolts(power_hw::PinBatAdc);
        std::sort(samples, samples + 8);
        uint32_t sum = 0;
        for (int i = 1; i < 7; ++i) sum += samples[i];
        const float avgMv = sum / 6.0f;
        const float rawV = BatteryEstimator::voltageFromAdcMilliVolts(avgMv);
        const bool burstActive = loadBurstDeadline.isActive(nowMs);
        const bool usbNow = usbDetector.update(usb_serial_jtag_is_connected(), bootedWithKey, rawV, burstActive);
        battery.update(avgMv, usbNow);
    }

    // Releases BAT_Control (GPIO7=LOW).
    // - Pure battery: hardware cuts VCC to 0V as soon as Key_BAT is released (function never returns).
    // - USB powered: USB_5V->D3->VCC keeps MCU alive after release -> enters UsbStandby with
    //   BAT_Control kept LOW so unplugging USB later immediately cuts power cleanly.
    void releasePowerHold(void (*wdtCb)() = nullptr) {
        mode = PowerMode::ShuttingDown;
        digitalWrite(power_hw::PinBatControl, LOW);
        latched = false;

        // Wait until user releases Key_BAT cleanly (150ms continuously HIGH) while feeding Task WDT so
        // holding the power button >12s never triggers an accidental WDT reboot instead of clean power-off!
        uint32_t releaseHighMs = 0;
        while (releaseHighMs < 150) {
            if (wdtCb) wdtCb();
            if (digitalRead(power_hw::PinKeyBat) == HIGH) releaseHighMs += 10;
            else releaseHighMs = 0;
            delay(10);
        }
        // On pure battery, power drops to 0V right here. If still alive after 350ms, USB is powering VCC.
        for (int i = 0; i < 35; ++i) {
            if (wdtCb) wdtCb();
            delay(10);
        }
        mode = PowerMode::UsbStandby;
        key.begin(false);
    }

    void wakeFromUsbStandby() {
        digitalWrite(power_hw::PinBatControl, HIGH);
        latched = true;
        mode = PowerMode::Active;
        sampleBatteryNow();
        lastAdcMs = millis();
    }

    void setMode(PowerMode next) { mode = next; }
    PowerMode currentMode() const { return mode; }
    bool bootedFromBatteryKey() const { return bootedWithKey; }
    bool isLatched() const { return latched; }

    PowerStatus status() const {
        PowerStatus s{};
        s.voltage = battery.voltage();
        s.percent = battery.percent();
        s.batteryPresent = battery.batteryPresent();
        s.usbPowered = battery.isUsbPowered();
        s.ecoMode = battery.isEcoMode();
        s.lowBattery = battery.isLowBattery();
        s.criticalBattery = battery.isCriticalBattery();
        s.shutdownHold = key.shutdownHoldProgress();
        return s;
    }

private:
    PowerKeyController key;
    BatteryEstimator battery;
    UsbPowerDetector usbDetector;
    PowerMode mode = PowerMode::Active;
    uint32_t lastAdcMs = 0;
    ArmedDeadlineMs loadBurstDeadline{};
    bool bootedWithKey = false;
    bool latched = false;
};

}
