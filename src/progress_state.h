#pragma once
#include "scene.h"

namespace aquarium {
// Each hunger value is stored in 0.01 increments. The version byte makes
// incompatible records distinguishable from valid progress on future firmware.
using ProgressRecord = uint8_t[N + 1];

inline void encodeProgress(const Scene &scene, ProgressRecord &record) {
    record[0] = 1;
    for (int i = 0; i < N; ++i) {
        record[i + 1] = static_cast<uint8_t>(scene.fish[i].hunger * 100 + 0.5f);
    }
}

inline bool restoreProgress(Scene &scene, const ProgressRecord &record) {
    if (record[0] != 1) return false;
    for (int i = 1; i <= N; ++i) {
        if (record[i] > 100) return false;
    }
    for (int i = 0; i < N; ++i) {
        scene.fish[i].hunger = record[i + 1] / 100.0f;
    }
    return true;
}
}
