#pragma once

#include "scene.h"
#include "time_utils.h"
#include "touch_input.h"
#include <cstdlib>

namespace aquarium {
// Left-edge vertical slide gesture (x <= 26, y >= 48) for smooth brightness adjustment.
// Yields cleanly to taps and horizontal drags so normal feeding and left grass dragging keep working.
class BrightnessSlideGesture {
public:
    bool sample(Scene &scene, const TouchPoint *point, bool enabled = true) {
        finishedFlag = false;
        if (sliding) {
            if (point) {
                emptySamples = 0;
                const int dy = lastY - point->y; // dragging UP increases brightness
                lastY = point->y;
                if (dy != 0) {
                    const float stepPerPx = scene.isQuiet() ? 0.22f : 0.54f;
                    scene.adjustBrightness(float(dy) * stepPerPx);
                }
            } else if (++emptySamples >= 3) {
                sliding = tracking = false;
                emptySamples = 0;
                finishedFlag = true;
            }
            return true;
        }
        if (!enabled) {
            tracking = false;
            return false;
        }
        if (!point) {
            if (tracking && ++emptySamples >= 3) {
                tracking = false;
                emptySamples = 0;
            }
            return false;
        }
        emptySamples = 0;
        if (!tracking) {
            if (point->x <= 26 && point->y >= 48 && point->y <= H - 10) {
                tracking = true;
                anchor = *point;
                lastY = point->y;
            }
            return false;
        }
        const int dx = std::abs(point->x - anchor.x);
        const int dy = std::abs(point->y - anchor.y);
        if (dx >= 10 && dx > dy) {
            // Horizontal drag: yield back to grass/water interaction.
            tracking = false;
            return false;
        }
        if (dy >= 7 && dy >= dx) {
            sliding = true;
            const float stepPerPx = scene.isQuiet() ? 0.22f : 0.54f;
            scene.adjustBrightness(float(anchor.y - point->y) * stepPerPx);
            lastY = point->y;
            return true;
        }
        return false;
    }

    bool active() const { return sliding; }
    bool justFinished() const { return finishedFlag; }
    void cancel() { tracking = sliding = finishedFlag = false; emptySamples = 0; }

private:
    bool tracking = false;
    bool sliding = false;
    bool finishedFlag = false;
    uint8_t emptySamples = 0;
    TouchPoint anchor{};
    int lastY = 0;
};

// Captures movable seabed props & shelter touches (clam, anemone, crab, charm, grass, cave, waterweed)
// so dragging lifts them smoothly and drops them gently back to the sand, while quick taps & clam long-press
// still fire their playful interactions! Garden eels are intentionally NOT captured (they burrow & relocate!).
class AquariumDragGesture {
public:
    enum class Target : uint8_t { None, Grass, Cave, WaterPlant, Clam, Anemone, Crab, Charm, Chest, AirStone, Snail };

    bool sample(Scene &scene, const TouchPoint *point, bool enabled = true) {
        return sampleImpl(scene, point, enabled, false, 0u);
    }
    bool sample(Scene &scene, const TouchPoint *point, bool enabled, uint32_t nowMs) {
        return sampleImpl(scene, point, enabled, true, nowMs);
    }

private:
    bool sampleImpl(Scene &scene, const TouchPoint *point, bool enabled, bool hasNowMs, uint32_t nowMs) {
        tappedTarget = Target::None;
        clamLongPressed = false;
        caveLongPressed = false;
        crabLongPressed = false;
        if (target != Target::None) {
            if (point) {
                emptySamples = 0;
                const bool dragThreshold = std::abs(point->x - anchor.x) >= 6 || std::abs(point->y - anchor.y) >= 6;
                if (!isDragging && target == Target::Clam && !clamLongSent && !dragThreshold &&
                    hasNowMs && hasStartMs && elapsedMs(nowMs, startedMs, 430u)) {
                    clamLongSent = true;
                    clamLongPressed = true;
                    return true;
                }
                if (!isDragging && target == Target::Cave && !caveLongSent && !dragThreshold &&
                    hasNowMs && hasStartMs && elapsedMs(nowMs, startedMs, 520u)) {
                    caveLongSent = true;
                    caveLongPressed = true;
                    return true;
                }
                if (!isDragging && target == Target::Crab && !crabLongSent && !dragThreshold &&
                    hasNowMs && hasStartMs && elapsedMs(nowMs, startedMs, 460u)) {
                    crabLongSent = true;
                    crabLongPressed = true;
                    return true;
                }
                if (!isDragging && !clamLongSent && !caveLongSent && !crabLongSent && dragThreshold) {
                    if (target == Target::Cave) isDragging = scene.beginCaveDrag(anchor.x, anchor.y);
                    else if (target == Target::Grass) isDragging = scene.beginGrassDrag(pendingIdx, anchor.x, anchor.y);
                    else if (target == Target::WaterPlant) isDragging = scene.beginWaterPlantDrag(pendingIdx, anchor.x, anchor.y);
                    else if (target == Target::Clam) isDragging = scene.beginClamDrag(anchor.x, anchor.y);
                    else if (target == Target::Anemone) isDragging = scene.beginAnemoneDrag(anchor.x, anchor.y);
                    else if (target == Target::Crab) isDragging = scene.beginCrabDrag(anchor.x, anchor.y);
                    else if (target == Target::Charm) isDragging = scene.beginCharmDrag(anchor.x, anchor.y);
                    else if (target == Target::Chest) isDragging = scene.beginChestDrag(anchor.x, anchor.y);
                    else if (target == Target::AirStone) isDragging = scene.beginAirStoneDrag(anchor.x, anchor.y);
                    else if (target == Target::Snail) isDragging = scene.beginSnailDrag(anchor.x, anchor.y);
                }
                if (isDragging) {
                    if (target == Target::Cave) scene.dragCaveTo(point->x, point->y);
                    else if (target == Target::WaterPlant) scene.dragWaterPlantTo(point->x, point->y);
                    else if (target == Target::Grass) scene.dragGrassTo(point->x, point->y);
                    else if (target == Target::Clam) scene.dragClamTo(point->x, point->y);
                    else if (target == Target::Anemone) scene.dragAnemoneTo(point->x, point->y);
                    else if (target == Target::Crab) scene.dragCrabTo(point->x, point->y);
                    else if (target == Target::Charm) scene.dragCharmTo(point->x, point->y);
                    else if (target == Target::Chest) scene.dragChestTo(point->x, point->y);
                    else if (target == Target::AirStone) scene.dragAirStoneTo(point->x, point->y);
                    else if (target == Target::Snail) scene.dragSnailTo(point->x, point->y);
                }
            } else if (++emptySamples >= 3) {
                if (!isDragging && !clamLongSent && !caveLongSent && !crabLongSent &&
                    target != Target::None) {
                    tappedTarget = target;
                    tapPoint = anchor;
                }
                release(scene);
                emptySamples = 0;
            }
            return true;
        }
        if (!enabled || !point || scene.hideSeekActive() || scene.isNightlightMode()) return false;
        // Foreground-to-background capture priority:
        // Crab -> Pearl Clam -> Seabed Charm -> Sea Anemone -> Shelter Grass -> Cave -> Ribbon Waterweed.
        const auto captureTapOrDrag = [&](Target t) {
            target = t;
            isDragging = false;
            clamLongSent = false;
            caveLongSent = false;
            crabLongSent = false;
            anchor = *point;
            startedMs = nowMs;
            hasStartMs = hasNowMs;
            emptySamples = 0;
            return true;
        };
        // v17.0 Foreground fish & 3★ companion babies swimming in front of seabed props always get tap priority!
        if (scene.foregroundFishAtTouch(point->x, point->y)) return false;
        if (scene.snailAtTouch(point->x, point->y)) return captureTapOrDrag(Target::Snail);
        if (scene.crabAtTouch(point->x, point->y)) return captureTapOrDrag(Target::Crab);
        if (scene.chestAtTouch(point->x, point->y)) return captureTapOrDrag(Target::Chest);
        if (scene.airStoneAtTouch(point->x, point->y)) return captureTapOrDrag(Target::AirStone);
        if (scene.clamAtTouch(point->x, point->y)) return captureTapOrDrag(Target::Clam);
        if (scene.charmAtTouch(point->x, point->y)) return captureTapOrDrag(Target::Charm);
        if (scene.anemoneAtTouch(point->x, point->y)) return captureTapOrDrag(Target::Anemone);
        // Garden eels sit in front of shelter grass/cave and are NEVER draggable — let taps poke them to burrow!
        if (scene.gardenEelAtTouch(point->x, point->y)) return false;
        // Blooming flowers & pearlescent egg clutches on grass yield cleanly to interactive taps!
        if (scene.bloomOrEggAtTouch(point->x, point->y)) return false;
        const int patch = scene.grassAtTouch(point->x, point->y);
        if (patch >= 0) {
            pendingIdx = static_cast<int8_t>(patch);
            return captureTapOrDrag(Target::Grass);
        }
        if (scene.caveAtTouch(point->x, point->y)) return captureTapOrDrag(Target::Cave);
        const int plant = scene.waterPlantAtTouch(point->x, point->y);
        if (plant < 0) return false;
        pendingIdx = static_cast<int8_t>(plant);
        return captureTapOrDrag(Target::WaterPlant);
    }

public:

    bool dragging() const { return isDragging; }
    bool captured() const { return target != Target::None; }
    bool consumeCaveTap(TouchPoint &out) {
        if (tappedTarget != Target::Cave) return false;
        tappedTarget = Target::None;
        out = tapPoint;
        return true;
    }
    bool consumePropTap(Target &which, TouchPoint &out) {
        if (tappedTarget == Target::None) return false;
        which = tappedTarget;
        out = tapPoint;
        tappedTarget = Target::None;
        return true;
    }
    bool consumeClamLongPress() {
        if (!clamLongPressed) return false;
        clamLongPressed = false;
        return true;
    }
    bool consumeCaveLongPress() {
        if (!caveLongPressed) return false;
        caveLongPressed = false;
        return true;
    }
    bool consumeCrabLongPress() {
        if (!crabLongPressed) return false;
        crabLongPressed = false;
        return true;
    }

    void cancel(Scene &scene) {
        release(scene);
        tappedTarget = Target::None;
        clamLongPressed = clamLongSent = false;
        caveLongPressed = caveLongSent = false;
        crabLongPressed = crabLongSent = false;
        emptySamples = 0;
    }

private:
    void release(Scene &scene) {
        if (isDragging) {
            if (target == Target::Cave) scene.endCaveDrag();
            else if (target == Target::WaterPlant) scene.endWaterPlantDrag();
            else if (target == Target::Grass) scene.endGrassDrag();
            else if (target == Target::Clam) scene.endClamDrag();
            else if (target == Target::Anemone) scene.endAnemoneDrag();
            else if (target == Target::Crab) scene.endCrabDrag();
            else if (target == Target::Charm) scene.endCharmDrag();
            else if (target == Target::Chest) scene.endChestDrag();
            else if (target == Target::AirStone) scene.endAirStoneDrag();
            else if (target == Target::Snail) scene.endSnailDrag();
        }
        target = Target::None;
        isDragging = false;
        clamLongSent = false;
        caveLongSent = false;
        crabLongSent = false;
        hasStartMs = false;
    }
    uint8_t emptySamples = 0;
    Target target = Target::None;
    int8_t pendingIdx = -1;
    bool isDragging = false;
    bool clamLongSent = false;
    bool clamLongPressed = false;
    bool caveLongSent = false;
    bool caveLongPressed = false;
    bool crabLongSent = false;
    bool crabLongPressed = false;
    bool hasStartMs = false;
    uint32_t startedMs = 0;
    TouchPoint anchor{};
    TouchPoint tapPoint{};
    Target tappedTarget = Target::None;
};
}
