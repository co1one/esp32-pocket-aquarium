#pragma once
#include "scene.h"

namespace aquarium {
constexpr int LegacyFishCount = 6;
using ProgressRecord = uint8_t[N + 1];
using LegacyProgressRecord = uint8_t[LegacyFishCount + 1];

inline void encodeProgress(const Scene &scene, ProgressRecord &record) {
    record[0] = 2;
    for (int i = 0; i < N; ++i) {
        record[i + 1] = static_cast<uint8_t>(scene.fish[i].hunger * 100 + 0.5f);
    }
}

template <unsigned Size>
inline bool restoreProgress(Scene &scene, const uint8_t (&record)[Size]) {
    static_assert(Size == N + 1 || Size == LegacyFishCount + 1);
    if (record[0] != (Size == N + 1 ? 2 : 1)) return false;
    for (unsigned i = 1; i < Size; ++i) {
        if (record[i] > 100) return false;
    }
    for (unsigned i = 1; i < Size; ++i) {
        scene.fish[i - 1].hunger = record[i] / 100.0f;
    }
    return true;
}
}
