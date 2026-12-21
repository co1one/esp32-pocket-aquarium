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
            gravityZ = neutralZ = z;
            ready = true;
            return false;
        }
        cooldown = std::fmax(0.0f, cooldown - dt);
        knockCooldown = std::fmax(0.0f, knockCooldown - dt);
        snowglobeCooldown = std::fmax(0.0f, snowglobeCooldown - dt);
        const float dx = x - gravityX;
        const float dy = y - gravityY;
        const float dz = z - gravityZ;
        const float weight = std::fmin(1.0f, 4.0f * dt);
        gravityX += dx * weight;
        gravityY += dy * weight;
        gravityZ += dz * weight;

        // 1. Flip-to-Sleep (screen flat face-down on desk: +Z >= 0.80g after having been seen upright/face-up)
        if (gravityZ < 0.45f) {
            faceUpSeenTime = std::fmin(2.0f, faceUpSeenTime + dt);
            if (faceUpSeenTime >= 0.45f) seenFaceUp = true;
        }
        const bool flatFaceDown = (gravityZ > 0.80f && std::fabs(gravityX) < 0.44f && std::fabs(gravityY) < 0.44f);
        if (seenFaceUp && flatFaceDown) {
            faceDownTimer += dt;
            faceUpWakeTimer = 0.0f;
            if (faceDownTimer >= 1.05f) faceDownLatched = true;
        } else if (faceDownLatched && gravityZ < 0.38f) {
            faceUpWakeTimer += dt;
            faceDownTimer = 0.0f;
            if (faceUpWakeTimer >= 0.30f) faceDownLatched = false;
        } else if (!faceDownLatched) {
            faceDownTimer = 0.0f;
        }

        // 2. Underwater Snowglobe (gentle 180-deg upside-down invert in screen plane -> return upright)
        const float downComp = ScreenAxes::project(axes.down, gravityX, gravityY);
        if (!faceDownLatched && snowglobeCooldown <= 0.0f && downComp <= -0.62f) {
            invertTimer += dt;
            invertReturnWindow = 0.0f;
            if (invertTimer >= 0.28f && invertTimer <= 3.5f) snowglobeArmed = true;
            else if (invertTimer > 3.5f) snowglobeArmed = false;
        } else {
            invertTimer = 0.0f;
            if (snowglobeArmed) {
                invertReturnWindow += dt;
                if (!faceDownLatched && (downComp >= 0.32f || gravityZ <= -0.62f)) {
                    pendingSnowglobe = true;
                    snowglobeArmed = false;
                    snowglobeCooldown = 7.0f;
                } else if (invertReturnWindow > 2.4f) {
                    snowglobeArmed = false;
                }
            }
        }

        // 3. Three-tier physical tap/shake distinction:
        //    - Hard Shake (>= 0.32g): scares fish into grass/cave!
        //    - Double-Knock (two 0.135..0.315g taps within 0.11..0.46s): playful rally!
        //    - Gentle Single-Knock (one crisp 0.135..0.315g tap followed by calm >= 0.46s): summons curious fish gently!
        const float d2 = dx * dx + dy * dy + dz * dz;
        // v25.0 Handheld Auto-Leveling Natural Horizon:
        // Keeps dramatic glass-bowl tilt/slosh alive during active gestures (>4.2s), then smoothly
        // re-levels the resting horizon if held steadily at a comfortable handheld viewing angle!
        if (!faceDownLatched && invertTimer <= 0.02f && d2 < 0.035f * 0.035f) {
            holdStillTimer = std::fmin(10.0f, holdStillTimer + dt);
            if (holdStillTimer > 4.2f) {
                const float driftW = std::fmin(1.0f, 0.48f * dt);
                neutralX += (gravityX - neutralX) * driftW;
                neutralY += (gravityY - neutralY) * driftW;
                neutralZ += (gravityZ - neutralZ) * driftW;
            }
        } else {
            holdStillTimer = 0.0f;
        }
        if (cooldown <= 0.0f && d2 >= 0.32f * 0.32f) {
            cooldown = 0.85f;
            knockStage = 0;
            knockAge = 0.0f;
            knockQuiet = 0.0f;
            pendingSingleKnock = false;
            return true;
        }
        if (!faceDownLatched && cooldown <= 0.0f && knockCooldown <= 0.0f) {
            const bool knockPulse = (d2 >= 0.135f * 0.135f && d2 < 0.315f * 0.315f);
            const bool isCalm = (d2 < 0.085f * 0.085f);
            if (knockStage == 0) {
                if (knockPulse) {
                    knockStage = 1;
                    knockAge = 0.0f;
                    knockQuiet = 0.0f;
                }
            } else {
                knockAge += dt;
                if (isCalm) knockQuiet += dt;
                if (knockPulse && knockAge >= 0.11f && knockAge <= 0.65f && knockQuiet >= 0.055f) {
                    pendingDoubleKnock = true;
                    pendingSingleKnock = false;
                    knockStage = 0;
                    knockAge = 0.0f;
                    knockQuiet = 0.0f;
                    knockCooldown = 1.6f;
                } else if (knockAge > 0.65f) {
                    if (knockQuiet >= 0.25f) {
                        pendingSingleKnock = true;
                        knockCooldown = 1.2f;
                    }
                    knockStage = 0;
                    knockAge = 0.0f;
                    knockQuiet = 0.0f;
                }
            }
        }
        return false;
    }

    bool faceDownSleeping() const { return faceDownLatched; }
    bool consumeDoubleKnock() {
        if (!pendingDoubleKnock) return false;
        pendingDoubleKnock = false;
        return true;
    }
    bool consumeGentleKnock() {
        if (!pendingSingleKnock) return false;
        pendingSingleKnock = false;
        return true;
    }
    bool consumeSnowglobe() {
        if (!pendingSnowglobe) return false;
        pendingSnowglobe = false;
        return true;
    }

    // v16.0 3-Axis Gyroscope (deg/s): auto zero-rate bias tracking + single-hand wrist-flick page turn
    // + zero-latency liquid slosh & 3D parallax feedforward!
    void updateGyro(float gxDps, float gyDps, float gzDps, float dt) {
        if (!std::isfinite(gxDps) || !std::isfinite(gyDps) || !std::isfinite(gzDps) ||
            !std::isfinite(dt) || dt <= 0.0f) return;
        dt = std::fmin(dt, 0.1f);
        flickCooldown = std::fmax(0.0f, flickCooldown - dt);
        if (!gyroReady) {
            gyroBiasX = gxDps; gyroBiasY = gyDps; gyroBiasZ = gzDps;
            gyroReady = true;
            return;
        }
        // Gently track steady zero-rate bias when stationary (<16 dps) so thermal drift vanishes
        if (std::fabs(gxDps - gyroBiasX) < 16.0f &&
            std::fabs(gyDps - gyroBiasY) < 16.0f &&
            std::fabs(gzDps - gyroBiasZ) < 16.0f) {
            const float bw = std::fmin(1.0f, dt * 0.45f);
            gyroBiasX += (gxDps - gyroBiasX) * bw;
            gyroBiasY += (gyDps - gyroBiasY) * bw;
            gyroBiasZ += (gzDps - gyroBiasZ) * bw;
        }
        const float gx = gxDps - gyroBiasX;
        const float gy = gyDps - gyroBiasY;
        const float gz = gzDps - gyroBiasZ;

        // Screen-aligned angular rates:
        // yawRate: turning left/right like flipping a book; rollRate: tilting in-plane; pitchRate: nodding forward/back
        const float yawRate = ScreenAxes::project(axes.down, gx, gy);
        const float pitchRate = ScreenAxes::project(axes.right, gx, gy);
        const float rollRate = gz;

        // Zero-latency liquid inertia feedforward with crisp deadzone (<12 dps -> exact 0.0 when still!)
        const float rawLat = (std::fabs(rollRate) >= std::fabs(yawRate)) ? rollRate : yawRate;
        const float effLat = std::fabs(rawLat) > 12.0f
            ? std::copysign(std::fmin(1.0f, (std::fabs(rawLat) - 12.0f) / 175.0f), rawLat) : 0.0f;
        const float effPitch = std::fabs(pitchRate) > 12.0f
            ? std::copysign(std::fmin(1.0f, (std::fabs(pitchRate) - 12.0f) / 175.0f), pitchRate) : 0.0f;
        const float sw = std::fmin(1.0f, dt * 10.0f);
        sloshFeedX += (effLat - sloshFeedX) * sw;
        sloshFeedY += (effPitch - sloshFeedY) * sw;
        if (std::fabs(sloshFeedX) < 0.004f) sloshFeedX = 0.0f;
        if (std::fabs(sloshFeedY) < 0.004f) sloshFeedY = 0.0f;

        // Deliberate single-hand Wrist-Flick page turn (>=110 dps sustained >=38ms, 0.65s refractory against snap-back!)
        if (!faceDownLatched && flickCooldown <= 0.0f && cooldown <= 0.0f) {
            const float flickRate = (std::fabs(yawRate) >= std::fabs(rollRate)) ? yawRate : rollRate;
            if (std::fabs(flickRate) >= 110.0f) {
                const int8_t dir = flickRate > 0.0f ? 1 : -1;
                if (dir == flickDir) {
                    flickHold += dt;
                } else {
                    flickDir = dir;
                    flickHold = dt;
                }
                if (flickHold >= 0.038f) {
                    pendingWristFlick = dir;
                    flickCooldown = 0.65f;
                    flickHold = 0.0f;
                    flickDir = 0;
                }
            } else {
                flickHold = 0.0f;
                flickDir = 0;
            }
        } else {
            flickHold = 0.0f;
            flickDir = 0;
        }
    }

    int8_t consumeWristFlick() {
        const int8_t v = pendingWristFlick;
        pendingWristFlick = 0;
        return v;
    }
    float gyroSloshX() const { return sloshFeedX; }
    float gyroSloshY() const { return sloshFeedY; }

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

        // v29.2 True signed forward/backward 3D pitch in the (inPlaneMag, Z) vertical plane:
        // linear in sin(deltaPitch), strictly 0 under pure left/right roll, works at any resting viewing angle!
        // Leaning top BACKWARD (face-up, gravityZ < neutralZ) -> positive tiltY (waterline drops, opens top surface).
        // Leaning top FORWARD (face-down, gravityZ > neutralZ) -> negative tiltY (water surges up front glass).
        const float planeMag = std::hypot(right, down);
        const float restMag = std::hypot(restRight, restDown);
        const float norm = std::fmax(0.001f, std::hypot(restMag, neutralZ));
        const float pitch = (planeMag * neutralZ - gravityZ * restMag) / norm;
        return current(pitch);
    }

    bool setAxes(ScreenAxes value) {
        if (!value.valid()) return false;
        axes = value;
        return true;
    }

    void recenter() {
        ready = false; cooldown = 0;
        knockStage = 0; knockAge = 0; knockQuiet = 0; knockCooldown = 0;
        invertTimer = 0; invertReturnWindow = 0; snowglobeArmed = false;
        faceDownTimer = 0; faceUpWakeTimer = 0; faceDownLatched = false;
        holdStillTimer = 0.0f;
        pendingDoubleKnock = false; pendingSnowglobe = false;
        gyroReady = false; sloshFeedX = sloshFeedY = 0.0f;
        flickHold = flickCooldown = 0.0f; flickDir = 0; pendingWristFlick = 0;
    }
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

    float neutralX = 0, neutralY = 0, neutralZ = 0;
    float holdStillTimer = 0.0f;
    bool ready = false;
    float gravityX = 0, gravityY = 0, gravityZ = 0, cooldown = 0;
    // Flip-to-Sleep state
    bool seenFaceUp = false;
    float faceUpSeenTime = 0.0f;
    float faceDownTimer = 0.0f;
    float faceUpWakeTimer = 0.0f;
    bool faceDownLatched = false;
    // Knock-on-Desk state
    uint8_t knockStage = 0;
    float knockAge = 0.0f;
    float knockQuiet = 0.0f;
    float knockCooldown = 0.0f;
    bool pendingDoubleKnock = false;
    bool pendingSingleKnock = false;
    // Underwater Snowglobe (invert & return) state
    float invertTimer = 0.0f;
    float invertReturnWindow = 0.0f;
    float snowglobeCooldown = 0.0f;
    bool snowglobeArmed = false;
    bool pendingSnowglobe = false;
    // 3-Axis Gyroscope state (bias, liquid slosh feedforward, wrist-flick page turn)
    bool gyroReady = false;
    float gyroBiasX = 0.0f, gyroBiasY = 0.0f, gyroBiasZ = 0.0f;
    float sloshFeedX = 0.0f, sloshFeedY = 0.0f;
    float flickHold = 0.0f, flickCooldown = 0.0f;
    int8_t flickDir = 0, pendingWristFlick = 0;
};
}
