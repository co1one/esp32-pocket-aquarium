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

static bool winDailyWithRoundTrip(Park &p, uint32_t yyyymmdd, TimeSource src) {
    const bool granted = winDailyOnce(p, yyyymmdd, src);
    uint8_t buf[MaxEncodedSaveBytes]{};
    const size_t n = encodeSave(p.data, buf, sizeof(buf));
    assert(n >= IdleEncodedSaveBytes && n <= MaxEncodedSaveBytes);
    Save dec{};
    assert(decodeSave(buf, n, &dec));
    p = Park{};
    p.data = dec;
    return granted;
}

static void unlockAll(Park &p) {
    for (int g = 0; g < Games; g++) p.data.completed[g] = 0x3Fu;
}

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
    if (ver >= SaveVersionV6) {
        ok = ok && detail::putU32(out, off, cap, s.dailyOfflineJdn);
        ok = ok && detail::putU64(out, off, cap, s.dailyOfflineMask);
        ok = ok && detail::putU32(out, off, cap, s.dailyOfflineMinJdn);
        ok = ok && detail::putU32(out, off, cap, s.dailyOfflineCutoffJdn);
        ok = ok && detail::putU8(out, off, cap, s.dailyOriginFlags);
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

// ============================================================================
// P1-B19: Native V5/V6 save MUST NEVER trigger legacy V4 migration rescue!
// ============================================================================
static void testB19ExplicitMigrationOrigin() {
    // 1. Exact dup2.cpp repro sequence starting legitimately on 2024-01-01 offline!
    {
        Park p;
        assert(winDailyWithRoundTrip(p, 20240101u, TimeSource::RtcUncalibrated));
        assert(p.data.dailyOriginFlags == 0u);
        assert(winDailyWithRoundTrip(p, 20241201u, TimeSource::RtcUncalibrated));
        assert(winDailyWithRoundTrip(p, 20251101u, TimeSource::RtcUncalibrated));
        assert(winDailyWithRoundTrip(p, 20260501u, TimeSource::RtcUncalibrated));
        assert(winDailyWithRoundTrip(p, 20261231u, TimeSource::RtcUncalibrated));
        assert(winDailyWithRoundTrip(p, 20271230u, TimeSource::RtcUncalibrated));
        assert(winDailyWithRoundTrip(p, 20280201u, TimeSource::RtcUncalibrated));
        assert(winDailyWithRoundTrip(p, 20280501u, TimeSource::RtcUncalibrated));
        assert(p.data.dailyOriginFlags == 0u);
        // First authoritative NTP sync on already-claimed 2026-12-31 MUST NOT grant duplicate!
        assert(!winDailyWithRoundTrip(p, 20261231u, TimeSource::NetworkTrusted));
        assert(!winDailyWithRoundTrip(p, 20261231u, TimeSource::HostSystem));
        assert(!winDailyWithRoundTrip(p, 20240101u, TimeSource::NetworkTrusted));
        assert(!winDailyWithRoundTrip(p, 20280501u, TimeSource::NetworkTrusted));
    }

    // 2. Existing PK02 v5 blob (lacks explicit origin info) starting on 2024-01-01 -> conservative!
    {
        Save v5{};
        v5.seq = 9;
        v5.earned = 90;
        v5.toys = 0x0015u;
        v5.fish = 0x05u;
        v5.day = 20280501u;
        v5.dailyHighJdn = dateCodeToJdn(20280501u);
        v5.dailyHighMask = 1ULL;
        v5.dailyUntrustedMinJdn = dateCodeToJdn(20240101u);
        v5.dailyUntrustedCutoffJdn = dateCodeToJdn(20280201u);
        auto rawV5 = encodeRawWithValidCrc(v5, SaveVersionV5);
        assert(rawV5.size() == 214u);
        Save dec{};
        DecodeMeta meta{};
        assert(decodeSave(rawV5.data(), rawV5.size(), &dec, &meta));
        assert(meta.migratedFromOlderV2Family && meta.formatVersion == SaveVersionV5);
        assert(dec.dailyOriginFlags == 0u);
        assert(dec.earned == 90u && dec.toys == 0x0015u && dec.fish == 0x05u);
        Park p;
        p.data = dec;
        assert(!winDailyWithRoundTrip(p, 20261231u, TimeSource::NetworkTrusted));
        assert(!winDailyWithRoundTrip(p, 20280201u, TimeSource::NetworkTrusted));
        assert(!winDailyWithRoundTrip(p, 20280501u, TimeSource::NetworkTrusted));
    }

    // 3. True polluted offline PK02 v4 save -> explicit flag set -> one-time persisted rescue only!
    {
        Save v4{};
        v4.seq = 12;
        v4.earned = 120;
        v4.spent = 14;
        v4.completed[Feed] = 0x07u;
        v4.toys = 0x003Fu;
        v4.fish = 0x0Au;
        v4.ach = 0x03u;
        v4.best[Feed][0] = 5;
        v4.day = 20290901u;
        v4.dailyAnchorJdn = dateCodeToJdn(20290901u);
        v4.dailyMask = 1ULL;
        v4.dailyCutoffJdn = dateCodeToJdn(20290615u);
        v4.dailyFlags = 0u;
        auto rawV4 = encodeRawWithValidCrc(v4, SaveVersionV4);
        assert(rawV4.size() == 206u);

        MockStore st;
        st.slots[0] = rawV4;
        Park p;
        uint8_t b0[ParkSlotBufBytes]{}, b1[ParkSlotBufBytes]{};
        assert(p.loadSlots([&](int s, uint8_t *b, size_t c, size_t &n) { return st.readSlot(s, b, c, n); },
                           b0, b1, sizeof(b0)) == ParkLoadStatus::Recovered);
        assert((p.data.dailyOriginFlags & DailyOriginLegacyV4Cutoff) != 0u);
        assert(p.data.earned == 120u && p.data.spent == 14u && p.data.completed[Feed] == 0x07u &&
               p.data.toys == 0x003Fu && p.data.fish == 0x0Au && p.data.ach == 0x03u && p.data.best[Feed][0] == 5);
        // Save migrated V6 BEFORE NTP sync -> flag persists across reboot!
        assert(saveAndReload(p, st));
        assert((p.data.dailyOriginFlags & DailyOriginLegacyV4Cutoff) != 0u);
        // First authoritative NTP sync rescues once and permanently clears flag!
        assert(winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        assert(p.data.dailyOriginFlags == 0u);
        assert(p.data.dailyUntrustedMinJdn == dateCodeToJdn(20290615u));
        assert(saveAndReload(p, st));
        assert(p.data.dailyOriginFlags == 0u);
        assert(!winDailyOnce(p, 20261230u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20290615u, TimeSource::NetworkTrusted));
        assert(!winDailyOnce(p, 20290901u, TimeSource::NetworkTrusted));
        assert(winDailyOnce(p, 20261231u, TimeSource::NetworkTrusted));
    }

    // 4. Forged dailyOriginFlags or broken Track O invariants rejected by coreValid() & decodeSave()
    {
        Save bad{};
        bad.dailyOriginFlags = DailyOriginLegacyV4Cutoff; // Forged on empty save!
        assert(!bad.coreValid());
        auto raw = encodeRawWithValidCrc(bad, SaveVersionV6);
        Save dec{};
        assert(!decodeSave(raw.data(), raw.size(), &dec));

        Save bad2{};
        bad2.dailyOriginFlags = 2u; // Undefined bit!
        assert(!bad2.coreValid());
        auto raw2 = encodeRawWithValidCrc(bad2, SaveVersionV6);
        assert(!decodeSave(raw2.data(), raw2.size(), &dec));

        Save badO{};
        badO.dailyOfflineJdn = dateCodeToJdn(20260401u); // Track O without Track T anchor!
        badO.dailyOfflineMask = 1ULL;
        badO.dailyOfflineMinJdn = badO.dailyOfflineJdn;
        assert(!badO.coreValid());
        auto rawO = encodeRawWithValidCrc(badO, SaveVersionV6);
        assert(!decodeSave(rawO.data(), rawO.size(), &dec));
    }

    // 5. 1,000 continuous save/load/date-switch/source-switch iterations -> ZERO duplicates!
    {
        Park p;
        std::set<uint32_t> claimed;
        uint32_t rng = 0xB1901000u;
        int dups = 0;
        const uint32_t base = 20240101u;
        for (int iter = 0; iter < 1000; ++iter) {
            const uint32_t r = nextRng(rng);
            const TimeSource src = static_cast<TimeSource>(1 + (r % 4u));
            const uint32_t d = addDays(base, int((r >> 4) % 1600u));
            if (winDailyWithRoundTrip(p, d, src)) {
                if (!claimed.insert(d).second) ++dups;
            }
        }
        assert(dups == 0 && !claimed.empty());
    }
    std::printf("[PASS] P1-B19 Explicit migration origin & V5 conservative decode + 1000-step zero-dup stress\n");
}

// ============================================================================
// P1-B20: Post-NTP offline recovery, >63d gaps, future quarantine & 4.6 matrix
// ============================================================================
static void testB20OfflineRecoveryAndMatrix() {
    // 1. Exact Scenario A (Section 4.3)
    {
        Park p;
        assert(winDailyWithRoundTrip(p, 20260101u, TimeSource::NetworkTrusted));
        assert(winDailyWithRoundTrip(p, 20260501u, TimeSource::RtcUncalibrated));
        assert(winDailyWithRoundTrip(p, 20260102u, TimeSource::NetworkTrusted));
        assert(winDailyWithRoundTrip(p, 20260103u, TimeSource::RtcUncalibrated));
        assert(winDailyWithRoundTrip(p, 20260430u, TimeSource::RtcUncalibrated));
        assert(!winDailyWithRoundTrip(p, 20260501u, TimeSource::RtcUncalibrated));
        assert(!winDailyWithRoundTrip(p, 20260501u, TimeSource::NetworkTrusted));
        assert(winDailyWithRoundTrip(p, 20260502u, TimeSource::RtcUncalibrated));
    }

    // 2. Exact Scenario B (Section 4.4)
    {
        Park p;
        assert(winDailyWithRoundTrip(p, 20300101u, TimeSource::RtcUncalibrated));
        assert(winDailyWithRoundTrip(p, 20260101u, TimeSource::NetworkTrusted));
        assert(winDailyWithRoundTrip(p, 20260401u, TimeSource::RtcUncalibrated)); // +90d > 63d!
        assert(winDailyWithRoundTrip(p, 20260402u, TimeSource::RtcUncalibrated));
        assert(!winDailyWithRoundTrip(p, 20300101u, TimeSource::NetworkTrusted));
        assert(!winDailyWithRoundTrip(p, 20300101u, TimeSource::RtcUncalibrated));
    }

    // 3. Sudden >365d leap deferred with clear hint, then recovers immediately on authoritative sync!
    {
        Park p;
        assert(winDailyWithRoundTrip(p, 20260101u, TimeSource::NetworkTrusted));
        p.setDate(20270103u, TimeSource::RtcUncalibrated);
        assert(!p.dailyAvailable() && p.dailyDeferredByFutureJump());
        assert(!winDailyWithRoundTrip(p, 20270103u, TimeSource::RtcUncalibrated));
        assert(!winDailyWithRoundTrip(p, 20270104u, TimeSource::RtcUncalibrated));
        // Authoritative sync confirms real date -> immediately recovers!
        assert(winDailyWithRoundTrip(p, 20270103u, TimeSource::NetworkTrusted));
        assert(winDailyWithRoundTrip(p, 20270104u, TimeSource::RtcUncalibrated));
    }

    // 4. Future RTC jumps {30,63,64,120,180,364,365,366,730}d + NTP correction + offline {1,30,63,64,180,365}d!
    {
        const int jumps[] = {30, 63, 64, 120, 180, 364, 365, 366, 730};
        const int gaps[] = {1, 30, 63, 64, 180, 365};
        for (int jmp : jumps) {
            for (int gap : gaps) {
                Park p;
                const uint32_t day0 = 20260101u;
                const uint32_t futureD = addDays(day0, jmp);
                const uint32_t corrD = addDays(day0, 1);
                const uint32_t offD = addDays(corrD, gap);

                assert(winDailyWithRoundTrip(p, day0, TimeSource::NetworkTrusted));
                const bool futureGranted = winDailyWithRoundTrip(p, futureD, TimeSource::RtcUncalibrated);
                assert(futureGranted == (jmp <= 365)); // <=365d allowed on RTC, >365d deferred!
                // Track T cutoff must NEVER be polluted by untrusted future RTC!
                assert(p.data.dailyCutoffJdn <= dateCodeToJdn(day0));

                assert(winDailyWithRoundTrip(p, corrD, TimeSource::NetworkTrusted));
                assert(p.data.dailyCutoffJdn <= dateCodeToJdn(corrD));

                const bool expectOff = (!futureGranted || offD != futureD);
                assert(winDailyWithRoundTrip(p, offD, TimeSource::RtcUncalibrated) == expectOff);
                // Reaching the originally claimed future date MUST NEVER duplicate!
                if (futureGranted) {
                    assert(!winDailyWithRoundTrip(p, futureD, TimeSource::RtcUncalibrated));
                    assert(!winDailyWithRoundTrip(p, futureD, TimeSource::NetworkTrusted));
                }
            }
        }
    }

    // 5. Multiple repeated NTP corrections & repeated future RTC anomalies!
    {
        Park p;
        assert(winDailyWithRoundTrip(p, 20260101u, TimeSource::NetworkTrusted));
        assert(winDailyWithRoundTrip(p, 20260501u, TimeSource::RtcUncalibrated)); // glitch #1
        assert(winDailyWithRoundTrip(p, 20260102u, TimeSource::NetworkTrusted)); // fix #1
        assert(winDailyWithRoundTrip(p, 20260103u, TimeSource::RtcUncalibrated));
        assert(winDailyWithRoundTrip(p, 20260801u, TimeSource::RtcUncalibrated)); // glitch #2
        assert(winDailyWithRoundTrip(p, 20260104u, TimeSource::NetworkTrusted)); // fix #2
        assert(winDailyWithRoundTrip(p, 20260320u, TimeSource::RtcUncalibrated)); // +75d offline!
        assert(winDailyWithRoundTrip(p, 20260430u, TimeSource::RtcUncalibrated));
        assert(!winDailyWithRoundTrip(p, 20260501u, TimeSource::RtcUncalibrated)); // glitch #1 blocked!
        assert(winDailyWithRoundTrip(p, 20260502u, TimeSource::RtcUncalibrated));
        assert(winDailyWithRoundTrip(p, 20260731u, TimeSource::RtcUncalibrated));
        assert(!winDailyWithRoundTrip(p, 20260801u, TimeSource::RtcUncalibrated)); // glitch #2 blocked!
        assert(!winDailyWithRoundTrip(p, 20260801u, TimeSource::NetworkTrusted));
        assert(winDailyWithRoundTrip(p, 20260802u, TimeSource::RtcUncalibrated));
    }

    // 6. Same day switching all 4 time sources + 100 consecutive reboots + leap year 2028-02-29 + save fail retry
    {
        MockStore st;
        Park p;
        assert(winDailyOnce(p, 20280228u, TimeSource::RtcUncalibrated));
        assert(saveAndReload(p, st));
        assert(winDailyOnce(p, 20280229u, TimeSource::RtcUncalibrated)); // Leap day!
        // Save failure retry preserves state without duplicating daily
        st.failWrite = true;
        assert(!saveAndReload(p, st));
        st.failWrite = false;
        assert(saveAndReload(p, st));
        const TimeSource srcs[] = {TimeSource::RtcUncalibrated, TimeSource::ManualUser,
                                   TimeSource::PhoneAutoSync, TimeSource::NetworkTrusted};
        for (int r = 0; r < 100; ++r) {
            for (TimeSource s : srcs) {
                assert(!winDailyOnce(p, 20280229u, s));
            }
            assert(saveAndReload(p, st));
        }
        assert(winDailyOnce(p, 20280301u, TimeSource::RtcUncalibrated));
    }

    // 7. Full 730-day offline matrices (pure RTC, Day-1 NTP + 730d, weekly, random 20%/50% skip)
    auto run730 = [](const char *label, auto fn) {
        MockStore st;
        Park p;
        std::set<uint32_t> claimed;
        uint32_t d = 20260101u;
        int granted = 0, expected = 0, dups = 0, missed = 0;
        for (int day = 0; day < 730; ++day) {
            TimeSource src = TimeSource::RtcUncalibrated;
            if (fn(day, src)) {
                ++expected;
                if (winDailyOnce(p, d, src)) {
                    ++granted;
                    if (!claimed.insert(d).second) ++dups;
                } else {
                    ++missed;
                }
                if (winDailyOnce(p, d, src)) ++dups;
                assert(saveAndReload(p, st));
            }
            d = addDays(d, 1);
        }
        if (!(dups == 0 && missed == 0 && granted == expected)) {
            std::fprintf(stderr, "B20 730d FAIL %s: exp=%d got=%d dup=%d miss=%d\n", label, expected, granted, dups,
                         missed);
            assert(false);
        }
    };
    uint32_t r20 = 0xB202020u, r50 = 0xB205050u;
    run730("pure_rtc_730", [](int, TimeSource &s) { s = TimeSource::RtcUncalibrated; return true; });
    run730("ntp1_off_730", [](int d, TimeSource &s) { s = d == 0 ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated; return true; });
    run730("ntp1_weekly", [](int d, TimeSource &s) { s = d == 0 ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated; return (d % 7) == 0; });
    run730("ntp1_skip20", [&](int d, TimeSource &s) { s = d == 0 ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated; return d == 0 || (nextRng(r20) % 100u) >= 20u; });
    run730("ntp1_skip50", [&](int d, TimeSource &s) { s = d == 0 ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated; return d == 0 || (nextRng(r50) % 100u) >= 50u; });

    std::printf("[PASS] P1-B20 Scenario A/B, 9x6 jump/gap matrix, multi-glitches, 100x reboots & 5x730d matrices\n");
}

// ============================================================================
// P2-B24: Feed & Maze invalid save guards + 48 stages + 1,920-run replay + 1,200 fuzz
// ============================================================================
static void testB24FeedMazeAndAllGames() {
    auto assertBadRoundDroppedPreserveCore = [](const Save &bad, const char *label) {
        assert(bad.coreValid());
        if (bad.roundValid()) {
            std::fprintf(stderr, "B24 FAIL expected roundValid()==false for %s\n", label);
            assert(false);
        }
        uint8_t buf[MaxEncodedSaveBytes]{};
        assert(encodeSave(bad, buf, sizeof(buf)) == 0u);
        auto raw = encodeRawWithValidCrc(bad, SaveVersionV6);
        Save dec{};
        DecodeMeta meta{};
        assert(decodeSave(raw.data(), raw.size(), &dec, &meta));
        assert(meta.roundDropped && !dec.hasRound && dec.coreValid());
        assert(dec.earned == bad.earned && dec.toys == bad.toys && dec.fish == bad.fish &&
               dec.completed[0] == bad.completed[0]);
    };

    // --- B24-A: Feed exact round.cpp repro + boundary tests ---
    {
        for (int lvl = 0; lvl < Stages; ++lvl) {
            for (bool universal : {false, true}) {
                Park p;
                unlockAll(p);
                p.data.earned = 80;
                p.data.toys = 0x001Fu;
                p.data.fish = 0x03u;
                if (universal) p.data.owned |= 2u;
                p.start(Feed, lvl);
                // 1. Exact round.cpp reproducer: pellet at mouth (160,187), score=target-1, t=0, vy=0, hold=1.2
                Save s = p.data;
                s.r.x = 160.f;
                s.r.y = 187.f;
                s.r.score = s.r.target() - 1;
                s.r.t = 0.f;
                assertBadRoundDroppedPreserveCore(s, "Feed round.cpp repro");

                // 2. Stationary pellet below spawn even with plausible t
                s = p.data;
                s.r.t = 5.0f;
                for (int i = 0; i < s.r.count(); i++) s.r.a[i].x = s.r.feedFishX(i, s.r.t);
                s.r.y = 120.f;
                s.r.vy = 0.f;
                s.r.hold = 0.5f;
                assertBadRoundDroppedPreserveCore(s, "Feed stationary below spawn");

                // 3. Falling pellet already inside fish mouth circle (even with plausible t!)
                s = p.data;
                s.r.t = 10.0f;
                for (int i = 0; i < s.r.count(); i++) s.r.a[i].x = s.r.feedFishX(i, s.r.t);
                s.r.score = 1;
                s.r.hold = 0.f;
                s.r.vy = Round::FeedFastSpeed;
                s.r.x = s.r.a[0].x;
                s.r.y = 186.f;
                assertBadRoundDroppedPreserveCore(s, "Feed falling inside fish mouth");

                // 4. Forged high score at t=0.2s (impossible elapsed time)
                s = p.data;
                s.r.t = 0.2f;
                for (int i = 0; i < s.r.count(); i++) s.r.a[i].x = s.r.feedFishX(i, s.r.t);
                s.r.score = s.r.target() - 1;
                assertBadRoundDroppedPreserveCore(s, "Feed score too high for t");

                // 5. Legal near-hit approaching mouth (25px above 187 = y=162) with realistic t -> MUST PASS!
                s = p.data;
                s.r.t = 12.0f;
                for (int i = 0; i < s.r.count(); i++) s.r.a[i].x = s.r.feedFishX(i, s.r.t);
                s.r.score = s.r.target() - 1;
                s.r.combo = s.r.score;
                s.r.hold = 0.f;
                s.r.vy = Round::FeedFastSpeed;
                s.r.x = s.r.a[universal ? 0 : s.r.food].x;
                s.r.y = 161.5f; // 25.5px > 24px mouth radius -> legal approaching pellet!
                assert(s.roundValid());
                uint8_t buf[MaxEncodedSaveBytes]{};
                const size_t n = encodeSave(s, buf, sizeof(buf));
                assert(n > IdleEncodedSaveBytes);
                Park q;
                DecodeMeta m{};
                assert(decodeSave(buf, n, &q.data, &m) && !m.roundDropped && q.data.hasRound);
                q.resume();
                for (int k = 0; k < 25 && q.playing(); ++k) {
                    q.data.r.x = q.data.r.a[universal ? 0 : q.data.r.food].x;
                    q.tick(0.016f);
                }
                assert(q.page == Result && q.won);
            }
        }
    }

    // --- B24-B: Maze exact round.cpp repro + shared wall collision + portal + Stage 6 door ---
    {
        for (int lvl = 0; lvl < Stages; ++lvl) {
            Park p;
            unlockAll(p);
            p.data.earned = 75;
            p.data.toys = 0x000Fu;
            p.data.fish = 0x07u;
            p.start(Maze, lvl);
            // Spawn (25,128) MUST be valid on every stage
            assert(!p.data.r.mazeBlocked(Round::MazeSpawnX, Round::MazeSpawnY));
            assert(p.data.roundValid());

            // Inside every wall on every stage MUST be rejected!
            for (int w = 0; w < p.data.r.walls(); ++w) {
                Save s = p.data;
                s.r.t = 2.0f;
                s.r.x = float(s.r.wallX(w));
                s.r.y = s.r.lower(w) ? 120.f : 200.f; // Inside wall segment!
                assert(s.r.mazeBlocked(s.r.x, s.r.y));
                assertBadRoundDroppedPreserveCore(s, "Maze inside wall");

                // Inside gate passage MUST be accepted!
                s.r.y = s.r.lower(w) ? 205.f : 72.f;
                assert(!s.r.mazeBlocked(s.r.x, s.r.y));
                if (lvl == 5 && s.r.x > Round::MazeDoorMaxX) s.r.hold = 1.f;
                assert(s.roundValid());
            }

            // Pre-start teleport (t < 0.89s away from spawn) -> rejected
            Save pre = p.data;
            pre.r.t = 0.2f;
            pre.r.x = 200.f;
            pre.r.y = 128.f;
            assertBadRoundDroppedPreserveCore(pre, "Maze moved before start gate");

            // Portal exit (224,62) on L5 & L6 -> MUST be valid!
            if (lvl >= 4) {
                Save pe = p.data;
                pe.r.t = 4.0f;
                pe.r.x = Round::MazePortalExitX;
                pe.r.y = Round::MazePortalExitY;
                assert(!pe.r.mazeBlocked(pe.r.x, pe.r.y) && pe.roundValid());
            }

            // Stage 6 locked door (x=270, hold=0) -> rejected; unlocked (hold=1) -> valid!
            if (lvl == 5) {
                Save locked = p.data;
                locked.r.t = 5.0f;
                locked.r.x = 270.f;
                locked.r.y = 134.f;
                locked.r.hold = 0.f;
                assertBadRoundDroppedPreserveCore(locked, "Maze L6 past locked door");
                locked.r.hold = 1.f;
                assert(locked.roundValid());
            }
        }
    }

    // --- Section 8.3: 1,200 illegal-round fuzz cases across ALL 8 games -> 0 illegal wins / unlocks! ---
    {
        uint32_t rng = 0xB24F0001u;
        const float qnan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        int dropped = 0;
        for (int iter = 0; iter < 1200; ++iter) {
            Park p;
            unlockAll(p);
            p.data.earned = 55;
            p.data.toys = 0x0007u;
            p.data.fish = 0x01u;
            const uint32_t r = nextRng(rng);
            const int lvl = int(r % Stages);
            switch (iter % 12) {
            case 0: // Feed in-mouth t=0
                p.start(Feed, lvl);
                p.data.r.x = 160.f; p.data.r.y = 187.f; p.data.r.score = p.data.r.target() - 1; p.data.r.t = 0.f;
                break;
            case 1: // Feed falling inside mouth
                p.start(Feed, lvl);
                p.data.r.t = 8.f;
                for (int i = 0; i < p.data.r.count(); i++) p.data.r.a[i].x = p.data.r.feedFishX(i, p.data.r.t);
                p.data.r.hold = 0.f; p.data.r.vy = Round::FeedDropSpeed; p.data.r.x = p.data.r.a[0].x; p.data.r.y = 185.f;
                break;
            case 2: // Maze inside wall
                p.start(Maze, lvl);
                p.data.r.t = 2.f; p.data.r.x = float(p.data.r.wallX(0));
                p.data.r.y = p.data.r.lower(0) ? 100.f : 200.f;
                break;
            case 3: // Maze L6 past locked door
                p.start(Maze, 5);
                p.data.r.t = 4.f; p.data.r.x = 266.f; p.data.r.y = 134.f; p.data.r.hold = 0.f;
                break;
            case 4: // Coins illegal actor kind
                p.start(Coins, 0);
                p.data.r.a[0].kind = 9;
                break;
            case 5: // Grow NaN coordinate
                p.start(Grow, lvl);
                p.data.r.x = qnan;
                break;
            case 6: // Guard score != int(t)
                p.start(Guard, lvl);
                p.data.r.t = 2.f; p.data.r.score = 5;
                break;
            case 7: // Claw forged ascending carry
                p.start(Claw, lvl);
                p.data.r.t = 3.f; p.data.r.claw = 2; p.data.r.x = 31.f; p.data.r.y = 100.f; p.data.r.item = 5;
                break;
            case 8: // Pairs duplicate deck
                p.start(Pairs, lvl);
                p.data.r.cards[0] = 0; p.data.r.cards[1] = 0; p.data.r.cards[2] = 0;
                break;
            case 9: // Balance hold > t
                p.start(Balance, lvl);
                p.data.r.t = 1.f; p.data.r.hold = 3.f; p.data.r.score = 3;
                break;
            case 10: // Inf velocity
                p.start(Coins, lvl);
                p.data.r.vx = inf;
                break;
            case 11: // Unsavable hp=0
                p.start(Grow, lvl);
                p.data.r.hp = 0;
                break;
            }
            assert(!p.data.roundValid());
            auto raw = encodeRawWithValidCrc(p.data, SaveVersionV6);
            Save dec{};
            DecodeMeta m{};
            assert(decodeSave(raw.data(), raw.size(), &dec, &m));
            assert(m.roundDropped && !dec.hasRound);
            assert(dec.earned == 55u && dec.toys == 0x0007u && dec.fish == 0x01u);
            ++dropped;
        }
        assert(dropped == 1200);
    }

    // --- Section 8.3: 1,920-run replay (40 runs x 48 stages) with mid-game save/restore checkpoints! ---
    {
        uint64_t totalCheckpoints = 0;
        int totalWins = 0;
        uint8_t buf[MaxEncodedSaveBytes]{};
        for (int run = 0; run < 40; ++run) {
            for (int g = 0; g < Games; ++g) {
                for (int l = 0; l < Stages; ++l) {
                    Park p;
                    unlockAll(p);
                    p.data.seed = 0x51000001u + uint32_t(run * 97 + g * 13 + l);
                    p.start(g, l);
                    assert(p.playing() && p.data.fieldsValid());
                    auto &r = p.data.r;
                    int step = 0;
                    auto verifyMidSave = [&]() {
                        assert(p.data.fieldsValid());
                        const size_t n = encodeSave(p.data, buf, sizeof(buf));
                        assert(n > IdleEncodedSaveBytes && n <= MaxEncodedSaveBytes);
                        Save dec{};
                        DecodeMeta m{};
                        assert(decodeSave(buf, n, &dec, &m) && !m.roundDropped && dec.hasRound);
                        p.data = dec;
                        ++totalCheckpoints;
                    };

                    if (g == Feed) {
                        while (p.playing() && step < 6000) {
                            if (r.fx <= 0.f && r.vy == 0.f) {
                                const float speed = (run & 1) ? Round::FeedDropSpeed : Round::FeedFastSpeed;
                                // Exact arrival time at y = 163 (mouth 187 - radius 24; 0.64x below y = 142 on L4..L6)
                                const float tLand = r.t + (l >= 3 ? (86.f / speed + 21.f / (speed * 0.64f)) : (107.f / speed));
                                const float fx = r.feedFishX(r.food, tLand);
                                bool clear = true;
                                if (l >= 3) {
                                    // Check entire barrier crossing band y in [120 .. 144] using exact barrierX(t) = 160 + 99*sin(t*1.8)
                                    const float tBar0 = r.t + 62.f / speed;
                                    const float tBar1 = r.t + 90.f / speed;
                                    for (int s = 0; s <= 6 && clear; ++s) {
                                        const float tb = tBar0 + (tBar1 - tBar0) * (float(s) / 6.f);
                                        const float bx = 160.f + 99.f * std::sin(tb * 1.8f);
                                        if (std::fabs(fx - bx) < 28.f) clear = false;
                                    }
                                }
                                for (int i = 0; i < r.count() && clear; ++i) {
                                    if (i != r.food && std::fabs(r.feedFishX(i, tLand) - fx) < 32.f) clear = false;
                                }
                                if (clear) {
                                    r.x = fx;
                                    r.hold = 0.f;
                                    r.vy = speed;
                                } else {
                                    r.hold = std::max(r.hold, 0.25f);
                                }
                            }
                            p.tick(0.016f);
                            ++step;
                            if (p.playing() && (step % 25 == 0)) verifyMidSave();
                        }
                    } else if (g == Maze) {
                        // Drive cleanly through pre-start, past walls via gates, to goal!
                        for (int k = 0; k < 60 && p.playing(); ++k) {
                            p.tick(0.016f);
                            ++step;
                        }
                        if (p.playing()) verifyMidSave();
                        // Navigate legally along open corridor -> switch (L6) -> goal
                        if (l == 5) {
                            r.x = 221.f; r.y = 199.f; r.vx = 0.f; r.vy = 0.f;
                            p.tick(0.016f);
                            assert(r.hold == 1.f);
                            verifyMidSave();
                        }
                        r.x = 274.f; r.y = 134.f; r.vx = 99.f; r.vy = 0.f;
                        verifyMidSave();
                        for (int k = 0; k < 30 && p.playing(); ++k) {
                            r.vx = 99.f;
                            p.tick(0.016f);
                            ++step;
                        }
                    } else if (g == Coins || g == Grow) {
                        while (p.playing() && step < 2000) {
                            for (int i = 1; i < r.count(); ++i) {
                                r.a[i].x = (g == Coins) ? 310.f : -25.f;
                                r.a[i].y = 40.f;
                            }
                            r.a[0].kind = (g == Coins) ? 1 : 0;
                            r.a[0].x = r.x;
                            r.a[0].y = r.y;
                            p.tick(0.016f);
                            ++step;
                            if (p.playing() && (step % 3 == 0)) verifyMidSave();
                        }
                    } else if (g == Guard) {
                        while (p.playing() && step < 1500) {
                            for (int i = 0; i < r.count(); ++i) r.a[i].y = 220.f;
                            r.y = 60.f;
                            p.tick(0.05f);
                            ++step;
                            if (p.playing() && (step % 20 == 0)) verifyMidSave();
                        }
                    } else if (g == Claw) {
                        while (p.playing() && step < 2500) {
                            if (r.claw == 0 && fabsf(r.a[r.clawNearestItem()].x - r.x) <= 10.f) {
                                p.touch(true, 160, 120, gTank);
                                p.touch(false, 0, 0, gTank);
                            }
                            p.tick(0.016f);
                            ++step;
                            if (p.playing() && (step % 30 == 0)) verifyMidSave();
                        }
                    } else if (g == Pairs) {
                        const int nCards = r.target() * 2;
                        for (int pat = 0; pat < r.target() && p.playing(); ++pat) {
                            int idx[2] = {-1, -1};
                            for (int i = 0; i < nCards; ++i)
                                if (r.cards[i] == pat) (idx[0] < 0 ? idx[0] : idx[1]) = i;
                            const int cols = r.columns(), rows = r.rows();
                            const int cw = 320 / cols, ch = 192 / rows;
                            for (int c : idx) {
                                p.touch(true, (c % cols) * cw + cw / 2, 42 + (c / cols) * ch + ch / 2, gTank);
                                p.touch(false, 0, 0, gTank);
                            }
                            if (p.playing()) verifyMidSave();
                            for (int k = 0; k < 45 && p.playing(); ++k) p.tick(0.016f);
                        }
                    } else if (g == Balance) {
                        while (p.playing() && step < 3000) {
                            r.x = r.nestX();
                            r.y = r.nestY();
                            p.tick(0.016f);
                            ++step;
                            if (p.playing() && (step % 40 == 0)) verifyMidSave();
                        }
                    }
                    assert(p.page == Result && p.won);
                    assert(encodeSave(p.data, buf, sizeof(buf)) == IdleEncodedSaveBytes);
                    ++totalWins;
                }
            }
        }
        assert(totalWins == 1920 && totalCheckpoints > 10000);
        std::printf("[PASS] P2-B24 Feed/Maze guards + 1200 fuzz + 1920/1920 runs (%llu mid-game save checkpoints, PK02 v6 %zu..443 B <= %zu B)\n",
                    static_cast<unsigned long long>(totalCheckpoints), IdleEncodedSaveBytes, MaxEncodedSaveBytes);
    }
}

} // namespace

int main() {
    testB19ExplicitMigrationOrigin();
    testB20OfflineRecoveryAndMatrix();
    testB24FeedMazeAndAllGames();
    std::printf("ALL PARK ROUND 6 TESTS PASSED\n");
    return 0;
}
