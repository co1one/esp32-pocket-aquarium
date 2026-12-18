#pragma once
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include "touch_input.h"

namespace aquarium {
class FishGuide {
public:
    bool opened() const { return open; }
    unsigned page() const { return selected; }
    float position() const { return visual; }
    void close() { open = false; visual = selected; }
    void cancel() { held = dragging = waterPress = false; }
    void step(float dt) {
        if (!open || dragging || dt <= 0) return;
        visual += (selected - visual) * std::min(1.0f, dt * 13);
        if (std::fabs(selected - visual) < .003f) visual = selected;
    }
    void next(int direction) {
        const int candidate = static_cast<int>(selected) + direction;
        if (candidate >= 0 && candidate < SpeciesCount) selected = candidate;
    }

    enum class Feeding { None, Single, Pinch };
    TouchPoint feedingPoint() const { return start; }

    // Valid null reports debounce release. Callers skip failed I2C reads.
    Feeding sample(const TouchPoint *point, uint32_t nowMs) {
        if (!point) {
            if (!held || ++emptySamples != 3) return Feeding::None;
            held = false;
            dragging = false;
            if (startedInGuide) finish();
            if (waterPress && !moved && !pinchSent) return Feeding::Single;
            return Feeding::None;
        }
        emptySamples = 0;
        if (held) {
            end = *point;
            const int dx = end.x - start.x, dy = end.y - start.y;
            moved |= std::abs(dx) >= 10 || std::abs(dy) >= 10;
            if (startedInGuide && open &&
                (dragging || (std::abs(dx) >= 6 && std::abs(dx) > std::abs(dy)))) {
                dragging = true;
                visual = std::clamp(dragFrom - float(dx) / W, 0.0f, float(SpeciesCount - 1));
            }
            if (waterPress && !moved && !pinchSent && nowMs - startedMs >= 525) {
                pinchSent = true;
                return Feeding::Pinch;
            }
            return Feeding::None;
        }
        held = true;
        start = end = *point;
        startedInGuide = open;
        const bool book = point->x >= W - 49 && point->y < 47;
        waterPress = !open && !book;
        if (book) open = true;
        startedMs = nowMs;
        moved = pinchSent = false;
        dragFrom = visual;
        return Feeding::None;
    }

private:
    TouchPoint start{}, end{};
    unsigned selected = 0;
    unsigned emptySamples = 0;
    uint32_t startedMs = 0;
    bool waterPress = false, pinchSent = false;
    float visual = 0, dragFrom = 0;
    bool dragging = false, moved = false;
    bool open = false, held = false, startedInGuide = false;

    void finish() {
        if (!open) return;
        const int dx = end.x - start.x;
        const int dy = end.y - start.y;
        if (std::abs(dx) >= 23 && std::abs(dx) > std::abs(dy)) {
            next(dx < 0 ? 1 : -1);
        } else if (!moved && std::abs(dx) < 10 && std::abs(dy) < 10) {
            if (start.x < 54 && start.y < 49) close();
            else if (start.y >= H - 37 && start.x < 58) next(-1);
            else if (start.y >= H - 37 && start.x >= W - 58) next(1);
        }
    }
};

void drawGuideButton(uint16_t *pixels);
void drawFishGuide(uint16_t *pixels, unsigned page, float time, float position = -1);
}
