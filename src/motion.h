#pragma once
#include <cmath>
#include <cstdint>

namespace aquarium {
// Signed, one-based sensor axes for screen-right and screen-down.
struct ScreenAxes {
    int8_t right = 2, down = -1;

    static bool validAxis(int axis) {
        return axis == 1 || axis == -1 || axis == 2 || axis == -2;
    }
    bool valid() const {
        return validAxis(right) && validAxis(down) && right != down && right != -down;
    }
    static int8_t downhillAxis(float x, float y, float z) {
        const float ax = std::fabs(x), ay = std::fabs(y), az = std::fabs(z);
        if (ax >= .5f && ax > ay * 1.7f && ax > az * 1.5f) return x > 0 ? -1 : 1;
        if (ay >= .5f && ay > ax * 1.7f && ay > az * 1.5f) return y > 0 ? -2 : 2;
        return 0;
    }
    static float project(int axis, float x, float y) {
        switch (axis) {
            case 1: return x;
            case -1: return -x;
            case 2: return y;
            case -2: return -y;
            default: return 0;
        }
    }
};

class MotionInput {
public:
    bool update(float x, float y, float z, float dt) {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)
            || !std::isfinite(dt) || dt <= 0) return false;
        dt = std::fmin(dt, .1f);
        if (!ready) {
            gravityX = neutralX = x;
            gravityY = neutralY = y;
            gravityZ = z;
            ready = true;
            return false;
        }
        cooldown = std::fmax(0.0f, cooldown - dt);
        const float dx = x - gravityX;
        const float dy = y - gravityY;
        const float dz = z - gravityZ;
        const float weight = std::fmin(1.0f, 4.0f * dt);
        gravityX += dx * weight;
        gravityY += dy * weight;
        gravityZ += dz * weight;
        if (cooldown > 0 || dx * dx + dy * dy + dz * dz < 0.32f * 0.32f) return false;
        cooldown = 0.85f;
        return true;
    }

    float tiltX() const { return tilt(axes.right); }
    float tiltY() const { return tilt(axes.down); }

    bool setAxes(ScreenAxes value) {
        if (!value.valid()) return false;
        axes = value;
        return true;
    }

    void recenter() { ready = false; cooldown = 0; }
    int8_t captureDownhillAxis() const {
        return ready ? ScreenAxes::downhillAxis(gravityX, gravityY, gravityZ) : 0;
    }
private:
    ScreenAxes axes;
    float tilt(int axis) const {
        return current(ScreenAxes::project(axis, gravityX - neutralX, gravityY - neutralY));
    }

    static float current(float displacement) {
        constexpr float deadZone = .045f;
        return std::copysign(std::fmax(0.0f, std::fabs(displacement) - deadZone) * 1.9f,
                             displacement);
    }

    float neutralX = 0, neutralY = 0;
    bool ready = false;
    float gravityX = 0, gravityY = 0, gravityZ = 0, cooldown = 0;
};
}
