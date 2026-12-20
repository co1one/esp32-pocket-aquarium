#pragma once
#include "scene.h"

namespace aquarium {
constexpr int LegacyFishCount = 6;
using ProgressRecord = uint8_t[N + 1];
using LegacyProgressRecord = uint8_t[LegacyFishCount + 1];
using LegacyCollectionRecord = uint8_t[3 + LegacySpeciesCount + N];   // v1 (16 species, 27 bytes)
using LegacyCollectionRecordV2 = uint8_t[4 + LegacySpeciesCount + N]; // v2 (16 species, 28 bytes)
using CollectionRecord = uint8_t[4 + TotalSpeciesCount + N];          // v3 (22 species, 34 bytes)
using LegacyWonderRecord = uint8_t[3 + LegacyWonderKindCount];        // v1 (7 wonders, 10 bytes)
using LegacyWonderRecordV2 = uint8_t[3 + LegacyWonderKindCountV2];    // v2 (8 wonders, 11 bytes)
using WonderRecord = uint8_t[3 + WonderKindCount];                    // v3 (9 wonders incl. Lanternfish, 12 bytes)
using StatsRecord = uint8_t[23];  // v1: companionDays + lastDateCode + lifetime counters
using LayoutRecord = uint8_t[17]; // v1: 8 draggable scenery X positions (int16_t LE)

inline void encodeLayout(const Scene &scene, LayoutRecord &r) {
    const auto put16 = [](uint8_t *dst, int16_t v) {
        const uint16_t u = static_cast<uint16_t>(v);
        dst[0] = u & 0xff;
        dst[1] = (u >> 8) & 0xff;
    };
    r[0] = 1;
    put16(r + 1,  static_cast<int16_t>(scene.cavePositionX()));
    put16(r + 3,  static_cast<int16_t>(scene.grassPositionX(0)));
    put16(r + 5,  static_cast<int16_t>(scene.grassPositionX(1)));
    put16(r + 7,  static_cast<int16_t>(scene.waterPlantPositionX(0)));
    put16(r + 9,  static_cast<int16_t>(scene.waterPlantPositionX(1)));
    put16(r + 11, static_cast<int16_t>(scene.clamPositionX() + 0.5f));
    put16(r + 13, static_cast<int16_t>(scene.anemonePositionX() + 0.5f));
    put16(r + 15, static_cast<int16_t>(scene.charmPositionX() + 0.5f));
}

inline bool restoreLayout(Scene &scene, const LayoutRecord &r) {
    if (r[0] != 1) return false;
    const auto get16 = [](const uint8_t *src) -> int16_t {
        return static_cast<int16_t>(uint16_t(src[0]) | (uint16_t(src[1]) << 8));
    };
    const int cx = get16(r + 1);
    const int g0 = get16(r + 3), g1 = get16(r + 5);
    const int wp0 = get16(r + 7), wp1 = get16(r + 9);
    const int cl = get16(r + 11), an = get16(r + 13), ch = get16(r + 15);
    if (cx < 20 || cx > W - 20 || g0 < 15 || g0 > W - 15 || g1 < 15 || g1 > W - 15 ||
        wp0 < 15 || wp0 > W - 15 || wp1 < 15 || wp1 > W - 15 ||
        cl < 15 || cl > W - 15 || an < 15 || an > W - 15 || ch < 15 || ch > W - 15) {
        return false;
    }
    scene.applySceneryLayout(cx, g0, g1, wp0, wp1, float(cl), float(an), float(ch));
    scene.layoutDirty = false;
    return true;
}

inline void encodeStats(const Scene &scene, StatsRecord &r) {
    const auto put16 = [](uint8_t *dst, uint16_t v) { dst[0] = v & 0xff; dst[1] = (v >> 8) & 0xff; };
    const auto put32 = [](uint8_t *dst, uint32_t v) {
        dst[0] = v & 0xff; dst[1] = (v >> 8) & 0xff; dst[2] = (v >> 16) & 0xff; dst[3] = (v >> 24) & 0xff;
    };
    r[0] = 1;
    put16(r + 1, scene.companionDays > 0 ? scene.companionDays : 1);
    put32(r + 3, scene.lastDateCode);
    put32(r + 7, scene.meals);
    put32(r + 11, scene.focusSessions);
    put32(r + 15, scene.mistCleans);
    put32(r + 19, scene.photoCalls);
}

inline bool restoreStats(Scene &scene, const StatsRecord &r) {
    if (r[0] != 1) return false;
    const auto get16 = [](const uint8_t *src) -> uint16_t { return uint16_t(src[0]) | (uint16_t(src[1]) << 8); };
    const auto get32 = [](const uint8_t *src) -> uint32_t {
        return uint32_t(src[0]) | (uint32_t(src[1]) << 8) | (uint32_t(src[2]) << 16) | (uint32_t(src[3]) << 24);
    };
    const uint16_t days = get16(r + 1);
    if (days == 0 || days > 36500) return false;
    scene.companionDays = days;
    scene.lastDateCode = get32(r + 3);
    scene.meals = get32(r + 7);
    scene.focusSessions = get32(r + 11);
    scene.mistCleans = get32(r + 15);
    scene.photoCalls = get32(r + 19);
    scene.statsDirty = false;
    return true;
}

inline void encodeWonders(const Scene &scene, WonderRecord &record) {
    record[0] = 3;
    record[1] = scene.unlockedCharms & ((1u << SeabedCharmCount) - 1u);
    record[2] = scene.equippedCharm <= SeabedCharmCount ? scene.equippedCharm : 0;
    for (int i = 0; i < WonderKindCount; ++i) {
        record[3 + i] = scene.wonderCounts[i] > 99 ? 99 : scene.wonderCounts[i];
    }
}

inline bool restoreWonders(Scene &scene, const WonderRecord &record) {
    if (record[0] != 3) return false;
    const uint8_t maxMask = (1u << SeabedCharmCount) - 1u;
    if (record[1] > maxMask || record[2] > SeabedCharmCount) return false;
    if (record[2] > 0 && !(record[1] & (1u << (record[2] - 1)))) return false;
    for (int i = 0; i < WonderKindCount; ++i) {
        if (record[3 + i] > 99) return false;
    }
    scene.unlockedCharms = record[1];
    scene.equippedCharm = record[2];
    for (int i = 0; i < WonderKindCount; ++i) scene.wonderCounts[i] = record[3 + i];
    scene.wonderDirty = false;
    return true;
}

inline bool restoreWonders(Scene &scene, const LegacyWonderRecordV2 &record) {
    if (record[0] != 2) return false;
    WonderRecord upgraded{};
    upgraded[0] = 3;
    upgraded[1] = record[1];
    upgraded[2] = record[2];
    for (int i = 0; i < LegacyWonderKindCountV2; ++i) upgraded[3 + i] = record[3 + i];
    return restoreWonders(scene, upgraded);
}

inline bool restoreWonders(Scene &scene, const LegacyWonderRecord &record) {
    if (record[0] != 1) return false;
    WonderRecord upgraded{};
    upgraded[0] = 3;
    upgraded[1] = record[1];
    upgraded[2] = record[2];
    for (int i = 0; i < LegacyWonderKindCount; ++i) upgraded[3 + i] = record[3 + i];
    return restoreWonders(scene, upgraded);
}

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

inline void encodeCollection(const Scene &scene, CollectionRecord &record) {
    record[0] = 3;
    record[1] = scene.unlockedHidden;
    record[2] = scene.customRoster ? 1 : 0;
    record[3] = scene.activeFishCount;
    for (int i = 0; i < TotalSpeciesCount; ++i) {
        record[4 + i] = scene.affection[i] > 100 ? 100 : scene.affection[i];
    }
    for (int i = 0; i < N; ++i) {
        record[4 + TotalSpeciesCount + i] = scene.fish[i].species;
    }
}

inline bool restoreCollection(Scene &scene, const CollectionRecord &record) {
    if (record[0] != 3) return false;
    const uint8_t maxMask = (1u << HiddenSpeciesCount) - 1u;
    const uint8_t count = record[3];
    if (record[1] > maxMask || record[2] > 1 || count < MinFishCount || count > N) return false;
    for (int i = 0; i < TotalSpeciesCount; ++i) {
        if (record[4 + i] > 100) return false;
    }
    if (record[2]) {
        bool seen[TotalSpeciesCount]{};
        for (int i = 0; i < count; ++i) {
            const uint8_t sp = record[4 + TotalSpeciesCount + i];
            if (sp >= TotalSpeciesCount || seen[sp]) return false;
            const int hSlot = hiddenSlotForSpecies(sp);
            if (hSlot >= 0 && !(record[1] & (1u << hSlot))) return false;
            seen[sp] = true;
        }
    }
    scene.unlockedHidden = record[1];
    for (int i = 0; i < TotalSpeciesCount; ++i) scene.affection[i] = record[4 + i];
    scene.customRoster = record[2] != 0;
    if (scene.customRoster) {
        scene.activeFishCount = count;
        for (int i = 0; i < count; ++i) {
            scene.fish[i].species = record[4 + TotalSpeciesCount + i];
        }
    }
    scene.collectionDirty = false;
    return true;
}

inline bool restoreCollection(Scene &scene, const LegacyCollectionRecordV2 &record) {
    if (record[0] != 2) return false;
    CollectionRecord upgraded{};
    upgraded[0] = 3;
    upgraded[1] = record[1];
    upgraded[2] = record[2];
    upgraded[3] = record[3];
    for (int i = 0; i < LegacySpeciesCount; ++i) upgraded[4 + i] = record[4 + i];
    for (int i = 0; i < N; ++i) upgraded[4 + TotalSpeciesCount + i] = record[4 + LegacySpeciesCount + i];
    return restoreCollection(scene, upgraded);
}

inline bool restoreCollection(Scene &scene, const LegacyCollectionRecord &record) {
    if (record[0] != 1) return false;
    CollectionRecord upgraded{};
    upgraded[0] = 3;
    upgraded[1] = record[1];
    upgraded[2] = record[2];
    upgraded[3] = N;
    for (int i = 0; i < LegacySpeciesCount; ++i) upgraded[4 + i] = record[3 + i];
    for (int i = 0; i < N; ++i) upgraded[4 + TotalSpeciesCount + i] = record[3 + LegacySpeciesCount + i];
    return restoreCollection(scene, upgraded);
}
}
