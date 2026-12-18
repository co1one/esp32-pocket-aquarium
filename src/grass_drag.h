#pragma once

#include "scene.h"
#include "touch_input.h"

namespace aquarium {
// Captures a grass-bed touch so it cannot also become a feed tap/long-press.
// Three empty touch samples debounce release, matching FishGuide behavior.
class GrassDragGesture {
public:
    bool sample(Scene &scene, const TouchPoint *point, bool enabled = true) {
        if (isCaptured) {
            if (point) {
                emptySamples = 0;
                if (isDragging) scene.dragGrassTo(point->x, point->y);
            } else if (++emptySamples >= 3) {
                if (isDragging) scene.endGrassDrag();
                isCaptured = isDragging = false;
                emptySamples = 0;
            }
            return true;
        }
        if (!enabled || !point) return false;
        const int patch = scene.grassAtTouch(point->x, point->y);
        if (patch < 0) return false;
        isCaptured = true;
        isDragging = scene.beginGrassDrag(patch, point->x, point->y);
        emptySamples = 0;
        return true;
    }

    bool dragging() const { return isDragging; }
    bool captured() const { return isCaptured; }

    void cancel(Scene &scene) {
        if (isDragging) scene.endGrassDrag();
        isCaptured = isDragging = false;
        emptySamples = 0;
    }

private:
    uint8_t emptySamples = 0;
    bool isCaptured = false;
    bool isDragging = false;
};
}
