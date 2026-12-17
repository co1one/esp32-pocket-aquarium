#pragma once
#include "scene.h"

namespace aquarium {
struct TouchPoint { int x; int y; };

inline bool landscapeTouch(unsigned rawX, unsigned rawY, TouchPoint &point) {
    if (rawX >= H || rawY >= W) return false;
    // Portrait coordinates rotated into the landscape display. Verify on glass.
    point = {static_cast<int>(rawY), H - 1 - static_cast<int>(rawX)};
    return true;
}

class TapInput {
public:
    bool update(bool pressed) {
        if (pressed) {
            emptySamples = 0;
            if (held) return false;
            held = true;
            return true;
        }
        if (held && ++emptySamples >= 3) held = false;
        return false;
    }

private:
    bool held = false;
    unsigned emptySamples = 0;
};
}
