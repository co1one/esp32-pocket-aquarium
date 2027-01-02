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
using EcoRecord = uint8_t[12];    // v1: plant growth/bloom + egg clutch progress + hatched/bloom totals
using GrowthRecord = uint8_t[2 + TotalSpeciesCount * 2]; // v1: version + checksum + per-species growth[22] + plump[22]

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

inline bool isValidLayout(const LayoutRecord &r) {
    if (r[0] != 1) return false;
    const auto get16 = [](const uint8_t *src) -> int16_t {
        return static_cast<int16_t>(uint16_t(src[0]) | (uint16_t(src[1]) << 8));
    };
    const int cx = get16(r + 1);
    const int g0 = get16(r + 3), g1 = get16(r + 5);
    const int wp0 = get16(r + 7), wp1 = get16(r + 9);
    const int cl = get16(r + 11), an = get16(r + 13), ch = get16(r + 15);
    return !(cx < 20 || cx > W - 20 || g0 < 15 || g0 > W - 15 || g1 < 15 || g1 > W - 15 ||
             wp0 < 15 || wp0 > W - 15 || wp1 < 15 || wp1 > W - 15 ||
             cl < 15 || cl > W - 15 || an < 15 || an > W - 15 || ch < 15 || ch > W - 15);
}

inline bool restoreLayout(Scene &scene, const LayoutRecord &r) {
    if (!isValidLayout(r)) return false;
    const auto get16 = [](const uint8_t *src) -> int16_t {
        return static_cast<int16_t>(uint16_t(src[0]) | (uint16_t(src[1]) << 8));
    };
    const int cx = get16(r + 1);
    const int g0 = get16(r + 3), g1 = get16(r + 5);
    const int wp0 = get16(r + 7), wp1 = get16(r + 9);
    const int cl = get16(r + 11), an = get16(r + 13), ch = get16(r + 15);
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

inline bool isValidStats(const StatsRecord &r) {
    if (r[0] != 1) return false;
    const uint16_t days = uint16_t(r[1]) | (uint16_t(r[2]) << 8);
    return days != 0 && days <= 36500;
}

inline bool restoreStats(Scene &scene, const StatsRecord &r) {
    if (!isValidStats(r)) return false;
    const auto get16 = [](const uint8_t *src) -> uint16_t { return uint16_t(src[0]) | (uint16_t(src[1]) << 8); };
    const auto get32 = [](const uint8_t *src) -> uint32_t {
        return uint32_t(src[0]) | (uint32_t(src[1]) << 8) | (uint32_t(src[2]) << 16) | (uint32_t(src[3]) << 24);
    };
    scene.companionDays = get16(r + 1);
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

inline bool isValidWonders(const WonderRecord &record) {
    if (record[0] != 3) return false;
    const uint8_t maxMask = (1u << SeabedCharmCount) - 1u;
    if (record[1] > maxMask || record[2] > SeabedCharmCount) return false;
    if (record[2] > 0 && !(record[1] & (1u << (record[2] - 1)))) return false;
    for (int i = 0; i < WonderKindCount; ++i) {
        if (record[3 + i] > 99) return false;
    }
    return true;
}

inline bool restoreWonders(Scene &scene, const WonderRecord &record) {
    if (!isValidWonders(record)) return false;
    scene.unlockedCharms = record[1];
    const uint8_t legacyMask = record[2] > 0 ? static_cast<uint8_t>(1u << (record[2] - 1u)) : 0u;
    scene.setEquippedCharmsMask(legacyMask, false);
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
inline bool isValidProgress(const uint8_t (&record)[Size]) {
    static_assert(Size == N + 1 || Size == LegacyFishCount + 1);
    if (record[0] != (Size == N + 1 ? 2 : 1)) return false;
    for (unsigned i = 1; i < Size; ++i) {
        if (record[i] > 100) return false;
    }
    return true;
}

template <unsigned Size>
inline bool restoreProgress(Scene &scene, const uint8_t (&record)[Size]) {
    if (!isValidProgress(record)) return false;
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

inline bool isValidCollection(const CollectionRecord &record) {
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
    return true;
}

inline bool restoreCollection(Scene &scene, const CollectionRecord &record) {
    if (!isValidCollection(record)) return false;
    const uint8_t count = record[3];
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

inline void encodeEco(const Scene &scene, EcoRecord &r) {
    r[0] = 1;
    r[1] = static_cast<uint8_t>(std::max(0, std::min(100, int(scene.plantGrowth(0) * 100.0f + 0.5f))));
    r[2] = static_cast<uint8_t>(std::max(0, std::min(100, int(scene.plantGrowth(1) * 100.0f + 0.5f))));
    r[3] = scene.plantBloomState(0) <= 2 ? scene.plantBloomState(0) : 0;
    r[4] = scene.plantBloomState(1) <= 2 ? scene.plantBloomState(1) : 0;
    const uint8_t cnt = scene.eggClutchCount() >= 3 && scene.eggClutchCount() <= 4 ? scene.eggClutchCount() : 4;
    r[5] = static_cast<uint8_t>((scene.eggClutchActive() ? 1u : 0u) | ((scene.eggClutchPatch() & 1u) << 1) | ((cnt & 7u) << 2));
    r[6] = scene.eggClutchSpecies() < TotalSpeciesCount ? scene.eggClutchSpecies() : 0;
    // Cap saved egg progress at 94% so power-off/reboot never silently hatches offscreen!
    r[7] = static_cast<uint8_t>(std::max(0, std::min(94, int(scene.eggIncubationProgress() * 100.0f + 0.5f))));
    const uint16_t hatched = scene.hatchedFryCount();
    const uint16_t blooms = scene.totalBloomsCount();
    r[8] = uint8_t(hatched & 0xffu);
    r[9] = uint8_t((hatched >> 8) & 0xffu);
    r[10] = uint8_t(blooms & 0xffu);
    r[11] = uint8_t((blooms >> 8) & 0xffu);
}

inline bool restoreEco(Scene &scene, const EcoRecord &r) {
    if (r[0] != 1) return false;
    if (r[1] > 100 || r[2] > 100 || r[3] > 2 || r[4] > 2 || r[6] >= TotalSpeciesCount || r[7] > 100) return false;
    scene.setPlantEco(0, float(r[1]) * 0.01f, r[3]);
    scene.setPlantEco(1, float(r[2]) * 0.01f, r[4]);
    const bool eggOn = (r[5] & 1u) != 0;
    const uint8_t patch = (r[5] >> 1) & 1u;
    const uint8_t cnt = (r[5] >> 2) & 7u;
    scene.restoreEggClutch(eggOn, patch, r[6], (cnt >= 3 && cnt <= 4) ? cnt : 4, std::min(0.94f, float(r[7]) * 0.01f));
    const uint16_t hatched = uint16_t(r[8]) | (uint16_t(r[9]) << 8);
    const uint16_t blooms = uint16_t(r[10]) | (uint16_t(r[11]) << 8);
    scene.restoreEcoTotals(hatched, blooms);
    scene.ecoDirty = false;
    return true;
}

using FocusWeekRecord = uint8_t[19];

inline void encodeFocusWeek(const Scene &scene, FocusWeekRecord &r) {
    r[0] = 1;
    const uint32_t dc = scene.focusWeekStampDate();
    r[1] = uint8_t(dc & 0xffu);
    r[2] = uint8_t((dc >> 8) & 0xffu);
    r[3] = uint8_t((dc >> 16) & 0xffu);
    r[4] = uint8_t((dc >> 24) & 0xffu);
    for (unsigned i = 0; i < 7u; ++i) {
        const uint16_t m = scene.focusWeekDayMinutes(i);
        r[5 + i * 2] = uint8_t(m & 0xffu);
        r[6 + i * 2] = uint8_t((m >> 8) & 0xffu);
    }
}

inline bool restoreFocusWeek(Scene &scene, const FocusWeekRecord &r) {
    if (r[0] != 1) return false;
    const uint32_t dc = uint32_t(r[1]) | (uint32_t(r[2]) << 8) | (uint32_t(r[3]) << 16) | (uint32_t(r[4]) << 24);
    uint16_t mins[7]{};
    for (unsigned i = 0; i < 7u; ++i) {
        mins[i] = uint16_t(r[5 + i * 2]) | (uint16_t(r[6 + i * 2]) << 8);
        if (mins[i] > 1440u) return false;
    }
    scene.restoreFocusWeek(dc, mins);
    scene.focusWeekDirty = false;
    return true;
}

inline uint8_t growthRecordChecksum(const GrowthRecord &r) {
    uint8_t sum = 0x5Au;
    for (size_t i = 2; i < sizeof(r); ++i) {
        sum = static_cast<uint8_t>((sum * 33u) ^ r[i]);
    }
    return sum;
}

inline bool isValidGrowth(const GrowthRecord &r) {
    if (r[0] != 1u || r[1] != growthRecordChecksum(r)) return false;
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        if (r[2 + sp] > 100u || r[2 + TotalSpeciesCount + sp] > 100u) return false;
    }
    return true;
}

inline void encodeGrowth(const Scene &scene, GrowthRecord &r) {
    r[0] = 1u;
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        r[2 + sp] = scene.speciesGrowthValue(sp);
        r[2 + TotalSpeciesCount + sp] = scene.speciesPlumpValue(sp);
    }
    r[1] = growthRecordChecksum(r);
}

inline bool restoreGrowth(Scene &scene, const GrowthRecord &r) {
    if (!isValidGrowth(r)) return false;
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        scene.setSpeciesGrowthState(sp, r[2 + sp], r[2 + TotalSpeciesCount + sp]);
    }
    scene.growthDirty = false;
    return true;
}

// v27.0 Scenery Studio State Record (13 bytes): 8-bit propMask + 4-bit multi-charm mask + dailyAutoRotate + 4 charm X positions!
using SceneryStateRecord = uint8_t[13];

inline void encodeSceneryState(const Scene &scene, SceneryStateRecord &r) {
    r[0] = 1;
    r[1] = scene.propMask();
    r[2] = scene.equippedCharms() & ((1u << SeabedCharmCount) - 1u);
    r[3] = scene.dailySceneryRotateEnabled() ? 1u : 0u;
    r[4] = 0u;
    for (unsigned i = 0; i < SeabedCharmCount; ++i) {
        const int16_t cx = static_cast<int16_t>(scene.charmItemX(i) + 0.5f);
        const uint16_t u = static_cast<uint16_t>(cx);
        r[5 + i * 2] = uint8_t(u & 0xffu);
        r[6 + i * 2] = uint8_t((u >> 8) & 0xffu);
    }
}

inline bool restoreSceneryState(Scene &scene, const SceneryStateRecord &r) {
    if (r[0] != 1) return false;
    const uint8_t maxCharm = (1u << SeabedCharmCount) - 1u;
    if (r[2] > maxCharm || r[3] > 1u) return false;
    int16_t xs[SeabedCharmCount]{};
    for (unsigned i = 0; i < SeabedCharmCount; ++i) {
        xs[i] = static_cast<int16_t>(uint16_t(r[5 + i * 2]) | (uint16_t(r[6 + i * 2]) << 8));
        if (xs[i] < 15 || xs[i] > W - 15) return false;
    }
    scene.setPropMask(r[1], false);
    scene.setEquippedCharmsMask(r[2], false);
    scene.setDailySceneryRotate(r[3] != 0u, false);
    for (unsigned i = 0; i < SeabedCharmCount; ++i) scene.setCharmItemX(i, float(xs[i]));
    scene.sceneryDirty = false;
    return true;
}
}
