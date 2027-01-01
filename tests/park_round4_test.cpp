#include "../simulator/sim_input.h"
#include "../src/park.h"
#include <SDL.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <set>
#include <vector>

using namespace aquarium;
using namespace aquarium::park;
using namespace aquarium::sim;

namespace {

static Scene gTank(20261230);

static uint32_t nextRng(uint32_t &s) {
    s = s * 1664525u + 1013904223u;
    return s;
}

static uint32_t jdnToDateCode(uint32_t jdn) {
    int l = int(jdn) + 68569;
    int n = (4 * l) / 146097;
    l = l - (146097 * n + 3) / 4;
    int i = (4000 * (l + 1)) / 1461001;
    l = l - (1461 * i) / 4 + 31;
    int j = (80 * l) / 2447;
    int d = l - (2447 * j) / 80;
    l = j / 11;
    int m = j + 2 - 12 * l;
    int y = 100 * (n - 49) + i + l;
    return uint32_t(y) * 10000u + uint32_t(m) * 100u + uint32_t(d);
}

static uint32_t addDays(uint32_t yyyymmdd, int delta) {
    const uint32_t j = dateCodeToJdn(yyyymmdd);
    assert(j != 0u);
    const uint32_t out = jdnToDateCode(uint32_t(int(j) + delta));
    assert(dateCodeToJdn(out) == uint32_t(int(j) + delta));
    return out;
}

static void unlockForTest(Park &p, int game, int level) {
    assert(game >= 0 && game < Games && level >= 0 && level < Stages);
    const int needCleared = std::max(0, game - 2);
    for (int g = 0; g < 3 && p.data.cleared() < needCleared; g++) {
        for (int l = 0; l < Stages && p.data.cleared() < needCleared; l++) {
            p.data.completed[g] |= uint8_t(1u << l);
        }
    }
    for (int l = 0; l < level; l++) {
        p.data.completed[game] |= uint8_t(1u << l);
    }
    assert(p.data.coreValid() && game < p.data.open() && level < p.data.available(game));
}

static void unlockAll(Park &p) {
    for (int g = 0; g < Games; g++) p.data.completed[g] = 0x3Fu;
    assert(p.data.coreValid() && p.data.open() == Games);
}

static void tap(Park &p, int x, int y, Scene &s = gTank) {
    p.touch(true, x, y, s);
    p.touch(false, 0, 0, s);
}

static void tickSec(Park &p, float sec) {
    while (sec > 0.0001f && p.playing()) {
        const float step = std::min(0.10f, sec);
        p.tick(step);
        sec -= step;
    }
}

static std::vector<uint8_t> encodeRawWithValidCrc(const Save &s, uint16_t version = SaveVersionV5) {
    uint8_t out[ParkSlotBufBytes]{};
    size_t off = 0;
    const size_t cap = sizeof(out);
    bool ok = true;
    ok = ok && detail::putU32(out, off, cap, SaveMagicV2);
    ok = ok && detail::putU16(out, off, cap, version);
    ok = ok && detail::putU16(out, off, cap, s.hasRound ? 1u : 0u);
    ok = ok && detail::putU32(out, off, cap, s.seq);
    ok = ok && detail::putU32(out, off, cap, s.seed);
    ok = ok && detail::putU32(out, off, cap, s.earned);
    ok = ok && detail::putU32(out, off, cap, s.spent);
    ok = ok && detail::putU32(out, off, cap, s.day);
    ok = ok && detail::putU32(out, off, cap, s.coins);
    ok = ok && detail::putU32(out, off, cap, s.pairWins);
    for (int g = 0; g < Games && ok; g++)
        for (int l = 0; l < Stages && ok; l++)
            ok = detail::putU16(out, off, cap, detail::clampU16(s.best[g][l]));
    for (int g = 0; g < Games && ok; g++)
        ok = detail::putU16(out, off, cap, detail::clampU16(s.wins[g]));
    ok = ok && detail::putU16(out, off, cap, detail::clampU16(s.combo));
    ok = ok && detail::putU16(out, off, cap, s.toys);
    for (auto v : s.recent) ok = ok && detail::putU8(out, off, cap, v);
    for (auto v : s.completed) ok = ok && detail::putU8(out, off, cap, v);
    ok = ok && detail::putU8(out, off, cap, s.owned);
    ok = ok && detail::putU8(out, off, cap, s.fish);
    ok = ok && detail::putU8(out, off, cap, s.ach);
    ok = ok && detail::putU8(out, off, cap, s.sensitivity);
    ok = ok && detail::putU8(out, off, cap, s.skin);
    ok = ok && detail::putU8(out, off, cap, s.streak);
    ok = ok && detail::putU8(out, off, cap, s.hasRound ? 1u : 0u);
    if (version >= SaveVersionV3) {
        ok = ok && detail::putU32(out, off, cap, s.dailyAnchorJdn);
        ok = ok && detail::putU64(out, off, cap, s.dailyMask);
        ok = ok && detail::putU32(out, off, cap, s.dailyHighJdn);
        ok = ok && detail::putU64(out, off, cap, s.dailyHighMask);
    }
    if (version >= SaveVersionV4) {
        ok = ok && detail::putU32(out, off, cap, s.dailyCutoffJdn);
        ok = ok && detail::putU8(out, off, cap, s.dailyFlags);
    }
    if (version >= SaveVersionV5) {
        ok = ok && detail::putU32(out, off, cap, s.dailyUntrustedMinJdn);
        ok = ok && detail::putU32(out, off, cap, s.dailyUntrustedCutoffJdn);
    }
    if (ok && s.hasRound) {
        const auto &r = s.r;
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(r.game));
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(r.level));
        ok = ok && detail::putU16(out, off, cap, detail::clampU16(r.score));
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(std::max(0, std::min(10, r.hp))));
        ok = ok && detail::putU16(out, off, cap, detail::clampU16(r.combo));
        ok = ok && detail::putU16(out, off, cap, detail::clampU16(r.moves));
        ok = ok && detail::putI8(out, off, cap, r.first);
        ok = ok && detail::putI8(out, off, cap, r.second);
        ok = ok && detail::putI8(out, off, cap, r.last);
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(r.food));
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(r.claw));
        ok = ok && detail::putI8(out, off, cap, r.item);
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(std::max(0, std::min(255, r.miss))));
        ok = ok && detail::putU16(out, off, cap, r.matched);
        ok = ok && detail::putF32(out, off, cap, r.x);
        ok = ok && detail::putF32(out, off, cap, r.y);
        ok = ok && detail::putF32(out, off, cap, r.vx);
        ok = ok && detail::putF32(out, off, cap, r.vy);
        ok = ok && detail::putF32(out, off, cap, r.t);
        ok = ok && detail::putF32(out, off, cap, r.fx);
        ok = ok && detail::putF32(out, off, cap, r.shield);
        ok = ok && detail::putF32(out, off, cap, r.slow);
        ok = ok && detail::putF32(out, off, cap, r.hold);
        const int ac = (r.game < Games && r.level >= 0 && r.level < Stages) ? detail::serializedActorCount(r) : 0;
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(ac));
        for (int i = 0; i < ac && ok; i++) {
            ok = ok && detail::putF32(out, off, cap, r.a[i].x);
            ok = ok && detail::putF32(out, off, cap, r.a[i].y);
            ok = ok && detail::putF32(out, off, cap, r.a[i].v);
            ok = ok && detail::putF32(out, off, cap, r.a[i].phase);
            ok = ok && detail::putI8(out, off, cap, r.a[i].kind);
        }
        if (ok && r.game == Pairs) {
            for (auto c : r.cards) ok = ok && detail::putU8(out, off, cap, c);
        }
    }
    const uint32_t crc = crc32Bytes(out, off);
    ok = ok && detail::putU32(out, off, cap, crc);
    assert(ok);
    return std::vector<uint8_t>(out, out + off);
}

struct MockStore {
    std::vector<uint8_t> slots[2];
    bool present[2]{};
    bool failWrite = false;
    int writes = 0;

    SlotReadStatus readSlot(int i, uint8_t *buf, size_t cap, size_t &outLen) const {
        outLen = 0u;
        const int k = i & 1;
        if (!present[k]) return SlotReadStatus::NotFound;
        if (slots[k].empty()) return SlotReadStatus::Corrupted;
        if (slots[k].size() > cap) {
            outLen = slots[k].size();
            return SlotReadStatus::Oversized;
        }
        std::memcpy(buf, slots[k].data(), slots[k].size());
        outLen = slots[k].size();
        return SlotReadStatus::Ok;
    }

    bool writeSlot(int i, const uint8_t *buf, size_t len) {
        ++writes;
        if (failWrite) return false;
        const int k = i & 1;
        present[k] = true;
        slots[k].assign(buf, buf + len);
        return true;
    }
};

static bool saveAndReload(Park &p, MockStore &store) {
    uint8_t buf[MaxEncodedSaveBytes]{};
    if (!p.saveEncoded([&](int s, const uint8_t *b, size_t n) { return store.writeSlot(s, b, n); }, buf, sizeof(buf)))
        return false;
    Park reloaded;
    uint8_t b0[ParkSlotBufBytes]{}, b1[ParkSlotBufBytes]{};
    const auto st = reloaded.loadSlots(
        [&](int s, uint8_t *b, size_t c, size_t &n) { return store.readSlot(s, b, c, n); }, b0, b1, sizeof(b0));
    assert(st == ParkLoadStatus::Loaded || st == ParkLoadStatus::Recovered);
    assert(reloaded.data.earned == p.data.earned && reloaded.data.spent == p.data.spent);
    assert(reloaded.data.day == p.data.day);
    assert(reloaded.data.dailyAnchorJdn == p.data.dailyAnchorJdn && reloaded.data.dailyMask == p.data.dailyMask);
    assert(reloaded.data.dailyCutoffJdn == p.data.dailyCutoffJdn && reloaded.data.dailyFlags == p.data.dailyFlags);
    assert(reloaded.data.dailyHighJdn == p.data.dailyHighJdn && reloaded.data.dailyHighMask == p.data.dailyHighMask);
    assert(reloaded.data.dailyUntrustedMinJdn == p.data.dailyUntrustedMinJdn &&
           reloaded.data.dailyUntrustedCutoffJdn == p.data.dailyUntrustedCutoffJdn);
    p.data = reloaded.data;
    p.lastValidSlot = reloaded.lastValidSlot;
    return true;
}

static bool winDailyOnce(Park &p, uint32_t date, TimeSource src) {
    p.setDate(date, src);
    const int g = p.daily();
    assert(g >= 0 && g < 3);
    p.start(g, 0);
    assert(p.playing());
    p.finish(true);
    assert(p.page == Result && p.won);
    // Verify wire round-trip after every single finish
    uint8_t buf[MaxEncodedSaveBytes]{};
    const size_t n = encodeSave(p.data, buf, sizeof(buf));
    assert(n == IdleEncodedSaveBytes);
    Save dec{};
    DecodeMeta meta{};
    assert(decodeSave(buf, n, &dec, &meta));
    assert(!meta.roundDropped);
    assert(dec.earned == p.data.earned && dec.day == p.data.day);
    assert(dec.dailyAnchorJdn == p.data.dailyAnchorJdn && dec.dailyMask == p.data.dailyMask);
    assert(dec.dailyHighJdn == p.data.dailyHighJdn && dec.dailyHighMask == p.data.dailyHighMask);
    assert(dec.dailyCutoffJdn == p.data.dailyCutoffJdn && dec.dailyFlags == p.data.dailyFlags);
    assert(dec.dailyUntrustedMinJdn == p.data.dailyUntrustedMinJdn &&
           dec.dailyUntrustedCutoffJdn == p.data.dailyUntrustedCutoffJdn);
    return p.goalDaily;
}

// ============================================================================
// B08: First-Frame Spawn Safety, Multi-dt Matrix & Normal Appearance Timing
// ============================================================================
static void testB08SpawnSafetyAndAppearance() {
    // Fixed repro Case A: Guard stage 5 (level=4), seed=5
    {
        Park p;
        unlockForTest(p, Guard, 4);
        p.data.seed = 5u;
        p.start(Guard, 4);
        for (int i = 0; i < p.data.r.count(); i++) {
            const auto &a = p.data.r.a[i];
            assert(a.v > 0.f ? (a.x <= -19.f) : (a.x >= 339.f));
            assert(fabsf(a.x - p.data.r.x) >= 179.f);
        }
        p.tick(0.016f);
        assert(p.playing() && p.data.r.hp == 3 && p.data.r.score == 0 && p.data.r.shield == 0.f &&
               p.data.r.slow == 0.f && p.data.r.fx == 0.f);
    }
    // Fixed repro Case B: Grow stage 3 (level=2), seed=6
    {
        Park p;
        unlockForTest(p, Grow, 2);
        p.data.seed = 6u;
        p.start(Grow, 2);
        for (int i = 0; i < p.data.r.count(); i++) {
            const auto &a = p.data.r.a[i];
            assert(a.v > 0.f ? (a.x <= -19.f) : (a.x >= 339.f));
            assert(fabsf(a.x - p.data.r.x) >= 179.f);
        }
        p.tick(0.016f);
        assert(p.playing() && p.data.r.hp == 3 && p.data.r.score == 0 && p.data.r.shield == 0.f &&
               p.data.r.slow == 0.f && p.data.r.fx == 0.f);
    }

    // Grow & Guard: all 6 stages x 1,000 seeds at dt=0.016f + appearance time measurement
    const float dts[] = {0.005f, 0.016f, 0.033f, 0.050f, 0.100f};
    for (int g : {int(Grow), int(Guard)}) {
        const char *gname = (g == Grow) ? "Grow" : "Guard";
        for (int l = 0; l < Stages; l++) {
            int hitCount = 0;
            int scoreCount = 0;
            float minFirstAppear = 999.f, maxFirstAppear = 0.f;
            float maxAllEntered = 0.f;
            for (uint32_t seed = 1; seed <= 1000; seed++) {
                Park p;
                unlockForTest(p, g, l);
                p.data.seed = seed;
                p.start(g, l);
                const int n = p.data.r.count();
                for (int i = 0; i < n; i++) {
                    const auto &a = p.data.r.a[i];
                    assert(a.v > 0.f ? (a.x <= -19.f) : (a.x >= 339.f));
                    assert(fabsf(a.x - p.data.r.x) >= 179.f);
                }
                p.tick(0.016f);
                if (p.data.r.hp < 3 || !p.playing()) ++hitCount;
                if (p.data.r.score > 0 || p.data.r.shield > 0.f || p.data.r.slow > 0.f) ++scoreCount;
                assert(p.playing() && p.data.r.hp == 3 && p.data.r.score == 0 && p.data.r.shield == 0.f &&
                       p.data.r.slow == 0.f && p.data.r.fx == 0.f);

                // Measure normal appearance timing on first 200 seeds (ensure no actor ever gets stuck off-screen)
                if (seed <= 200) {
                    bool seen[10]{};
                    int seenCnt = 0;
                    float firstT = -1.f;
                    // Keep player parked out of center so we measure natural actor entry without absorption
                    p.data.r.x = 160.f;
                    p.data.r.y = 56.f;
                    for (int step = 1; step <= 500 && seenCnt < n; step++) {
                        p.data.r.shield = 3.f; // prevent death while observing full actor wave arrival
                        p.tick(0.016f);
                        for (int i = 0; i < n; i++) {
                            if (!seen[i] && p.data.r.a[i].x >= 0.f && p.data.r.a[i].x <= 320.f) {
                                seen[i] = true;
                                ++seenCnt;
                                if (firstT < 0.f) firstT = p.data.r.t;
                            }
                        }
                    }
                    assert(firstT > 0.05f && firstT < 1.20f);
                    assert(seenCnt == n);
                    minFirstAppear = std::min(minFirstAppear, firstT);
                    maxFirstAppear = std::max(maxFirstAppear, firstT);
                    maxAllEntered = std::max(maxAllEntered, p.data.r.t);
                }
            }
            assert(hitCount == 0 && scoreCount == 0);
            std::printf("  [B08] %-5s L%d: 1000 seeds hit=%d gain=%d first_appear=[%.2fs..%.2fs] all_entered<=%.2fs\n",
                        gname, l + 1, hitCount, scoreCount, minFirstAppear, maxFirstAppear, maxAllEntered);

            // Multi-dt matrix (all 5 dt values, 200 seeds each, fresh round per dt)
            for (float dt : dts) {
                for (uint32_t seed = 1; seed <= 200; seed++) {
                    Park p;
                    unlockForTest(p, g, l);
                    p.data.seed = seed * 17u + 3u;
                    p.start(g, l);
                    p.tick(dt);
                    assert(p.playing() && p.data.r.hp == 3 && p.data.r.score == 0 && p.data.r.shield == 0.f &&
                           p.data.r.slow == 0.f && p.data.r.fx == 0.f);
                }
            }
        }
    }

    // All other 6 games: 6 stages x 100 seeds x 5 dt values -> zero first-frame hurt / false win / free buffs
    for (int g = 0; g < Games; g++) {
        if (g == Grow || g == Guard) continue;
        for (int l = 0; l < Stages; l++) {
            for (float dt : dts) {
                for (uint32_t seed = 1; seed <= 100; seed++) {
                    Park p;
                    unlockForTest(p, g, l);
                    p.data.seed = seed * 31u + uint32_t(g * 7 + l);
                    p.start(g, l);
                    p.tick(dt);
                    assert(p.playing());
                    assert(p.data.r.hp == 3);
                    assert(p.data.r.score == 0);
                    assert(p.data.r.shield == 0.f && p.data.r.slow == 0.f && p.data.r.fx == 0.f);
                    if (g == Pairs) assert(p.data.r.matched == 0 && p.data.r.moves == 0);
                    if (g == Claw) assert(p.data.r.claw == 0 && p.data.r.item == -1 && p.data.r.miss == 0);
                }
            }
        }
    }
    std::printf("[PASS] B08 spawn safety (Grow/Guard 12,000 seeds + 5-dt matrix + all 8 games)\n");
}

// ============================================================================
// B07: Dual-Track Calendar Recovery, Legacy Migration & Independent Reference
// ============================================================================
static void testB07CalendarAndTimeRecovery() {
    // 1. Same day 100 repeats -> exactly 1 grant
    {
        Park p;
        int grants = 0;
        for (int i = 0; i < 100; i++) grants += winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted) ? 1 : 0;
        assert(grants == 1);
    }

    // 2. A -> B -> A -> 1, 1, 0
    {
        Park p;
        assert(winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p, 20261231u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
    }

    // 3 & 4. 365 continuous days: NetworkTrusted AND pure offline RtcUncalibrated
    for (TimeSource mode : {TimeSource::NetworkTrusted, TimeSource::RtcUncalibrated}) {
        Park p;
        uint32_t d = 20260101u;
        for (int i = 0; i < 365; i++) {
            assert(winDailyOnce(p, d, mode));
            d = addDays(d, 1);
        }
        // Revisiting any of the 365 already-claimed days must grant 0
        d = 20260101u;
        for (int i = 0; i < 365; i++) {
            assert(!winDailyOnce(p, d, mode));
            d = addDays(d, 1);
        }
    }

    // 5 & 6. Month-end, year-end, leap year (2028-02-29 valid, 2026-02-29 invalid)
    {
        Park p;
        const uint32_t dates[] = {20260131u, 20260201u, 20260228u, 20260301u, 20261231u,
                                  20270101u, 20280228u, 20280229u, 20280301u};
        for (uint32_t d : dates) assert(winDailyOnce(p, d, TimeSource::NetworkTrusted));
        p.setDate(20260229u, TimeSource::NetworkTrusted);
        assert(p.today == 0u && !p.dailyAvailable());
        p.setDate(0u, TimeSource::NetworkTrusted);
        assert(p.today == 0u && !p.dailyAvailable());
        p.setDate(20280302u, TimeSource::Invalid);
        assert(p.today == 0u && !p.dailyAvailable());
        // Recovery to valid date
        assert(winDailyOnce(p, 20280302u, TimeSource::NetworkTrusted));
    }

    // 7, 8, 9. Reboot persistence, save-failure retry, backup slot restore
    {
        MockStore store;
        Park p;
        assert(winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        assert(saveAndReload(p, store));
        // Simulate write failure on 2026-12-31, then retry succeeds without duplicate reward
        assert(winDailyOnce(p, 20261231u, TimeSource::NetworkTrusted));
        const uint32_t earnedAfterWin = p.data.earned;
        store.failWrite = true;
        uint8_t buf[MaxEncodedSaveBytes]{};
        assert(!p.saveEncoded([&](int s, const uint8_t *b, size_t n) { return store.writeSlot(s, b, n); }, buf,
                              sizeof(buf)));
        assert(p.saveError && p.lastSaveError == ParkSaveError::WriteFailed && !p.hasPermanentSaveError());
        store.failWrite = false;
        assert(saveAndReload(p, store));
        assert(p.data.earned == earnedAfterWin);
        assert(!winDailyOnce(p, 20261231u, TimeSource::NetworkTrusted));
        // Corrupt newest slot -> backup slot (2026-12-30) still recovers cleanly
        store.slots[p.lastValidSlot][10] ^= 0xFFu;
        Park boot;
        uint8_t b0[ParkSlotBufBytes]{}, b1[ParkSlotBufBytes]{};
        const auto st = boot.loadSlots(
            [&](int s, uint8_t *b, size_t c, size_t &n) { return store.readSlot(s, b, c, n); }, b0, b1, sizeof(b0));
        assert(st == ParkLoadStatus::Recovered && boot.data.day == 20261230u);
        assert(!winDailyOnce(boot, 20261230u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(boot, 20261231u, TimeSource::NetworkTrusted));
    }

    // 7 Abnormal future cases + 6-month offline power-off
    // Case A: Fresh -> RtcUncalibrated 2029-06-15 -> NetworkTrusted 2026-12-30 / 12-31
    {
        Park p;
        assert(winDailyOnce(p, 20290615u, TimeSource::RtcUncalibrated));
        assert(winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p, 20261231u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        // Real clock eventually reaching 2029-06-15 remembers Track U claim (0 duplicate)
        assert(!winDailyOnce(p, 20290615u, TimeSource::NetworkTrusted));
        // Real clock passing 2029-06-16 merges Track U into Track T cleanly and clears Track U
        assert(winDailyOnce(p, 20290616u, TimeSource::NetworkTrusted));
        assert(p.data.dailyHighJdn == 0u && p.data.dailyHighMask == 0ULL);
        assert(!winDailyOnce(p, 20290615u, TimeSource::NetworkTrusted));
    }
    // Case B: NetworkTrusted 2026-12-30 -> RtcUncalibrated 2029-06-15 (deferred!) -> NetworkTrusted 2026-12-31
    {
        Park p;
        assert(winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        const uint32_t beforeEarned = p.data.earned;
        // On anomalous far-future jump (>365d), daily bonus is deferred (0),
        // but first-clear (+6), replay (+1), 3-win streak (+3), and achievement (+4) all stay intact!
        p.setDate(20290615u, TimeSource::RtcUncalibrated);
        const int g = p.daily();
        const int nextLvl = bits(p.data.completed[g]); // guaranteed unlocked & uncompleted (0 or 1)
        p.start(g, nextLvl);
        assert(p.playing());
        p.finish(true); // 2nd win -> first-clear (+6), streak=2
        assert(!p.goalDaily && p.reward == 6 && p.data.earned == beforeEarned + 6u);
        p.data.coins = 50u; // trigger Coins50 achievement (+4) on next win
        p.start(g, nextLvl); // replay (+1) + 3rd win streak (+3) + ach (+4) = +8, daily deferred (+0)
        assert(p.playing());
        p.finish(true);
        assert(!p.goalDaily && p.reward == (1 + 3 + 4) && p.data.earned == beforeEarned + 14u);
        // After NTP returns to 2026-12-31, real daily bonus works cleanly!
        assert(winDailyOnce(p, 20261231u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
    }
    // Case C: RtcUncalibrated 2029-06-15 -> 2029-09-01 (78d, Track U cutoff) -> NetworkTrusted 2026-12-30 / 12-31
    {
        Park p;
        assert(winDailyOnce(p, 20290615u, TimeSource::RtcUncalibrated));
        assert(winDailyOnce(p, 20290901u, TimeSource::RtcUncalibrated));
        assert(p.data.dailyCutoffJdn == 0u && p.data.dailyUntrustedCutoffJdn == dateCodeToJdn(20290615u));
        assert(winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p, 20261231u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20290615u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20290901u, TimeSource::NetworkTrusted));
    }
    // Case 4: ManualUser 2030-01-01 -> PhoneAutoSync -> NetworkTrusted + PhoneAutoSync continuing Track T
    {
        Park p;
        assert(winDailyOnce(p, 20300101u, TimeSource::ManualUser));
        assert(winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        // PhoneAutoSync on next day continues Track T even while Track U holds quarantined 2030-01-01
        assert(winDailyOnce(p, 20261231u, TimeSource::PhoneAutoSync));
        assert(!winDailyOnce(p, 20261231u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p, 20270101u, TimeSource::NetworkTrusted));
    }
    // Case 7: Offline 6-month power-off (180 days <= 365d -> allowed; old date remains claimed)
    {
        Park p;
        assert(winDailyOnce(p, 20261230u, TimeSource::RtcUncalibrated));
        const uint32_t sixMonthsLater = addDays(20261230u, 180);
        assert(winDailyOnce(p, sixMonthsLater, TimeSource::RtcUncalibrated));
        assert(!winDailyOnce(p, 20261230u, TimeSource::RtcUncalibrated));
    }

    // Legacy PK02 v4 -> v5 migration:
    // (a) Offline v4 (flags=0) polluted by 2029 future RTC -> auto-rescued into Track U on v5 load!
    {
        Save v4{};
        v4.seq = 7;
        v4.earned = 40;
        v4.day = 20290901u;
        v4.dailyAnchorJdn = dateCodeToJdn(20290901u);
        v4.dailyMask = 1ULL;
        v4.dailyCutoffJdn = dateCodeToJdn(20290615u);
        v4.dailyFlags = 0u; // untrusted v4!
        auto rawV4 = encodeRawWithValidCrc(v4, SaveVersionV4);
        assert(rawV4.size() == 206u);
        Save dec{};
        DecodeMeta meta{};
        assert(decodeSave(rawV4.data(), rawV4.size(), &dec, &meta));
        assert(meta.migratedFromOlderV2Family && meta.formatVersion == SaveVersionV4);
        assert(dec.dailyAnchorJdn == 0u && dec.dailyCutoffJdn == 0u && dec.dailyFlags == 0u);
        assert(dec.dailyHighJdn == dateCodeToJdn(20290901u));
        assert(dec.dailyUntrustedCutoffJdn == dateCodeToJdn(20290615u));
        Park p;
        p.data = dec;
        assert(winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p, 20261231u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20290615u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20290901u, TimeSource::NetworkTrusted));
    }
    // (b) Trusted v4 (flags=1) -> conservatively preserved in Track T
    {
        Save v4{};
        v4.seq = 9;
        v4.earned = 55;
        v4.day = 20261230u;
        v4.dailyAnchorJdn = dateCodeToJdn(20261230u);
        v4.dailyMask = 1ULL;
        v4.dailyCutoffJdn = dateCodeToJdn(20260901u);
        v4.dailyFlags = 1u;
        auto rawV4 = encodeRawWithValidCrc(v4, SaveVersionV4);
        assert(rawV4.size() == 206u);
        Save dec{};
        DecodeMeta meta{};
        assert(decodeSave(rawV4.data(), rawV4.size(), &dec, &meta));
        assert(meta.migratedFromOlderV2Family && dec.dailyFlags == 1u);
        Park p;
        p.data = dec;
        assert(!winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20260901u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p, 20261231u, TimeSource::NetworkTrusted));
    }
    // (c) PK02 v3, v2, and Legacy V1 migrations
    {
        Save v3{};
        v3.seq = 4;
        v3.earned = 25;
        v3.day = 20261230u;
        v3.dailyAnchorJdn = dateCodeToJdn(20261230u);
        v3.dailyMask = 1ULL;
        auto rawV3 = encodeRawWithValidCrc(v3, SaveVersionV3);
        assert(rawV3.size() == 201u);
        Save dec3{};
        DecodeMeta m3{};
        assert(decodeSave(rawV3.data(), rawV3.size(), &dec3, &m3) && m3.migratedFromOlderV2Family && dec3.earned == 25);

        Save v2{};
        v2.seq = 3;
        v2.earned = 18;
        v2.day = 20261230u;
        auto rawV2 = encodeRawWithValidCrc(v2, SaveVersionV2);
        assert(rawV2.size() == 177u);
        Save dec2{};
        DecodeMeta m2{};
        assert(decodeSave(rawV2.data(), rawV2.size(), &dec2, &m2) && m2.migratedFromOlderV2Family && dec2.earned == 18);

        detail::LegacySaveV1 v1{};
        v1.seq = 2;
        v1.earned = 12;
        v1.day = 20261230u;
        v1.crc = crc32Bytes(reinterpret_cast<const uint8_t *>(&v1), offsetof(detail::LegacySaveV1, crc));
        Save dec1{};
        DecodeMeta m1{};
        assert(decodeSave(reinterpret_cast<const uint8_t *>(&v1), sizeof(v1), &dec1, &m1) && m1.migratedFromLegacyV1 &&
               dec1.earned == 12);
    }

    // All 11 spans (1, 7, 30, 63, 64, 65, 90, 128, 365, 730, 1095): zero duplicate on rewind!
    const int spans[] = {1, 7, 30, 63, 64, 65, 90, 128, 365, 730, 1095};
    for (int span : spans) {
        Park p;
        const uint32_t d0 = 20260115u;
        const uint32_t d1 = addDays(d0, span);
        assert(winDailyOnce(p, d0, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p, d1, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, d0, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, d0, TimeSource::RtcUncalibrated));
    }

    // Stress 1: 1,000 normal forward days + periodic save/reboot
    {
        MockStore store;
        Park p;
        std::set<uint32_t> claimed;
        int missed = 0, dup = 0;
        uint32_t d = 20260101u;
        for (int i = 0; i < 1000; i++) {
            const bool g = winDailyOnce(p, d, TimeSource::NetworkTrusted);
            if (!g) ++missed;
            if (g && !claimed.insert(d).second) ++dup;
            if ((i % 13) == 0) assert(saveAndReload(p, store));
            d = addDays(d, 1);
        }
        assert(missed == 0 && dup == 0 && claimed.size() == 1000u);
    }

    // Stress 2a: 1,000 uniform random trusted/untrusted/rewind/jump transitions vs independent std::set
    {
        Park p;
        std::set<uint32_t> claimed;
        uint32_t rng = 0xB0712345u;
        int dup = 0, granted = 0;
        const uint32_t base = 20260601u;
        for (int i = 0; i < 1000; i++) {
            const uint32_t r = nextRng(rng);
            const TimeSource src = (r & 3u) == 0u   ? TimeSource::NetworkTrusted
                                   : (r & 3u) == 1u ? TimeSource::RtcUncalibrated
                                   : (r & 3u) == 2u ? TimeSource::PhoneAutoSync
                                                    : TimeSource::ManualUser;
            const int offset = int((r >> 4) % 1500u) - 100; // [-100 .. +1399] days
            const uint32_t d = addDays(base, offset);
            const bool g = winDailyOnce(p, d, src);
            if (g) {
                ++granted;
                if (!claimed.insert(d).second) ++dup;
            }
        }
        assert(dup == 0 && granted >= 10);
        std::printf("  [B07] Stress 2a (1000 random jumps [-100..+1399d]): granted=%d dup=%d\n", granted, dup);
    }

    // Stress 2b: 1,000 progressive real-time walk steps mixed with random untrusted jumps/rewinds vs std::set.
    // Zero duplicates across all 1,000 steps; any trusted day conservatively skipped must fall strictly
    // inside an expired Track U [dailyUntrustedMinJdn..dailyUntrustedCutoffJdn] historical window (Section 6.8 C).
    {
        Park p;
        std::set<uint32_t> claimed;
        uint32_t rng = 0xB076789Au;
        int dup = 0, unexplainedMiss = 0, cutoffConservative = 0, grantedTrusted = 0, grantedUntrusted = 0;
        uint32_t realDay = 20260601u;
        for (int i = 0; i < 1000; i++) {
            const uint32_t r = nextRng(rng);
            if ((r & 3u) == 0u) {
                realDay = addDays(realDay, 1 + int((r >> 2) % 3u));
                const bool alreadyClaimed = claimed.count(realDay) > 0;
                const uint32_t rj = dateCodeToJdn(realDay);
                const bool inExpiredUntrusted = p.data.dailyUntrustedCutoffJdn != 0u &&
                                                rj >= p.data.dailyUntrustedMinJdn &&
                                                rj <= p.data.dailyUntrustedCutoffJdn;
                const bool g = winDailyOnce(p, realDay, TimeSource::NetworkTrusted);
                if (!alreadyClaimed && !g) {
                    if (inExpiredUntrusted) ++cutoffConservative;
                    else ++unexplainedMiss;
                }
                if (g) {
                    ++grantedTrusted;
                    if (!claimed.insert(realDay).second) ++dup;
                }
            } else {
                const TimeSource src = (r & 3u) == 1u ? TimeSource::RtcUncalibrated
                                       : (r & 3u) == 2u ? TimeSource::PhoneAutoSync
                                                        : TimeSource::ManualUser;
                const int delta = int((r >> 4) % 1400u) - 200;
                const uint32_t d = addDays(realDay, delta);
                const bool g = winDailyOnce(p, d, src);
                if (g) {
                    ++grantedUntrusted;
                    if (!claimed.insert(d).second) ++dup;
                }
            }
        }
        std::printf("  [B07] Stress 2b (1000 mixed walk+glitches): trusted=%d conservative=%d unexplained=%d untrusted=%d dup=%d\n",
                    grantedTrusted, cutoffConservative, unexplainedMiss, grantedUntrusted, dup);
        assert(dup == 0 && unexplainedMiss == 0 && grantedTrusted >= 50);
        // Once authoritative realDay moves past any chained untrusted window, forward daily grants recover 100%!
        uint32_t recDay = addDays(realDay, 1);
        while (p.data.dailyHighJdn != 0u && dateCodeToJdn(recDay) <= p.data.dailyHighJdn) recDay = addDays(recDay, 30);
        for (int k = 0; k < 30; ++k) {
            assert(winDailyOnce(p, recDay, TimeSource::NetworkTrusted));
            recDay = addDays(recDay, 1);
        }
    }

    // Stress 2c: 1,000 progressive real-time walk steps mixed with random far-future (>365d) & rewind glitches -> 0 missed, 0 dup!
    {
        Park p;
        std::set<uint32_t> claimed;
        uint32_t rng = 0xB076789Bu;
        int dup = 0, missedTrusted = 0, grantedTrusted = 0;
        uint32_t realDay = 20260601u;
        for (int i = 0; i < 1000; i++) {
            const uint32_t r = nextRng(rng);
            if ((r & 3u) == 0u) {
                realDay = addDays(realDay, 1 + int((r >> 2) % 3u));
                const bool alreadyClaimed = claimed.count(realDay) > 0;
                const bool g = winDailyOnce(p, realDay, TimeSource::NetworkTrusted);
                if (!alreadyClaimed && !g) ++missedTrusted;
                if (g) {
                    ++grantedTrusted;
                    if (!claimed.insert(realDay).second) ++dup;
                }
            } else {
                const TimeSource src = (r & 3u) == 1u ? TimeSource::RtcUncalibrated
                                       : (r & 3u) == 2u ? TimeSource::PhoneAutoSync
                                                        : TimeSource::ManualUser;
                const bool farFut = ((r >> 4) & 1u) != 0u;
                const int delta = farFut ? (400 + int((r >> 5) % 1000u)) : -(1 + int((r >> 5) % 200u));
                const uint32_t d = addDays(realDay, delta);
                const bool g = winDailyOnce(p, d, src);
                if (g && !claimed.insert(d).second) ++dup;
            }
        }
        assert(dup == 0 && missedTrusted == 0 && grantedTrusted >= 200);
        std::printf("  [B07] Stress 2c (1000 walk+far-future/rewind): trusted=%d missed=%d dup=%d\n",
                    grantedTrusted, missedTrusted, dup);
    }

    // Stress 3: 1,000 normal-day <-> wrong-future-RTC alternations (including catching up to day-0 glitch at i=900!)
    {
        Park p;
        std::set<uint32_t> claimed;
        int missedNormal = 0, dup = 0, realGranted = 0, alreadySkipped = 0;
        uint32_t d = 20260101u;
        for (int i = 0; i < 1000; i++) {
            const uint32_t bogus = addDays(d, 900 + (i % 400));
            const bool gBogus = winDailyOnce(p, bogus, TimeSource::RtcUncalibrated);
            if (gBogus && !claimed.insert(bogus).second) ++dup;

            const bool already = claimed.count(d) > 0;
            const bool gReal = winDailyOnce(p, d, TimeSource::NetworkTrusted);
            if (!already && !gReal) ++missedNormal;
            if (already && !gReal) ++alreadySkipped;
            if (gReal) {
                ++realGranted;
                if (!claimed.insert(d).second) ++dup;
            }
            d = addDays(d, 1);
        }
        assert(missedNormal == 0 && dup == 0 && realGranted == 999 && alreadySkipped == 1);
        std::printf("  [B07] Stress 3 (1000 normal<->future alternations): realGranted=%d alreadySkipped=%d missed=%d dup=%d\n",
                    realGranted, alreadySkipped, missedNormal, dup);
    }

    // Stress 4: 100 repeated RTC glitch + NTP recovery cycles
    {
        Park p;
        int recovered = 0;
        uint32_t d = 20260301u;
        for (int c = 0; c < 100; c++) {
            winDailyOnce(p, addDays(d, 730 + c * 3), TimeSource::RtcUncalibrated);
            winDailyOnce(p, addDays(d, 850 + c * 3), TimeSource::ManualUser);
            if (winDailyOnce(p, d, TimeSource::NetworkTrusted)) ++recovered;
            assert(!winDailyOnce(p, d, TimeSource::NetworkTrusted));
            d = addDays(d, 1);
        }
        assert(recovered == 100);
    }

    // Stress 5: 1,000 date save/decode/reload round-trips
    {
        MockStore store;
        Park p;
        uint32_t d = 20260101u;
        for (int i = 0; i < 1000; i++) {
            if ((i % 7) == 0) {
                winDailyOnce(p, addDays(d, 1100), TimeSource::RtcUncalibrated);
            } else {
                assert(winDailyOnce(p, d, TimeSource::NetworkTrusted));
                d = addDays(d, 1);
            }
            assert(saveAndReload(p, store));
        }
    }
    std::printf("[PASS] B07 dual-track daily recovery, v4->v5 migration & 5x stress suites (0 missed, 0 dup)\n");
}

// ============================================================================
// B09 (A/B/C/D) + Section 5.5 + Section 7.2 (1920-run) + Section 7.3 (1050 fuzz)
// ============================================================================
static void testB09StateInvariantsAndRecovery() {
    // --- B09-A: Pairs (10 scenarios across all 6 stages) ---
    for (int l = 0; l < Stages; l++) {
        // 1. moves=0, first=0, second=1, fx=0.005 -> INVALID
        {
            Park p;
            unlockForTest(p, Pairs, l);
            p.start(Pairs, l);
            p.data.r.moves = 0;
            p.data.r.first = 0;
            p.data.r.second = 1;
            p.data.r.fx = 0.005f;
            assert(!p.data.roundValid());
            uint8_t buf[MaxEncodedSaveBytes]{};
            assert(encodeSave(p.data, buf, sizeof(buf)) == 0u);
            auto raw = encodeRawWithValidCrc(p.data, SaveVersionV5);
            Save dec{};
            DecodeMeta meta{};
            assert(decodeSave(raw.data(), raw.size(), &dec, &meta));
            assert(meta.roundDropped && !dec.hasRound && dec.coreValid());
        }
        // 2. moves=1, score=1, first/second open -> needs moves>=2 -> INVALID
        {
            Park p;
            unlockForTest(p, Pairs, l);
            p.start(Pairs, l);
            int p0 = -1, p1 = -1, q0 = -1, q1 = -1;
            const int n = p.data.r.target() * 2;
            for (int i = 0; i < n; i++) {
                if (p.data.r.cards[i] == 0) (p0 < 0 ? p0 : p1) = i;
                if (p.data.r.cards[i] == 1) (q0 < 0 ? q0 : q1) = i;
            }
            p.data.r.matched = uint16_t((1u << p0) | (1u << p1));
            p.data.r.score = 1;
            p.data.r.moves = 1; // illegal: 1 move cannot cover 1 matched pair + 1 open pair!
            p.data.r.first = q0;
            p.data.r.second = q1;
            p.data.r.fx = 0.005f;
            assert(!p.data.roundValid());
        }
        // 3 & 4 & 8 & 9. Valid matching & mismatching pending states survive save/restore/resolve
        {
            Park p;
            unlockForTest(p, Pairs, l);
            p.start(Pairs, l);
            int p0 = -1, p1 = -1, q0 = -1;
            const int n = p.data.r.target() * 2;
            for (int i = 0; i < n; i++) {
                if (p.data.r.cards[i] == 0) (p0 < 0 ? p0 : p1) = i;
                if (p.data.r.cards[i] == 1 && q0 < 0) q0 = i;
            }
            // Valid matching pending
            p.data.r.first = p0;
            p.data.r.second = p1;
            p.data.r.moves = 1;
            p.data.r.fx = 0.30f;
            assert(p.data.roundValid());
            uint8_t buf[MaxEncodedSaveBytes]{};
            size_t len = encodeSave(p.data, buf, sizeof(buf));
            assert(len > 0u);
            Save dec{};
            DecodeMeta meta{};
            assert(decodeSave(buf, len, &dec, &meta) && !meta.roundDropped && dec.hasRound);
            p.data = dec;
            tickSec(p, 0.40f);
            assert(p.playing() && p.data.r.score == 1 && p.data.r.moves == 1 && p.data.r.second == -1 &&
                   p.data.r.fx == 0.f && p.data.fieldsValid());
            assert(encodeSave(p.data, buf, sizeof(buf)) > 0u);

            // Valid mismatching pending (find another card != pattern 1)
            int r0 = -1;
            for (int i = 0; i < n; i++) {
                if (i != q0 && !(p.data.r.matched & (1u << i)) && p.data.r.cards[i] != p.data.r.cards[q0]) {
                    r0 = i;
                    break;
                }
            }
            if (r0 >= 0) {
                p.data.r.first = q0;
                p.data.r.second = r0;
                p.data.r.moves = 2;
                p.data.r.fx = 0.25f;
                assert(p.data.roundValid());
                len = encodeSave(p.data, buf, sizeof(buf));
                assert(len > 0u && decodeSave(buf, len, &dec, &meta) && !meta.roundDropped);
                p.data = dec;
                tickSec(p, 0.35f);
                assert(p.playing() && p.data.r.score == 1 && p.data.r.moves == 2 && p.data.r.first == -1 &&
                       p.data.r.second == -1 && p.data.fieldsValid());
            }
        }
        // 5 & 6. Last-move match (wins) & last-move mismatch (loses cleanly)
        {
            Park p;
            unlockForTest(p, Pairs, l);
            p.start(Pairs, l);
            const int pairs = p.data.r.target();
            const int n = pairs * 2;
            uint16_t mask = 0;
            int u0 = -1, u1 = -1;
            for (int i = 0; i < n; i++) {
                if (p.data.r.cards[i] < pairs - 1)
                    mask |= uint16_t(1u << i);
                else
                    (u0 < 0 ? u0 : u1) = i;
            }
            p.data.r.matched = mask;
            p.data.r.score = pairs - 1;
            p.data.r.moves = p.data.r.moveCap();
            p.data.r.first = u0;
            p.data.r.second = u1;
            p.data.r.fx = 0.10f;
            assert(p.data.roundValid());
            tickSec(p, 0.20f);
            assert(p.page == Result && p.won);
        }
        {
            Park p;
            unlockForTest(p, Pairs, l);
            p.start(Pairs, l);
            int a = -1, b = -1;
            for (int i = 0; i < p.data.r.target() * 2; i++) {
                if (p.data.r.cards[i] == 0 && a < 0) a = i;
                if (p.data.r.cards[i] == 1 && b < 0) b = i;
            }
            p.data.r.moves = p.data.r.moveCap();
            p.data.r.first = a;
            p.data.r.second = b;
            p.data.r.fx = 0.10f;
            assert(p.data.roundValid());
            tickSec(p, 0.20f);
            assert(p.page == Result && !p.won);
        }
        // 7 & 10. 1 card open valid (fx=0), invalid (fx>0), and moves==moveCap with second==-1 invalid
        {
            Park p;
            unlockForTest(p, Pairs, l);
            p.start(Pairs, l);
            p.data.r.first = 0;
            p.data.r.second = -1;
            p.data.r.fx = 0.f;
            assert(p.data.roundValid());
            p.data.r.fx = 0.1f;
            assert(!p.data.roundValid());
            p.data.r.fx = 0.f;
            p.data.r.first = -1;
            p.data.r.moves = p.data.r.moveCap();
            assert(!p.data.roundValid());
        }
    }

    // --- B09-B: Balance (11 scenarios) ---
    {
        struct BalCase {
            float t, hold;
            int score;
            bool expectValid;
        };
        const float qnan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        const BalCase cases[] = {
            {0.50f, 0.00f, 0, true},  {1.50f, 0.99f, 0, true},  {1.50f, 1.01f, 1, true},
            {1.50f, 1.01f, 0, false}, {6.00f, 5.999f, 5, true}, {7.00f, 6.00f, 6, false},
            {11.0f, 10.0f, 0, false}, {0.50f, 0.80f, 0, false}, {3.00f, 2.00f, 3, false},
            {3.00f, 2.50f, 1, false}, {1.00f, qnan, 0, false},  {1.00f, inf, 0, false},
        };
        for (const auto &c : cases) {
            Park p;
            unlockForTest(p, Balance, 0);
            p.start(Balance, 0);
            p.data.earned = 20;
            p.data.r.t = c.t;
            p.data.r.hold = c.hold;
            p.data.r.score = c.score;
            assert(p.data.roundValid() == c.expectValid);
            if (!c.expectValid) {
                auto raw = encodeRawWithValidCrc(p.data, SaveVersionV5);
                Save dec{};
                DecodeMeta meta{};
                assert(decodeSave(raw.data(), raw.size(), &dec, &meta));
                assert(meta.roundDropped && !dec.hasRound && dec.earned == 20u);
            }
        }
        // Normal Balance save + restore -> continues cleanly and wins legitimately
        Park p;
        unlockForTest(p, Balance, 0);
        p.start(Balance, 0);
        p.data.r.t = 4.0f;
        p.data.r.hold = 3.5f;
        p.data.r.score = 3;
        uint8_t buf[MaxEncodedSaveBytes]{};
        size_t len = encodeSave(p.data, buf, sizeof(buf));
        assert(len > 0u);
        Save dec{};
        DecodeMeta meta{};
        assert(decodeSave(buf, len, &dec, &meta) && !meta.roundDropped && dec.hasRound);
        p.data = dec;
        for (int step = 0; step < 300 && p.playing(); step++) {
            p.data.r.x = p.data.r.nestX();
            p.data.r.y = p.data.r.nestY();
            p.tick(0.016f);
        }
        assert(p.page == Result && p.won);
    }

    // --- B09-C: Feed (9 scenarios) ---
    {
        auto checkFeedCombo = [](int level, int score, int combo, bool expectValid) {
            Park p;
            unlockForTest(p, Feed, level);
            p.start(Feed, level);
            p.data.r.score = score;
            p.data.r.combo = combo;
            p.data.r.t = float(score) * 2.0f;
            for (int i = 0; i < p.data.r.count(); i++) p.data.r.a[i].x = p.data.r.feedFishX(i, p.data.r.t);
            assert(p.data.roundValid() == expectValid);
            if (!expectValid) {
                auto raw = encodeRawWithValidCrc(p.data, SaveVersionV5);
                Save dec{};
                DecodeMeta meta{};
                assert(decodeSave(raw.data(), raw.size(), &dec, &meta) && meta.roundDropped && !dec.hasRound);
            }
        };
        checkFeedCombo(0, 0, 1, false);
        checkFeedCombo(0, 1, 2, false);
        checkFeedCombo(0, 0, 65535, false);
        checkFeedCombo(1, 3, 3, true); // L2 target=4
        checkFeedCombo(5, 7, 7, true); // L6 target=8

        // Feed miss resets combo=0, final food wins, mid-fx save+restore, normal + universal food
        for (bool universal : {false, true}) {
            Park p;
            unlockForTest(p, Feed, 2);
            if (universal) p.data.owned |= 2u;
            p.start(Feed, 2); // target = 5
            // Hit 1 via real fast-drop kinematics (never teleporting pellet into mouth at t=0!)
            p.data.r.hold = 0.f;
            p.data.r.vy = Round::FeedFastSpeed;
            while (p.playing() && p.data.r.score == 0) {
                p.data.r.x = p.data.r.a[p.data.r.food].x;
                p.tick(0.016f);
            }
            assert(p.data.r.score == 1 && p.data.r.combo == 1 && p.data.r.fx > 0.f && p.data.roundValid());
            // Mid-fx save + restore
            uint8_t buf[MaxEncodedSaveBytes]{};
            size_t len = encodeSave(p.data, buf, sizeof(buf));
            assert(len > 0u);
            Save dec{};
            DecodeMeta meta{};
            assert(decodeSave(buf, len, &dec, &meta) && !meta.roundDropped);
            p.data = dec;
            // Clear fx then genuine miss -> combo resets to 0
            tickSec(p, 0.60f);
            p.data.r.hold = 0.f;
            p.data.r.vy = Round::FeedFastSpeed;
            while (p.playing() && p.data.r.hp == 3) {
                p.data.r.x = Round::FeedMinX;
                p.tick(0.016f);
            }
            assert(p.data.r.combo == 0 && p.data.r.hp == 2 && p.data.roundValid());
            // Score remaining hits legitimately to win cleanly
            while (p.playing()) {
                if (p.data.r.fx <= 0.f) {
                    p.data.r.hold = 0.f;
                    p.data.r.vy = Round::FeedFastSpeed;
                    p.data.r.x = p.data.r.a[universal ? 0 : p.data.r.food].x;
                }
                p.tick(0.016f);
            }
            assert(p.page == Result && p.won && p.data.fieldsValid());
            assert(encodeSave(p.data, buf, sizeof(buf)) == IdleEncodedSaveBytes);
        }
    }

    // --- B09-D: Permanent vs Transient Save Errors & Explicit User Recovery UI ---
    {
        MockStore store;
        Park p;
        p.setDate(20261230u, TimeSource::NetworkTrusted);
        p.data.earned = 88;
        p.data.spent = 12;
        p.data.completed[Feed] = 0x07u;
        p.data.wins[Feed] = 5;
        p.data.toys = 0x001Fu;
        p.data.owned = 1u;
        p.data.fish = 2u;
        p.data.ach = 1u;
        p.mark();
        assert(saveAndReload(p, store));
        const int baselineWrites = store.writes;
        const auto savedSnapshot = store.slots[p.lastValidSlot];

        // 1. Recoverable EncodeInvalid (valid core, broken active round)
        p.start(Feed, 0);
        p.data.r.combo = 999; // illegal round field while core remains 100% valid
        p.mark();
        uint8_t buf[MaxEncodedSaveBytes]{};
        assert(!p.saveEncoded([&](int s, const uint8_t *b, size_t n) { return store.writeSlot(s, b, n); }, buf,
                              sizeof(buf)));
        assert(store.writes == baselineWrites); // 0 Flash writes!
        assert(store.slots[p.lastValidSlot] == savedSnapshot);
        assert(p.saveError && p.lastSaveError == ParkSaveError::EncodeInvalid);
        assert(p.hasPermanentSaveError() && p.canRecoverByDroppingRound());

        // Render recoverable error card to verify zero crashes / glyph bounds
        std::vector<uint16_t> fb(W * H, 0);
        p.draw(fb.data(), gTank);

        // Non-button tap must NOT silently drop round
        tap(p, 160, 100);
        assert(p.saveError && p.data.hasRound);

        // Top-left exit returns to Aquarium WITHOUT dropping round (user did not confirm drop)
        tap(p, 20, 20);
        assert(!p.active() && p.saveError && p.data.hasRound);

        // Re-enter & tap explicit confirm button (50..270, 148..190) -> drops ONLY broken round!
        p.enter();
        assert(p.active() && p.saveError && p.canRecoverByDroppingRound());
        tap(p, 160, 168);
        assert(!p.saveError && p.lastSaveError == ParkSaveError::None && !p.data.hasRound);
        assert(p.page == Lobby && p.noticeKind == NoticePartialRecovery);
        assert(p.data.earned == 88 && p.data.spent == 12 && p.data.completed[Feed] == 0x07u &&
               p.data.wins[Feed] == 5 && p.data.toys == 0x001Fu && p.data.owned == 1u &&
               p.data.fish == 2u && p.data.ach == 1u);
        // Persists cleanly on next flush
        assert(saveAndReload(p, store));

        // 2. BufferTooSmall -> permanent error, NOT droppable, 0 writes, distinct card draws
        p.start(Grow, 0);
        p.mark();
        uint8_t tiny[220]{};
        assert(!p.saveEncoded([&](int s, const uint8_t *b, size_t n) { return store.writeSlot(s, b, n); }, tiny,
                              sizeof(tiny)));
        assert(p.saveError && p.lastSaveError == ParkSaveError::BufferTooSmall && p.hasPermanentSaveError() &&
               !p.canRecoverByDroppingRound());
        p.draw(fb.data(), gTank);

        // 3. Transient WriteFailed -> NOT permanent, retryable, distinct card draws
        store.failWrite = true;
        assert(!p.saveEncoded([&](int s, const uint8_t *b, size_t n) { return store.writeSlot(s, b, n); }, buf,
                              sizeof(buf)));
        assert(p.saveError && p.lastSaveError == ParkSaveError::WriteFailed && !p.hasPermanentSaveError());
        p.draw(fb.data(), gTank);
        store.failWrite = false;
        assert(saveAndReload(p, store));

        // 4. Non-recoverable core EncodeInvalid (spent > earned) -> permanent, cannot drop, 0 writes
        p.data.hasRound = 0;
        p.data.spent = p.data.earned + 10u;
        p.mark();
        const int wBefore = store.writes;
        assert(!p.saveEncoded([&](int s, const uint8_t *b, size_t n) { return store.writeSlot(s, b, n); }, buf,
                              sizeof(buf)));
        assert(store.writes == wBefore);
        assert(p.hasPermanentSaveError() && !p.canRecoverByDroppingRound());
        tap(p, 160, 168); // must NOT clear or alter core data!
        assert(p.saveError && p.data.spent == p.data.earned + 10u);
        p.draw(fb.data(), gTank);
    }

    // --- Section 5.5: Generic Per-Game Invariant Checks (Maze, Coins, Grow, Guard, Claw) ---
    {
        auto assertRoundDropped = [](const Save &s) {
            assert(s.coreValid() && !s.roundValid());
            auto raw = encodeRawWithValidCrc(s, SaveVersionV5);
            Save dec{};
            DecodeMeta meta{};
            assert(decodeSave(raw.data(), raw.size(), &dec, &meta));
            assert(meta.roundDropped && !dec.hasRound && dec.earned == s.earned);
        };
        // Maze: hold=1 on L1, hold=2 on L6, at goal (295,134), out-of-bounds x=5, shield=2.0
        {
            Park p;
            unlockAll(p);
            p.data.earned = 33;
            p.start(Maze, 0);
            Save s = p.data; s.r.hold = 1.f; assertRoundDropped(s);
            s = p.data; s.r.x = 295.f; s.r.y = 134.f; assertRoundDropped(s);
            s = p.data; s.r.x = 5.f; assertRoundDropped(s);
            s = p.data; s.r.shield = 2.0f; assertRoundDropped(s);
            p.start(Maze, 5);
            s = p.data; s.r.hold = 2.f; assertRoundDropped(s);
        }
        // Coins: kind=9 on L1, slow=1, hp=4
        {
            Park p;
            unlockAll(p);
            p.data.earned = 33;
            p.start(Coins, 0);
            Save s = p.data; s.r.a[0].kind = 9; assertRoundDropped(s);
            s = p.data; s.r.slow = 1.f; assertRoundDropped(s);
            s = p.data; s.r.hp = 4; assertRoundDropped(s);
        }
        // Grow: kind=3, slow=1
        {
            Park p;
            unlockAll(p);
            p.data.earned = 33;
            p.start(Grow, 0);
            Save s = p.data; s.r.a[0].kind = 3; assertRoundDropped(s);
            s = p.data; s.r.slow = 1.f; assertRoundDropped(s);
        }
        // Guard: score != int(t), kind=4 on L1, shield=4.0
        {
            Park p;
            unlockAll(p);
            p.data.earned = 33;
            p.start(Guard, 0);
            Save s = p.data; s.r.t = 1.0f; s.r.score = 5; assertRoundDropped(s);
            s = p.data; s.r.a[0].kind = 4; assertRoundDropped(s);
            s = p.data; s.r.shield = 4.0f; assertRoundDropped(s);
        }
        // Claw: miss=2, claw=0 & y=120, claw=1 & item=0, kind=12
        {
            Park p;
            unlockAll(p);
            p.data.earned = 33;
            p.start(Claw, 0);
            Save s = p.data; s.r.miss = 2; assertRoundDropped(s);
            s = p.data; s.r.claw = 0; s.r.y = 120.f; assertRoundDropped(s);
            s = p.data; s.r.claw = 1; s.r.item = 0; assertRoundDropped(s);
            s = p.data; s.r.a[0].kind = 12; assertRoundDropped(s);
        }
    }

    // --- Section 7.2: 1,920-Run Normal Play Stress Test (8 games x 6 stages x 40 runs, seed 7001) ---
    {
        Scene tank(20261230);
        uint32_t rng = 7001u;
        uint64_t totalCheckpoints = 0;
        uint8_t buf[MaxEncodedSaveBytes]{};
        for (int g = 0; g < Games; g++) {
            for (int l = 0; l < Stages; l++) {
                for (int run = 0; run < 40; run++) {
                    Park p;
                    p.setDate(20261230u, TimeSource::NetworkTrusted);
                    unlockAll(p);
                    p.data.seed = nextRng(rng) | 1u;
                    p.enter();
                    p.start(g, l);
                    assert(p.playing());
                    bool down = false;
                    for (int step = 0; step < 1600 && p.playing(); step++) {
                        const uint32_t r = nextRng(rng);
                        if ((r & 7u) == 0u) {
                            down = !down;
                            if (down)
                                p.touch(true, int((r >> 8) % 320u), 44 + int((r >> 16) % 190u), tank);
                            else
                                p.touch(false, 0, 0, tank);
                        } else if (down && (r & 3u) == 0u) {
                            p.touch(true, int((r >> 8) % 320u), 44 + int((r >> 16) % 190u), tank);
                        }
                        if (p.motionGame() && (r & 15u) == 0u) {
                            const float ax = (int((r >> 20) % 21u) - 10) * 0.04f;
                            const float ay = (int((r >> 25) % 21u) - 10) * 0.04f;
                            p.sensor(ax, ay, 1.f, 5.f, 0.016f, true);
                        }
                        p.tick(0.032f);
                        assert(p.data.fieldsValid());
                        ++totalCheckpoints;
                        if ((step & 31) == 0) {
                            const size_t n = encodeSave(p.data, buf, sizeof(buf));
                            assert(n > 0u);
                            Save dec{};
                            DecodeMeta meta{};
                            assert(decodeSave(buf, n, &dec, &meta));
                            assert(!meta.roundDropped);
                            assert(dec.hasRound == p.data.hasRound);
                            if (p.playing()) p.data = dec;
                        }
                    }
                    if (down) p.touch(false, 0, 0, tank);
                    assert(p.data.fieldsValid());
                    assert(encodeSave(p.data, buf, sizeof(buf)) > 0u);
                }
            }
        }
        std::printf("  [7.2] normal play: 1920 runs %llu checkpoints OK (0 failures)\n",
                    static_cast<unsigned long long>(totalCheckpoints));
    }

    // --- Section 7.3: 1,050 Valid-CRC Illegal Business Field Fuzz Tests (15 fault classes x 70) ---
    {
        uint32_t rng = 0xF0224394u;
        const float qnan = std::numeric_limits<float>::quiet_NaN();
        const float pinf = std::numeric_limits<float>::infinity();
        const float ninf = -std::numeric_limits<float>::infinity();
        int coreRejected = 0, roundDroppedCount = 0;

        for (int cls = 0; cls < 15; cls++) {
            for (int iter = 0; iter < 70; iter++) {
                Park p;
                p.setDate(20261230u, TimeSource::NetworkTrusted);
                unlockAll(p);
                p.data.earned = 75u;
                p.data.spent = 10u;
                p.data.wins[Feed] = 4;
                p.data.toys = 0x0007u;
                const uint32_t r = nextRng(rng);
                bool expectCoreReject = false;

                switch (cls) {
                case 0: // Pairs pending moves invalid
                    p.start(Pairs, int(r % Stages));
                    p.data.r.first = 0;
                    p.data.r.second = 1;
                    p.data.r.moves = 0;
                    p.data.r.fx = 0.01f;
                    break;
                case 1: // Balance hold/score invalid
                    p.start(Balance, int(r % Stages));
                    p.data.r.t = 12.f;
                    p.data.r.hold = float(p.data.r.target()) + float(r % 5u);
                    p.data.r.score = 0;
                    break;
                case 2: // Feed combo > score
                    p.start(Feed, int(r % Stages));
                    p.data.r.score = int(r % 2u);
                    p.data.r.combo = p.data.r.score + 1 + int(r % 60000u);
                    break;
                case 3: // Illegal skin (unowned)
                    p.data.completed[Guard] = 0;
                    p.data.owned = 0;
                    p.data.skin = (r & 1u) ? 1u : 2u;
                    expectCoreReject = true;
                    break;
                case 4: // Locked stage or game
                    p.data.completed[Feed] = 0;
                    p.data.completed[Maze] = 0;
                    p.data.completed[Coins] = 0;
                    for (int g = 3; g < Games; g++) p.data.completed[g] = 0;
                    p.data.hasRound = 1;
                    p.data.r = Round{};
                    p.data.r.game = static_cast<Game>(3 + int(r % 5u));
                    p.data.r.level = 1 + int(r % 5u);
                    break;
                case 5: // Illegal game enum
                    p.start(Coins, 0);
                    p.data.r.game = static_cast<Game>(8 + int(r % 5u));
                    break;
                case 6: // Illegal actor kind
                    p.start(Grow, int(r % Stages));
                    p.data.r.a[0].kind = 3 + int(r % 10u);
                    break;
                case 7: // Duplicate/corrupt Pairs cards
                    p.start(Pairs, int(r % Stages));
                    for (int i = 0; i < 16; i++) p.data.r.cards[i] = 0;
                    break;
                case 8: // Already-won score >= target
                    p.start(Coins, int(r % Stages));
                    p.data.r.score = p.data.r.target() + int(r % 5u);
                    break;
                case 9: // Huge finite floats
                    p.start(Grow, int(r % Stages));
                    p.data.r.x = 99999.f;
                    p.data.r.a[0].v = 50000.f;
                    break;
                case 10: // NaN
                    p.start(Balance, int(r % Stages));
                    p.data.r.hold = qnan;
                    break;
                case 11: // Infinity
                    p.start(Guard, int(r % Stages));
                    p.data.r.t = (r & 1u) ? pinf : ninf;
                    break;
                case 12: // Oversized shield / slow
                    p.start(Coins, int(r % Stages));
                    p.data.r.shield = 4.5f;
                    p.data.r.slow = 3.0f;
                    break;
                case 13: // Claw stage vs item mismatch
                    p.start(Claw, int(r % Stages));
                    p.data.r.claw = (r & 1u) ? 0 : 1;
                    p.data.r.item = int(r % 6u);
                    break;
                case 14: // Inconsistent daily history
                    p.data.day = 20261230u;
                    p.data.dailyAnchorJdn = 0u;
                    p.data.dailyMask = 0ULL;
                    p.data.dailyHighJdn = 0u;
                    p.data.dailyHighMask = 0ULL;
                    expectCoreReject = true;
                    break;
                }

                auto raw = encodeRawWithValidCrc(p.data, SaveVersionV5);
                Save dec{};
                DecodeMeta meta{};
                const bool ok = decodeSave(raw.data(), raw.size(), &dec, &meta);
                if (expectCoreReject) {
                    assert(!ok);
                    ++coreRejected;
                } else {
                    assert(ok && meta.roundDropped && !dec.hasRound && dec.coreValid());
                    assert(dec.earned == 75u && dec.spent == 10u && dec.wins[Feed] == 4 && dec.toys == 0x0007u);
                    uint8_t reenc[MaxEncodedSaveBytes]{};
                    assert(encodeSave(dec, reenc, sizeof(reenc)) == IdleEncodedSaveBytes);
                    ++roundDroppedCount;
                }
            }
        }
        assert(coreRejected + roundDroppedCount == 1050);
        std::printf("  [7.3] illegal valid-CRC fuzz: 1050 cases OK (coreRejected=%d, roundDroppedWithGrowthSaved=%d)\n",
                    coreRejected, roundDroppedCount);
    }
    std::printf("[PASS] B09 state invariants, explicit recovery UI & 1920+1050 stress tests\n");
}

// ============================================================================
// B10: Real SDL2 Event Queue Simulator Input & Firmware pollTouch Contract
// ============================================================================
static void pushMouse(uint32_t type, int x, int y) {
    SDL_Event e{};
    e.type = type;
    if (type == SDL_MOUSEMOTION) {
        e.motion.x = x;
        e.motion.y = y;
    } else {
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = x;
        e.button.y = y;
    }
    assert(SDL_PushEvent(&e) == 1);
}

static void pushKey(SDL_Keycode sym) {
    SDL_Event e{};
    e.type = SDL_KEYDOWN;
    e.key.keysym.sym = sym;
    assert(SDL_PushEvent(&e) == 1);
}

static void pushWindowEvt(uint8_t wevt) {
    SDL_Event e{};
    e.type = SDL_WINDOWEVENT;
    e.window.event = wevt;
    assert(SDL_PushEvent(&e) == 1);
}

static void testB10SimulatorSdlInput() {
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);

    struct Harness {
        Scene scene{20261230};
        FishGuide guide{};
        AquariumDragGesture drag{};
        Park park{};
        SimulatorInput input{};
        int tankTouches = 0;
        int saveCalls = 0;
        bool leftButtonDownOnFocus = false;

        Harness() {
            park.setDate(20261230u, TimeSource::HostSystem);
            park.data.earned = 50u;
        }

        void drainEvents() {
            SDL_Event e{};
            while (SDL_PollEvent(&e)) {
                auto saveFn = [&]() { ++saveCalls; };
                auto tankFn = [&](const TouchPoint *pt) {
                    if (pt) ++tankTouches;
                };
                if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                    if (e.key.keysym.sym == SDLK_a) {
                        if (!park.active()) {
                            input.enterPark(park, scene, guide, drag,
                                            [&]() { park.setDate(20261230u, TimeSource::HostSystem); });
                        }
                    } else if (e.key.keysym.sym == SDLK_ESCAPE && park.active()) {
                        input.onEscapeInPark(park, scene, saveFn);
                    }
                } else if (e.type == SDL_WINDOWEVENT) {
                    if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                        input.onFocusLost(park, scene, guide, drag);
                    } else if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                        input.onFocusGained(leftButtonDownOnFocus, park, scene, guide, drag);
                    }
                } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                    input.onMouseDown(e.button.x, e.button.y, park, scene, guide, drag, false, saveFn, tankFn);
                } else if (e.type == SDL_MOUSEMOTION && input.physicalMouseDown) {
                    input.onMouseMoveOrHold(e.motion.x, e.motion.y, park, scene, guide, drag, false, saveFn, tankFn);
                } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
                    input.onMouseUp(park, scene, guide, drag, false, saveFn, tankFn);
                }
            }
        }
    };

    // Scenario 1: Exact B10 repro — A -> click Exit (12,12) -> release -> A -> FIRST click (80,75) enters Levels!
    {
        Harness h;
        pushKey(SDLK_a);
        h.drainEvents();
        assert(h.park.page == Lobby);
        pushMouse(SDL_MOUSEBUTTONDOWN, 12, 12);
        pushMouse(SDL_MOUSEBUTTONUP, 12, 12);
        h.drainEvents();
        assert(h.park.page == Closed && !h.park.held && !h.park.waitForRelease && h.tankTouches == 0);
        pushKey(SDLK_a);
        h.drainEvents();
        assert(h.park.page == Lobby && !h.park.held && !h.park.waitForRelease);
        pushMouse(SDL_MOUSEBUTTONDOWN, 80, 75);
        pushMouse(SDL_MOUSEBUTTONUP, 80, 75);
        h.drainEvents();
        assert(h.park.page == Levels && h.park.selected == Feed);
    }

    // Scenario 2: A -> Esc -> A -> FIRST click works!
    {
        Harness h;
        pushKey(SDLK_a);
        pushKey(SDLK_ESCAPE);
        pushKey(SDLK_a);
        pushMouse(SDL_MOUSEBUTTONDOWN, 80, 75);
        pushMouse(SDL_MOUSEBUTTONUP, 80, 75);
        h.drainEvents();
        assert(h.park.page == Levels);
    }

    // Scenario 3: Settings OpenPark -> Exit -> release -> OpenPark -> FIRST click works!
    {
        Harness h;
        h.input.enterPark(h.park, h.scene, h.guide, h.drag, []() {});
        pushMouse(SDL_MOUSEBUTTONDOWN, 12, 12);
        pushMouse(SDL_MOUSEBUTTONUP, 12, 12);
        h.drainEvents();
        assert(h.park.page == Closed && !h.park.needsTouchRelease());
        h.input.enterPark(h.park, h.scene, h.guide, h.drag, []() {});
        pushMouse(SDL_MOUSEBUTTONDOWN, 240, 75); // Maze tile
        pushMouse(SDL_MOUSEBUTTONUP, 240, 75);
        h.drainEvents();
        assert(h.park.page == Levels && h.park.selected == Maze);
    }

    // Scenario 4: Hold Exit button for 10 seconds (600 frames) -> ZERO tank taps/feeds, then release & re-enter works!
    {
        Harness h;
        pushKey(SDLK_a);
        pushMouse(SDL_MOUSEBUTTONDOWN, 12, 12);
        h.drainEvents();
        assert(h.park.page == Closed);
        for (int f = 0; f < 600; f++) {
            pushMouse(SDL_MOUSEMOTION, 12 + (f & 1), 12);
            h.drainEvents();
            assert(h.tankTouches == 0);
        }
        pushMouse(SDL_MOUSEBUTTONUP, 12, 12);
        h.drainEvents();
        assert(h.tankTouches == 0 && !h.park.needsTouchRelease());
        pushKey(SDLK_a);
        pushMouse(SDL_MOUSEBUTTONDOWN, 80, 75);
        pushMouse(SDL_MOUSEBUTTONUP, 80, 75);
        h.drainEvents();
        assert(h.park.page == Levels);
    }

    // Scenario 5: Hold mouse on aquarium, press A while STILL held -> guarded until real release, then 1st click works!
    {
        Harness h;
        pushMouse(SDL_MOUSEBUTTONDOWN, 160, 120);
        h.drainEvents();
        pushKey(SDLK_a);
        h.drainEvents();
        assert(h.park.page == Lobby && h.park.waitForRelease);
        pushMouse(SDL_MOUSEMOTION, 80, 75);
        h.drainEvents();
        assert(h.park.page == Lobby); // did NOT accidentally enter Levels while held!
        pushMouse(SDL_MOUSEBUTTONUP, 80, 75);
        h.drainEvents();
        assert(!h.park.needsTouchRelease());
        pushMouse(SDL_MOUSEBUTTONDOWN, 80, 75);
        pushMouse(SDL_MOUSEBUTTONUP, 80, 75);
        h.drainEvents();
        assert(h.park.page == Levels);
    }

    // Scenario 6 & 7: Focus lost while playing pauses & clears hold; focus regained with button up responds immediately
    {
        Harness h;
        pushKey(SDLK_a);
        h.drainEvents();
        h.park.start(Feed, 0);
        pushMouse(SDL_MOUSEBUTTONDOWN, 160, 120);
        h.drainEvents();
        assert(h.park.held);
        pushWindowEvt(SDL_WINDOWEVENT_FOCUS_LOST);
        h.drainEvents();
        assert(h.park.page == Pause && !h.park.held && !h.park.waitForRelease);
        h.leftButtonDownOnFocus = false;
        pushWindowEvt(SDL_WINDOWEVENT_FOCUS_GAINED);
        h.drainEvents();
        // Tap "继续" button on Pause screen (x < 160, y in [79..142])
        pushMouse(SDL_MOUSEBUTTONDOWN, 80, 110);
        pushMouse(SDL_MOUSEBUTTONUP, 80, 110);
        h.drainEvents();
        assert(h.park.page == Play);
    }

    // Scenario 8: Exit & immediate A while still held -> guarded until release; then 1st click works!
    {
        Harness h;
        pushKey(SDLK_a);
        pushMouse(SDL_MOUSEBUTTONDOWN, 12, 12);
        h.drainEvents();
        assert(h.park.page == Closed && h.input.physicalMouseDown);
        pushKey(SDLK_a);
        h.drainEvents();
        assert(h.park.page == Lobby && h.park.waitForRelease);
        pushMouse(SDL_MOUSEMOTION, 80, 75);
        h.drainEvents();
        assert(h.park.page == Lobby);
        pushMouse(SDL_MOUSEBUTTONUP, 80, 75);
        h.drainEvents();
        pushMouse(SDL_MOUSEBUTTONDOWN, 80, 75);
        pushMouse(SDL_MOUSEBUTTONUP, 80, 75);
        h.drainEvents();
        assert(h.park.page == Levels);
    }

    // Scenario 9: 1,000 consecutive enter -> Exit -> release -> re-enter -> 1st click enters Levels!
    {
        Harness h;
        for (int i = 0; i < 1000; i++) {
            pushKey(SDLK_a);
            pushMouse(SDL_MOUSEBUTTONDOWN, 12, 12);
            pushMouse(SDL_MOUSEBUTTONUP, 12, 12);
            pushKey(SDLK_a);
            pushMouse(SDL_MOUSEBUTTONDOWN, 80, 75);
            pushMouse(SDL_MOUSEBUTTONUP, 80, 75);
            h.drainEvents();
            assert(h.park.page == Levels && h.park.selected == Feed && h.tankTouches == 0);
            // Return to Lobby -> Closed for next cycle
            pushMouse(SDL_MOUSEBUTTONDOWN, 12, 12);
            pushMouse(SDL_MOUSEBUTTONUP, 12, 12);
            pushMouse(SDL_MOUSEBUTTONDOWN, 12, 12);
            pushMouse(SDL_MOUSEBUTTONUP, 12, 12);
            h.drainEvents();
            assert(h.park.page == Closed && !h.park.needsTouchRelease() && h.tankTouches == 0);
        }
    }

    // Scenario 10: Alarm pre-wake / ringing over Park Shop -> tap dismisses alarm ONLY, 0 pearls spent, no bleed-through!
    {
        Harness h;
        pushKey(SDLK_a);
        pushMouse(SDL_MOUSEBUTTONDOWN, 160, 215); // Shop button
        pushMouse(SDL_MOUSEBUTTONUP, 160, 215);
        h.drainEvents();
        assert(h.park.page == Shop);
        const uint32_t spentBefore = h.park.data.spent;
        h.scene.applyCalendarDate({2026, 12, 30});
        h.scene.setAlarm(true, 7, 0);
        h.scene.applyClockMinutes(6 * 60 + 58, false);
        h.scene.step(0.25f);
        assert(h.scene.sunriseWakeNeeded() && !h.scene.isAlarmRinging());
        // Tap right over Shop item #0 (80, 77) during sunrise pre-wake -> blocked, 0 pearls spent!
        pushMouse(SDL_MOUSEBUTTONDOWN, 80, 77);
        pushMouse(SDL_MOUSEMOTION, 80, 77);
        pushMouse(SDL_MOUSEBUTTONUP, 80, 77);
        h.drainEvents();
        assert(h.park.page == Shop && h.park.data.spent == spentBefore && h.park.data.owned == 0);
        // Now alarm rings at 07:00 -> fresh tap dismisses alarm ONLY, held motion never leaks to Shop!
        h.scene.applyClockMinutes(7 * 60 + 0, false);
        h.scene.step(0.25f);
        assert(h.scene.isAlarmRinging());
        pushMouse(SDL_MOUSEBUTTONDOWN, 80, 77);
        pushMouse(SDL_MOUSEMOTION, 80, 77);
        pushMouse(SDL_MOUSEBUTTONUP, 80, 77);
        h.drainEvents();
        assert(!h.scene.isAlarmRinging() && !h.scene.sunriseWakeNeeded());
        assert(h.park.page == Shop && h.park.data.spent == spentBefore && h.park.data.owned == 0);
    }

    // Firmware pollTouch() release-after-close contract (audit fix in aquarium.ino):
    // Pressing Exit sets page=Closed while park.needsTouchRelease()==true; physical finger lift
    // arrives when !park.active() and MUST still call park.touch(false, 0, 0, scene).
    {
        Park p;
        Scene s(20261230);
        p.enter();
        p.touch(true, 12, 12, s); // Exit Lobby
        assert(!p.active() && p.needsTouchRelease());
        // Mirror aquarium.ino pollTouch(): check park.needsTouchRelease() unconditionally on release!
        if (p.needsTouchRelease()) p.touch(false, 0, 0, s);
        assert(!p.needsTouchRelease());
        p.enter();
        p.touch(true, 80, 75, s);
        p.touch(false, 0, 0, s);
        assert(p.page == Levels);
    }

    SDL_Quit();
    std::printf("[PASS] B10 real SDL2 event input (10 scenarios + 1,000 cycles + firmware pollTouch contract)\n");
}

} // namespace

int main() {
    testB08SpawnSafetyAndAppearance();
    testB07CalendarAndTimeRecovery();
    testB09StateInvariantsAndRecovery();
    testB10SimulatorSdlInput();
    std::printf("ALL ROUND 4 PARK TESTS PASSED!\n");
    return 0;
}
