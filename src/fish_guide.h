#pragma once
#include <cstdlib>
#include "touch_input.h"

namespace aquarium {
class FishGuide {
public:
    bool opened() const { return open; }
    unsigned page() const { return selected; }
    void close() { open = false; }
    void next(int direction) {
        const int candidate = static_cast<int>(selected) + direction;
        if (candidate >= 0 && candidate < SpeciesCount) selected = candidate;
    }

    // Return true only on the initial press in the aquarium's water area.
    // Empty touch samples are debounced; null on a controller error is not a release.
    bool sample(const TouchPoint *point) {
        if (!point) {
            if (held && ++emptySamples == 3) {
                held = false;
                if (startedInGuide) finish();
            }
            return false;
        }
        emptySamples = 0;
        if (held) {
            end = *point;
            return false;
        }
        held = true;
        start = end = *point;
        startedInGuide = open;
        if (open) return false;
        if (point->x >= W - 49 && point->y < 47) {
            open = true;
            return false;
        }
        return true;
    }

private:
    TouchPoint start{}, end{};
    unsigned selected = 0;
    unsigned emptySamples = 0;
    bool open = false, held = false, startedInGuide = false;

    void finish() {
        if (!open) return;
        const int dx = end.x - start.x;
        const int dy = end.y - start.y;
        if (std::abs(dx) >= 28 && std::abs(dx) > std::abs(dy)) {
            next(dx < 0 ? 1 : -1);
        } else if (std::abs(dx) < 15 && std::abs(dy) < 15) {
            if (start.x < 54 && start.y < 49) close();
            else if (start.y >= H - 37 && start.x < 58) next(-1);
            else if (start.y >= H - 37 && start.x >= W - 58) next(1);
        }
    }
};

void drawGuideButton(uint16_t *pixels);
void drawFishGuide(uint16_t *pixels, unsigned page, float time);
}
