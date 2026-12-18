#pragma once
#include <cmath>

namespace aquarium {
class MotionInput {
public:
    bool update(float x, float y, float z, float dt) {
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
        if (cooldown > 0 || dx * dx + dy * dy + dz * dz < 0.45f * 0.45f) return false;
        cooldown = 0.7f;
        return true;
    }

    float tiltX() const { return gravityY - neutralY; }
    float tiltY() const { return neutralX - gravityX; }
private:
    float neutralX = 0, neutralY = 0;
    bool ready = false;
    float gravityX = 0, gravityY = 0, gravityZ = 0, cooldown = 0;
};
}
