#pragma once
#include <Wire.h>

// QMI8658C register layout per the Waveshare V2 sample. Accelerometer only:
// 4 g range and 120 Hz ODR, sampled once per aquarium frame.
class QmiMotion {
public:
    bool begin() {
        uint8_t who = 0;
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (attempt > 0) delay(6);
            for (uint8_t candidate : {0x6b, 0x6a}) {
                address = candidate;
                if (read(0x00, &who, 1) && who == 0x05) {
                    uint8_t control = 0;
                    if (read(0x02, &control, 1) && write(0x08, 0x00)
                        && write(0x02, (control & 0xfe) | 0x40)
                        && write(0x03, 0x16) && write(0x08, 0x41)) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    bool sample(float &x, float &y, float &z) {
        uint8_t bytes[6]{};
        if (!read(0x35, bytes, sizeof(bytes))) return false;
        x = acceleration(bytes);
        y = acceleration(bytes + 2);
        z = acceleration(bytes + 4);
        return true;
    }

private:
    uint8_t address = 0x6b;

    bool read(uint8_t reg, uint8_t *buffer, size_t size) {
        Wire.beginTransmission(address);
        Wire.write(reg);
        if (Wire.endTransmission(false) || Wire.requestFrom(address, size) != size) return false;
        for (size_t i = 0; i < size; ++i) buffer[i] = static_cast<uint8_t>(Wire.read());
        return true;
    }

    bool write(uint8_t reg, uint8_t value) {
        Wire.beginTransmission(address);
        Wire.write(reg);
        Wire.write(value);
        return Wire.endTransmission() == 0;
    }

    static float acceleration(const uint8_t *bytes) {
        return static_cast<int16_t>(bytes[0] | (bytes[1] << 8)) / 8192.0f;
    }
};
