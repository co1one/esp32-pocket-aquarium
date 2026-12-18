#pragma once
#include <cmath>

namespace aquarium {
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

    float tiltX() const { return current(gravityY - neutralY); }
    float tiltY() const { return current(neutralX - gravityX); }
private:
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
