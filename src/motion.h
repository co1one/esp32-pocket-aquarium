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
    enum class GyroBiasState : uint8_t {
        Untrusted = 0,
        Provisional,
        Trusted,
        ColdSuspicious
    };

    static const char *gyroBiasStateAscii(GyroBiasState st) {
        switch (st) {
        case GyroBiasState::Untrusted: return "UNTRUSTED";
        case GyroBiasState::Provisional: return "PROVISIONAL";
        case GyroBiasState::Trusted: return "TRUSTED";
        case GyroBiasState::ColdSuspicious: return "COLD_SUSPICIOUS";
        }
        return "UNKNOWN";
    }
    bool repeatShake() const { return repeatShakeEdge; }
    bool update(float x, float y, float z, float dt, bool allowAutoLevel = true) {
        repeatShakeEdge = false;
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)
            || !std::isfinite(dt) || dt <= 0) return false;
        dt = std::fmin(dt, .1f);
        // Reject unready / stuck-bus / corrupt readings (e.g. all-0x00 or all-0xFF I2C fault)
        // so they never poison gravity/neutral or trigger false shakes.
        const float norm2 = x * x + y * y + z * z;
        if (norm2 < 0.20f * 0.20f || norm2 > 6.0f * 6.0f) {
            lastAccelDelta2 = 1.0f; // Never report calm accel to gyro bias tracker on rejected shock/glitch
            return false;
        }
        const float norm = std::sqrt(norm2);
        if (!ready) {
            // Wait for a physically plausible ~1g gravity sample before locking initial posture
            // so cold-boot / pickup linear-acceleration jerks never seed a skewed horizon.
            if (norm < 0.65f || norm > 1.35f) {
                lastAccelDelta2 = 1.0f;
                return false;
            }
            gravityX = x;
            gravityY = y;
            gravityZ = z;
            const float invN = 1.0f / norm;
            const float gR = ScreenAxes::project(axes.right, x, y) * invN;
            const float gD = ScreenAxes::project(axes.down, x, y) * invN;
            const float gZ = z * invN;
            rollOffset = captureRollOnReady ? gR : 0.0f;
            captureRollOnReady = false;
            if (!hasPitchNeutral) {
                // Keep pitch neutral strictly inside the viewable quadrant (plane in [0,1], z in [-1,0]):
                // - Flat pose -> (0, -1) (never +1 face-down antipodal trap!).
                // - Upright / leaned-back viewing pose (gD >= 0.30, gZ <= 0.05) -> clamped z <= 0.
                // - Upside-down or forward-leaning (gZ > 0.05) -> anchor strictly upright (1, 0)!
                if (std::fabs(gD) < 0.30f) {
                    setPitchNeutral(0.0f, -1.0f);
                } else if (gD >= 0.30f && gZ <= 0.05f) {
                    setPitchNeutral(std::hypot(gR, gD), std::fmin(0.0f, gZ));
                } else {
                    setPitchNeutral(1.0f, 0.0f);
                }
                hasPitchNeutral = true;
            }
            deskPickupRecovering = false;
            deskPickupTimer = 0.0f;
            lastAccelDelta2 = 0.0f;
            ready = true;
            return false;
        }
        cooldown = std::fmax(0.0f, cooldown - dt);
        knockCooldown = std::fmax(0.0f, knockCooldown - dt);
        snowglobeCooldown = std::fmax(0.0f, snowglobeCooldown - dt);
        const float dx = x - gravityX;
        const float dy = y - gravityY;
        const float dz = z - gravityZ;
        const float d2 = dx * dx + dy * dy + dz * dz;
        lastAccelDelta2 = d2;
        const float baseWeight = std::fmin(1.0f, 4.0f * dt);
        // Attenuate gravity update during strong non-1g linear acceleration bursts (bumps/shakes)
        // while keeping full responsiveness during real 1g rotations.
        const float gravWeight = (std::fabs(norm - 1.0f) > 0.30f) ? (baseWeight * 0.30f) : baseWeight;
        gravityX += dx * gravWeight;
        gravityY += dy * gravWeight;
        gravityZ += dz * gravWeight;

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

        // 3. Pitch-only Handheld / Desk-Stand Auto-Leveling + Desk-Pickup Fast Recovery:
        //    - Lateral roll ALWAYS stays anchored to true gravity horizontal (rollOffset is never
        //      drifted sideways), so holding the device upright/level ALWAYS levels the water!
        //    - Pitch smoothly adapts to comfortable upright/stand/handheld viewing angles (0..~70 deg
        //      back) or flat face-up desk rest, and recovers quickly when picked up from flat to upright.
        if (allowAutoLevel && !faceDownLatched && invertTimer <= 0.02f) {
            const float gNorm = std::sqrt(gravityX * gravityX + gravityY * gravityY + gravityZ * gravityZ);
            if (gNorm >= 0.50f) {
                const float invG = 1.0f / gNorm;
                const float gR = ScreenAxes::project(axes.right, gravityX, gravityY) * invG;
                const float gD = ScreenAxes::project(axes.down, gravityX, gravityY) * invG;
                const float gZ = gravityZ * invG;
                const bool calmAccel = (d2 < 0.055f * 0.055f);
                const bool calmGyro = !gyroReady || (lastGyroRateDps < 18.0f);
                if (!deskPickupRecovering && neutralPlane < 0.42f && gD >= 0.48f && gZ <= 0.15f &&
                    std::fabs(gR) < 0.50f && (gD - neutralPlane) >= 0.18f) {
                    deskPickupRecovering = true;
                    deskPickupTimer = 0.0f;
                }
                if (deskPickupRecovering) {
                    deskPickupTimer += dt;
                    if (gD < 0.40f || gZ > 0.25f) {
                        deskPickupRecovering = false;
                        deskPickupTimer = 0.0f;
                    } else {
                        const float pMag = std::hypot(gR, gD);
                        const float tzRaw = std::fmin(0.0f, gZ);
                        const float pn = std::fmax(0.001f, std::hypot(pMag, tzRaw));
                        const float tPlane = pMag / pn;
                        const float tZ = tzRaw / pn;
                        const float w = std::fmin(1.0f, 4.2f * dt);
                        setPitchNeutral(neutralPlane + (tPlane - neutralPlane) * w,
                                        neutralZ + (tZ - neutralZ) * w);
                        // Exit once aligned within ~2.4 deg (strictly inside 3.15 deg deadzone -> exact 0.0f!)
                        // Never gate on d2 < 0.04^2 which deadlocked under +/-0.045g handheld tremor!
                        if ((neutralPlane * tPlane + neutralZ * tZ) >= 0.9991f || deskPickupTimer >= 1.5f) {
                            deskPickupRecovering = false;
                            deskPickupTimer = 0.0f;
                        }
                    }
                    holdStillTimer = 0.0f;
                } else if (calmAccel && calmGyro) {
                    holdStillTimer = std::fmin(10.0f, holdStillTimer + dt);
                    if (holdStillTimer > 4.2f) {
                        const bool validViewingPitch = (gD >= 0.30f && gZ <= 0.05f);
                        const bool flatFaceUpDesk = (gD < 0.30f && gZ <= -0.80f && std::fabs(gR) < 0.35f);
                        if (validViewingPitch || flatFaceUpDesk) {
                            float tPlane = 0.0f;
                            float tZ = -1.0f;
                            if (validViewingPitch) {
                                const float pMag = std::hypot(gR, gD);
                                const float tzRaw = std::fmin(0.0f, gZ);
                                const float pn = std::fmax(0.001f, std::hypot(pMag, tzRaw));
                                tPlane = pMag / pn;
                                tZ = tzRaw / pn;
                            }
                            const float driftW = std::fmin(1.0f, 0.55f * dt);
                            setPitchNeutral(neutralPlane + (tPlane - neutralPlane) * driftW,
                                            neutralZ + (tZ - neutralZ) * driftW);
                        }
                    }
                } else if (d2 >= 0.12f * 0.12f || !calmGyro) {
                    holdStillTimer = 0.0f;
                } else {
                    // Gently decay on minor handheld micro-tremor so natural hand jitter doesn't starve leveling.
                    holdStillTimer = std::fmax(0.0f, holdStillTimer - dt * 2.0f);
                }
            }
        } else {
            holdStillTimer = 0.0f;
            deskPickupRecovering = false;
            deskPickupTimer = 0.0f;
        }

        // 4. Three-tier physical tap/shake distinction:
        //    - Hard Shake (>= 0.32g): scares fish into grass/cave!
        //    - Double-Knock (two 0.135..0.315g taps within 0.11..0.65s): playful rally!
        //    - Gentle Single-Knock (one crisp 0.135..0.315g tap followed by calm >= 0.25s): summons curious fish gently!
        // A separate edge for the bubble cat. Require a return to calm between two impulses.
        if (d2 < 0.13f * 0.13f) repeatArmed = true;
        if (d2 >= 0.32f * 0.32f) {
            repeatShakeEdge = repeatArmed && cooldown > 0.f && cooldown <= 0.77f;
            repeatArmed = false;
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

    // v16.0 / B16 / B22 3-Axis Gyroscope (deg/s): confidence-managed zero-rate bias tracking
    // (Untrusted -> Provisional -> Trusted vs ColdSuspicious).
    // - Normal physical QMI8658C ZRO band (|raw| <= 5.2 dps): confirms into Trusted after 0.45s
    //   of stillness, then allows only slow slew-limited thermal drift within +-3.5 dps (B16 immune
    //   to sustained constant-rate rotation around gravity!).
    // - High-magnitude cold-boot steady band (5.2 < |raw| <= 35.0 dps): enters ColdSuspicious after
    //   1.50s (never permanently locked into Trusted!), compensating genuine outlier hardware ZRO
    //   (e.g. 25 dps) while safely revoking if the sensor later rests calmly closer to physical zero
    //   (e.g. cold-boot spinning at 15.5 dps for 3s then stopping to -2.5 dps!).
    // - Physical observability note (6-axis IMU without magnetometer): a sustained cold-boot spin
    //   along gravity whose sum |ZRO + omega| <= 5.2 dps cannot be mathematically separated from a
    //   stationary chip with that ZRO; manual recenter() / serial 'Z' provides explicit reset.
    void updateGyro(float gxDps, float gyDps, float gzDps, float dt) {
        if (!std::isfinite(gxDps) || !std::isfinite(gyDps) || !std::isfinite(gzDps) ||
            !std::isfinite(dt) || dt <= 0.0f) return;
        dt = std::fmin(dt, 0.1f);
        flickCooldown = std::fmax(0.0f, flickCooldown - dt);
        // Never lock gyro bias or drive water slosh before accel has acquired a valid ~1g frame!
        if (!ready) {
            gyroCalmTime = 0.0f;
            provisionalCalmTime = 0.0f;
            outlierZeroCalmTime = 0.0f;
            sloshFeedX = sloshFeedY = 0.0f;
            lastGyroRateDps = 0.0f;
            flickHold = 0.0f;
            flickDir = 0;
            return;
        }
        constexpr float MaxNormalZroDps = 5.2f;       // Typical QMI8658C ZRO band (0..+-4.5 dps + margin)
        constexpr float MaxPlausibleBiasDps = 35.0f;  // Upper bound for extreme hardware outlier ZRO
        constexpr float ThermalTrackBandDps = 3.5f;   // Slow thermal drift band once Trusted (freezes on >= +-5 dps spin!)
        constexpr float MaxTrustedSlewDpsPerSec = 0.45f;
        constexpr float ProvisionalConfirmSec = 0.45f;
        const bool plausibleNormal =
            std::fabs(gxDps) <= MaxNormalZroDps &&
            std::fabs(gyDps) <= MaxNormalZroDps &&
            std::fabs(gzDps) <= MaxNormalZroDps;
        const bool plausibleRawZero =
            std::fabs(gxDps) <= MaxPlausibleBiasDps &&
            std::fabs(gyDps) <= MaxPlausibleBiasDps &&
            std::fabs(gzDps) <= MaxPlausibleBiasDps;
        const bool accelCalm = (lastAccelDelta2 < 0.045f * 0.045f);
        if (!gyroReady) {
            prevGyroX = gxDps; prevGyroY = gyDps; prevGyroZ = gzDps;
            gyroCalmTime = 0.0f;
            provisionalCalmTime = 0.0f;
            outlierZeroCalmTime = 0.0f;
            if (plausibleNormal && accelCalm) {
                // Enter Provisional (NOT Trusted) on first low-magnitude sample so short startup
                // motion recovers rapidly instead of locking; high-magnitude (>5.2 dps) cold-boot
                // readings stay Untrusted until sustained stillness evidence accumulates.
                gyroBiasX = gxDps; gyroBiasY = gyDps; gyroBiasZ = gzDps;
                gyroBiasState = GyroBiasState::Provisional;
            } else if (gyroBiasState == GyroBiasState::Untrusted) {
                gyroBiasX = gyroBiasY = gyroBiasZ = 0.0f;
            }
            lastGyroRateDps = 0.0f;
            gyroReady = true;
            return;
        }
        const float dgx = std::fabs(gxDps - prevGyroX);
        const float dgy = std::fabs(gyDps - prevGyroY);
        const float dgz = std::fabs(gzDps - prevGyroZ);
        prevGyroX = gxDps; prevGyroY = gyDps; prevGyroZ = gzDps;
        const bool gyroSteady = plausibleRawZero && accelCalm && dgx < 2.2f && dgy < 2.2f && dgz < 2.2f;
        if (gyroSteady) {
            gyroCalmTime = std::fmin(10.0f, gyroCalmTime + dt);
        } else {
            gyroCalmTime = 0.0f;
        }

        const float errX = gxDps - gyroBiasX;
        const float errY = gyDps - gyroBiasY;
        const float errZ = gzDps - gyroBiasZ;
        const float maxErr = std::fmax(std::fabs(errX), std::fmax(std::fabs(errY), std::fabs(errZ)));

        switch (gyroBiasState) {
        case GyroBiasState::Untrusted:
            if (gyroSteady && plausibleNormal && gyroCalmTime >= 0.20f) {
                const float bw = std::fmin(1.0f, dt * 6.0f);
                gyroBiasX += errX * bw;
                gyroBiasY += errY * bw;
                gyroBiasZ += errZ * bw;
                if (maxErr < 2.5f) {
                    gyroBiasState = GyroBiasState::Provisional;
                    provisionalCalmTime = dt;
                }
            } else if (gyroSteady && !plausibleNormal && gyroCalmTime >= 1.50f) {
                // B22: High-magnitude cold-boot steady reading (5.2..35 dps) — could be a cold-boot
                // spin around gravity (e.g. 15.5 dps) OR an extreme outlier hardware ZRO (e.g. 25 dps).
                // Enter ColdSuspicious (revocable!) rather than permanently locking into Trusted.
                const float bw = std::fmin(1.0f, dt * 4.5f);
                gyroBiasX += errX * bw;
                gyroBiasY += errY * bw;
                gyroBiasZ += errZ * bw;
                if (maxErr < 0.25f) {
                    gyroBiasState = GyroBiasState::ColdSuspicious;
                    outlierZeroCalmTime = 0.0f;
                }
            }
            break;

        case GyroBiasState::Provisional:
            if (gyroSteady && plausibleNormal && maxErr < 2.5f) {
                const float bw = std::fmin(1.0f, dt * 3.5f);
                gyroBiasX += errX * bw;
                gyroBiasY += errY * bw;
                gyroBiasZ += errZ * bw;
                provisionalCalmTime = std::fmin(5.0f, provisionalCalmTime + dt);
                if (provisionalCalmTime >= ProvisionalConfirmSec && maxErr < 0.15f) {
                    gyroBiasState = GyroBiasState::Trusted;
                }
            } else if (gyroSteady && plausibleNormal && gyroCalmTime >= 0.25f) {
                // Initial provisional sample came from transient motion -> rapidly re-seed to true
                // low-magnitude stationary ZRO and re-confirm stillness before locking!
                const float bw = std::fmin(1.0f, dt * 6.0f);
                gyroBiasX += errX * bw;
                gyroBiasY += errY * bw;
                gyroBiasZ += errZ * bw;
                provisionalCalmTime = 0.0f;
            } else {
                provisionalCalmTime = 0.0f;
            }
            break;

        case GyroBiasState::Trusted:
            // Established low-magnitude stationary bias: allow ONLY slow, slew-limited thermal drift
            // tracking inside +-3.5 dps. Any sustained rotation (>= +-5 dps around gravity or Z-axis)
            // FREEZES gyroBias so stopping produces zero reverse ghost slosh (B16)!
            if (gyroSteady && maxErr < ThermalTrackBandDps) {
                const float bw = std::fmin(1.0f, dt * 0.30f);
                const float maxStep = MaxTrustedSlewDpsPerSec * dt;
                auto slew = [&](float &b, float e) {
                    const float step = std::fmax(-maxStep, std::fmin(maxStep, e * bw));
                    b = std::fmax(-MaxPlausibleBiasDps, std::fmin(MaxPlausibleBiasDps, b + step));
                };
                slew(gyroBiasX, errX);
                slew(gyroBiasY, errY);
                slew(gyroBiasZ, errZ);
            }
            break;

        case GyroBiasState::ColdSuspicious: {
            // B22: Revocable cold-boot candidate (5.2..35 dps). If raw later rests rock-steady inside
            // the normal QMI8658C ZRO band (|raw| <= 5.2 dps) for >= 0.70s — even when opposite-sign
            // spin + ZRO gave small |bias| - |raw| like (+10 - 4.5 = +5.5) -> -4.5 — revoke the
            // suspicious cold-boot bias and hand off to Provisional so it converges to Trusted ZRO!
            // Otherwise track only slow thermal drift around the outlier ZRO so real outlier hardware
            // (e.g. 25 dps) still reaches 0 dps without false revocation.
            if (gyroSteady && plausibleNormal) {
                outlierZeroCalmTime = std::fmin(5.0f, outlierZeroCalmTime + dt);
                if (outlierZeroCalmTime >= 0.70f) {
                    gyroBiasState = GyroBiasState::Provisional;
                    provisionalCalmTime = 0.0f;
                    outlierZeroCalmTime = 0.0f;
                    const float bw = std::fmin(1.0f, dt * 6.0f);
                    gyroBiasX += errX * bw;
                    gyroBiasY += errY * bw;
                    gyroBiasZ += errZ * bw;
                }
            } else if (gyroSteady && maxErr < ThermalTrackBandDps) {
                outlierZeroCalmTime = 0.0f;
                const float bw = std::fmin(1.0f, dt * 0.30f);
                const float maxStep = MaxTrustedSlewDpsPerSec * dt;
                auto slew = [&](float &b, float e) {
                    const float step = std::fmax(-maxStep, std::fmin(maxStep, e * bw));
                    b = std::fmax(-MaxPlausibleBiasDps, std::fmin(MaxPlausibleBiasDps, b + step));
                };
                slew(gyroBiasX, errX);
                slew(gyroBiasY, errY);
                slew(gyroBiasZ, errZ);
            } else {
                outlierZeroCalmTime = 0.0f;
            }
            break;
        }
        }
        gyroBiasX = std::fmax(-MaxPlausibleBiasDps, std::fmin(MaxPlausibleBiasDps, gyroBiasX));
        gyroBiasY = std::fmax(-MaxPlausibleBiasDps, std::fmin(MaxPlausibleBiasDps, gyroBiasY));
        gyroBiasZ = std::fmax(-MaxPlausibleBiasDps, std::fmin(MaxPlausibleBiasDps, gyroBiasZ));
        const float gx = gxDps - gyroBiasX;
        const float gy = gyDps - gyroBiasY;
        const float gz = gzDps - gyroBiasZ;
        lastGyroRateDps = std::sqrt(gx * gx + gy * gy + gz * gz);

        if (faceDownLatched) {
            sloshFeedX = sloshFeedY = 0.0f;
            flickHold = 0.0f;
            flickDir = 0;
            return;
        }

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
        if (flickCooldown <= 0.0f && cooldown <= 0.0f) {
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
    float gyroRateDps() const { return lastGyroRateDps; }
    bool gyroBiasTrusted() const {
        return gyroBiasState == GyroBiasState::Trusted;
    }
    GyroBiasState gyroBiasConfidence() const { return gyroBiasState; }
    bool gyroNeedsStationaryCalHint() const {
        return gyroBiasState == GyroBiasState::ColdSuspicious || gyroBiasState == GyroBiasState::Untrusted;
    }
    // Suppresses spurious knock/shake spikes on the first frame after an IMU outage recovery
    // without clearing established face-down sleep posture.
    void clearTransientGestureEdges() {
        repeatArmed = repeatShakeEdge = false;
        knockStage = 0;
        knockAge = 0.0f;
        knockQuiet = 0.0f;
        pendingDoubleKnock = false;
        pendingSingleKnock = false;
        pendingSnowglobe = false;
        flickHold = 0.0f;
        flickDir = 0;
        pendingWristFlick = 0;
        cooldown = std::fmax(cooldown, 0.35f);
    }

    float tiltX() const {
        if (!ready || faceDownLatched) return 0.0f;
        const float norm = std::sqrt(gravityX * gravityX + gravityY * gravityY + gravityZ * gravityZ);
        if (norm < 0.55f) return 0.0f;
        // Clamp divisor to >= 0.90g so brisk 180-deg flip LPF chord-collapse never amplifies
        // small in-deadzone lateral MEMS offsets into spurious sideways water pours!
        const float gR = ScreenAxes::project(axes.right, gravityX, gravityY) / std::fmax(norm, 0.90f);
        return current(gR - rollOffset);
    }

    float tiltY() const {
        if (!ready || faceDownLatched) return 0.0f;
        const float norm = std::sqrt(gravityX * gravityX + gravityY * gravityY + gravityZ * gravityZ);
        if (norm < 0.55f) return 0.0f;
        const float invN = 1.0f / std::fmax(norm, 0.90f);
        const float gR = ScreenAxes::project(axes.right, gravityX, gravityY) * invN;
        const float gD = ScreenAxes::project(axes.down, gravityX, gravityY) * invN;
        const float gZ = gravityZ * invN;

        if (neutralPlane >= 0.30f && gD < -0.15f) return 0.0f; // Upside-down snowglobe pose
        // Smooth C0-continuous blend from signed gD (flat desk, zero roll leak) to planeMag
        // (upright / stand viewing angles, zero roll leak) with zero jump across neutralPlane=0.30!
        const float planeMag = std::hypot(gR, gD);
        const float blend = std::fmax(0.0f, std::fmin(1.0f, (neutralPlane - 0.10f) / 0.35f));
        const float effPlane = gD + (planeMag - gD) * blend;
        return current(effPlane * neutralZ - gZ * neutralPlane);
    }

    bool setAxes(ScreenAxes value) {
        if (!value.valid()) return false;
        axes = value;
        rollOffset = 0.0f;
        return true;
    }

    // Explicit manual calibration zero (serial 'Z'): zeroes both roll and pitch at the next valid sample.
    void recenter() {
        repeatArmed = repeatShakeEdge = false;
        ready = false; cooldown = 0;
        captureRollOnReady = true;
        hasPitchNeutral = false;
        deskPickupRecovering = false;
        deskPickupTimer = 0.0f;
        rollOffset = 0.0f;
        neutralPlane = 1.0f; neutralZ = 0.0f;
        lastAccelDelta2 = 0.0f;
        knockStage = 0; knockAge = 0; knockQuiet = 0; knockCooldown = 0;
        invertTimer = 0; invertReturnWindow = 0; snowglobeArmed = false;
        faceDownTimer = 0; faceUpWakeTimer = 0; faceDownLatched = false;
        holdStillTimer = 0.0f;
        pendingDoubleKnock = false; pendingSingleKnock = false; pendingSnowglobe = false;
        gyroReady = false; gyroCalmTime = 0.0f;
        provisionalCalmTime = 0.0f; outlierZeroCalmTime = 0.0f;
        gyroBiasState = GyroBiasState::Untrusted;
        gyroBiasX = gyroBiasY = gyroBiasZ = 0.0f;
        sloshFeedX = sloshFeedY = 0.0f; lastGyroRateDps = 0.0f;
        flickHold = flickCooldown = 0.0f; flickDir = 0; pendingWristFlick = 0;
    }

    // Clean wake / mode-resume reset: keeps lateral roll strictly gravity-anchored (rollOffset = 0),
    // clears stale sleep/flip/blocking transients without locking mid-motion poses as neutral!
    void resetForWake(bool resetPitchToUpright = false) {
        repeatArmed = repeatShakeEdge = false;
        ready = false; cooldown = 0;
        captureRollOnReady = false;
        rollOffset = 0.0f;
        deskPickupRecovering = false;
        deskPickupTimer = 0.0f;
        if (resetPitchToUpright) {
            neutralPlane = 1.0f;
            neutralZ = 0.0f;
            hasPitchNeutral = true;
            seenFaceUp = false;
            faceUpSeenTime = 0.0f;
        } else {
            hasPitchNeutral = false;
        }
        lastAccelDelta2 = 0.0f;
        knockStage = 0; knockAge = 0; knockQuiet = 0; knockCooldown = 0;
        invertTimer = 0; invertReturnWindow = 0; snowglobeArmed = false;
        faceDownTimer = 0; faceUpWakeTimer = 0; faceDownLatched = false;
        holdStillTimer = 0.0f;
        pendingDoubleKnock = false; pendingSingleKnock = false; pendingSnowglobe = false;
        gyroReady = false; gyroCalmTime = 0.0f;
        provisionalCalmTime = 0.0f; outlierZeroCalmTime = 0.0f;
        gyroBiasState = GyroBiasState::Untrusted;
        gyroBiasX = gyroBiasY = gyroBiasZ = 0.0f;
        sloshFeedX = sloshFeedY = 0.0f; lastGyroRateDps = 0.0f;
        flickHold = flickCooldown = 0.0f; flickDir = 0; pendingWristFlick = 0;
    }

    void clearGyroSlosh() {
        sloshFeedX = sloshFeedY = 0.0f;
        lastGyroRateDps = 0.0f;
        flickHold = 0.0f;
        flickDir = 0;
        pendingWristFlick = 0;
    }

    int8_t captureDownhillAxis() const {
        return ready ? ScreenAxes::downhillAxis(gravityX, gravityY, gravityZ) : 0;
    }
private:
    ScreenAxes axes;

    static float current(float displacement) {
        constexpr float deadZone = .055f;
        return std::copysign(std::fmax(0.0f, std::fabs(displacement) - deadZone) * 1.9f,
                             displacement);
    }

    void setPitchNeutral(float plane, float z) {
        plane = std::fmax(0.0f, plane);
        z = std::fmin(0.0f, z);
        const float rn = std::hypot(plane, z);
        if (rn < 0.001f) {
            neutralPlane = 1.0f;
            neutralZ = 0.0f;
        } else {
            neutralPlane = plane / rn;
            neutralZ = z / rn;
        }
    }

    float rollOffset = 0.0f;
    float neutralPlane = 1.0f, neutralZ = 0.0f;
    bool captureRollOnReady = false;
    bool hasPitchNeutral = false;
    bool deskPickupRecovering = false;
    float deskPickupTimer = 0.0f;
    float holdStillTimer = 0.0f;
    float lastAccelDelta2 = 0.0f;
    bool ready = false;
    bool repeatArmed = false, repeatShakeEdge = false;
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
    // 3-Axis Gyroscope state (confidence-managed bias learning, liquid slosh feedforward, wrist-flick)
    bool gyroReady = false;
    GyroBiasState gyroBiasState = GyroBiasState::Untrusted;
    float gyroBiasX = 0.0f, gyroBiasY = 0.0f, gyroBiasZ = 0.0f;
    float prevGyroX = 0.0f, prevGyroY = 0.0f, prevGyroZ = 0.0f;
    float gyroCalmTime = 0.0f;
    float provisionalCalmTime = 0.0f;
    float outlierZeroCalmTime = 0.0f;
    float lastGyroRateDps = 0.0f;
    float sloshFeedX = 0.0f, sloshFeedY = 0.0f;
    float flickHold = 0.0f, flickCooldown = 0.0f;
    int8_t flickDir = 0, pendingWristFlick = 0;
};
}
