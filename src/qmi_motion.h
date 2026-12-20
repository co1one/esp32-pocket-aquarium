#pragma once
#include <Wire.h>

// QMI8658C 6-axis IMU driver (Waveshare ESP32-S3-Touch-LCD-2.8 V2).
// Accelerometer: ±4 g @ 117.5 Hz (8192 LSB/g, CTRL2=0x16)
// Gyroscope:     ±512 deg/s @ 117.5 Hz (64 LSB/dps, CTRL3=0x56)
// CTRL7=0x43 enables synchronized Accel + Gyro sampling in a single 12-byte burst from 0x35!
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
                        && write(0x03, 0x16) && write(0x04, 0x56) && write(0x08, 0x43)) {
                        gyroActive = true;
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

    // Reads synchronized 3-axis acceleration (g) + 3-axis angular velocity (deg/s) in one 12-byte I2C burst!
    bool sample6(float &ax, float &ay, float &az, float &gx, float &gy, float &gz) {
        uint8_t bytes[12]{};
        if (!read(0x35, bytes, sizeof(bytes))) return false;
        ax = acceleration(bytes);
        ay = acceleration(bytes + 2);
        az = acceleration(bytes + 4);
        gx = gyroDps(bytes + 6);
        gy = gyroDps(bytes + 8);
        gz = gyroDps(bytes + 10);
        return true;
    }

    bool hasGyro() const { return gyroActive; }

private:
    uint8_t address = 0x6b;
    bool gyroActive = false;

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

    static float gyroDps(const uint8_t *bytes) {
        return static_cast<int16_t>(bytes[0] | (bytes[1] << 8)) / 64.0f;
    }
};
