#pragma once

#include "scene.h"
#include "touch_input.h"
#include <cstdlib>

namespace aquarium {
// Captures movable shelter/grass touches so they cannot become feed gestures.
// Three empty touch samples debounce release, matching FishGuide behavior.
class AquariumDragGesture {
public:
    bool sample(Scene &scene, const TouchPoint *point, bool enabled = true) {
        if (isCaptured) {
            if (point) {
                emptySamples = 0;
                if (isCave && !isDragging &&
                    (std::abs(point->x - anchor.x) >= 6 || std::abs(point->y - anchor.y) >= 6)) {
                    isDragging = scene.beginCaveDrag(anchor.x, anchor.y);
                }
                if (isDragging) {
                    if (isCave) scene.dragCaveTo(point->x, point->y);
                    else if (isWaterPlant) scene.dragWaterPlantTo(point->x, point->y);
                    else scene.dragGrassTo(point->x, point->y);
                }
            } else if (++emptySamples >= 3) {
                release(scene);
                emptySamples = 0;
            }
            return true;
        }
        if (!enabled || !point) return false;
        // Foreground shelter clumps are painted over the cave, so they win
        // hit testing wherever the two touch regions overlap.
        const int patch = scene.grassAtTouch(point->x, point->y);
        if (patch >= 0) {
            isCaptured = true;
            isCave = false;
            isWaterPlant = false;
            isDragging = scene.beginGrassDrag(patch, point->x, point->y);
            emptySamples = 0;
            return true;
        }
        if (scene.caveAtTouch(point->x, point->y)) {
            isCaptured = true;
            isCave = true;
            isWaterPlant = false;
            isDragging = false;
            anchor = *point;
            emptySamples = 0;
            return true;
        }
        const int plant = scene.waterPlantAtTouch(point->x, point->y);
        if (plant < 0) return false;
        isCaptured = true;
        isWaterPlant = true;
        isCave = false;
        waterPlantIndex = plant;
        isDragging = scene.beginWaterPlantDrag(plant, point->x, point->y);
        emptySamples = 0;
        return true;
    }

    bool dragging() const { return isDragging; }
    bool captured() const { return isCaptured; }

    void cancel(Scene &scene) {
        release(scene);
        emptySamples = 0;
    }

private:
    void release(Scene &scene) {
        if (isDragging) {
            if (isCave) scene.endCaveDrag();
            else if (isWaterPlant) scene.endWaterPlantDrag();
            else scene.endGrassDrag();
        }
        isCaptured = isDragging = isCave = isWaterPlant = false;
        waterPlantIndex = -1;
    }
    uint8_t emptySamples = 0;
    bool isCaptured = false;
    bool isDragging = false;
    bool isCave = false;
    bool isWaterPlant = false;
    int waterPlantIndex = -1;
    TouchPoint anchor{};
};
}
