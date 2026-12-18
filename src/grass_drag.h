#pragma once

#include "scene.h"
#include "touch_input.h"
#include <cstdlib>

namespace aquarium {
// Captures movable shelter/grass touches so they cannot become feed gestures.
// Three empty touch samples debounce release, matching FishGuide behavior.
class ShelterDragGesture {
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
                    else scene.dragGrassTo(point->x, point->y);
                }
            } else if (++emptySamples >= 3) {
                release(scene);
                emptySamples = 0;
            }
            return true;
        }
        if (!enabled || !point) return false;
        if (scene.caveAtTouch(point->x, point->y)) {
            isCaptured = true;
            isCave = true;
            isDragging = false;
            anchor = *point;
            emptySamples = 0;
            return true;
        }
        const int patch = scene.grassAtTouch(point->x, point->y);
        if (patch < 0) return false;
        isCaptured = true;
        isCave = false;
        isDragging = scene.beginGrassDrag(patch, point->x, point->y);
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
            else scene.endGrassDrag();
        }
        isCaptured = isDragging = isCave = false;
    }
    uint8_t emptySamples = 0;
    bool isCaptured = false;
    bool isDragging = false;
    bool isCave = false;
    TouchPoint anchor{};
};
}
