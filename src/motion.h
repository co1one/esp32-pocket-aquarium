#pragma once
#include <cmath>
#include <cstdint>

namespace aquarium {
// Signed, one-based sensor axes for screen-right and screen-down.
struct ScreenAxes {
    // A stationary upright board reports roughly -1 g on Y; X is lateral.
    // Keep explicit per-board R/D calibrations in preference to this default.
    int8_t right = -1, down = -2;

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

    float tiltX() const {
        const float right = ScreenAxes::project(axes.right, gravityX, gravityY);
        const float down = ScreenAxes::project(axes.down, gravityX, gravityY);
        const float restRight = ScreenAxes::project(axes.right, neutralX, neutralY);
        const float restDown = ScreenAxes::project(axes.down, neutralX, neutralY);
        if (!upright(restRight, restDown)) return current(right - restRight);

        // Tangent to the resting gravity vector: opposite rolls have opposite
        // signs, even though both reduce the component on the resting axis.
        const float lateral = (right * restDown - down * restRight)
                            / std::hypot(restRight, restDown);
        return current(restDown < 0 ? -lateral : lateral);
    }

    float tiltY() const {
        const float right = ScreenAxes::project(axes.right, gravityX, gravityY);
        const float down = ScreenAxes::project(axes.down, gravityX, gravityY);
        const float restRight = ScreenAxes::project(axes.right, neutralX, neutralY);
        const float restDown = ScreenAxes::project(axes.down, neutralX, neutralY);
        if (!upright(restRight, restDown)) return current(down - restDown);

        // Roll redistributes in-plane gravity without changing its magnitude.
        const float pitch = std::hypot(right, down) - std::hypot(restRight, restDown);
        return current(restDown < 0 ? -pitch : pitch);
    }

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
    static bool upright(float right, float down) {
        return std::fabs(down) >= .55f && std::fabs(down) > std::fabs(right);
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
