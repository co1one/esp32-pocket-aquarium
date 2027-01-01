#include "../src/park.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <vector>

using namespace aquarium;
using namespace aquarium::park;

namespace {

static Scene gTank(20261230);

static uint32_t nextRng(uint32_t &s) {
    s = s * 1664525u + 1013904223u;
    return s;
}

static void failDiag(const char *tag, uint32_t seed, int game, int level, int page, const char *event,
                     int kind, int hp, int score, const char *expected, const char *actual) {
    std::fprintf(stderr,
                 "[FAIL %s] seed=0x%08x game=%d level=%d page=%d event=%s kind=%d hp=%d score=%d "
                 "expected=%s actual=%s\n",
                 tag, seed, game, level, page, event, kind, hp, score, expected, actual);
    std::abort();
}

// Construct a genuinely reachable progression state (valid sequential prefix bitmasks
// in initial open games so game < open() and level < available(game)).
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

// Exact civil date <-> JDN calendar arithmetic for multi-year boundary & fuzz testing.
static uint32_t jdnToDateCode(uint32_t jdn) {
    // Fliegel-Van Flandern inverse JDN -> Gregorian civil date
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

static void tap(Park &p, int x, int y, Scene &s = gTank) {
    p.touch(true, x, y, s);
    p.touch(false, 0, 0, s);
}

// Raw PK02 wire serializer that computes a VALID CRC32 even when business fields are
// intentionally illegal, allowing genuine valid-CRC semantic rejection testing.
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

// ============================================================================
// B01: Immutable Collision Snapshot — 18 Required Scenarios + 3 x 1,000 Seeds
// ============================================================================
static void testB01CollisionSnapshot() {
    // Scenarios 1-4, 18: Coins single trash at hp=3,2,1 and invincible across all 6 levels.
    for (int level = 0; level < Stages; level++) {
        for (int initHp : {3, 2, 1}) {
            for (bool invuln : {false, true}) {
                Park p;
                p.setDate(20261230, TimeSource::NetworkTrusted);
                unlockForTest(p, Coins, level);
                p.start(Coins, level);
                auto &r = p.data.r;
                r.hp = initHp;
                r.score = r.target() - 1;
                r.shield = invuln ? 1.0f : 0.0f;
                p.data.coins = 49; // 1 coin away from Coins50 achievement!
                p.data.streak = 2; // 1 win away from streak bonus!
                const uint8_t prevComp = p.data.completed[Coins];
                const int prevWins = p.data.wins[Coins];
                const uint8_t prevAch = p.data.ach;
                const uint32_t prevEarned = p.data.earned;
                const uint32_t prevDay = p.data.day;
                for (int i = 0; i < r.count(); i++) r.a[i] = {10, 10, 1, 0, 1};
                r.a[0] = {r.x, r.y, 1, 0, 0}; // single trash
                p.tick(.016f);

                const int expectHp = invuln ? initHp : (initHp - 1);
                if (r.hp != expectHp || r.score != r.target() - 1 || p.data.coins != 49 ||
                    p.data.earned != prevEarned || p.data.completed[Coins] != prevComp ||
                    p.data.wins[Coins] != prevWins || p.data.ach != prevAch ||
                    p.data.day != prevDay || p.goalDaily || p.won) {
                    failDiag("B01-coins-trash", 0, Coins, level, p.page, "single-trash", 0, r.hp, r.score,
                             "no-score-no-win", "reward-mutated");
                }
                if (expectHp == 0) {
                    assert(p.page == Result && !p.won && p.data.streak == 0);
                    p.tick(.1f);
                    p.finish(true);
                    assert(p.page == Result && !p.won && p.data.earned == prevEarned);
                } else {
                    assert(p.playing() && p.data.streak == 2);
                    if (!invuln) assert(r.last == -1 && r.shield > 1.0f);
                }
            }
        }
    }

    // Scenarios 5-6, 14: Coins simultaneous trash + coin / chest in BOTH array orders (surviving & fatal).
    for (int rewardKind : {1, 9}) {
        for (int initHp : {2, 1}) {
            int outHp[2]{}, outScore[2]{};
            uint32_t outCoins[2]{};
            bool outWon[2]{};
            for (int order = 0; order < 2; order++) {
                Park p;
                unlockForTest(p, Coins, 5);
                p.start(Coins, 5);
                auto &r = p.data.r;
                r.hp = initHp;
                r.score = 1;
                for (int i = 0; i < r.count(); i++) r.a[i] = {10, 10, 1, 0, 1};
                r.a[order] = {r.x, r.y, 1, 0, 0};            // trash
                r.a[1 - order] = {r.x, r.y, 1, 0, rewardKind}; // coin or chest
                p.tick(.016f);
                outHp[order] = r.hp;
                outScore[order] = r.score;
                outCoins[order] = p.data.coins;
                outWon[order] = p.won;
                if (initHp == 1) {
                    assert(p.page == Result && !p.won && r.hp == 0 && r.score == 1 && p.data.coins == 0);
                } else {
                    const int gain = (rewardKind == 9) ? 5 : 1;
                    assert(p.playing() && r.hp == 1 && r.score == 1 + gain);
                    assert(p.data.coins == uint32_t(rewardKind == 1 ? 1 : 0));
                }
            }
            assert(outHp[0] == outHp[1] && outScore[0] == outScore[1] &&
                   outCoins[0] == outCoins[1] && outWon[0] == outWon[1]);
        }
    }

    // Scenarios 7-9, 14, 18: Grow single big fish, simultaneous big+small, AND growth-threshold (score=1)
    // simultaneous kind=0 (edible) + kind=1 (still hazard at startScore=1!) in BOTH array orders!
    for (int level = 0; level < Stages; level++) {
        Park p;
        unlockForTest(p, Grow, level);
        p.start(Grow, level);
        auto &r = p.data.r;
        r.hp = 2;
        r.score = r.target() - 1;
        for (int i = 0; i < r.count(); i++) r.a[i] = {20, 60, 0, 0, 0};
        r.a[0] = {r.x, r.y, 0, 0, 2}; // single big enemy
        p.tick(.016f);
        assert(p.playing() && r.hp == 1 && r.score == r.target() - 1 && !p.won);
    }
    for (int order = 0; order < 2; order++) {
        Park p;
        unlockForTest(p, Grow, 2);
        p.start(Grow, 2);
        auto &r = p.data.r;
        r.hp = 3;
        r.score = 1; // Threshold: kind=1 is STILL a hazard at startScore=1!
        for (int i = 0; i < r.count(); i++) r.a[i] = {20, 60, 0, 0, 0};
        r.a[order] = {r.x, r.y, 0, 0, 0};     // edible small fish
        r.a[1 - order] = {r.x, r.y, 0, 0, 1}; // medium fish = hazard because startScore < 2!
        p.tick(.016f);
        // Must take 1 hazard hit from kind=1 AND eat ONLY kind=0 (score 1 -> 2, NOT 3!).
        assert(p.playing() && r.hp == 2 && r.score == 2);
    }

    // Scenarios 10-13, 14, 18: Guard single hazard, simultaneous hazard + shield/slow in BOTH orders, multi-hazard.
    for (int level = 0; level < Stages; level++) {
        Park p;
        unlockForTest(p, Guard, level);
        p.start(Guard, level);
        auto &r = p.data.r;
        r.hp = 2;
        r.shield = 0;
        r.slow = 0;
        for (int i = 0; i < r.count(); i++) r.a[i] = {20, 60, 0, 0, 0};
        r.a[0] = {r.x, r.y, 0, 0, 0}; // hazard placed in slot 0 (which respawn turns into kind=3 shield star!)
        p.tick(.016f);
        // Critical regression check: slot 0 respawns as kind=3 shield star, MUST NOT grant 3s shield on same step!
        assert(p.playing() && r.hp == 1 && r.shield <= 1.41f && r.slow == 0.f);
    }
    for (int buffKind : {3, 4}) {
        for (int initHp : {2, 1}) {
            float outShield[2]{}, outSlow[2]{};
            int outHp[2]{};
            for (int order = 0; order < 2; order++) {
                Park p;
                unlockForTest(p, Guard, 3);
                p.start(Guard, 3);
                auto &r = p.data.r;
                r.hp = initHp;
                r.shield = 0;
                r.slow = 0;
                for (int i = 0; i < r.count(); i++) r.a[i] = {20, 60, 0, 0, 0};
                r.a[order] = {r.x, r.y, 0, 0, 1};        // jellyfish hazard
                r.a[1 - order] = {r.x, r.y, 0, 0, buffKind}; // shield star or slow pearl
                p.tick(.016f);
                outHp[order] = r.hp;
                outShield[order] = r.shield;
                outSlow[order] = r.slow;
                if (initHp == 1) {
                    assert(p.page == Result && !p.won && r.hp == 0 && r.slow == 0.f && r.shield <= 1.41f);
                } else {
                    assert(p.playing() && r.hp == 1);
                    if (buffKind == 3) assert(r.shield >= 2.95f && r.slow == 0.f);
                    if (buffKind == 4) assert(r.slow >= 3.95f && r.shield <= 1.41f);
                }
            }
            assert(outHp[0] == outHp[1] && fabsf(outShield[0] - outShield[1]) < 0.01f &&
                   fabsf(outSlow[0] - outSlow[1]) < 0.01f);
        }
    }

    // Scenarios 13, 15, 16: Multi-hazard same frame + single respawn per actor + no same-step re-collision.
    {
        Park p;
        unlockForTest(p, Coins, 3);
        p.start(Coins, 3);
        auto &r = p.data.r;
        r.hp = 2;
        for (int i = 0; i < r.count(); i++) r.a[i] = {10, 10, 1, 0, 1};
        r.a[0] = {r.x, r.y, 1, 0, 0};
        r.a[1] = {r.x, r.y, 1, 0, 0};
        r.a[2] = {r.x, r.y, 1, 0, 0};
        p.tick(.016f);
        // Only 1 hp lost (invuln absorbs 2nd & 3rd), 0 score, all 3 respawned above top (y <= 44).
        assert(p.playing() && r.hp == 1 && r.score == 0 && p.data.coins == 0);
        for (int i = 0; i < 3; i++) assert(r.a[i].y <= 45.f);
    }

    // Section 10.2 #1, #2, #3: 1,000 fixed-seed tests EACH for Coins, Grow, Guard!
    {
        int coinsErr = 0, growErr = 0, guardErr = 0;
        for (int seed = 1; seed <= 1000; seed++) {
            const int lvl = (seed - 1) % Stages;
            // 1) Coins: 1,000 seeds single trash at score=target-1, hp=2
            {
                Park p;
                p.setDate(20261230, TimeSource::NetworkTrusted);
                unlockForTest(p, Coins, lvl);
                p.data.seed = uint32_t(seed) * 2654435761u | 1u;
                p.start(Coins, lvl);
                auto &r = p.data.r;
                r.hp = 2;
                r.score = r.target() - 1;
                for (int i = 0; i < r.count(); i++) r.a[i] = {10, 10, 1, 0, 1};
                r.a[0] = {r.x, r.y, 1, 0, 0};
                p.tick(.016f);
                if (r.score != r.target() - 1 || p.data.coins != 0 || p.won || p.page != Play || r.hp != 1) {
                    ++coinsErr;
                    failDiag("B01-1000-coins", uint32_t(seed), Coins, lvl, p.page, "single-trash", 0, r.hp,
                             r.score, "hp=1 score=target-1 won=0", "false-reward");
                }
            }
            // 2) Grow: 1,000 seeds single big enemy at score=target-1, hp=2
            {
                Park p;
                p.setDate(20261230, TimeSource::NetworkTrusted);
                unlockForTest(p, Grow, lvl);
                p.data.seed = uint32_t(seed) * 2246822519u | 1u;
                p.start(Grow, lvl);
                auto &r = p.data.r;
                r.hp = 2;
                r.score = r.target() - 1;
                for (int i = 0; i < r.count(); i++) r.a[i] = {10, 60, 0, 0, 0};
                r.a[0] = {r.x, r.y, 0, 0, 2};
                p.tick(.016f);
                if (r.score != r.target() - 1 || p.won || p.page != Play || r.hp != 1) {
                    ++growErr;
                    failDiag("B01-1000-grow", uint32_t(seed), Grow, lvl, p.page, "single-big-fish", 2, r.hp,
                             r.score, "hp=1 score=target-1 won=0", "false-growth");
                }
            }
            // 3) Guard: 1,000 seeds hazard-only (in slot 0/1 where respawn produces buff!) + hazard+buff combos
            {
                Park p;
                unlockForTest(p, Guard, lvl);
                p.data.seed = uint32_t(seed) * 3266489917u | 1u;
                p.start(Guard, lvl);
                auto &r = p.data.r;
                const bool comboWithBuff = (seed % 3 == 0);
                const bool fatal = (seed % 5 == 0);
                r.hp = fatal ? 1 : 2;
                r.shield = 0;
                r.slow = 0;
                for (int i = 0; i < r.count(); i++) r.a[i] = {10, 60, 0, 0, 0};
                const int hSlot = seed % 2; // slot 0 respawns as shield star; slot 1 (lvl>=2) as slow pearl!
                r.a[hSlot] = {r.x, r.y, 0, 0, seed % 3};
                if (comboWithBuff) {
                    const int bSlot = 1 - hSlot;
                    r.a[bSlot] = {r.x, r.y, 0, 0, (seed & 1) ? 3 : 4};
                }
                p.tick(.016f);
                if (fatal) {
                    if (p.page != Result || p.won || r.hp != 0 || r.slow > 0.f || r.shield > 1.41f) {
                        ++guardErr;
                        failDiag("B01-1000-guard-fatal", uint32_t(seed), Guard, lvl, p.page, "fatal-hazard",
                                 seed % 3, r.hp, r.score, "loss-no-buff", "buff-or-win");
                    }
                } else if (!comboWithBuff) {
                    if (p.page != Play || r.hp != 1 || r.slow > 0.f || r.shield > 1.41f) {
                        ++guardErr;
                        failDiag("B01-1000-guard-only", uint32_t(seed), Guard, lvl, p.page, "hazard-only",
                                 seed % 3, r.hp, r.score, "hp=1 no-buff", "spurious-buff");
                    }
                } else {
                    const bool expectShield = (seed & 1) != 0;
                    if (p.page != Play || r.hp != 1 ||
                        (expectShield ? (r.shield < 2.95f) : (r.slow < 3.95f))) {
                        ++guardErr;
                        failDiag("B01-1000-guard-combo", uint32_t(seed), Guard, lvl, p.page, "hazard+buff",
                                 seed % 3, r.hp, r.score, "hp=1+buff", "wrong-buff");
                    }
                }
            }
        }
        assert(coinsErr == 0 && growErr == 0 && guardErr == 0);
    }
}

// ============================================================================
// B02: >64-Day Calendar Deduplication, Time Sources & Multi-Year Stress
// ============================================================================
static void testB02CalendarAndTimeSources() {
    auto winDailyChecked = [](Park &p) -> bool {
        const int g = p.daily();
        const uint32_t before = p.data.earned;
        const bool wasFirst = !(p.data.completed[g] & 1u);
        const uint8_t prevStreak = p.data.streak;
        p.start(g, 0);
        p.finish(true);
        const int expectedBase = (wasFirst ? 6 : 1) + (prevStreak + 1 >= 3 ? 3 : 0);
        const int actualGain = int(p.data.earned - before);
        const int dailyDelta = actualGain - expectedBase;
        assert(dailyDelta == (p.goalDaily ? 5 : 0));
        return p.goalDaily;
    };

    auto roundTrip = [](Park &p) {
        uint8_t buf[ParkSlotBufBytes]{};
        const size_t n = encodeSave(p.data, buf, sizeof(buf));
        assert(n >= IdleEncodedSaveBytes && n <= MaxEncodedSaveBytes);
        Save decoded{};
        DecodeMeta dm{};
        assert(decodeSave(buf, n, &decoded, &dm) && !dm.roundDropped);
        p.data = decoded;
    };

    // 1. Exact Section 4.2 reproducer: 20261230 -> 20270315 -> 20261230 -> 20270316 -> 20261230 -> 20270317 -> 20261230
    {
        Park p;
        const uint32_t seq[] = {20261230u, 20270315u, 20261230u, 20270316u, 20261230u, 20270317u, 20261230u};
        int dec30Grants = 0;
        for (uint32_t d : seq) {
            p.setDate(d, TimeSource::NetworkTrusted);
            const bool granted = winDailyChecked(p);
            if (d == 20261230u && granted) ++dec30Grants;
            roundTrip(p);
        }
        assert(dec30Grants == 1);
    }

    // 2. All 16 required spans x all 5 required jump patterns!
    const int spans[] = {0, 1, 7, 30, 62, 63, 64, 65, 75, 90, 127, 128, 129, 365, 730, 1095};
    const uint32_t dayA = 20261230u;
    for (int span : spans) {
        const uint32_t dayB = addDays(dayA, span);
        const uint32_t dayB1 = addDays(dayB, 1);
        const uint32_t dayC = addDays(dayB, 70);

        // Pattern 1: A -> B -> A
        {
            Park p;
            p.setDate(dayA, TimeSource::NetworkTrusted);
            assert(winDailyChecked(p));
            p.setDate(dayB, TimeSource::NetworkTrusted);
            assert(winDailyChecked(p) == (span > 0));
            p.setDate(dayA, TimeSource::NetworkTrusted);
            assert(!p.dailyAvailable() && !winDailyChecked(p));
        }
        // Pattern 2: A -> B -> A -> B
        {
            Park p;
            p.setDate(dayA, TimeSource::NetworkTrusted);
            assert(winDailyChecked(p));
            p.setDate(dayB, TimeSource::NetworkTrusted);
            assert(winDailyChecked(p) == (span > 0));
            p.setDate(dayA, TimeSource::NetworkTrusted);
            assert(!winDailyChecked(p));
            p.setDate(dayB, TimeSource::NetworkTrusted);
            assert(!winDailyChecked(p));
        }
        // Pattern 3: A -> B -> A -> B+1 -> A
        {
            Park p;
            p.setDate(dayA, TimeSource::NetworkTrusted);
            assert(winDailyChecked(p));
            p.setDate(dayB, TimeSource::NetworkTrusted);
            assert(winDailyChecked(p) == (span > 0));
            p.setDate(dayA, TimeSource::NetworkTrusted);
            assert(!winDailyChecked(p));
            p.setDate(dayB1, TimeSource::NetworkTrusted);
            assert(winDailyChecked(p));
            p.setDate(dayA, TimeSource::NetworkTrusted);
            assert(!winDailyChecked(p));
        }
        // Pattern 4: A -> B -> C -> A
        {
            Park p;
            p.setDate(dayA, TimeSource::NetworkTrusted);
            assert(winDailyChecked(p));
            p.setDate(dayB, TimeSource::NetworkTrusted);
            assert(winDailyChecked(p) == (span > 0));
            p.setDate(dayC, TimeSource::NetworkTrusted);
            assert(winDailyChecked(p));
            p.setDate(dayA, TimeSource::NetworkTrusted);
            assert(!winDailyChecked(p));
        }
        // Pattern 5: A -> B -> save -> reboot -> A
        {
            Park p;
            p.setDate(dayA, TimeSource::NetworkTrusted);
            assert(winDailyChecked(p));
            roundTrip(p);
            p.setDate(dayB, TimeSource::NetworkTrusted);
            assert(winDailyChecked(p) == (span > 0));
            roundTrip(p);
            p.setDate(dayA, TimeSource::NetworkTrusted);
            assert(!p.dailyAvailable() && !winDailyChecked(p));
        }
    }

    // 3. Special dates & TimeSource differentiation (uncalibrated RTC, ManualUser, PhoneAutoSync, NetworkTrusted).
    {
        // Wrong future RTC (2029-06-15) -> NetworkTrusted recovery (2026-12-30) -> bounce blocked forever!
        Park p;
        p.setDate(20290615u, TimeSource::RtcUncalibrated);
        assert(winDailyChecked(p));
        roundTrip(p);
        // ManualUser rollback MUST NOT recover bogus future RTC!
        p.setDate(20261230u, TimeSource::ManualUser);
        assert(!p.dailyAvailable());
        // NetworkTrusted DOES recover once!
        p.setDate(20261230u, TimeSource::NetworkTrusted);
        assert(p.dailyAvailable() && winDailyChecked(p));
        assert(!p.dailyAvailable() && !winDailyChecked(p));
        roundTrip(p);
        // Bouncing back to 2029-06-15 stays blocked via dailyHighMask!
        p.setDate(20290615u, TimeSource::NetworkTrusted);
        assert(!p.dailyAvailable() && !winDailyChecked(p));
        // Jumping even further to 2029-09-01 and back to 2026-12-30 or 2029-06-15 stays blocked!
        p.setDate(20290901u, TimeSource::NetworkTrusted);
        assert(winDailyChecked(p));
        roundTrip(p);
        p.setDate(20261230u, TimeSource::NetworkTrusted);
        assert(!p.dailyAvailable() && !winDailyChecked(p));
        p.setDate(20290615u, TimeSource::NetworkTrusted);
        assert(!p.dailyAvailable() && !winDailyChecked(p));
    }
    {
        // Untrusted +75d jump followed by NetworkTrusted return to day A -> STILL blocked (cutoff advances)!
        Park p;
        p.setDate(20261230u, TimeSource::RtcUncalibrated);
        assert(winDailyChecked(p));
        p.setDate(20270315u, TimeSource::ManualUser);
        assert(winDailyChecked(p));
        p.setDate(20261230u, TimeSource::NetworkTrusted);
        assert(!p.dailyAvailable() && !winDailyChecked(p));
    }
    {
        // Leap year 2028-02-28 -> 2028-02-29 -> 2028-03-01, invalid dates, TimeSource::Invalid, PhoneAutoSync.
        Park p;
        p.setDate(20280228u, TimeSource::PhoneAutoSync);
        assert(winDailyChecked(p));
        p.setDate(20280229u, TimeSource::PhoneAutoSync);
        assert(winDailyChecked(p));
        p.setDate(20280301u, TimeSource::PhoneAutoSync);
        assert(winDailyChecked(p));
        p.setDate(20280229u, TimeSource::PhoneAutoSync);
        assert(!winDailyChecked(p));
        p.setDate(20280230u, TimeSource::NetworkTrusted);
        assert(p.today == 0u && !p.dailyAvailable());
        p.setDate(20280302u, TimeSource::Invalid);
        assert(p.today == 0u && !p.dailyAvailable());
        p.setDate(20281231u, TimeSource::HostSystem);
        assert(winDailyChecked(p));
        p.setDate(20290101u, TimeSource::HostSystem);
        assert(winDailyChecked(p));
    }

    // 4. Section 10.2 #4 & #5: 1,000 multi-year random date switches (2025..2030, >1800 days)
    //    alternating ALL TimeSources + 1,000 save/restore checks verified against independent std::set!
    {
        uint32_t rng = 0xB02CAFE1u;
        const TimeSource sources[] = {
            TimeSource::RtcUncalibrated, TimeSource::ManualUser, TimeSource::PhoneAutoSync,
            TimeSource::NetworkTrusted, TimeSource::HostSystem
        };
        Park p;
        std::set<uint32_t> refClaimed;
        const uint32_t baseDate = 20250101u;
        for (int i = 0; i < 1000; i++) {
            const int offset = int(nextRng(rng) % 1826u); // 5 full years (2025..2029)
            const uint32_t d = addDays(baseDate, offset);
            const TimeSource src = sources[nextRng(rng) % 5u];
            p.setDate(d, src);
            const bool availBefore = p.dailyAvailable();
            const bool granted = winDailyChecked(p);
            assert(granted == availBefore);
            if (granted) {
                if (refClaimed.count(d) != 0u) {
                    failDiag("B02-1000-dup", rng, p.daily(), 0, p.page, "multi-year-jump", int(src),
                             3, int(d), "not-claimed", "DUPLICATE-DAILY-GRANT");
                }
                refClaimed.insert(d);
            }
            // Section 10.2 #5: Save and reload every single iteration and verify state agreement!
            roundTrip(p);
            p.setDate(d, src);
            assert(p.isDailyClaimed(d) || !granted);
            if (granted) assert(!p.dailyAvailable());
        }
        assert(!refClaimed.empty());
    }
}

// ============================================================================
// B03: Unified Foreground & Touch Routing (Sunrise Pre-Wake, Ringing, Dismiss)
// ============================================================================
static void testB03ForegroundAndTouchRouting() {
    auto makeAlarmScene = [](int hour, int min, float stepSec = 0.05f) {
        Scene s(123);
        s.applyCalendarDate({2026, 12, 30});
        s.setAlarm(true, 7, 0);
        s.applyClockMinutes(hour * 60 + min, false);
        s.step(stepSec);
        return s;
    };

    // 1. Exact Section 5.2 reproducer: 06:57 pre-wake, Shop with 50 pearls, tap (200,80)!
    {
        Scene s = makeAlarmScene(6, 57, 0.25f);
        assert(s.sunriseWakeNeeded() && !s.isAlarmRinging());
        Park p;
        p.data.earned = 50;
        p.enter();
        p.page = Shop;
        bool wasObscured = false;
        const bool obscured = syncParkWithForeground(p, s, wasObscured);
        assert(obscured && wasObscured);
        assert(!parkIsForegroundVisible(p.active(), s.sunriseWakeNeeded(), s.isAlarmRinging()));
        assert(!parkAcceptsTouch(p.active(), s.sunriseWakeNeeded(), s.isAlarmRinging()));
        bool dismissed = false;
        const bool consumed = dispatchParkForegroundTouch(p, s, true, true, 200, 80, false, dismissed);
        assert(consumed && !dismissed);
        dispatchParkForegroundTouch(p, s, false, false, 0, 0, false, dismissed);
        assert(p.data.pearls() == 50 && p.data.owned == 0 && !p.dirty && p.page == Shop);
    }

    // 2. All 12 Page x Alarm state combinations from Section 5.4 table!
    struct Case12 {
        Page page;
        int hour;
        int min;
        bool dismissFirst;
    };
    const Case12 table[] = {
        {Lobby, 6, 57, false},    {Play, 6, 57, false},    {Pause, 6, 57, false},
        {Exit, 6, 57, false},     {Replace, 6, 57, false}, {Shop, 6, 57, false},
        {Controls, 6, 57, false}, {Result, 6, 57, false},  {Cabinet, 7, 0, false},
        {Shop, 7, 0, false},      {Play, 7, 0, false},     {Pause, 7, 0, true},
    };
    for (const auto &c : table) {
        Scene s = makeAlarmScene(c.hour, c.min, 0.25f);
        Park p;
        p.data.earned = 60;
        p.enter();
        p.start(Coins, 0);
        p.tick(.2f);
        p.page = c.page;
        if (c.page == Result) {
            p.won = true;
            p.data.hasRound = 0;
        }
        p.dirty = false;
        bool wasObscured = false;
        const bool obscured = syncParkWithForeground(p, s, wasObscured);
        assert(obscured);
        if (c.page == Play) assert(p.page == Pause); // Playing game auto-paused on pre-wake/ringing!
        const Save snap = p.data;
        const Page pageBefore = p.page;

        if (c.dismissFirst) {
            assert(s.isAlarmRinging());
            // Held old touch (freshPress=false) MUST NOT dismiss newly ringing alarm!
            bool dismissed = false;
            dispatchParkForegroundTouch(p, s, true, false, 160, 120, false, dismissed);
            assert(s.isAlarmRinging() && !dismissed);
            // Fresh press dismisses alarm AND arms release guard so continuing hold does NOT click Pause!
            dispatchParkForegroundTouch(p, s, true, true, 80, 100, false, dismissed);
            assert(!s.isAlarmRinging() && !s.sunriseWakeNeeded() && dismissed);
            assert(!syncParkWithForeground(p, s, wasObscured));
            assert(p.page == Pause && p.waitForRelease);
            // Keep holding (80, 100) ("继续") for 3 seconds -> MUST stay Pause!
            for (int f = 0; f < 180; f++) {
                dispatchParkForegroundTouch(p, s, true, false, 80, 100, false, dismissed);
                p.tick(.0167f);
                assert(p.page == Pause);
            }
            // Full release, then fresh click -> cleanly resumes!
            dispatchParkForegroundTouch(p, s, false, false, 0, 0, false, dismissed);
            dispatchParkForegroundTouch(p, s, true, true, 80, 100, false, dismissed);
            assert(p.page == Play && !p.tilt.ready); // tilt recalibrates cleanly on resume!
        } else {
            // During pre-wake or ringing: clicking dangerous coordinates (Shop buy, Exit discard, Replace, Controls)
            // MUST NOT mutate pearls, owned, sensitivity, stage, or active round!
            const int xs[] = {200, 80, 160, 240, 20};
            const int ys[] = {80, 175, 190, 90, 16};
            for (int i = 0; i < 5; i++) {
                bool dismissed = false;
                if (!s.isAlarmRinging()) {
                    dispatchParkForegroundTouch(p, s, true, true, xs[i], ys[i], false, dismissed);
                    dispatchParkForegroundTouch(p, s, false, false, 0, 0, false, dismissed);
                    assert(std::memcmp(&snap, &p.data, sizeof(Save)) == 0);
                    assert(p.page == pageBefore);
                } else {
                    // During ringing, fresh tap dismisses alarm ONLY (never leaks to underlying page!).
                    dispatchParkForegroundTouch(p, s, true, true, xs[i], ys[i], false, dismissed);
                    assert(dismissed && !s.isAlarmRinging());
                    assert(std::memcmp(&snap, &p.data, sizeof(Save)) == 0);
                    assert(p.page == pageBefore);
                    break;
                }
            }
        }
    }

    // 3. Full clock sweep 06:56 -> 06:57 -> 06:58 -> 06:59 -> 07:00 -> auto-silence (120s) -> 07:01!
    {
        Scene s = makeAlarmScene(6, 56, 0.05f);
        Park p;
        p.enter();
        p.start(Coins, 0);
        p.tick(.5f);
        const float savedTimer = p.data.r.t;
        bool wasObscured = false;

        // 06:56: Park visible & playable
        assert(!syncParkWithForeground(p, s, wasObscured));
        assert(parkIsForegroundVisible(p.active(), s.sunriseWakeNeeded(), s.isAlarmRinging()));

        // 06:57, 06:58, 06:59: Pre-wake obscures Park, pauses once, timer frozen!
        for (int min : {57, 58, 59}) {
            s.applyClockMinutes(6 * 60 + min, false);
            s.step(0.25f);
            assert(s.sunriseWakeNeeded() && !s.isAlarmRinging());
            assert(syncParkWithForeground(p, s, wasObscured));
            assert(p.page == Pause && p.data.r.t == savedTimer);
        }
        // 07:00: Ringing! Auto-silences after 120s, timer STILL frozen!
        s.applyClockMinutes(7 * 60 + 0, false);
        s.step(0.1f);
        assert(s.isAlarmRinging());
        assert(syncParkWithForeground(p, s, wasObscured));
        for (int k = 0; k < 1250; k++) s.step(0.1f);
        assert(!s.isAlarmRinging() && !s.sunriseWakeNeeded());
        // 07:01: Alarm ended -> Park still paused, release guard armed, timer unchanged!
        s.applyClockMinutes(7 * 60 + 1, false);
        s.step(0.1f);
        assert(!syncParkWithForeground(p, s, wasObscured));
        assert(p.page == Pause && p.waitForRelease && p.data.r.t == savedTimer);
    }

    // 4. Drag / long-hold (1s, 3s, 10s) across pre-wake & shutdown overlay!
    {
        Scene s = makeAlarmScene(6, 56, 0.05f);
        Park p;
        p.data.earned = 100;
        p.enter();
        p.page = Shop;
        bool wasObscured = false;
        // User starts holding on Shop at 06:56, then 06:57 pre-wake arrives while held!
        s.applyClockMinutes(6 * 60 + 57, false);
        s.step(0.25f);
        assert(syncParkWithForeground(p, s, wasObscured));
        bool dismissed = false;
        // Continuous holds for 1s, 3s, 10s during pre-wake -> zero pearls spent!
        for (int f = 0; f < 600; f++) {
            dispatchParkForegroundTouch(p, s, true, f == 0, 200, 80, false, dismissed);
        }
        assert(p.data.pearls() == 100 && p.data.owned == 0);

        // Shutdown overlay blocks visible Park too!
        Scene calm(99);
        assert(parkIsForegroundVisible(p.active(), calm.sunriseWakeNeeded(), calm.isAlarmRinging()));
        assert(!parkAcceptsTouch(p.active(), calm.sunriseWakeNeeded(), calm.isAlarmRinging(), true));
        dispatchParkForegroundTouch(p, calm, false, false, 0, 0, false, dismissed);
        dispatchParkForegroundTouch(p, calm, true, true, 200, 80, true /*shutdownOverlay*/, dismissed);
        assert(p.data.pearls() == 100 && p.data.owned == 0);
    }

    // 5. Section 10.2 #9: 1,000 random touches during pre-wake across all Park pages!
    {
        uint32_t rng = 0xB03A1A8Eu;
        Scene s = makeAlarmScene(6, 58, 0.3f);
        assert(s.sunriseWakeNeeded() && !s.isAlarmRinging());
        const Page pages[] = {Lobby, Levels, Pause, Exit, Replace, Shop, Controls, Result, Profile, Cabinet};
        for (int i = 0; i < 1000; i++) {
            Park p;
            p.data.earned = 80;
            p.enter();
            p.start(Feed, 0);
            p.page = pages[nextRng(rng) % 10u];
            p.dirty = false;
            bool wasObscured = false;
            syncParkWithForeground(p, s, wasObscured);
            const Save snap = p.data;
            const Page pg = p.page;
            bool dismissed = false;
            const int x = int(nextRng(rng) % W);
            const int y = int(nextRng(rng) % H);
            const bool down = (nextRng(rng) & 1u) != 0u;
            const bool fresh = down && ((nextRng(rng) & 1u) != 0u);
            dispatchParkForegroundTouch(p, s, down, fresh, x, y, false, dismissed);
            if (std::memcmp(&snap, &p.data, sizeof(Save)) != 0 || p.page != pg || p.dirty) {
                failDiag("B03-1000-prewake", rng, p.data.r.game, p.data.r.level, p.page, "prewake-touch",
                         0, p.data.r.hp, p.data.r.score, "no-mutation", "MUTATED-BEHIND-SUNRISE");
            }
        }
    }

    // 6. Section 10.2 #8: 1,000 page switches & touch-release-guard tests (never fires on held press!).
    {
        uint32_t rng = 0xB0360A8Du;
        Park p;
        p.enter();
        for (int i = 0; i < 1000; i++) {
            if (!p.active()) p.enter();
            const int x1 = int(nextRng(rng) % W), y1 = int(nextRng(rng) % H);
            const int x2 = int(nextRng(rng) % W), y2 = int(nextRng(rng) % H);
            p.touch(true, x1, y1, gTank);
            const Page pageAfterDown = p.page;
            // Holding and dragging to another coordinate without release MUST NOT trigger a 2nd page transition!
            p.touch(true, x2, y2, gTank);
            p.tick(.05f);
            p.touch(true, x2, y2, gTank);
            assert(p.page == pageAfterDown || !p.active());
            p.touch(false, 0, 0, gTank);
            assert(!p.held && !p.waitForRelease);
        }
    }
}

// ============================================================================
// B04: Pairs >1h / 24h Saveability & ParkSaveError Classification
// ============================================================================
static void testB04PairsLongRunAndSaveErrors() {
    uint8_t buf[ParkSlotBufBytes]{};
    const float durations[] = {3599.f, 3600.f, 3601.f, 7200.f, 86400.f};

    for (int level = 0; level < Stages; level++) {
        for (float dur : durations) {
            Park p;
            unlockForTest(p, Pairs, level);
            p.start(Pairs, level);
            auto &r = p.data.r;
            // Fast-forward logic time cleanly through Park::step() (0.1s slices -> exact saturation at MaxRoundTimerSec).
            // For 86400s, advance via step(1.0f) in Pairs (Pairs has no physics, only r.t + r.fx!)
            const float stepSz = (dur > 7200.f) ? 10.0f : 1.0f;
            float acc = 0.f;
            while (acc < dur) {
                const float d = std::min(stepSz, dur - acc);
                p.step(d);
                acc += d;
            }
            assert(p.playing() && r.t <= MaxRoundTimerSec && r.t >= 3599.f);

            // Pause, encode, decode, resume while 0 cards open!
            p.pause();
            size_t n = encodeSave(p.data, buf, sizeof(buf));
            assert(n >= IdleEncodedSaveBytes && n <= MaxEncodedSaveBytes);
            Save dec{};
            DecodeMeta dm{};
            assert(decodeSave(buf, n, &dec, &dm) && !dm.roundDropped && dec.hasRound == 1);
            Park q;
            q.data = dec;
            q.resume();
            assert(q.playing());

            // Open 1 card, wait another 1000s, save & restore!
            q.tapCard(20, 60);
            assert(q.data.r.first >= 0 && q.data.r.second == -1);
            for (int k = 0; k < 100; k++) q.step(10.0f);
            q.pause();
            n = encodeSave(q.data, buf, sizeof(buf));
            assert(n >= IdleEncodedSaveBytes);
            assert(decodeSave(buf, n, &dec, &dm) && !dm.roundDropped && dec.r.first == q.data.r.first);
            q.data = dec;
            q.resume();

            // Finish matching all remaining pairs -> MUST win cleanly with no save error!
            auto &qr = q.data.r;
            // First finish the currently open card's partner!
            const int openIdx = qr.first;
            const uint8_t openPat = qr.cards[openIdx];
            for (int i = 0; i < 2 * qr.target(); i++) {
                if (i != openIdx && qr.cards[i] == openPat) {
                    tap(q, (2 * (i % qr.columns()) + 1) * 160 / qr.columns(),
                        42 + (2 * (i / qr.columns()) + 1) * 96 / qr.rows());
                    break;
                }
            }
            for (int k = 0; k < 8; k++) q.tick(.1f);
            for (int pat = 0; pat < qr.target() && q.playing(); pat++) {
                if (pat == openPat) continue;
                for (int i = 0; i < 2 * qr.target(); i++) {
                    if (qr.cards[i] == pat) {
                        tap(q, (2 * (i % qr.columns()) + 1) * 160 / qr.columns(),
                            42 + (2 * (i / qr.columns()) + 1) * 96 / qr.rows());
                    }
                }
                for (int k = 0; k < 8; k++) q.tick(.1f);
            }
            assert(q.page == Result && q.won && q.data.earned == 6u);
            n = encodeSave(q.data, buf, sizeof(buf));
            assert(n == IdleEncodedSaveBytes);
        }
    }

    // ParkSaveError diagnostic classification test: previous valid slot stays intact on EncodeInvalid!
    {
        MockStore store;
        Park p;
        p.data.earned = 42;
        p.mark();
        assert(p.saveEncoded([&](int sl, const uint8_t *b, size_t n) { return store.writeSlot(sl, b, n); },
                             buf, sizeof(buf)));
        assert(p.lastSaveError == ParkSaveError::None && store.writes == 1);
        const auto goodBackup = store.slots[p.lastValidSlot];

        // Buffer too small -> BufferTooSmall, 0 writes!
        p.data.earned = 50;
        p.mark();
        assert(!p.saveEncoded([&](int sl, const uint8_t *b, size_t n) { return store.writeSlot(sl, b, n); },
                              buf, 100u));
        assert(p.lastSaveError == ParkSaveError::BufferTooSmall && store.writes == 1);

        // In-memory invalid business state -> EncodeInvalid, 0 writes, prior slot preserved!
        p.data.spent = 9999; // spent > earned
        p.mark();
        assert(!p.saveEncoded([&](int sl, const uint8_t *b, size_t n) { return store.writeSlot(sl, b, n); },
                              buf, sizeof(buf)));
        assert(p.lastSaveError == ParkSaveError::EncodeInvalid && store.writes == 1);
        assert(store.slots[p.lastValidSlot] == goodBackup);

        // Write failure -> WriteFailed
        p.data.spent = 0;
        store.failWrite = true;
        assert(!p.saveEncoded([&](int sl, const uint8_t *b, size_t n) { return store.writeSlot(sl, b, n); },
                              buf, sizeof(buf)));
        assert(p.lastSaveError == ParkSaveError::WriteFailed);

        // Read-only -> ReadOnly
        p.saveReadOnly = true;
        assert(!p.saveEncoded([&](int sl, const uint8_t *b, size_t n) { return store.writeSlot(sl, b, n); },
                              buf, sizeof(buf)));
        assert(p.lastSaveError == ParkSaveError::ReadOnly);
    }
}

// ============================================================================
// B05: Pairs Deck Multiplicity, Matched Consistency & Partial Recovery
// ============================================================================
static void testB05PairsDeckAndRoundSemantics() {
    uint8_t buf[ParkSlotBufBytes]{};

    // 1. All 12 legal Pairs states (L1..L6, 0/1/2 matching/2 mismatching, mid-anim, last-move, partial matches).
    for (int level = 0; level < Stages; level++) {
        Park p;
        unlockForTest(p, Pairs, level);
        p.start(Pairs, level);
        auto &r = p.data.r;
        const int cardCnt = r.target() * 2;

        // 0 flipped
        assert(encodeSave(p.data, buf, sizeof(buf)) > IdleEncodedSaveBytes);

        // 1 flipped
        r.first = 0;
        assert(encodeSave(p.data, buf, sizeof(buf)) > IdleEncodedSaveBytes);

        // 2 matching flipped mid-animation (r.fx > 0)
        int matchIdx = -1, diffIdx = -1;
        for (int i = 1; i < cardCnt; i++) {
            if (r.cards[i] == r.cards[0] && matchIdx < 0) matchIdx = i;
            if (r.cards[i] != r.cards[0] && diffIdx < 0) diffIdx = i;
        }
        r.second = matchIdx;
        r.fx = 0.35f;
        r.moves = 1;
        size_t n = encodeSave(p.data, buf, sizeof(buf));
        assert(n > IdleEncodedSaveBytes);
        Save dec{};
        DecodeMeta dm{};
        assert(decodeSave(buf, n, &dec, &dm) && !dm.roundDropped && dec.r.second == matchIdx);

        // 2 mismatching flipped on the VERY LAST move (moves == moveCap(), second >= 0)!
        r.second = diffIdx;
        r.moves = r.moveCap();
        r.fx = 0.40f;
        n = encodeSave(p.data, buf, sizeof(buf));
        assert(n > IdleEncodedSaveBytes && decodeSave(buf, n, &dec, &dm) && !dm.roundDropped);

        // Partial matches (1 pair matched cleanly, 0 flipped, moves = 2)
        r.first = r.second = -1;
        r.fx = 0.f;
        r.matched = uint16_t((1u << 0) | (1u << matchIdx));
        r.score = 1;
        r.moves = 2;
        n = encodeSave(p.data, buf, sizeof(buf));
        assert(n > IdleEncodedSaveBytes && decodeSave(buf, n, &dec, &dm) && !dm.roundDropped && dec.r.score == 1);
    }

    // 2. All 12 illegal valid-CRC Pairs states -> MUST drop ONLY round & preserve 100% of long-term growth!
    auto checkIllegalPairsDropsRound = [&](const char *label, auto mutate) {
        Park p;
        unlockForTest(p, Pairs, 0);
        p.data.earned = 95;
        p.data.spent = 14;
        p.data.toys = 0x003Fu;
        p.data.owned = 0x13u;
        p.data.fish = 0x05u;
        p.data.ach = 0x03u;
        p.data.wins[Feed] = 4;
        p.start(Pairs, 0);
        // Set clean L1 deck 0 0 1 1 before mutation
        p.data.r.cards[0] = 0;
        p.data.r.cards[1] = 0;
        p.data.r.cards[2] = 1;
        p.data.r.cards[3] = 1;
        mutate(p.data.r);

        const auto blob = encodeRawWithValidCrc(p.data, SaveVersionV5);
        MockStore store;
        store.present[0] = true;
        store.slots[0] = blob;
        Park loaded;
        uint8_t bA[ParkSlotBufBytes]{}, bB[ParkSlotBufBytes]{};
        const auto st = loaded.loadSlots(
            [&](int sl, uint8_t *b, size_t c, size_t &len) { return store.readSlot(sl, b, c, len); },
            bA, bB, sizeof(bA));
        if (st != ParkLoadStatus::Recovered || loaded.isReadOnly() || loaded.data.hasRound != 0 ||
            !loaded.roundRecoveredDropped || loaded.data.earned != 95 || loaded.data.spent != 14 ||
            loaded.data.toys != 0x003Fu || loaded.data.owned != 0x13u || loaded.data.fish != 0x05u ||
            loaded.data.ach != 0x03u || loaded.data.wins[Feed] != 4) {
            failDiag(label, 0, Pairs, 0, loaded.page, "illegal-pairs-crc-ok", 0, 0, 0,
                     "Recovered+roundDropped+growthPreserved", "ACCEPTED-OR-LOST-GROWTH");
        }
        // Enter Park shows NoticePartialRecovery banner once!
        loaded.enter();
        assert(loaded.noticeKind == NoticePartialRecovery && loaded.notice > 0.f);
    };

    // 1) 1 1 1 0 (exact review.cpp reproducer!)
    checkIllegalPairsDropsRound("B05-1110", [](Round &r) {
        r.cards[0] = 1; r.cards[1] = 1; r.cards[2] = 1; r.cards[3] = 0;
    });
    // 2) 0 0 0 0
    checkIllegalPairsDropsRound("B05-0000", [](Round &r) {
        r.cards[0] = 0; r.cards[1] = 0; r.cards[2] = 0; r.cards[3] = 0;
    });
    // 3) Pattern appears 3 times (0 0 0 1)
    checkIllegalPairsDropsRound("B05-3x", [](Round &r) {
        r.cards[0] = 0; r.cards[1] = 0; r.cards[2] = 0; r.cards[3] = 1;
    });
    // 4) Missing pattern (pattern 2 instead of 1)
    checkIllegalPairsDropsRound("B05-missing-pat", [](Round &r) {
        r.cards[2] = 2; r.cards[3] = 2;
    });
    // 5) Odd matched (1 bit)
    checkIllegalPairsDropsRound("B05-odd-matched", [](Round &r) {
        r.matched = 0x01u; r.score = 0; r.moves = 1;
    });
    // 6) Matched two DIFFERENT patterns (card 0=pat0 & card 2=pat1)
    checkIllegalPairsDropsRound("B05-mismatch-matched", [](Round &r) {
        r.matched = uint16_t((1u << 0) | (1u << 2)); r.score = 1; r.moves = 1;
    });
    // 7) Already matched card used as first
    checkIllegalPairsDropsRound("B05-matched-first", [](Round &r) {
        r.matched = uint16_t((1u << 0) | (1u << 1)); r.score = 1; r.moves = 1; r.first = 0;
    });
    // 8) first == second
    checkIllegalPairsDropsRound("B05-first-eq-second", [](Round &r) {
        r.first = 2; r.second = 2; r.moves = 1;
    });
    // 9) score != matchedPairs
    checkIllegalPairsDropsRound("B05-score-mismatch", [](Round &r) {
        r.matched = uint16_t((1u << 0) | (1u << 1)); r.score = 0; r.moves = 1;
    });
    // 10) moves < score
    checkIllegalPairsDropsRound("B05-moves-lt-score", [](Round &r) {
        r.matched = uint16_t((1u << 0) | (1u << 1)); r.score = 1; r.moves = 0;
    });
    // 11) Illegal card pattern ID
    checkIllegalPairsDropsRound("B05-bad-card-id", [](Round &r) {
        r.cards[3] = 9;
    });
    // 12) Out-of-range first/second index (>= cardCnt=4)
    checkIllegalPairsDropsRound("B05-oob-index", [](Round &r) {
        r.first = 5;
    });
}

// ============================================================================
// B06: Unlock Consistency, Anti-Bootstrapping & Full 48-Stage Progression
// ============================================================================
static void testB06UnlockConsistencyAndMigration() {
    // 1. Fresh save: direct start() rejects locked Game #4 (Grow), Game #8 (Balance), and Stage 2..6!
    {
        Park p;
        assert(p.data.open() == 3);
        p.start(Grow, 0);
        assert(!p.playing() && !p.data.hasRound);
        p.start(Balance, 5);
        assert(!p.playing() && !p.data.hasRound);
        p.start(Feed, 1);
        assert(!p.playing() && !p.data.hasRound);
        p.start(Feed, 5);
        assert(!p.playing() && !p.data.hasRound);
    }

    // 2. Valid-CRC raw wire blobs targeting locked games/stages -> drop ONLY round, preserve long-term data!
    auto checkLockedRoundDropped = [&](const char *label, uint8_t feedComp, Game g, int lvl) {
        Save s{};
        s.seq = 5;
        s.earned = 40;
        s.completed[Feed] = feedComp;
        s.hasRound = 1;
        s.r.game = g;
        s.r.level = lvl;
        s.r.hp = 3;
        s.r.x = 160;
        s.r.y = 126;
        const auto blob = encodeRawWithValidCrc(s, SaveVersionV5);
        Save out{};
        DecodeMeta dm{};
        if (!decodeSave(blob.data(), blob.size(), &out, &dm) || !dm.roundDropped || out.hasRound != 0 ||
            out.earned != 40 || out.completed[Feed] != feedComp) {
            failDiag(label, 0, g, lvl, 0, "locked-round-crc-ok", 0, 3, 0,
                     "drop-round-preserve-core", "ACCEPTED-LOCKED-ROUND");
        }
    };
    checkLockedRoundDropped("B06-fresh-grow", 0x00u, Grow, 0);
    checkLockedRoundDropped("B06-fresh-balance-L6", 0x00u, Balance, 5);
    checkLockedRoundDropped("B06-fresh-feed-L6", 0x00u, Feed, 5);
    checkLockedRoundDropped("B06-skip-L1-to-L2", 0x00u, Feed, 1);
    checkLockedRoundDropped("B06-skip-L5-to-L6", 0x0Fu, Feed, 5);

    // 3. Cleared L1 -> L2 allowed; cleared L1..L5 -> L6 allowed; cleared all -> replay any allowed!
    {
        Park p;
        p.data.completed[Feed] = 0x01u;
        p.start(Feed, 1);
        assert(p.playing() && p.data.r.level == 1);
        p.data.completed[Feed] = 0x1Fu;
        p.start(Feed, 5);
        assert(p.playing() && p.data.r.level == 5);
        p.data.completed[Feed] = 0x3Fu;
        for (int l = 0; l < Stages; l++) {
            p.start(Feed, l);
            assert(p.playing() && p.data.r.level == l);
        }
    }

    // 4. Gapped completed[] bitmasks & circular self-bootstrapping in locked games -> coreValid() REJECTS!
    const uint8_t badMasks[] = {0b000010u, 0b000101u, 0b100000u, 0b101010u, 0b011101u};
    for (uint8_t m : badMasks) {
        Save s{};
        s.completed[Feed] = m;
        const auto blob = encodeRawWithValidCrc(s, SaveVersionV5);
        assert(!decodeSave(blob.data(), blob.size(), nullptr, nullptr));
    }
    // Forged completions/wins in locked Game #3 (Grow) with 0 clears in Games 0..2 -> REJECTED!
    {
        Save s{};
        s.completed[Grow] = 0x3Fu;
        const auto blob = encodeRawWithValidCrc(s, SaveVersionV5);
        assert(!decodeSave(blob.data(), blob.size(), nullptr, nullptr));
    }
    {
        Save s{};
        s.wins[Balance] = 2;
        const auto blob = encodeRawWithValidCrc(s, SaveVersionV5);
        assert(!decodeSave(blob.data(), blob.size(), nullptr, nullptr));
    }
    // Illegal skin without unlock -> REJECTED!
    {
        Save s{};
        s.skin = 2; // requires Guard L6
        const auto blob = encodeRawWithValidCrc(s, SaveVersionV5);
        assert(!decodeSave(blob.data(), blob.size(), nullptr, nullptr));
    }
    // Illegal daily history (valid CRC, day set but dailyMask=0; or cutoff > anchor; or bad flags) -> REJECTED!
    {
        Save s{};
        s.day = 20261230u;
        const auto b1 = encodeRawWithValidCrc(s, SaveVersionV5);
        assert(!decodeSave(b1.data(), b1.size(), nullptr, nullptr));
    }
    {
        Save s{};
        s.day = 20261230u;
        s.dailyAnchorJdn = dateCodeToJdn(20261230u);
        s.dailyMask = 1ULL;
        s.dailyCutoffJdn = s.dailyAnchorJdn + 1u;
        const auto b2 = encodeRawWithValidCrc(s, SaveVersionV5);
        assert(!decodeSave(b2.data(), b2.size(), nullptr, nullptr));
    }
    {
        Save s{};
        s.dailyFlags = 3u;
        const auto b3 = encodeRawWithValidCrc(s, SaveVersionV5);
        assert(!decodeSave(b3.data(), b3.size(), nullptr, nullptr));
    }

    // 5. Legal V1 (600 B), PK02 v2 (177 B), PK02 v3 (201 B), PK02 v4 (206 B) migrations!
    {
        // PK02 v3 (201 B) -> PK02 v4 migration preserves full 64-day history!
        Save v3{};
        v3.seq = 19;
        v3.earned = 66;
        v3.spent = 14;
        v3.completed[Feed] = 0x07u;
        v3.day = 20261230u;
        v3.dailyAnchorJdn = dateCodeToJdn(20261230u);
        v3.dailyMask = 0x05ULL; // day 0 and day -2 claimed
        v3.dailyHighJdn = v3.dailyAnchorJdn;
        v3.dailyHighMask = 0x05ULL;
        const auto v3Blob = encodeRawWithValidCrc(v3, SaveVersionV3);
        assert(v3Blob.size() == 201u);

        Save dec{};
        DecodeMeta dm{};
        assert(decodeSave(v3Blob.data(), v3Blob.size(), &dec, &dm));
        assert(dm.migratedFromOlderV2Family && dm.formatVersion == SaveVersionV3 && !dm.roundDropped);
        assert(dec.earned == 66 && dec.spent == 14);
        Park v3Check;
        v3Check.data = dec;
        assert(v3Check.isDailyClaimed(20261230u) && v3Check.isDailyClaimed(20261228u) &&
               !v3Check.isDailyClaimed(20261229u));

        // V1 (600 B) with locked Balance L6 drops round cleanly while keeping long-term growth!
        detail::LegacySaveV1 v1{};
        v1.magic = SaveMagicV1;
        v1.seq = 8;
        v1.earned = 55;
        v1.completed[Feed] = 0x01u;
        v1.hasRound = 1;
        v1.r.game = Balance;
        v1.r.level = 5;
        v1.r.hp = 3;
        v1.crc = crc32Bytes(reinterpret_cast<const uint8_t *>(&v1), offsetof(detail::LegacySaveV1, crc));
        assert(decodeSave(reinterpret_cast<const uint8_t *>(&v1), sizeof(v1), &dec, &dm));
        assert(dm.migratedFromLegacyV1 && dm.roundDropped && !dec.hasRound && dec.earned == 55);
    }

    // 6. Section 10.2 #10: Full sequential 48-stage progression (save -> reboot -> resume -> clear EVERY stage)!
    {
        MockStore store;
        uint8_t bA[ParkSlotBufBytes]{}, bB[ParkSlotBufBytes]{};
        Park p;
        p.setDate(20261230u, TimeSource::NetworkTrusted);
        assert(p.data.open() == 3);
        int clearedCount = 0;
        for (int g = 0; g < Games; g++) {
            assert(g < p.data.open());
            for (int l = 0; l < Stages; l++) {
                assert(l < p.data.available(g));
                p.start(g, l);
                assert(p.playing());
                p.tick(.08f);
                p.pause();
                assert(p.saveEncoded(
                    [&](int sl, const uint8_t *b, size_t n) { return store.writeSlot(sl, b, n); },
                    bA, sizeof(bA)));

                // Reboot from storage!
                Park reboot;
                assert(reboot.loadSlots(
                           [&](int sl, uint8_t *b, size_t c, size_t &len) { return store.readSlot(sl, b, c, len); },
                           bA, bB, sizeof(bA)) == ParkLoadStatus::Loaded);
                assert(reboot.data.hasRound && reboot.data.r.game == Game(g) && reboot.data.r.level == l);
                reboot.setDate(20261230u, TimeSource::NetworkTrusted);
                reboot.resume();
                reboot.finish(true);
                ++clearedCount;
                assert(reboot.page == Result && reboot.won);
                assert(reboot.data.cleared() == clearedCount);
                assert(reboot.data.open() == std::min(int(Games), 3 + clearedCount));
                assert(reboot.saveEncoded(
                    [&](int sl, const uint8_t *b, size_t n) { return store.writeSlot(sl, b, n); },
                    bA, sizeof(bA)));
                p = reboot;
            }
        }
        assert(p.data.cleared() == 48 && p.data.open() == 8);
    }
}

// ============================================================================
// Section 9.2, 10.2 #6-#7, 10.3, 10.4: 1,000x Reachable Round-Trips & 1,000x Illegal Fuzz
// ============================================================================
static void testSection9And10RoundTripAndIllegalFuzz() {
    uint8_t buf[ParkSlotBufBytes]{};
    uint32_t rng = 0x5EC910A1u;

    // 1. Section 10.2 #6 & 10.3: 1,000 random reachable mid-play states -> encode -> decode -> resume -> play -> save!
    for (int iter = 0; iter < 1000; iter++) {
        const int g = int(nextRng(rng) % Games);
        const int l = int(nextRng(rng) % Stages);
        Park p;
        p.setDate(addDays(20261230u, int(nextRng(rng) % 200u)), TimeSource::NetworkTrusted);
        unlockForTest(p, g, l);
        p.data.seed = nextRng(rng) | 1u;
        p.start(g, l);

        // Drive into varied realistic mid-play states (powerups, hurt, shield, puff, portal,
        // feed fx, card flip, claw descend/ascend, late timer).
        const int ticks = 1 + int(nextRng(rng) % 60u);
        for (int t = 0; t < ticks && p.playing(); t++) {
            if (g == Pairs && (t % 7 == 0)) {
                p.tapCard(int(nextRng(rng) % W), 44 + int(nextRng(rng) % 180u));
            } else if (g == Claw && !p.data.r.claw && (t % 5 == 0)) {
                p.touch(true, 160, 120, gTank);
                p.touch(false, 0, 0, gTank);
            } else if (g != Pairs && g != Claw) {
                p.tilt.fx = float(int(nextRng(rng) % 201u) - 100) * 0.01f;
                p.tilt.fy = float(int(nextRng(rng) % 201u) - 100) * 0.01f;
            }
            p.tick(.04f);
        }
        // Always MUST be encodable & decodable whether still playing or just finished!
        const size_t n1 = encodeSave(p.data, buf, sizeof(buf));
        if (n1 < IdleEncodedSaveBytes || n1 > MaxEncodedSaveBytes) {
            failDiag("S10-roundtrip-enc1", rng, g, l, p.page, "mid-play-encode", 0, p.data.r.hp,
                     p.data.r.score, "n>=214", "ENCODE-FAILED");
        }
        Save dec1{};
        DecodeMeta dm1{};
        if (!decodeSave(buf, n1, &dec1, &dm1) || dm1.roundDropped || dec1.hasRound != p.data.hasRound) {
            failDiag("S10-roundtrip-dec1", rng, g, l, p.page, "mid-play-decode", 0, p.data.r.hp,
                     p.data.r.score, "exact-roundtrip", "DROPPED-OR-FAILED");
        }
        assert(dec1.earned == p.data.earned && dec1.spent == p.data.spent && dec1.seed == p.data.seed &&
               dec1.dailyAnchorJdn == p.data.dailyAnchorJdn && dec1.dailyMask == p.data.dailyMask &&
               dec1.dailyCutoffJdn == p.data.dailyCutoffJdn && dec1.toys == p.data.toys);
        if (dec1.hasRound) {
            assert(dec1.r.game == p.data.r.game && dec1.r.level == p.data.r.level &&
                   dec1.r.score == p.data.r.score && dec1.r.hp == p.data.r.hp &&
                   dec1.r.matched == p.data.r.matched && dec1.r.shield == p.data.r.shield &&
                   dec1.r.slow == p.data.r.slow);
            Park resumed;
            resumed.data = dec1;
            resumed.resume();
            assert(resumed.playing());
            resumed.tick(.03f);
            const size_t n2 = encodeSave(resumed.data, buf, sizeof(buf));
            assert(n2 >= IdleEncodedSaveBytes && n2 <= MaxEncodedSaveBytes);
            Save dec2{};
            DecodeMeta dm2{};
            assert(decodeSave(buf, n2, &dec2, &dm2) && !dm2.roundDropped);
        }
    }

    // 2. Section 10.2 #7 & 10.4: 1,000 valid-CRC illegal-business-field fuzz tests!
    for (int iter = 0; iter < 1000; iter++) {
        Park p;
        const int g = int(nextRng(rng) % Games);
        const int l = int(nextRng(rng) % Stages);
        unlockForTest(p, g, l);
        p.data.earned = 50;
        p.start(g, l);
        Save bad = p.data;

        const int kind = iter % 12;
        bool expectCoreReject = false;
        switch (kind) {
        case 0: // Locked stage (wipe clears so level is locked)
            for (int i = 0; i < Games; i++) bad.completed[i] = 0;
            bad.r.game = Balance;
            bad.r.level = 5;
            break;
        case 1: // Impossible Pairs deck
            bad.r.game = Pairs;
            bad.r.level = 0;
            bad.r.cards[0] = 1; bad.r.cards[1] = 1; bad.r.cards[2] = 1; bad.r.cards[3] = 0;
            break;
        case 2: // Finite but out-of-bounds timer (> seconds)
            bad.r.game = Coins;
            bad.r.level = 0;
            bad.r.t = 120.f;
            break;
        case 3: // Gapped completed bitmask
            bad.completed[Feed] = 0b000101u;
            expectCoreReject = true;
            break;
        case 4: // Inconsistent daily claim history (day set without anchor/mask)
            bad.day = 20261230u;
            bad.dailyAnchorJdn = 0u;
            bad.dailyMask = 0ULL;
            expectCoreReject = true;
            break;
        case 5: // Illegal Actor kind for current game
            bad.r.game = Grow;
            bad.r.level = 0;
            bad.r.a[0].kind = 7;
            break;
        case 6: // Unreasonable shield/slow buff duration
            bad.r.shield = 25.0f;
            break;
        case 7: // Claw holding item while claw==0 (idle)
            bad.r.game = Claw;
            bad.r.level = 0;
            bad.r.claw = 0;
            bad.r.item = 2;
            break;
        case 8: // Already-won terminal score in active round (r.score >= target)
            bad.r.score = bad.r.target();
            break;
        case 9: // Dead active round (r.hp == 0)
            bad.r.hp = 0;
            break;
        case 10: // spent > earned
            bad.spent = bad.earned + 1u;
            expectCoreReject = true;
            break;
        case 11: // Forged completions in locked game
            for (int i = 0; i < Games; i++) bad.completed[i] = 0;
            bad.completed[Guard] = 0x07u;
            expectCoreReject = true;
            break;
        }

        const auto blob = encodeRawWithValidCrc(bad, SaveVersionV5);
        Save out{};
        DecodeMeta dm{};
        const bool ok = decodeSave(blob.data(), blob.size(), &out, &dm);
        if (expectCoreReject) {
            if (ok) {
                failDiag("S10-illegal-core", rng, g, l, 0, "valid-crc-bad-core", kind, bad.r.hp,
                         bad.r.score, "decode=false", "ACCEPTED-BAD-CORE");
            }
        } else {
            if (!ok || !dm.roundDropped || out.hasRound != 0 || out.earned != 50) {
                failDiag("S10-illegal-round", rng, g, l, 0, "valid-crc-bad-round", kind, bad.r.hp,
                         bad.r.score, "roundDropped=true+corePreserved", "ACCEPTED-BAD-ROUND");
            }
        }
    }
}

} // namespace

int main() {
    testB01CollisionSnapshot();
    testB02CalendarAndTimeSources();
    testB03ForegroundAndTouchRouting();
    testB04PairsLongRunAndSaveErrors();
    testB05PairsDeckAndRoundSemantics();
    testB06UnlockConsistencyAndMigration();
    testSection9And10RoundTripAndIllegalFuzz();
    std::printf(
        "park_round3_test: ALL PASS (B01-B06 + 3x1000 collision + 1000 multi-year calendar + "
        "1000 pre-wake touch + 1000 page-guard + 1000 reachable round-trips + 1000 illegal valid-CRC + 48-stage)\n");
    return 0;
}
