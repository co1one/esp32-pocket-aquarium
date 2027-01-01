#include "../src/park.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <set>
#include <vector>

using namespace aquarium;
using namespace aquarium::park;

namespace {

static Scene gTank(20261231u);

static uint32_t nextRng(uint32_t &s) {
    s = s * 1664525u + 1013904223u;
    return s;
}

static uint32_t addDays(uint32_t yyyymmdd, int delta) {
    const uint32_t j = dateCodeToJdn(yyyymmdd);
    assert(j != 0u);
    const int32_t nj = int32_t(j) + delta;
    assert(nj > 0);
    // Civil date from JDN (Fliegel-Van Flandern)
    const int32_t l = nj + 68569;
    const int32_t n = (4 * l) / 146097;
    const int32_t l2 = l - (146097 * n + 3) / 4;
    const int32_t i = (4000 * (l2 + 1)) / 1461001;
    const int32_t l3 = l2 - (1461 * i) / 4 + 31;
    const int32_t j2 = (80 * l3) / 2447;
    const int32_t d = l3 - (2447 * j2) / 80;
    const int32_t l4 = j2 / 11;
    const int32_t m = j2 + 2 - 12 * l4;
    const int32_t y = 100 * (n - 49) + i + l4;
    return uint32_t(y) * 10000u + uint32_t(m) * 100u + uint32_t(d);
}

struct MockStore {
    std::vector<uint8_t> slots[2];
    bool failWrite = false;
    bool failRead[2] = {false, false};
    int writes = 0;

    bool writeSlot(int s, const uint8_t *buf, size_t len) {
        if (failWrite) return false;
        slots[s].assign(buf, buf + len);
        ++writes;
        return true;
    }
    SlotReadStatus readSlot(int s, uint8_t *buf, size_t cap, size_t &outLen) const {
        outLen = 0u;
        if (failRead[s]) return SlotReadStatus::ReadError;
        if (slots[s].empty()) return SlotReadStatus::NotFound;
        outLen = slots[s].size();
        if (outLen > cap) return SlotReadStatus::Oversized;
        std::memcpy(buf, slots[s].data(), outLen);
        return SlotReadStatus::Ok;
    }
};

static bool saveAndReload(Park &p, MockStore &st) {
    uint8_t buf[MaxEncodedSaveBytes]{};
    if (p.dirty) {
        if (!p.saveEncoded([&](int s, const uint8_t *b, size_t n) { return st.writeSlot(s, b, n); }, buf, sizeof(buf)))
            return false;
    }
    Park boot;
    uint8_t b0[ParkSlotBufBytes]{}, b1[ParkSlotBufBytes]{};
    const auto status = boot.loadSlots([&](int s, uint8_t *b, size_t c, size_t &n) { return st.readSlot(s, b, c, n); },
                                       b0, b1, sizeof(b0));
    if (status != ParkLoadStatus::Loaded && status != ParkLoadStatus::Recovered) return false;
    boot.setDate(p.today, p.timeSource);
    p.data = boot.data;
    p.lastValidSlot = boot.lastValidSlot;
    p.dirty = boot.dirty;
    p.saveReadOnly = boot.saveReadOnly;
    return true;
}

static bool winDailyOnce(Park &p, uint32_t yyyymmdd, TimeSource src) {
    p.setDate(yyyymmdd, src);
    const int g = p.daily();
    p.start(g, 0);
    if (!p.playing()) return false;
    p.finish(true);
    return p.goalDaily;
}

static void unlockAll(Park &p) {
    for (int g = 0; g < Games; g++) p.data.completed[g] = 0x3Fu;
}

// Raw encoder producing a valid-CRC blob for any PK02 version (v2, v3, v4, v5) bypassing fieldsValid().
static std::vector<uint8_t> encodeRawWithValidCrc(const Save &s, uint16_t ver) {
    uint8_t out[MaxEncodedSaveBytes]{};
    size_t off = 0;
    const size_t cap = sizeof(out);
    bool ok = true;
    ok = ok && detail::putU32(out, off, cap, SaveMagicV2);
    ok = ok && detail::putU16(out, off, cap, ver);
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
    if (ver >= SaveVersionV3) {
        ok = ok && detail::putU32(out, off, cap, s.dailyAnchorJdn);
        ok = ok && detail::putU64(out, off, cap, s.dailyMask);
        ok = ok && detail::putU32(out, off, cap, s.dailyHighJdn);
        ok = ok && detail::putU64(out, off, cap, s.dailyHighMask);
    }
    if (ver >= SaveVersionV4) {
        ok = ok && detail::putU32(out, off, cap, s.dailyCutoffJdn);
        ok = ok && detail::putU8(out, off, cap, s.dailyFlags);
    }
    if (ver >= SaveVersionV5) {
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

static detail::LegacySaveV1 makeLegacyV1Save(const Save &s) {
    detail::LegacySaveV1 v1{};
    v1.magic = SaveMagicV1;
    v1.seq = s.seq;
    v1.seed = s.seed;
    v1.earned = s.earned;
    v1.spent = s.spent;
    v1.day = s.day;
    v1.coins = s.coins;
    v1.pairWins = s.pairWins;
    std::memcpy(v1.best, s.best, sizeof(v1.best));
    std::memcpy(v1.wins, s.wins, sizeof(v1.wins));
    v1.combo = s.combo;
    v1.toys = s.toys;
    std::memcpy(v1.recent, s.recent, sizeof(v1.recent));
    std::memcpy(v1.completed, s.completed, sizeof(v1.completed));
    v1.owned = s.owned;
    v1.fish = s.fish;
    v1.ach = s.ach;
    v1.sensitivity = s.sensitivity;
    v1.skin = s.skin;
    v1.streak = s.streak;
    v1.hasRound = s.hasRound;
    if (s.hasRound) {
        v1.r.game = s.r.game;
        v1.r.level = s.r.level;
        v1.r.score = s.r.score;
        v1.r.hp = s.r.hp;
        v1.r.combo = s.r.combo;
        v1.r.moves = s.r.moves;
        v1.r.first = s.r.first;
        v1.r.second = s.r.second;
        v1.r.last = s.r.last;
        v1.r.food = s.r.food;
        v1.r.claw = s.r.claw;
        v1.r.item = s.r.item;
        v1.r.miss = s.r.miss;
        v1.r.x = s.r.x;
        v1.r.y = s.r.y;
        v1.r.vx = s.r.vx;
        v1.r.vy = s.r.vy;
        v1.r.t = s.r.t;
        v1.r.fx = s.r.fx;
        v1.r.shield = s.r.shield;
        v1.r.slow = s.r.slow;
        v1.r.hold = s.r.hold;
        std::memcpy(v1.r.a, s.r.a, sizeof(v1.r.a));
        std::memcpy(v1.r.cards, s.r.cards, sizeof(v1.r.cards));
        v1.r.matched = s.r.matched;
    }
    v1.crc = crc32Bytes(reinterpret_cast<const uint8_t *>(&v1), offsetof(detail::LegacySaveV1, crc));
    return v1;
}

// ============================================================================
// B11: 12 long-term 730-day offline/gapped/intermittent-Wi-Fi patterns + edges
// ============================================================================
static void testB11LongTermOfflineCalendar() {
    struct PatternResult {
        const char *name;
        int attempts = 0, expected = 0, granted = 0, dup = 0, missed = 0;
    };

    auto runPattern = [](const char *name, auto decide) -> PatternResult {
        PatternResult res{name};
        MockStore store;
        Park p;
        std::set<uint32_t> claimed;
        uint32_t d = 20260101u;
        for (int day = 0; day < 730; ++day) {
            TimeSource src = TimeSource::RtcUncalibrated;
            if (decide(day, src)) {
                ++res.attempts;
                const bool shouldGrant = (claimed.count(d) == 0u);
                if (shouldGrant) ++res.expected;
                const bool g = winDailyOnce(p, d, src);
                if (g) {
                    ++res.granted;
                    if (!claimed.insert(d).second) ++res.dup;
                } else if (shouldGrant) {
                    ++res.missed;
                    std::fprintf(stderr, "B11 MISS pattern='%s' day=%d date=%u src=%d\n", name, day, d, int(src));
                }
                // Replay same day must ALWAYS return false (0 dup!)
                if (winDailyOnce(p, d, src)) ++res.dup;
                assert(saveAndReload(p, store));
            }
            d = addDays(d, 1);
        }
        assert(res.dup == 0 && res.missed == 0 && res.granted == res.expected);
        return res;
    };

    uint32_t rng20 = 0xB1120201u;
    uint32_t rng50 = 0xB1150501u;
    std::vector<PatternResult> results;
    results.push_back(runPattern("1. Pure offline 730d", [](int, TimeSource &s) { s = TimeSource::RtcUncalibrated; return true; }));
    results.push_back(runPattern("2. Day1 NTP then offline 730d", [](int day, TimeSource &s) {
        s = (day == 0) ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated;
        return true;
    }));
    results.push_back(runPattern("3. Day1 NTP, skip Day3, then daily", [](int day, TimeSource &s) {
        if (day == 2) return false;
        s = (day == 0) ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated;
        return true;
    }));
    results.push_back(runPattern("4. Skip 1 day per week", [](int day, TimeSource &s) {
        if ((day % 7) == 3) return false;
        s = (day == 0) ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated;
        return true;
    }));
    results.push_back(runPattern("5. Weekend only (2d/wk)", [](int day, TimeSource &s) {
        if ((day % 7) != 0 && (day % 7) != 6) return false;
        s = (day == 0) ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated;
        return true;
    }));
    results.push_back(runPattern("6. Every 7 days", [](int day, TimeSource &s) {
        if ((day % 7) != 0) return false;
        s = (day == 0) ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated;
        return true;
    }));
    results.push_back(runPattern("7. Every 30 days", [](int day, TimeSource &s) {
        if ((day % 30) != 0) return false;
        s = (day == 0) ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated;
        return true;
    }));
    results.push_back(runPattern("8. Random skip 20%", [&](int day, TimeSource &s) {
        s = (day == 0) ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated;
        return day == 0 || (nextRng(rng20) % 100u) >= 20u;
    }));
    results.push_back(runPattern("9. Random skip 50%", [&](int day, TimeSource &s) {
        s = (day == 0) ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated;
        return day == 0 || (nextRng(rng50) % 100u) >= 50u;
    }));
    results.push_back(runPattern("10. Intermittent Wi-Fi (180d)", [](int day, TimeSource &s) {
        if ((day % 3) == 1) return false;
        s = ((day % 180) == 0) ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated;
        return true;
    }));
    results.push_back(runPattern("11. Offline 1yr then NTP", [](int day, TimeSource &s) {
        if (day == 2 || day == 100) return false;
        s = (day >= 365) ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated;
        return true;
    }));
    results.push_back(runPattern("12. Offline 2yr then NTP", [](int day, TimeSource &s) {
        if ((day % 5) == 2) return false;
        s = (day >= 725) ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated;
        return true;
    }));

    std::printf("  [B11] 730-day offline calendar matrix:\n");
    for (const auto &r : results) {
        std::printf("    %-36s att=%3d exp=%3d got=%3d dup=%d miss=%d\n", r.name, r.attempts, r.expected, r.granted,
                    r.dup, r.missed);
    }

    // Exact hole boundary checks: Day 1 NTP, Day 2 RTC, skip Day 3, check Days 63..70, 128, 365, 366, 730
    {
        Park p;
        const int checkDays[] = {63, 64, 65, 66, 67, 68, 69, 70, 128, 365, 366, 730};
        std::set<int> watched(std::begin(checkDays), std::end(checkDays));
        int watchedPassed = 0;
        uint32_t d = 20260101u;
        for (int day = 1; day <= 730; ++day) {
            if (day != 3) {
                const bool g = winDailyOnce(p, d, day == 1 ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated);
                assert(g);
                if (watched.count(day)) ++watchedPassed;
            }
            d = addDays(d, 1);
        }
        assert(watchedPassed == int(watched.size()));
    }

    // Abnormal dates: 2099 glitch, leap year 2028-02-29, 6-month power-off, midnight rollover, 1,000 random jumps
    {
        Park p;
        assert(winDailyOnce(p, 20260101u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20991231u, TimeSource::RtcUncalibrated)); // >365d deferred
        assert(winDailyOnce(p, 20260102u, TimeSource::RtcUncalibrated));
        assert(winDailyOnce(p, 20260701u, TimeSource::RtcUncalibrated)); // ~6mo offline OK
        assert(!winDailyOnce(p, 20260102u, TimeSource::RtcUncalibrated));
        assert(winDailyOnce(p, 20280229u, TimeSource::NetworkTrusted)); // Leap day
        assert(!winDailyOnce(p, 20280229u, TimeSource::NetworkTrusted));
        // Round started before midnight (2028-02-29), finished after midnight (2028-03-01)
        p.setDate(20280229u, TimeSource::NetworkTrusted);
        p.start(p.daily(), 0);
        p.setDate(20280301u, TimeSource::NetworkTrusted);
        // Settle only grants daily if daily(today) matches game, and records under settlement date with zero dup!
        const int gAfter = p.daily();
        p.finish(true);
        if (p.data.r.game == gAfter) assert(p.goalDaily && !winDailyOnce(p, 20280301u, TimeSource::NetworkTrusted));
        else assert(!p.goalDaily && winDailyOnce(p, 20280301u, TimeSource::NetworkTrusted));
    }

    // Stress 7 (Section 12.2 #7): 1,000 random abnormal date adjustments -> 0 duplicates
    {
        Park p;
        std::set<uint32_t> claimed;
        uint32_t rng = 0xB11F0007u;
        int dup = 0;
        const uint32_t base = 20260601u;
        for (int i = 0; i < 1000; ++i) {
            const uint32_t r = nextRng(rng);
            const TimeSource src = static_cast<TimeSource>(1 + (r % 4u));
            const int off = int((r >> 4) % 2000u) - 300;
            const uint32_t d = addDays(base, off);
            if (winDailyOnce(p, d, src)) {
                if (!claimed.insert(d).second) ++dup;
            }
        }
        assert(dup == 0 && !claimed.empty());
    }
    std::printf("[PASS] B11 Long-term offline calendar (12x730d patterns + boundaries + 1000 abnormal jumps)\n");
}

// ============================================================================
// B15: V4 -> V5 migration historical daily protection & one-time pollution rescue
// ============================================================================
static void testB15V4DailyMigration() {
    // 1. Offline V4 with historical cutoff (Jan 1, Jan 5, May 1) -> Jan 1 & Jan 5 MUST stay blocked!
    {
        Save v4{};
        v4.seq = 12;
        v4.earned = 80;
        v4.day = 20260501u;
        v4.dailyAnchorJdn = dateCodeToJdn(20260501u);
        v4.dailyMask = 1ULL;
        v4.dailyHighJdn = dateCodeToJdn(20260501u);
        v4.dailyHighMask = 1ULL;
        v4.dailyCutoffJdn = dateCodeToJdn(20260105u);
        v4.dailyFlags = 0u;
        auto raw = encodeRawWithValidCrc(v4, SaveVersionV4);
        assert(raw.size() == 206u);

        MockStore store;
        store.slots[0] = raw;
        Park p;
        uint8_t b0[ParkSlotBufBytes]{}, b1[ParkSlotBufBytes]{};
        assert(p.loadSlots([&](int s, uint8_t *b, size_t c, size_t &n) { return store.readSlot(s, b, c, n); },
                           b0, b1, sizeof(b0)) == ParkLoadStatus::Recovered);
        assert(p.migrationPending && p.dirty);
        // Persist migrated save to backup slot 1 (slot 0 preserved!)
        assert(saveAndReload(p, store));
        assert(!store.slots[0].empty() && !store.slots[1].empty());

        // Pre-cutoff claimed day (2026-01-01) & cutoff day itself (2026-01-05) -> BLOCKED!
        assert(!winDailyOnce(p, 20260101u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20260105u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20260501u, TimeSource::NetworkTrusted));
        // Unclaimed post-cutoff day (2026-01-06) & next normal day (2026-05-02) -> ALLOWED!
        assert(winDailyOnce(p, 20260106u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20260106u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p, 20260502u, TimeSource::RtcUncalibrated));
        assert(saveAndReload(p, store));
        // Re-check after reboot!
        assert(!winDailyOnce(p, 20260101u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20260105u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20260502u, TimeSource::NetworkTrusted));
    }

    // 2. Trusted V4 with cutoff & second distinct history window (both older & newer high window)
    {
        Save v4{};
        v4.seq = 15;
        v4.earned = 95;
        v4.day = 20260501u;
        v4.dailyAnchorJdn = dateCodeToJdn(20260501u);
        v4.dailyMask = 1ULL;
        v4.dailyHighJdn = dateCodeToJdn(20260410u); // older distinct window
        v4.dailyHighMask = 1ULL | (1ULL << 5);      // 2026-04-10 and 2026-04-05
        v4.dailyCutoffJdn = dateCodeToJdn(20260105u);
        v4.dailyFlags = 1u;
        auto raw = encodeRawWithValidCrc(v4, SaveVersionV4);
        Save dec{};
        DecodeMeta meta{};
        assert(decodeSave(raw.data(), raw.size(), &dec, &meta));
        Park p;
        p.data = dec;
        assert(!winDailyOnce(p, 20260101u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20260105u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20260405u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20260410u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20260501u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p, 20260411u, TimeSource::NetworkTrusted));
    }

    // 3. Offline V4 with TWO distinct windows (anchor + future high) -> both preserved!
    {
        Save v4{};
        v4.seq = 16;
        v4.earned = 60;
        v4.day = 20260501u;
        v4.dailyAnchorJdn = dateCodeToJdn(20260410u);
        v4.dailyMask = 1ULL | (1ULL << 2); // Apr 10, Apr 8
        v4.dailyHighJdn = dateCodeToJdn(20260501u);
        v4.dailyHighMask = 1ULL; // May 1
        v4.dailyCutoffJdn = 0u;
        v4.dailyFlags = 0u;
        auto raw = encodeRawWithValidCrc(v4, SaveVersionV4);
        Save dec{};
        assert(decodeSave(raw.data(), raw.size(), &dec));
        Park p;
        p.data = dec;
        assert(!winDailyOnce(p, 20260408u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20260410u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20260501u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p, 20260409u, TimeSource::NetworkTrusted));
    }

    // 4. Polluted 2029 V4 offline save -> one-time persisted rescue on first NTP, non-repeatable!
    {
        Save v4{};
        v4.seq = 20;
        v4.earned = 50;
        v4.day = 20290901u;
        v4.dailyAnchorJdn = dateCodeToJdn(20290901u);
        v4.dailyMask = 1ULL;
        v4.dailyCutoffJdn = dateCodeToJdn(20290615u);
        v4.dailyFlags = 0u;
        auto raw = encodeRawWithValidCrc(v4, SaveVersionV4);
        MockStore store;
        store.slots[0] = raw;
        Park p;
        uint8_t b0[ParkSlotBufBytes]{}, b1[ParkSlotBufBytes]{};
        assert(p.loadSlots([&](int s, uint8_t *b, size_t c, size_t &n) { return store.readSlot(s, b, c, n); },
                           b0, b1, sizeof(b0)) == ParkLoadStatus::Recovered);
        assert(winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        assert(p.data.dailyUntrustedMinJdn == dateCodeToJdn(20290615u)); // Rescue persisted!
        assert(saveAndReload(p, store));
        assert(!winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p, 20261231u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20290615u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20290901u, TimeSource::NetworkTrusted));
        // Continue 730 days offline after V4 migration -> 0 missed, 0 dup!
        uint32_t d = 20270101u;
        for (int i = 0; i < 365; ++i) {
            assert(winDailyOnce(p, d, TimeSource::RtcUncalibrated));
            d = addDays(d, 1);
        }
    }

    // 5. Migration write failure & readback failure preserve original valid V4 slot!
    {
        Save v4{};
        v4.seq = 21;
        v4.earned = 42;
        v4.day = 20260501u;
        v4.dailyAnchorJdn = dateCodeToJdn(20260501u);
        v4.dailyMask = 1ULL;
        v4.dailyCutoffJdn = dateCodeToJdn(20260105u);
        v4.dailyFlags = 0u;
        auto raw = encodeRawWithValidCrc(v4, SaveVersionV4);
        MockStore store;
        store.slots[0] = raw;

        Park p;
        uint8_t b0[ParkSlotBufBytes]{}, b1[ParkSlotBufBytes]{};
        assert(p.loadSlots([&](int s, uint8_t *b, size_t c, size_t &n) { return store.readSlot(s, b, c, n); },
                           b0, b1, sizeof(b0)) == ParkLoadStatus::Recovered);
        store.failWrite = true;
        uint8_t buf[MaxEncodedSaveBytes]{};
        assert(!p.saveEncoded([&](int s, const uint8_t *b, size_t n) { return store.writeSlot(s, b, n); }, buf,
                              sizeof(buf)));
        assert(store.slots[0] == raw && store.slots[1].empty()); // Original V4 untouched!
        store.failWrite = false;
        assert(saveAndReload(p, store));
        // Corrupt new slot 1 -> reload falls back cleanly to original V4 slot 0!
        store.slots[1][12] ^= 0xFFu;
        Park boot;
        assert(boot.loadSlots([&](int s, uint8_t *b, size_t c, size_t &n) { return store.readSlot(s, b, c, n); },
                              b0, b1, sizeof(b0)) == ParkLoadStatus::Recovered);
        assert(boot.data.earned == 42u && !winDailyOnce(boot, 20260101u, TimeSource::NetworkTrusted));
        // Read error on slot 1 enters ReadOnly without overwriting slot 0
        store.failRead[1] = true;
        Park bootErr;
        assert(bootErr.loadSlots([&](int s, uint8_t *b, size_t c, size_t &n) { return store.readSlot(s, b, c, n); },
                                 b0, b1, sizeof(b0)) == ParkLoadStatus::ReadError);
        assert(bootErr.isReadOnly() && store.slots[0] == raw);
    }

    // 6. V1, V2, V3 normal migrations preserve core + daily protection
    {
        Save s{};
        s.seq = 3;
        s.earned = 30;
        s.day = 20260501u;
        s.dailyAnchorJdn = dateCodeToJdn(20260501u);
        s.dailyMask = 1ULL;
        auto v1 = makeLegacyV1Save(s);
        Save d1{};
        assert(decodeSave(reinterpret_cast<const uint8_t *>(&v1), sizeof(v1), &d1) && d1.earned == 30u);
        Park p1;
        p1.data = d1;
        assert(!winDailyOnce(p1, 20260501u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p1, 20260502u, TimeSource::RtcUncalibrated));

        for (uint16_t ver : {SaveVersionV2, SaveVersionV3}) {
            auto raw = encodeRawWithValidCrc(s, ver);
            Save d{};
            DecodeMeta m{};
            assert(decodeSave(raw.data(), raw.size(), &d, &m) && m.migratedFromOlderV2Family && d.earned == 30u);
            Park pv;
            pv.data = d;
            assert(!winDailyOnce(pv, 20260501u, TimeSource::NetworkTrusted));
            assert(winDailyOnce(pv, 20260502u, TimeSource::RtcUncalibrated));
        }
    }
    std::printf("[PASS] B15 V4->V5 daily migration (12 scenarios incl. cutoff, 2-window, rescue, fault recovery)\n");
}

// ============================================================================
// B18: RtcTimeSourceTracker recovery from Invalid -> RtcUncalibrated
// ============================================================================
static void testB18RtcTimeSourceRecovery() {
    RtcTimeSourceTracker tracker;
    Park p;

    // 1, 2, 3: Boot RTC read fails & no fallback clock -> Invalid
    tracker.onClockUnavailable();
    CalendarDate rtcDate{};
    p.setDate(rtcDate.code(), tracker.effectiveForDate(rtcDate));
    assert(p.today == 0u && p.timeSource == TimeSource::Invalid && !p.dailyAvailable());

    // 4, 5, 6, 7: Later hardware RTC recovers valid date -> RtcUncalibrated (NEVER NetworkTrusted!) -> daily works!
    rtcDate = {2026, 12, 30};
    assert(!tracker.onRtcDateRead(rtcDate, 15000u));
    assert(tracker.source == TimeSource::RtcUncalibrated);
    p.setDate(rtcDate.code(), tracker.effectiveForDate(rtcDate));
    assert(p.today == 20261230u && p.timeSource == TimeSource::RtcUncalibrated && p.dailyAvailable());
    assert(winDailyOnce(p, p.today, p.timeSource));
    assert(!p.dailyAvailable()); // Already claimed today

    // 8: Later NTP sync -> NetworkTrusted (preserves Dec 30 claim, allows Dec 31)
    rtcDate = {2026, 12, 31};
    tracker.onExplicitTimeSync(TimeSource::NetworkTrusted, rtcDate, 60000u);
    assert(tracker.source == TimeSource::NetworkTrusted);
    p.setDate(rtcDate.code(), tracker.effectiveForDate(rtcDate));
    assert(p.timeSource == TimeSource::NetworkTrusted && p.dailyAvailable());
    assert(winDailyOnce(p, p.today, p.timeSource));
    assert(!winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));

    // 9: Subsequent anomalous RTC jump backward or +10d -> downgrades to RtcUncalibrated!
    assert(tracker.onRtcDateRead({2026, 12, 20}, 75000u));
    assert(tracker.source == TimeSource::RtcUncalibrated);
    tracker.onExplicitTimeSync(TimeSource::NetworkTrusted, {2026, 12, 31}, 80000u);
    assert(tracker.onRtcDateRead({2027, 1, 20}, 95000u));
    assert(tracker.source == TimeSource::RtcUncalibrated);
    // Normal next-day midnight advance does NOT downgrade NetworkTrusted!
    tracker.onExplicitTimeSync(TimeSource::NetworkTrusted, {2026, 12, 31}, 100000u);
    assert(!tracker.onRtcDateRead({2027, 1, 1}, 115000u));
    assert(tracker.source == TimeSource::NetworkTrusted);

    std::printf("[PASS] B18 RtcTimeSourceTracker (Invalid -> RtcUncalibrated -> NetworkTrusted -> jump downgrade)\n");
}

// ============================================================================
// B14-A (Claw), B14-B (Maze), B14-C (Feed) & B17 (Legacy Maze hold migration)
// ============================================================================
static void testB14AndB17SaveInvariants() {
    auto assertRejectedAndCorePreserved = [](const Save &bad, const char *label) {
        assert(bad.coreValid());
        if (bad.roundValid()) {
            std::fprintf(stderr, "B14 FAIL expected roundValid()==false for %s\n", label);
            assert(false);
        }
        uint8_t buf[MaxEncodedSaveBytes]{};
        assert(encodeSave(bad, buf, sizeof(buf)) == 0u);
        auto raw = encodeRawWithValidCrc(bad, SaveVersionV5);
        Save dec{};
        DecodeMeta meta{};
        assert(decodeSave(raw.data(), raw.size(), &dec, &meta));
        assert(meta.roundDropped && !dec.hasRound && dec.coreValid());
        assert(dec.earned == bad.earned && dec.toys == bad.toys);
    };

    // --- B14-A: Claw (all 12 scenarios across all 6 stages) ---
    {
        // Forged Claw states (including exact edge.cpp reproducer!)
        {
            Park p;
            unlockAll(p);
            p.data.earned = 50;
            p.data.toys = 3u;
            p.start(Claw, 0);
            // Exact edge.cpp repro: score=1, t=0, x=31, y=65, claw=2, item=5, miss=1
            Save s = p.data;
            s.r.score = 1; s.r.t = 0.f; s.r.x = 31.f; s.r.y = 65.f; s.r.claw = 2; s.r.item = 5; s.r.miss = 1;
            assertRejectedAndCorePreserved(s, "Claw edge.cpp");

            // Left claw carrying rightmost item even with valid t & y & miss=0
            s = p.data;
            s.r.t = 3.0f; s.r.x = 31.f; s.r.y = 100.f; s.r.claw = 2; s.r.item = 5; s.r.miss = 0;
            assertRejectedAndCorePreserved(s, "Claw x/item mismatch");

            // Zero elapsed time with score=1
            s = p.data;
            s.r.t = 0.f; s.r.score = 1;
            assertRejectedAndCorePreserved(s, "Claw t=0 score=1");

            // Carrying item with miss=1
            s = p.data;
            s.r.t = 2.0f; s.r.x = 31.f; s.r.y = 100.f; s.r.claw = 2; s.r.item = 0; s.r.miss = 1;
            assertRejectedAndCorePreserved(s, "Claw item>=0 miss=1");

            // Empty ascending claw right on top of toy (impossible miss!)
            s = p.data;
            s.r.t = 2.0f; s.r.x = 31.f; s.r.y = 100.f; s.r.claw = 2; s.r.item = -1; s.r.miss = 1;
            assertRejectedAndCorePreserved(s, "Claw empty miss on center");

            // Shifted actor coordinate
            s = p.data;
            s.r.a[5].x = 31.f;
            assertRejectedAndCorePreserved(s, "Claw forged actor X");

            // Wrong horizontal speed
            s = p.data;
            s.r.vx = 500.f;
            assertRejectedAndCorePreserved(s, "Claw forged vx");
        }

        // Legal Claw save/restore across ALL 6 stages and ALL phases (incl. empty miss & pity grab!)
        for (int l = 0; l < Stages; ++l) {
            Park p;
            unlockAll(p);
            p.enter();
            p.start(Claw, l);
            uint8_t buf[MaxEncodedSaveBytes]{};
            bool sawClaw0 = false, sawDropStart = false, sawNearBottom = false;
            bool sawCarryUp = false, sawEmptyUp = false, sawPityUp = false, sawNearTop = false;
            bool wantMissFirst = true;
            for (int step = 0; step < 900 && p.playing(); ++step) {
                auto &r = p.data.r;
                if (r.claw == 0) {
                    sawClaw0 = true;
                    const int nearest = r.clawNearestItem();
                    const float dist = fabsf(r.a[nearest].x - r.x);
                    if (wantMissFirst && dist > 22.f) {
                        p.touch(true, 160, 120, gTank);
                        p.touch(false, 0, 0, gTank);
                        sawDropStart = (r.claw == 1);
                        wantMissFirst = false;
                    } else if (!wantMissFirst && r.miss == 1 && dist > 22.f) {
                        // Trigger pity grab at off-center position!
                        p.touch(true, 160, 120, gTank);
                        p.touch(false, 0, 0, gTank);
                    } else if (!wantMissFirst && r.miss == 0 && dist <= 10.f) {
                        p.touch(true, 160, 120, gTank);
                        p.touch(false, 0, 0, gTank);
                    }
                }
                p.tick(0.016f);
                if (!p.playing()) break;
                if (r.claw == 1 && r.y > 155.f) sawNearBottom = true;
                if (r.claw == 2 && r.item >= 0 && fabsf(r.a[r.item].x - r.x) > 21.f) sawPityUp = true;
                if (r.claw == 2 && r.item >= 0) sawCarryUp = true;
                if (r.claw == 2 && r.item < 0) sawEmptyUp = true;
                if (r.claw == 2 && r.y < 70.f) sawNearTop = true;
                // Every single legal Claw frame MUST encode & decode cleanly!
                assert(p.data.fieldsValid());
                const size_t n = encodeSave(p.data, buf, sizeof(buf));
                assert(n > 0u);
                Save dec{};
                DecodeMeta meta{};
                assert(decodeSave(buf, n, &dec, &meta) && !meta.roundDropped && dec.hasRound);
                p.data = dec;
            }
            assert(sawClaw0 && sawDropStart && sawNearBottom && sawCarryUp && sawEmptyUp && sawPityUp && sawNearTop);
        }
    }

    // --- B14-B: Maze unified goal radius (9 distances x 5 directions + portal + Stage 6 switch) ---
    {
        const float dists[] = {18.0f, 18.49f, 18.5f, 18.6f, 18.99f, 19.0f, 19.01f, 19.5f, 20.0f};
        const float dirs[5][2] = {{1.f, 0.f}, {-1.f, 0.f}, {0.f, 1.f}, {0.f, -1.f}, {-0.70710678f, -0.70710678f}};
        for (float dist : dists) {
            for (const auto &d : dirs) {
                const float x = Round::MazeGoalX + d[0] * dist;
                const float y = Round::MazeGoalY + d[1] * dist;
                if (x < 12.f || x > 308.f || y < 52.f || y > 228.f) continue;
                Park p;
                unlockAll(p);
                p.data.earned = 40;
                p.start(Maze, 0);
                p.data.r.t = 2.0f;
                p.data.r.x = x;
                p.data.r.y = y;
                p.data.r.vx = 0.f;
                p.data.r.vy = 0.f;
                const bool expectValid = !p.data.r.atMazeGoal();
                if (dist <= 18.99f) assert(!expectValid);
                if (dist >= 19.01f) assert(expectValid);
                if (dist == 19.0f && (d[0] == 0.f || d[1] == 0.f)) assert(expectValid);
                assert(p.data.roundValid() == expectValid);
                if (!expectValid) {
                    assertRejectedAndCorePreserved(p.data, "Maze inside goal radius");
                } else {
                    uint8_t buf[MaxEncodedSaveBytes]{};
                    const size_t n = encodeSave(p.data, buf, sizeof(buf));
                    assert(n > 0u);
                    Save dec{};
                    DecodeMeta meta{};
                    assert(decodeSave(buf, n, &dec, &meta) && !meta.roundDropped);
                    // Restoring stationary at >= 19.0 px MUST NOT auto-win on next tick!
                    p.data = dec;
                    p.tick(0.016f);
                    assert(p.playing() && p.data.r.score == 0);
                    // Moving deliberately toward goal wins cleanly!
                    if (d[0] < 0.f && d[1] == 0.f) {
                        p.data.r.vx = 99.f;
                        for (int k = 0; k < 20 && p.playing(); ++k) p.tick(0.016f);
                        assert(p.page == Result && p.won);
                    }
                }
            }
        }
        // Portal landing (224, 62) & Stage 6 switch states (hold=0 & hold=1)
        Park pm;
        unlockAll(pm);
        pm.start(Maze, 5);
        pm.data.r.t = 5.0f;
        pm.data.r.x = 224.f;
        pm.data.r.y = 62.f;
        pm.data.r.hold = 0.f;
        assert(pm.data.roundValid());
        pm.data.r.hold = 1.f;
        assert(pm.data.roundValid());
    }

    // --- B14-C: Feed kinematics & animation validation ---
    {
        Park p;
        unlockAll(p);
        p.data.earned = 45;
        p.start(Feed, 0);
        // Exact edge.cpp reproducer: x=160, y=-100, vy=-10
        Save s = p.data;
        s.r.x = 160.f; s.r.y = -100.f; s.r.vy = -10.f;
        assertRejectedAndCorePreserved(s, "Feed edge.cpp");

        // Negative vy inside screen, invalid speed, out-of-range y, falling with hold>0 or fx>0, fx mid-air
        s = p.data; s.r.y = 100.f; s.r.vy = -5.f; assertRejectedAndCorePreserved(s, "Feed neg vy");
        s = p.data; s.r.y = 100.f; s.r.vy = 50.f; s.r.hold = 0.f; assertRejectedAndCorePreserved(s, "Feed bad vy");
        s = p.data; s.r.y = 50.f; s.r.vy = 0.f; assertRejectedAndCorePreserved(s, "Feed y above spawn");
        s = p.data; s.r.y = 225.f; s.r.vy = 76.f; s.r.hold = 0.f; assertRejectedAndCorePreserved(s, "Feed y below miss");
        s = p.data; s.r.y = 150.f; s.r.vy = 0.f; s.r.fx = 0.3f; assertRejectedAndCorePreserved(s, "Feed fx mid-air");
        s = p.data; s.r.y = 100.f; s.r.vy = 76.f; s.r.hold = 0.5f; assertRejectedAndCorePreserved(s, "Feed fall+hold");
        s = p.data; s.r.y = 100.f; s.r.vy = 143.f; s.r.hold = 0.f; s.r.fx = 0.2f; assertRejectedAndCorePreserved(s, "Feed fall+fx");

        // All legal Feed phases round-trip and stay savable after ticking!
        p.start(Feed, 3);
        uint8_t buf[MaxEncodedSaveBytes]{};
        for (int step = 0; step < 400 && p.playing(); ++step) {
            if (step == 20) { p.touch(true, 160, 120, gTank); p.touch(false, 0, 0, gTank); } // quick tap fast drop
            p.tick(0.016f);
            if (!p.playing()) break;
            assert(p.data.fieldsValid());
            const size_t n = encodeSave(p.data, buf, sizeof(buf));
            assert(n > 0u);
            Save dec{};
            DecodeMeta meta{};
            assert(decodeSave(buf, n, &dec, &meta) && !meta.roundDropped);
            p.data = dec;
        }
    }

    // --- B17: Legacy Maze hold=1 compatibility matrix (V1, V2, V3, V4 vs V5) ---
    {
        const float qnan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        const uint16_t allVers[] = {1u, SaveVersionV2, SaveVersionV3, SaveVersionV4, SaveVersionV5};
        for (uint16_t ver : allVers) {
            auto runMazeCase = [&](int lvl, float x, float y, float holdVal, bool expectRoundKept, float expectHold) {
                Park p;
                unlockAll(p);
                p.data.earned = 66;
                p.start(Maze, lvl);
                p.data.r.t = 16.f;
                p.data.r.x = x;
                p.data.r.y = y;
                p.data.r.hold = holdVal;
                std::vector<uint8_t> raw;
                if (ver == 1u) {
                    auto v1 = makeLegacyV1Save(p.data);
                    raw.assign(reinterpret_cast<const uint8_t *>(&v1),
                               reinterpret_cast<const uint8_t *>(&v1) + sizeof(v1));
                } else {
                    raw = encodeRawWithValidCrc(p.data, ver);
                }
                Save dec{};
                DecodeMeta meta{};
                assert(decodeSave(raw.data(), raw.size(), &dec, &meta));
                assert(dec.earned == 66u && dec.coreValid());
                assert(bool(dec.hasRound) == expectRoundKept);
                assert(meta.roundDropped == !expectRoundKept);
                if (expectRoundKept) {
                    assert(dec.r.hold == expectHold && dec.fieldsValid());
                    uint8_t reenc[MaxEncodedSaveBytes]{};
                    assert(encodeSave(dec, reenc, sizeof(reenc)) > 0u);
                }
            };
            const bool isLegacy = (ver < SaveVersionV5);
            runMazeCase(0, 231.f, 199.f, 0.f, true, 0.f);
            runMazeCase(0, 231.f, 199.f, 1.f, isLegacy, 0.f); // Near switch
            runMazeCase(0, 120.f, 120.f, 1.f, isLegacy, 0.f); // Left switch area
            runMazeCase(4, 231.f, 199.f, 1.f, isLegacy, 0.f); // Stage 5
            runMazeCase(5, 231.f, 199.f, 0.f, true, 0.f);     // Stage 6 off
            runMazeCase(5, 231.f, 199.f, 1.f, true, 1.f);     // Stage 6 active switch preserved!
            runMazeCase(0, 231.f, 199.f, 2.f, false, 0.f);    // Illegal hold=2 rejected
            runMazeCase(0, 231.f, 199.f, -1.f, false, 0.f);   // Illegal hold=-1 rejected
            runMazeCase(0, 231.f, 199.f, qnan, false, 0.f);   // NaN rejected
            runMazeCase(0, 231.f, 199.f, inf, false, 0.f);    // Inf rejected
        }

        // Migration write failure, readback failure, and post-migration stage completion!
        Park p;
        unlockAll(p);
        p.data.earned = 77;
        p.start(Maze, 0);
        p.data.r.t = 16.f;
        p.data.r.x = 231.f;
        p.data.r.y = 199.f;
        p.data.r.hold = 1.f;
        auto rawV4 = encodeRawWithValidCrc(p.data, SaveVersionV4);
        MockStore store;
        store.slots[0] = rawV4;
        Park boot;
        uint8_t b0[ParkSlotBufBytes]{}, b1[ParkSlotBufBytes]{};
        assert(boot.loadSlots([&](int s, uint8_t *b, size_t c, size_t &n) { return store.readSlot(s, b, c, n); },
                              b0, b1, sizeof(b0)) == ParkLoadStatus::Recovered);
        assert(boot.data.hasRound && boot.data.r.hold == 0.f);
        store.failWrite = true;
        uint8_t buf[MaxEncodedSaveBytes]{};
        assert(!boot.saveEncoded([&](int s, const uint8_t *b, size_t n) { return store.writeSlot(s, b, n); }, buf,
                                 sizeof(buf)));
        assert(store.slots[0] == rawV4); // Old slot intact!
        store.failWrite = false;
        assert(saveAndReload(boot, store));
        // Resume and clear Maze L1 cleanly!
        boot.resume();
        boot.data.r.x = 276.f;
        boot.data.r.y = 134.f;
        boot.data.r.vx = 99.f;
        for (int k = 0; k < 20 && boot.playing(); ++k) boot.tick(0.016f);
        assert(boot.page == Result && boot.won);
    }

    // --- Section 12.2 #8: 1,000 valid-CRC illegal business-field fuzz cases ---
    {
        uint32_t rng = 0xB14F0008u;
        int dropped = 0;
        for (int iter = 0; iter < 1000; ++iter) {
            Park p;
            unlockAll(p);
            p.data.earned = 99;
            p.data.toys = 7u;
            const uint32_t r = nextRng(rng);
            switch (iter % 8) {
            case 0:
                p.start(Claw, int(r % Stages));
                p.data.r.claw = 2; p.data.r.x = 31.f; p.data.r.y = 65.f + float(r % 20u); p.data.r.item = 1 + int(r % 5u);
                break;
            case 1:
                p.start(Claw, int(r % Stages));
                p.data.r.score = 1; p.data.r.t = float(r % 100u) * 0.005f;
                break;
            case 2:
                p.start(Claw, int(r % Stages));
                p.data.r.claw = 2; p.data.r.x = 31.f; p.data.r.y = 110.f; p.data.r.t = 3.f; p.data.r.item = 0; p.data.r.miss = 1;
                break;
            case 3:
                p.start(Maze, int(r % Stages));
                p.data.r.t = 2.f; p.data.r.x = 295.f - float(r % 18u); p.data.r.y = 134.f;
                break;
            case 4:
                p.start(Feed, int(r % Stages));
                p.data.r.y = -float(1 + int(r % 99u)); p.data.r.vy = -float(1 + int(r % 50u));
                break;
            case 5:
                p.start(Feed, int(r % Stages));
                p.data.r.y = 120.f; p.data.r.vy = 0.f; p.data.r.fx = 0.3f;
                break;
            case 6:
                p.start(Maze, int(r % 5u));
                p.data.r.hold = 1.f; // V5 must reject!
                break;
            case 7:
                p.start(Feed, int(r % Stages));
                p.data.r.y = 100.f; p.data.r.vy = 143.f; p.data.r.hold = 0.5f;
                break;
            }
            assert(!p.data.roundValid());
            auto raw = encodeRawWithValidCrc(p.data, SaveVersionV5);
            Save dec{};
            DecodeMeta meta{};
            assert(decodeSave(raw.data(), raw.size(), &dec, &meta));
            assert(meta.roundDropped && !dec.hasRound && dec.earned == 99u && dec.toys == 7u);
            ++dropped;
        }
        assert(dropped == 1000);
    }

    // --- Section 12.2 #10: Full 8 games x 6 stages = 48 stages end-to-end auto-clear! ---
    {
        MockStore store;
        Park p;
        p.setDate(20261230u, TimeSource::NetworkTrusted);
        unlockAll(p);
        for (int g = 0; g < Games; ++g) p.data.completed[g] = 0u;
        // Progressive unlock through all 48 stages naturally!
        int totalClears = 0;
        for (int g = 0; g < Games; ++g) {
            assert(g < p.data.open());
            for (int l = 0; l < Stages; ++l) {
                assert(l < p.data.available(g));
                p.enter();
                p.start(g, l);
                assert(p.playing());
                auto &r = p.data.r;
                if (g == Feed) {
                    while (p.playing()) {
                        if (r.fx <= 0.f) {
                            r.x = r.a[r.food].x;
                            r.hold = 0.f;
                            r.vy = Round::FeedFastSpeed;
                        }
                        p.tick(0.016f);
                    }
                } else if (g == Maze) {
                    r.t = 1.0f;
                    if (l == 5) r.hold = 1.f;
                    r.x = 276.f;
                    r.y = 134.f;
                    r.vx = 99.f;
                    for (int k = 0; k < 25 && p.playing(); ++k) p.tick(0.016f);
                } else if (g == Coins || g == Grow) {
                    while (p.playing()) {
                        r.a[0].kind = (g == Coins) ? 1 : 0;
                        r.a[0].x = r.x;
                        r.a[0].y = r.y;
                        p.tick(0.016f);
                    }
                } else if (g == Guard) {
                    while (p.playing()) {
                        for (int i = 0; i < r.count(); ++i) r.a[i].y = 220.f;
                        r.y = 60.f;
                        p.tick(0.05f);
                    }
                } else if (g == Claw) {
                    for (int k = 0; k < 2000 && p.playing(); ++k) {
                        if (r.claw == 0 && fabsf(r.a[r.clawNearestItem()].x - r.x) <= 10.f) {
                            p.touch(true, 160, 120, gTank);
                            p.touch(false, 0, 0, gTank);
                        }
                        p.tick(0.016f);
                    }
                } else if (g == Pairs) {
                    const int n = r.target() * 2;
                    for (int pat = 0; pat < r.target() && p.playing(); ++pat) {
                        int idx[2] = {-1, -1};
                        for (int i = 0; i < n; ++i)
                            if (r.cards[i] == pat) (idx[0] < 0 ? idx[0] : idx[1]) = i;
                        const int cols = r.columns(), rows = r.rows();
                        const int cw = 320 / cols, ch = 192 / rows;
                        for (int c : idx) {
                            const int tx = (c % cols) * cw + cw / 2;
                            const int ty = 42 + (c / cols) * ch + ch / 2;
                            p.touch(true, tx, ty, gTank);
                            p.touch(false, 0, 0, gTank);
                        }
                        for (int k = 0; k < 45 && p.playing(); ++k) p.tick(0.016f);
                    }
                } else if (g == Balance) {
                    while (p.playing()) {
                        r.x = r.nestX();
                        r.y = r.nestY();
                        p.tick(0.016f);
                    }
                }
                assert(p.page == Result && p.won);
                assert(saveAndReload(p, store));
                ++totalClears;
            }
        }
        assert(totalClears == 48 && p.data.cleared() == 48 && p.data.open() == Games);
    }

    // Check actual min/max PK02 v5 encoded save sizes
    {
        uint8_t buf[MaxEncodedSaveBytes]{};
        Park p;
        const size_t minSize = encodeSave(p.data, buf, sizeof(buf));
        size_t maxSize = minSize;
        unlockAll(p);
        for (int g = 0; g < Games; ++g) {
            p.start(g, Stages - 1);
            const size_t sz = encodeSave(p.data, buf, sizeof(buf));
            assert(sz > 0u && sz <= MaxEncodedSaveBytes);
            if (sz > maxSize) maxSize = sz;
        }
        std::printf("[PASS] B14-A/B/C + B17 + 1000 fuzz + 48/48 auto-clear (PK02 v5 min=%zu B, max=%zu B <= %zu B)\n",
                    minSize, maxSize, MaxEncodedSaveBytes);
    }
}

} // namespace

int main() {
    testB11LongTermOfflineCalendar();
    testB15V4DailyMigration();
    testB18RtcTimeSourceRecovery();
    testB14AndB17SaveInvariants();
    std::printf("ALL PARK ROUND 5 TESTS PASSED\n");
    return 0;
}
