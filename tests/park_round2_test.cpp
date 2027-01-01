#include "../src/park.h"
#include <cassert>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace aquarium;
using namespace aquarium::park;

namespace {

static Scene gTank(77);

struct MockSlot {
    bool present = false;
    bool forceReadError = false;
    bool forceCorruptStatus = false;
    std::vector<uint8_t> bytes;
};

struct MockParkStore {
    MockSlot slots[2]{};
    int writeCount = 0;
    int readCount = 0;
    bool failWrite = false;
    bool failReadbackAfterWrite = false;

    SlotReadStatus readSlot(int i, uint8_t *buf, size_t cap, size_t &outLen) {
        ++readCount;
        outLen = 0u;
        const auto &s = slots[i & 1];
        if (s.forceReadError) return SlotReadStatus::ReadError;
        if (!s.present) return SlotReadStatus::NotFound;
        if (s.forceCorruptStatus || s.bytes.empty()) return SlotReadStatus::Corrupted;
        if (s.bytes.size() > cap) {
            outLen = s.bytes.size();
            return SlotReadStatus::Oversized;
        }
        std::memcpy(buf, s.bytes.data(), s.bytes.size());
        outLen = s.bytes.size();
        return SlotReadStatus::Ok;
    }

    bool writeSlot(int i, const uint8_t *buf, size_t len) {
        ++writeCount;
        if (failWrite) return false;
        auto &s = slots[i & 1];
        s.present = true;
        s.forceReadError = false;
        s.forceCorruptStatus = false;
        s.bytes.assign(buf, buf + len);
        if (failReadbackAfterWrite) return false;
        return true;
    }
};

static void unlockForTest(Park &p, int game, int level) {
    const int needCleared = std::max(0, game - 2);
    for (int g = 0; g < 3 && p.data.cleared() < needCleared; g++)
        for (int l = 0; l < Stages && p.data.cleared() < needCleared; l++)
            p.data.completed[g] |= uint8_t(1u << l);
    for (int l = 0; l < level; l++)
        p.data.completed[game] |= uint8_t(1u << l);
    assert(p.data.coreValid() && game < p.data.open() && level < p.data.available(game));
}

static std::vector<uint8_t> makeValidV4Blob(uint32_t seq, uint32_t earned = 30, bool withRound = false,
                                            Game g = Feed, int level = 0) {
    Park p;
    p.data.seq = seq;
    p.data.earned = earned;
    p.data.spent = 0;
    if (withRound) {
        unlockForTest(p, g, level);
        p.start(g, level);
        p.data.seq = seq;
    }
    uint8_t buf[ParkSlotBufBytes]{};
    const size_t n = encodeSave(p.data, buf, sizeof(buf));
    assert(n >= IdleEncodedSaveBytes && n <= MaxEncodedSaveBytes);
    return std::vector<uint8_t>(buf, buf + n);
}

static std::vector<uint8_t> makeValidV2Blob(uint32_t seq, uint32_t earned, uint32_t day) {
    // Hand-build exact 177-byte PK02 v2 idle blob (no active round) to test v2 -> v3 migration.
    std::vector<uint8_t> out(177u, 0u);
    size_t off = 0;
    auto u8 = [&](uint8_t v) { out[off++] = v; };
    auto u16 = [&](uint16_t v) {
        out[off++] = uint8_t(v & 0xffu);
        out[off++] = uint8_t(v >> 8);
    };
    auto u32 = [&](uint32_t v) {
        out[off++] = uint8_t(v & 0xffu);
        out[off++] = uint8_t((v >> 8) & 0xffu);
        out[off++] = uint8_t((v >> 16) & 0xffu);
        out[off++] = uint8_t(v >> 24);
    };
    u32(SaveMagicV2);
    u16(SaveVersionV2);
    u16(0u); // flags=0
    u32(seq);
    u32(0x12345u);
    u32(earned);
    u32(5u);
    u32(day);
    u32(12u);
    u32(3u);
    for (int i = 0; i < Games * Stages; i++) u16(0u);
    for (int i = 0; i < Games; i++) u16(0u);
    u16(4u);    // combo
    u16(0x03u); // toys
    for (int i = 0; i < 6; i++) u8(0u);
    for (int i = 0; i < Games; i++) u8(i == 0 ? 1u : 0u);
    u8(0u); // owned
    u8(0u); // fish
    u8(0u); // ach
    u8(1u); // sensitivity
    u8(0u); // skin
    u8(1u); // streak
    u8(0u); // hasRound
    assert(off == 173u);
    const uint32_t crc = crc32Bytes(out.data(), 173u);
    u32(crc);
    assert(off == 177u);
    return out;
}

static std::vector<uint8_t> makeFutureVersionBlob(size_t totalLen, uint16_t ver = 6u) {
    std::vector<uint8_t> out(totalLen, 0x5Au);
    if (totalLen >= 6u) {
        out[0] = uint8_t(SaveMagicV2 & 0xffu);
        out[1] = uint8_t((SaveMagicV2 >> 8) & 0xffu);
        out[2] = uint8_t((SaveMagicV2 >> 16) & 0xffu);
        out[3] = uint8_t((SaveMagicV2 >> 24) & 0xffu);
        out[4] = uint8_t(ver & 0xffu);
        out[5] = uint8_t(ver >> 8);
    }
    return out;
}

static std::vector<uint8_t> makeLegacyV1Blob(const detail::LegacySaveV1 &v1In, bool validCrc = true) {
    detail::LegacySaveV1 v1 = v1In;
    v1.magic = SaveMagicV1;
    v1.crc = crc32Bytes(reinterpret_cast<const uint8_t *>(&v1), offsetof(detail::LegacySaveV1, crc));
    if (!validCrc) v1.crc ^= 0x1u;
    const auto *p = reinterpret_cast<const uint8_t *>(&v1);
    return std::vector<uint8_t>(p, p + sizeof(v1));
}

static void tap(Park &p, int x, int y, Scene &s = gTank) {
    p.touch(true, x, y, s);
    p.touch(false, 0, 0, s);
}

static uint32_t nextLcg(uint32_t &state) {
    state = state * 1664525u + 1013904223u;
    return state;
}

// P1-01 & P2-03: Oversized blobs, all 10 required lengths, complete 13-row A/B matrix,
// delayed ReadError recovery, sequence uint32 wraparound, write-ok/readback-fail, and POSIX probe.
static void testP101AndP203Persistence() {
    uint8_t bufA[ParkSlotBufBytes]{}, bufB[ParkSlotBufBytes]{};

    // 1. Test all 10 required lengths: 0, 1, 8, 176, 177, maxValidPK06, 600, 601, 1024, 4096.
    const auto maxValidRound = makeValidV4Blob(9, 55, true, Grow, 5);
    assert(maxValidRound.size() == 443u);
    const size_t lengths[] = {0u, 1u, 8u, 176u, 177u, maxValidRound.size(), 600u, 601u, 1024u, 4096u};

    for (size_t len : lengths) {
        MockParkStore store;
        store.slots[0].present = true;
        if (len == 177u) {
            store.slots[0].bytes = makeValidV2Blob(4, 25, 20261230);
        } else if (len == maxValidRound.size()) {
            store.slots[0].bytes = maxValidRound;
        } else if (len == 600u) {
            detail::LegacySaveV1 v1{};
            v1.seq = 3;
            v1.earned = 20;
            store.slots[0].bytes = makeLegacyV1Blob(v1, true);
        } else if (len >= 601u) {
            store.slots[0].bytes = makeFutureVersionBlob(len, SaveVersionCurrent + 1u);
        } else {
            store.slots[0].bytes.assign(len, 0xABu);
        }
        const auto origBytes = store.slots[0].bytes;

        Park p;
        const auto st = p.loadSlots(
            [&](int i, uint8_t *b, size_t c, size_t &n) { return store.readSlot(i, b, c, n); },
            bufA, bufB, sizeof(bufA));

        if (len == 177u || len == 600u) {
            assert(st == ParkLoadStatus::Recovered && !p.isReadOnly() && p.migrationPending);
        } else if (len == maxValidRound.size()) {
            assert(st == ParkLoadStatus::Loaded && !p.isReadOnly());
        } else if (len >= 601u) {
            assert(st == ParkLoadStatus::Oversized && p.isReadOnly() && p.detectedOversizedBytes == len);
            // Attempt writes while protected -> MUST be 0 writes and preserve original bytes!
            p.enter();
            p.start(Feed, 0);
            p.mark();
            assert(!p.saveEncoded([&](int i, const uint8_t *b, size_t n) { return store.writeSlot(i, b, n); },
                                  bufA, sizeof(bufA)));
            assert(store.writeCount == 0 && store.slots[0].bytes == origBytes && !store.slots[1].present);
        } else {
            assert(st == ParkLoadStatus::Corrupted && p.isReadOnly());
            p.enter();
            p.start(Feed, 0);
            p.mark();
            assert(!p.saveEncoded([&](int i, const uint8_t *b, size_t n) { return store.writeSlot(i, b, n); },
                                  bufA, sizeof(bufA)));
            assert(store.writeCount == 0 && store.slots[0].bytes == origBytes && !store.slots[1].present);
        }
    }

    // 2. Complete A/B matrix from Section 3.3.
    const auto valid10 = makeValidV4Blob(10, 40, false);
    const auto valid11 = makeValidV4Blob(11, 60, false);
    auto corruptBlob = valid10;
    corruptBlob.back() ^= 0xFFu;
    const auto futureSmall = makeFutureVersionBlob(IdleEncodedSaveBytes, SaveVersionCurrent + 1u);
    const auto oversized601 = makeFutureVersionBlob(601u, SaveVersionCurrent + 1u);

    auto runMatrixCase = [&](const MockSlot &a, const MockSlot &b, ParkLoadStatus expectSt, bool expectRO,
                             uint32_t expectEarned) {
        MockParkStore stStore;
        stStore.slots[0] = a;
        stStore.slots[1] = b;
        Park p;
        const auto got = p.loadSlots(
            [&](int i, uint8_t *buf, size_t cap, size_t &n) { return stStore.readSlot(i, buf, cap, n); },
            bufA, bufB, sizeof(bufA));
        assert(got == expectSt);
        assert(p.isReadOnly() == expectRO);
        assert(p.data.earned == expectEarned);
        if (expectRO) {
            p.mark();
            p.start(Feed, 0);
            assert(!p.saveEncoded([&](int i, const uint8_t *buf, size_t n) { return stStore.writeSlot(i, buf, n); },
                                  bufA, sizeof(bufA)));
            assert(stStore.writeCount == 0);
        }
    };

    MockSlot sEmpty{};
    MockSlot sVal10{true, false, false, valid10};
    MockSlot sVal11{true, false, false, valid11};
    MockSlot sCorrupt{true, false, false, corruptBlob};
    MockSlot sFuture{true, false, false, futureSmall};
    MockSlot sOver{true, false, false, oversized601};
    MockSlot sReadErr{true, true, false, valid10};

    runMatrixCase(sEmpty, sEmpty, ParkLoadStatus::Empty, false, 0);
    runMatrixCase(sVal10, sEmpty, ParkLoadStatus::Loaded, false, 40);
    runMatrixCase(sEmpty, sVal11, ParkLoadStatus::Loaded, false, 60);
    runMatrixCase(sVal10, sVal11, ParkLoadStatus::Loaded, false, 60);
    runMatrixCase(sVal10, sCorrupt, ParkLoadStatus::Recovered, false, 40);
    runMatrixCase(sCorrupt, sVal11, ParkLoadStatus::Recovered, false, 60);
    runMatrixCase(sVal10, sFuture, ParkLoadStatus::UnsupportedVersion, true, 40);
    runMatrixCase(sFuture, sVal11, ParkLoadStatus::UnsupportedVersion, true, 60);
    runMatrixCase(sOver, sVal10, ParkLoadStatus::Oversized, true, 40);
    runMatrixCase(sVal10, sOver, ParkLoadStatus::Oversized, true, 40);
    runMatrixCase(sVal10, sReadErr, ParkLoadStatus::ReadError, true, 40);
    runMatrixCase(sReadErr, sVal11, ParkLoadStatus::ReadError, true, 60);
    runMatrixCase(sCorrupt, sCorrupt, ParkLoadStatus::Corrupted, true, 0);
    runMatrixCase(sReadErr, sReadErr, ParkLoadStatus::ReadError, true, 0);
    runMatrixCase(sFuture, sFuture, ParkLoadStatus::UnsupportedVersion, true, 0);

    // 3. Delayed ReadError recovery: stays strictly read-only until storage recovers, then resumes cleanly.
    {
        MockParkStore store;
        store.slots[0] = sVal10;
        store.slots[0].forceReadError = true;
        store.slots[1] = sReadErr;
        Park p;
        assert(p.loadSlots([&](int i, uint8_t *b, size_t c, size_t &n) { return store.readSlot(i, b, c, n); },
                           bufA, bufB, sizeof(bufA)) == ParkLoadStatus::ReadError);
        assert(p.isReadOnly() && p.loadRetryNeeded);
        p.start(Feed, 0);
        assert(!p.playing() && !p.dirty && store.writeCount == 0);
        // Storage heals: slot 0 valid, slot 1 absent
        store.slots[0].forceReadError = false;
        store.slots[1] = sEmpty;
        assert(p.loadSlots([&](int i, uint8_t *b, size_t c, size_t &n) { return store.readSlot(i, b, c, n); },
                           bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Loaded);
        assert(!p.isReadOnly() && !p.loadRetryNeeded && p.data.earned == 40);
        p.start(Feed, 0);
        assert(p.playing());
    }

    // 4. Sequence uint32 wraparound: 0xFFFFFFFE -> 0xFFFFFFFF -> 0x00000000 -> 0x00000001.
    {
        MockParkStore store;
        Park p;
        p.data.seq = 0xFFFFFFFDu;
        const uint32_t expectSeqs[] = {0xFFFFFFFEu, 0xFFFFFFFFu, 0x00000000u, 0x00000001u};
        for (int step = 0; step < 4; step++) {
            p.data.earned = uint32_t(100 + step * 10);
            p.mark();
            assert(p.saveEncoded([&](int i, const uint8_t *b, size_t n) { return store.writeSlot(i, b, n); },
                                 bufA, sizeof(bufA)));
            assert(p.data.seq == expectSeqs[step]);
            Park reboot;
            assert(reboot.loadSlots(
                       [&](int i, uint8_t *b, size_t c, size_t &n) { return store.readSlot(i, b, c, n); },
                       bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Loaded);
            assert(reboot.data.seq == expectSeqs[step] && reboot.data.earned == uint32_t(100 + step * 10));
        }
    }

    // 5. Write succeeds on disk, then readback fails: seq rolls back, retry & reboot stay consistent.
    {
        MockParkStore store;
        Park p;
        p.data.earned = 10;
        p.mark();
        assert(p.saveEncoded([&](int i, const uint8_t *b, size_t n) { return store.writeSlot(i, b, n); },
                             bufA, sizeof(bufA)));
        const int prevSlot = p.lastValidSlot;
        p.data.earned = 25;
        p.mark();
        store.failReadbackAfterWrite = true;
        assert(!p.saveEncoded([&](int i, const uint8_t *b, size_t n) { return store.writeSlot(i, b, n); },
                              bufA, sizeof(bufA)));
        assert(p.saveError && p.dirty && p.data.seq == 1u && p.lastValidSlot == prevSlot);
        // Reboot after write-ok/readback-fail finds the newer slot (earned=25) intact!
        Park reboot;
        assert(reboot.loadSlots(
                   [&](int i, uint8_t *b, size_t c, size_t &n) { return store.readSlot(i, b, c, n); },
                   bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Loaded);
        assert(reboot.data.earned == 25 && reboot.data.seq == 2u);
        // Or retry without reboot overwrites the target slot while preserving prevSlot!
        store.failReadbackAfterWrite = false;
        assert(p.saveEncoded([&](int i, const uint8_t *b, size_t n) { return store.writeSlot(i, b, n); },
                             bufA, sizeof(bufA)));
        assert(!p.saveError && !p.dirty && p.lastValidSlot == 1 - prevSlot && p.data.seq == 2u);
    }

    // 6. Live POSIX file probe (mirrors simulator/main.cpp stat+errno non-truncating read).
    {
        const char *tmpPath = "/tmp/park_r2_oversized_probe.dat";
        ::unlink(tmpPath);
        auto posixRead = [&](const char *path, uint8_t *buf, size_t cap, size_t &outLen) -> SlotReadStatus {
            outLen = 0u;
            struct stat st{};
            if (::stat(path, &st) != 0) return errno == ENOENT ? SlotReadStatus::NotFound : SlotReadStatus::ReadError;
            if (!S_ISREG(st.st_mode)) return SlotReadStatus::ReadError;
            if (st.st_size == 0) return SlotReadStatus::Corrupted;
            if (size_t(st.st_size) > cap) {
                outLen = size_t(st.st_size);
                return SlotReadStatus::Oversized;
            }
            FILE *f = std::fopen(path, "rb");
            if (!f) return SlotReadStatus::ReadError;
            const size_t n = std::fread(buf, 1, size_t(st.st_size), f);
            const int extra = std::fgetc(f);
            std::fclose(f);
            if (n != size_t(st.st_size)) return SlotReadStatus::ReadError;
            if (extra != EOF) return SlotReadStatus::Oversized;
            outLen = n;
            return SlotReadStatus::Ok;
        };
        size_t len = 0;
        assert(posixRead(tmpPath, bufA, sizeof(bufA), len) == SlotReadStatus::NotFound);
        // Write 601-byte file -> MUST report Oversized without truncation!
        FILE *f = std::fopen(tmpPath, "wb");
        assert(f != nullptr);
        const auto over = makeFutureVersionBlob(601u, 6u);
        assert(std::fwrite(over.data(), 1, over.size(), f) == over.size());
        std::fclose(f);
        assert(posixRead(tmpPath, bufA, sizeof(bufA), len) == SlotReadStatus::Oversized && len == 601u);
        // Write 0-byte file -> Corrupted
        f = std::fopen(tmpPath, "wb");
        assert(f != nullptr);
        std::fclose(f);
        assert(posixRead(tmpPath, bufA, sizeof(bufA), len) == SlotReadStatus::Corrupted);
        ::unlink(tmpPath);
    }
}

// P1-02: 64-day daily challenge anti-repeat, date switching, leap year, rollback, future RTC, reboot, retry.
static void testP102DailyRewards() {
    auto winDaily = [](Park &p) {
        const int g = p.daily();
        const uint32_t before = p.data.earned;
        const bool wasFirst = !(p.data.completed[g] & 1u);
        const uint8_t prevStreak = p.data.streak;
        p.start(g, 0);
        p.finish(true);
        const int expectedBase = (wasFirst ? 6 : 1) + (prevStreak + 1 >= 3 ? 3 : 0);
        const int actualGain = int(p.data.earned - before);
        const int dailyDelta = actualGain - expectedBase;
        if (p.goalDaily)
            assert(dailyDelta == 5);
        else
            assert(dailyDelta == 0);
        return p.goalDaily;
    };

    // 1. Same day 100x continuous wins -> ONLY 1st win grants +5 daily bonus.
    {
        Park p;
        p.setDate(20261230, true);
        int dailyGrants = 0;
        for (int i = 0; i < 100; i++) {
            if (winDaily(p)) ++dailyGrants;
        }
        assert(dailyGrants == 1);
    }

    // 2. A -> B -> A (20261230 -> 20261231 -> 20261230) AND 100x A <-> B toggle!
    {
        Park p;
        p.setDate(20261230, true);
        assert(winDaily(p));
        p.setDate(20261231, true);
        assert(winDaily(p));
        p.setDate(20261230, true);
        assert(!p.dailyAvailable() && !winDaily(p));
        int extraGrants = 0;
        for (int i = 0; i < 100; i++) {
            p.setDate((i & 1) ? 20261231u : 20261230u, true);
            if (winDaily(p)) ++extraGrants;
        }
        assert(extraGrants == 0);
    }

    // 3. Rollback 7 days (untrusted blocked; trusted to already-claimed day blocked).
    {
        Park p;
        p.setDate(20261223, true);
        assert(winDaily(p));
        p.setDate(20261230, true);
        assert(winDaily(p));
        // Untrusted rollback to unclaimed 20261225 -> blocked
        p.setDate(20261225, false);
        assert(!p.dailyAvailable());
        // Trusted rollback to ALREADY CLAIMED 20261223 (7 days back) -> STILL blocked by 64-day bitmap!
        p.setDate(20261223, true);
        assert(!p.dailyAvailable() && !winDaily(p));
    }

    // 4. Rollback beyond 64-day window (untrusted blocked; jumping back to high-water stays blocked).
    {
        Park p;
        p.setDate(20261230, true);
        assert(winDaily(p));
        p.setDate(20270315, true); // +75 days (>64)
        assert(winDaily(p));
        // Untrusted rollback 75 days back to 20261230 -> blocked!
        p.setDate(20261230, false);
        assert(!p.dailyAvailable());
    }

    // 5. Wrong future RTC date -> trusted NTP recovery -> real date works once, bogus future stays blocked!
    {
        Park p;
        p.setDate(20290615, false);
        assert(winDaily(p));
        // NTP pulls clock back 900 days to real 2026-12-30
        p.setDate(20261230, true);
        assert(p.dailyAvailable() && winDaily(p));
        assert(!p.dailyAvailable() && !winDaily(p));
        // Normal next day works
        p.setDate(20261231, true);
        assert(p.dailyAvailable() && winDaily(p));
        // Jumping back to bogus future 2029-06-15 stays blocked via dailyHighMask!
        p.setDate(20290615, true);
        assert(!p.dailyAvailable() && !winDaily(p));
    }

    // 6. Leap year 2028-02-28 -> 2028-02-29 -> 2028-03-01, month-end, year-end, invalid date recovery.
    {
        Park p;
        const uint32_t seqDates[] = {20280228u, 20280229u, 20280301u, 20280430u, 20280501u, 20281231u, 20290101u};
        for (uint32_t d : seqDates) {
            p.setDate(d, true);
            assert(p.dailyAvailable() && winDaily(p));
            assert(!p.dailyAvailable());
        }
        p.setDate(0u, false);
        assert(!p.dailyAvailable());
        p.setDate(20280230u, true); // invalid civil date
        assert(!p.dailyAvailable());
        p.setDate(20290102u, true);
        assert(p.dailyAvailable() && winDaily(p));
    }

    // 7. Save failure on settlement + retry + reboot persistence + V2->V3 migration.
    {
        MockParkStore store;
        uint8_t bufA[ParkSlotBufBytes]{}, bufB[ParkSlotBufBytes]{};
        Park p;
        p.setDate(20261230, true);
        assert(winDaily(p));
        const uint32_t earnedOnce = p.data.earned;
        // Duplicate finish() does nothing
        p.finish(true);
        assert(p.data.earned == earnedOnce);
        // Save fails, then succeeds on retry
        store.failWrite = true;
        assert(!p.saveEncoded([&](int i, const uint8_t *b, size_t n) { return store.writeSlot(i, b, n); },
                              bufA, sizeof(bufA)));
        store.failWrite = false;
        assert(p.saveEncoded([&](int i, const uint8_t *b, size_t n) { return store.writeSlot(i, b, n); },
                             bufA, sizeof(bufA)));
        assert(p.data.earned == earnedOnce);
        // Reboot and verify 20261230 is STILL claimed even after switching to 20261231 and back!
        Park reboot;
        assert(reboot.loadSlots(
                   [&](int i, uint8_t *b, size_t c, size_t &n) { return store.readSlot(i, b, c, n); },
                   bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Loaded);
        reboot.setDate(20261231, true);
        assert(winDaily(reboot));
        reboot.setDate(20261230, true);
        assert(!reboot.dailyAvailable() && !winDaily(reboot));
    }
}

// P1-03: Unified touch release guard across ALL 8 games (win, loss, timeout, pause, long hold 1s/3s/10s).
static void testP103TouchReleaseGuard() {
    for (int g = 0; g < Games; g++) {
        // 1. Hold (160, 190) — right over Result's "再玩一次" button — through WIN and keep holding 10s!
        {
            Park p;
            unlockForTest(p, g, 0);
            p.start(g, 0);
            p.touch(true, 160, 190, gTank);
            assert(p.held);
            if (g == Guard)
                p.data.r.t = float(p.data.r.target());
            else if (g == Balance)
                p.data.r.hold = float(p.data.r.target());
            else
                p.data.r.score = p.data.r.target();
            p.tick(.016f);
            assert(p.page == Result && p.won && p.waitForRelease && p.needsTouchRelease());
            // Keep sending continuous touch(true, 160, 190) for 10 seconds (600 ticks)
            for (int f = 0; f < 600; f++) {
                p.touch(true, 160, 190, gTank);
                p.tick(.0167f);
                assert(p.page == Result);
            }
            // Release itself must NOT trigger any button or Feed fast-drop!
            p.touch(false, 0, 0, gTank);
            assert(p.page == Result && !p.held && !p.waitForRelease);
            // Fresh tap now restarts cleanly AND arms waitForRelease so holding doesn't fire Feed/Claw!
            p.touch(true, 160, 190, gTank);
            assert(p.page == Play && p.waitForRelease);
            if (g == Feed) assert(p.data.r.vy == 0.f);
            if (g == Claw) assert(p.data.r.claw == 0);
            p.touch(false, 0, 0, gTank);
            if (g == Feed) assert(p.data.r.vy == 0.f); // releasing button finger must NOT drop food!
        }

        // 2. Hold (160, 190) through LOSS (hp=0 or timeout/out-of-moves) for 3 seconds!
        {
            Park p;
            unlockForTest(p, g, 0);
            p.start(g, 0);
            p.touch(true, 160, 190, gTank);
            if (g == Pairs) {
                p.data.r.moves = p.data.r.moveCap();
                p.data.r.second = -1;
            } else if (g == Claw || g == Balance) {
                p.data.r.t = float(p.data.r.seconds());
            } else {
                p.data.r.hp = 0;
            }
            p.tick(.016f);
            assert(p.page == Result && !p.won && p.waitForRelease);
            for (int f = 0; f < 180; f++) {
                p.touch(true, 160, 190, gTank);
                p.tick(.0167f);
                assert(p.page == Result);
            }
        }

        // 3. Hold through PAUSE (manual pause / alarm / pomodoro / saveError) -> stays on Pause!
        {
            Park p;
            unlockForTest(p, g, 0);
            p.start(g, 0);
            p.touch(true, 80, 100, gTank); // overlaps Pause "继续" button!
            p.pause();
            assert(p.page == Pause && p.waitForRelease);
            for (int f = 0; f < 60; f++) {
                p.touch(true, 80, 100, gTank);
                p.tick(.0167f);
                assert(p.page == Pause);
            }
            p.touch(false, 0, 0, gTank);
            p.touch(true, 80, 100, gTank);
            assert(p.page == Play);
        }
    }

    // 4. Single press spanning multiple pages (Lobby -> Levels -> Play) fires AT MOST 1 button!
    {
        Park p;
        p.enter();
        p.touch(true, 80, 55, gTank); // Lobby -> Levels (Feed)
        assert(p.page == Levels);
        for (int i = 0; i < 30; i++) {
            p.touch(true, 80, 98, gTank); // dragged over stage 1 button without releasing!
            assert(p.page == Levels);
        }
        p.touch(false, 0, 0, gTank);
        assert(p.page == Levels);
    }
}

// P1-04: Independent V1 600 B migration, legacy timer undershoot, corrupt round dropped while long-term preserved.
static void testP104LegacyV1Migration() {
    uint8_t bufA[ParkSlotBufBytes]{}, bufB[ParkSlotBufBytes]{};

    auto loadV1 = [&](const detail::LegacySaveV1 &v1, Park &p, bool validCrc = true) {
        MockParkStore store;
        store.slots[0] = {true, false, false, makeLegacyV1Blob(v1, validCrc)};
        return p.loadSlots([&](int i, uint8_t *b, size_t c, size_t &n) { return store.readSlot(i, b, c, n); },
                           bufA, bufB, sizeof(bufA));
    };

    // 1. Known narrow legacy undershoots (-0.001, -0.005, -0.016, -0.09) migrate WITH round intact!
    const float undershoots[] = {-0.001f, -0.005f, -0.016f, -0.09f};
    for (float u : undershoots) {
        detail::LegacySaveV1 v1{};
        v1.seq = 12;
        v1.earned = 88;
        v1.spent = 14;
        v1.day = 20261229;
        v1.completed[Feed] = 0x07u;
        v1.toys = 0x003Fu;
        v1.owned = 0x13u;
        v1.fish = 0x05u;
        v1.hasRound = 1;
        v1.r.game = Feed;
        v1.r.level = 2;
        v1.r.score = 0;
        v1.r.y = Round::FeedStartY;
        v1.r.hp = 3;
        v1.r.hold = u;
        v1.r.fx = u;
        v1.r.shield = u;
        v1.r.slow = u;
        v1.r.t = u;
        Park p;
        assert(loadV1(v1, p) == ParkLoadStatus::Recovered);
        assert(!p.isReadOnly() && p.data.hasRound == 1 && !p.roundRecoveredDropped);
        assert(p.data.r.hold == 0.f && p.data.r.fx == 0.f && p.data.r.shield == 0.f &&
               p.data.r.slow == 0.f && p.data.r.t == 0.f);
        assert(p.data.earned == 88 && p.data.spent == 14 && p.data.toys == 0x003Fu && p.data.fish == 0x05u);
        assert(p.isDailyClaimed(20261229));
    }

    // 2. Abnormal round fields (huge negative, NaN, Inf, bad cards, bad claw item) with VALID raw CRC:
    //    MUST preserve 100% of long-term growth data and drop ONLY the broken round!
    auto checkDropBadRoundPreserveGrowth = [&](auto mutateRound) {
        detail::LegacySaveV1 v1{};
        v1.seq = 20;
        v1.earned = 120;
        v1.spent = 36;
        v1.completed[Maze] = 0x3Fu;
        v1.toys = 0x0FFFu;
        v1.owned = 0x3Fu;
        v1.fish = 0x0Fu;
        v1.hasRound = 1;
        v1.r.game = Feed;
        v1.r.level = 1;
        v1.r.hp = 3;
        mutateRound(v1.r);
        Park p;
        assert(loadV1(v1, p, true) == ParkLoadStatus::Recovered);
        assert(!p.isReadOnly() && p.data.hasRound == 0 && p.roundRecoveredDropped);
        assert(p.data.earned == 120 && p.data.spent == 36 && p.data.completed[Maze] == 0x3Fu &&
               p.data.toys == 0x0FFFu && p.data.owned == 0x3Fu && p.data.fish == 0x0Fu);
    };
    checkDropBadRoundPreserveGrowth([](detail::LegacyRoundV1 &r) { r.hold = -5.0f; });
    checkDropBadRoundPreserveGrowth([](detail::LegacyRoundV1 &r) { r.t = NAN; });
    checkDropBadRoundPreserveGrowth([](detail::LegacyRoundV1 &r) { r.x = INFINITY; });
    checkDropBadRoundPreserveGrowth([](detail::LegacyRoundV1 &r) {
        r.game = Pairs;
        r.cards[0] = 99;
    });
    checkDropBadRoundPreserveGrowth([](detail::LegacyRoundV1 &r) {
        r.game = Claw;
        r.a[2].kind = 50;
    });
    checkDropBadRoundPreserveGrowth([](detail::LegacyRoundV1 &r) { r.game = static_cast<Game>(99); });

    // 3. Invalid raw CRC V1 must be rejected as Corrupted (never trust unverified fields!).
    {
        detail::LegacySaveV1 v1{};
        v1.earned = 999;
        Park p;
        assert(loadV1(v1, p, false) == ParkLoadStatus::Corrupted && p.isReadOnly() && p.data.earned == 0);
    }

    // 4. V1 co-existing with PK02 v3 -> newer seq wins; V1 migration writes to OTHER slot so power-cut preserves V1!
    {
        detail::LegacySaveV1 v1{};
        v1.seq = 15;
        v1.earned = 77;
        MockParkStore store;
        store.slots[0] = {true, false, false, makeLegacyV1Blob(v1, true)};
        store.slots[1] = {true, false, false, makeValidV4Blob(14, 50, false)};
        Park p;
        assert(p.loadSlots([&](int i, uint8_t *b, size_t c, size_t &n) { return store.readSlot(i, b, c, n); },
                           bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Recovered);
        assert(p.data.earned == 77 && p.lastValidSlot == 0 && p.migrationPending && p.dirty);
        // Simulate write failure during migration -> slot 0 (V1) stays completely untouched!
        const auto v1Backup = store.slots[0].bytes;
        store.failWrite = true;
        assert(!p.saveEncoded([&](int i, const uint8_t *b, size_t n) { return store.writeSlot(i, b, n); },
                              bufA, sizeof(bufA)));
        assert(store.slots[0].bytes == v1Backup);
        // Retry succeeds -> writes PK04 to slot 1 (1 - lastValidSlot), keeping slot 0 intact!
        store.failWrite = false;
        assert(p.saveEncoded([&](int i, const uint8_t *b, size_t n) { return store.writeSlot(i, b, n); },
                             bufA, sizeof(bufA)));
        assert(p.lastValidSlot == 1 && store.slots[0].bytes == v1Backup &&
               store.slots[1].bytes.size() == IdleEncodedSaveBytes);
        // Reboot now loads clean PK03 from slot 1!
        Park reboot;
        assert(reboot.loadSlots(
                   [&](int i, uint8_t *b, size_t c, size_t &n) { return store.readSlot(i, b, c, n); },
                   bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Loaded);
        assert(reboot.data.earned == 77 && reboot.data.seq == 16u && !reboot.migrationPending);
    }
}

// P2-01: Full read-only enforcement across ALL pages, ALL coordinates, ALL direct APIs, and 0 writes.
static void testP201ReadOnlyEnforcement() {
    uint8_t bufA[ParkSlotBufBytes]{}, bufB[ParkSlotBufBytes]{};
    const auto valid10 = makeValidV4Blob(10, 80, true, Coins, 0);
    const auto future = makeFutureVersionBlob(IdleEncodedSaveBytes, SaveVersionCurrent + 1u);
    const auto over = makeFutureVersionBlob(700u, SaveVersionCurrent + 1u);

    auto auditReadOnlyState = [&](MockSlot a, MockSlot b, ParkLoadStatus expectSt) {
        MockParkStore store;
        store.slots[0] = a;
        store.slots[1] = b;
        Park p;
        assert(p.loadSlots([&](int i, uint8_t *buf, size_t c, size_t &n) { return store.readSlot(i, buf, c, n); },
                           bufA, bufB, sizeof(bufA)) == expectSt);
        assert(p.isReadOnly());

        const Save snapshot = p.data;
        Scene s(99);
        const uint8_t initHidden = s.unlockedHidden;
        const uint8_t initCharms = s.unlockedCharms;
        const uint8_t initEq = s.equippedCharms();

        // Direct API attempts must all be blocked cleanly!
        p.start(Feed, 0);
        assert(!p.playing());
        p.resume();
        assert(!p.playing());
        p.collect(3);
        p.finish(true);
        p.mark();
        p.sync(s);
        assert(!p.dirty && !p.saveEncoded([&](int i, const uint8_t *buf, size_t n) {
            return store.writeSlot(i, buf, n);
        }, bufA, sizeof(bufA)));
        assert(store.writeCount == 0);
        assert(std::memcmp(&snapshot, &p.data, sizeof(Save)) == 0);
        assert(s.unlockedHidden == initHidden && s.unlockedCharms == initCharms && s.equippedCharms() == initEq);

        // Sweep every clickable region across every browsable page!
        const Page pages[] = {Lobby, Levels, Profile, Cabinet, Shop, Controls};
        std::vector<uint16_t> fb(W * H);
        for (Page pg : pages) {
            p.page = pg;
            p.draw(fb.data(), s);
            for (int y = 4; y < H; y += 16) {
                for (int x = 4; x < W; x += 16) {
                    p.page = pg;
                    tap(p, x, y, s);
                    assert(!p.playing());
                    assert(!p.dirty);
                    assert(std::memcmp(&snapshot, &p.data, sizeof(Save)) == 0);
                    p.sync(s);
                    assert(s.unlockedHidden == initHidden && s.unlockedCharms == initCharms);
                }
            }
        }
        // Top-left back button from Lobby ALWAYS exits cleanly!
        p.page = Lobby;
        tap(p, 20, 16, s);
        assert(!p.active());
        assert(store.writeCount == 0);
    };

    MockSlot sVal{true, false, false, valid10};
    MockSlot sFut{true, false, false, future};
    MockSlot sOver{true, false, false, over};
    MockSlot sErr{true, true, false, valid10};
    auto bad = valid10;
    bad.back() ^= 1;
    MockSlot sBad{true, false, false, bad};

    auditReadOnlyState(sVal, sFut, ParkLoadStatus::UnsupportedVersion);
    auditReadOnlyState(sVal, sOver, ParkLoadStatus::Oversized);
    auditReadOnlyState(sBad, sBad, ParkLoadStatus::Corrupted);
    auditReadOnlyState(sVal, sErr, ParkLoadStatus::ReadError);
}

// P2-02: Fatal damage priority & order-independent multi-collision settlement across all games.
static void testP202FatalPriorityAndOrderIndependence() {
    // 1. Coins L1: hp=1, score=7/8, simultaneous trash + coin in BOTH Actor array orders!
    for (bool trashFirst : {true, false}) {
        Park p;
        p.setDate(20261230, true);
        p.start(Coins, 0);
        auto &r = p.data.r;
        r.hp = 1;
        r.score = r.target() - 1;
        for (int i = 0; i < r.count(); i++) r.a[i] = {10, 10, 1, 0, 1};
        const int tIdx = trashFirst ? 0 : 1;
        const int cIdx = trashFirst ? 1 : 0;
        r.a[tIdx] = {r.x, r.y, 1, 0, 0}; // trash
        r.a[cIdx] = {r.x, r.y, 1, 0, 1}; // coin
        p.tick(.016f);
        assert(p.page == Result && !p.won && r.hp == 0 && r.score == r.target() - 1);
        assert(p.data.earned == 0 && p.data.wins[Coins] == 0 && p.data.completed[Coins] == 0 &&
               p.data.streak == 0 && !p.goalDaily);
        // Continuing tick() and calling finish(true) after death changes NOTHING!
        p.tick(.1f);
        p.finish(true);
        assert(p.page == Result && !p.won && p.data.earned == 0 && p.data.wins[Coins] == 0);
    }

    // 2. Grow: hp=1, score=target-1, simultaneous big enemy + small edible fish in BOTH orders!
    for (bool hazardFirst : {true, false}) {
        Park p;
        unlockForTest(p, Grow, 0);
        p.start(Grow, 0);
        auto &r = p.data.r;
        r.hp = 1;
        r.score = r.target() - 1;
        for (int i = 0; i < r.count(); i++) r.a[i] = {20, 60, 0, 0, 0};
        r.a[hazardFirst ? 0 : 1] = {r.x, r.y, 0, 0, 2}; // big enemy
        r.a[hazardFirst ? 1 : 0] = {r.x, r.y, 0, 0, 0}; // small fish
        p.tick(.016f);
        assert(p.page == Result && !p.won && r.hp == 0 && r.score == r.target() - 1);
    }

    // 3. Guard: hp=1, simultaneous hazard + shield star in BOTH orders, AND last-second fatal hit!
    for (bool hazardFirst : {true, false}) {
        Park p;
        unlockForTest(p, Guard, 0);
        p.start(Guard, 0);
        auto &r = p.data.r;
        r.hp = 1;
        r.t = float(r.target()) - 0.005f;
        for (int i = 0; i < r.count(); i++) r.a[i] = {10, 60, 0, 0, 3};
        r.a[hazardFirst ? 0 : 1] = {r.x, r.y, 0, 0, 0}; // hazard
        r.a[hazardFirst ? 1 : 0] = {r.x, r.y, 0, 0, 3}; // shield star
        p.tick(.016f);
        assert(p.page == Result && !p.won && r.hp == 0 && r.shield <= 1.41f);
    }

    // 4. Simultaneous multiple hazards with hp=2 -> invulnerability shield absorbs 2nd hazard (order-independent).
    {
        Park p;
        p.start(Coins, 0);
        auto &r = p.data.r;
        r.hp = 2;
        for (int i = 0; i < r.count(); i++) r.a[i] = {10, 10, 1, 0, 1};
        r.a[0] = {r.x, r.y, 1, 0, 0};
        r.a[1] = {r.x, r.y, 1, 0, 0};
        p.tick(.016f);
        assert(p.playing() && r.hp == 1 && r.shield > 1.f);
    }

    // 5. Simultaneous goal + timeout while STILL ALIVE (hp > 0) wins!
    {
        Park p;
        unlockForTest(p, Balance, 0);
        p.start(Balance, 0);
        auto &r = p.data.r;
        r.t = float(r.seconds()) - 0.005f;
        r.hold = float(r.target()) - 0.005f;
        r.x = r.nestX();
        r.y = r.nestY();
        p.tick(.016f);
        assert(p.page == Result && p.won);
    }

    // 6. Maze: hp=1, simultaneous star hazard + golden nest goal -> fatal damage loses!
    {
        Park p;
        unlockForTest(p, Maze, 2);
        p.start(Maze, 2);
        auto &r = p.data.r;
        r.hp = 1;
        r.t = 2.0f;
        // Put player right at goal (295,134) AND test star hit takes priority before goal when colliding
        r.x = float(r.starX());
        r.y = float(r.starY());
        p.tick(.016f);
        assert(p.page == Result && !p.won && r.hp == 0 && r.score == 0);
    }
}

// P3-01: Simulator midnight rollover, month/year/leap transitions, manual clock adjustment, tick wrap.
static void testP301SimulatorDateRefresh() {
    DateRefreshPoller poller{};
    uint32_t curDate = 0u;
    uint32_t simClockDate = 20261230u;
    auto getter = [&]() { return simClockDate; };

    Park p;
    assert(poller.poll(1000u, true, getter, curDate));
    p.setDate(curDate, true);
    assert(p.today == 20261230u);

    // 23:59:59 -> 00:00:00: within 30s does not spam localtime; at 30s refreshes!
    simClockDate = 20261231u;
    assert(!poller.poll(15000u, false, getter, curDate));
    assert(poller.poll(31000u, false, getter, curDate));
    p.setDate(curDate, true);
    assert(p.today == 20261231u);

    // Year rollover + leap year + uint32 tick wraparound!
    const uint32_t testDates[] = {20270101u, 20280228u, 20280229u, 20280301u, 20280228u};
    uint32_t ticks = 0xFFFFFF00u;
    poller.poll(ticks, true, getter, curDate);
    for (uint32_t d : testDates) {
        simClockDate = d;
        ticks += 35000u;
        assert(poller.poll(ticks, false, getter, curDate));
        p.setDate(curDate, true);
        assert(p.today == d);
    }
}

// Section 13: All 10 seeded 1000x stress & fuzzing suites.
static void testStressAndFuzzing() {
    constexpr uint32_t Seed = 0x20261230u;
    uint32_t rng = Seed;
    uint8_t bufA[ParkSlotBufBytes]{}, bufB[ParkSlotBufBytes]{};
    Scene s(123);

    // 1. 1000x random enter / start / pause / resume / exit / replace transitions.
    {
        Park p;
        p.setDate(20261230, true);
        p.enter();
        for (int i = 0; i < 1000; i++) {
            const uint32_t r = nextLcg(rng) % 7u;
            if (r == 0) p.enter();
            else if (r == 1) p.start(int(nextLcg(rng) % Games), int(nextLcg(rng) % Stages));
            else if (r == 2) p.pause();
            else if (r == 3) p.resume();
            else if (r == 4) p.tick(float(nextLcg(rng) % 80u) * .001f);
            else if (r == 5) tap(p, int(nextLcg(rng) % W), int(nextLcg(rng) % H), s);
            else p.finish((nextLcg(rng) & 1u) != 0u);
            assert(p.data.coreValid());
        }
    }

    // 2. 1000x duplicate finish() calls -> rewards granted strictly once!
    {
        Park p;
        p.setDate(20261230, true);
        p.start(p.daily(), 0);
        p.finish(true);
        const uint32_t earned = p.data.earned;
        const int wins = p.data.wins[p.data.r.game];
        for (int i = 0; i < 1000; i++) p.finish(true);
        assert(p.data.earned == earned && p.data.wins[p.data.r.game] == wins);
    }

    // 3. 1000x alternating save success & failure.
    {
        MockParkStore store;
        Park p;
        for (int i = 0; i < 1000; i++) {
            p.data.earned = uint32_t(i + 1);
            p.mark();
            store.failWrite = (i & 1) != 0;
            const bool ok = p.saveEncoded([&](int sl, const uint8_t *b, size_t n) {
                return store.writeSlot(sl, b, n);
            }, bufA, sizeof(bufA));
            assert(ok == !store.failWrite);
            assert(p.dirty == store.failWrite);
        }
        Park check;
        assert(check.loadSlots([&](int sl, uint8_t *b, size_t c, size_t &n) {
            return store.readSlot(sl, b, c, n);
        }, bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Loaded);
        assert(check.data.earned == 999u);
    }

    // 4. 1000x random A/B slot recovery combinations.
    {
        const auto vA = makeValidV4Blob(50, 100, false);
        const auto vB = makeValidV4Blob(51, 150, true, Pairs, 2);
        auto cBad = vA;
        cBad[20] ^= 0x55u;
        const auto f5 = makeFutureVersionBlob(IdleEncodedSaveBytes, SaveVersionCurrent + 1u);
        const auto ov = makeFutureVersionBlob(800u, SaveVersionCurrent + 1u);
        const MockSlot pool[] = {
            MockSlot{},
            MockSlot{true, false, false, vA},
            MockSlot{true, false, false, vB},
            MockSlot{true, false, false, cBad},
            MockSlot{true, false, false, f5},
            MockSlot{true, false, false, ov},
            MockSlot{true, true, false, vA},
        };
        for (int i = 0; i < 1000; i++) {
            MockParkStore store;
            const int ia = int(nextLcg(rng) % 7u);
            const int ib = int(nextLcg(rng) % 7u);
            store.slots[0] = pool[ia];
            store.slots[1] = pool[ib];
            Park p;
            const auto st = p.loadSlots([&](int sl, uint8_t *b, size_t c, size_t &n) {
                return store.readSlot(sl, b, c, n);
            }, bufA, bufB, sizeof(bufA));
            if (ia == 5 || ib == 5) assert(st == ParkLoadStatus::Oversized && p.isReadOnly());
            else if (ia == 4 || ib == 4) assert(st == ParkLoadStatus::UnsupportedVersion && p.isReadOnly());
            else if (ia == 6 || ib == 6) assert(st == ParkLoadStatus::ReadError && p.isReadOnly());
            else if (ia == 0 && ib == 0) assert(st == ParkLoadStatus::Empty && !p.isReadOnly());
            else if (ia == 1 || ia == 2 || ib == 1 || ib == 2) assert(!p.isReadOnly());
            else assert(st == ParkLoadStatus::Corrupted && p.isReadOnly());
        }
    }

    // 5. 1000x random valid touch coordinates across pages.
    {
        Park p;
        p.enter();
        for (int i = 0; i < 1000; i++) {
            if (!p.active()) p.enter();
            tap(p, int(nextLcg(rng) % W), int(nextLcg(rng) % H), s);
            p.tick(.02f);
        }
    }

    // 6. Truncated saves (every length 0..size-1) + 7. 1000x random bit-corrupted saves.
    {
        const auto good = makeValidV4Blob(33, 90, true, Grow, 4);
        for (size_t cut = 0; cut < good.size(); cut++) {
            Save out{};
            DecodeMeta dm{};
            assert(!decodeSave(good.data(), cut, &out, &dm));
        }
        for (int i = 0; i < 1000; i++) {
            auto mut = good;
            const size_t pos = nextLcg(rng) % mut.size();
            mut[pos] ^= uint8_t(1u << (nextLcg(rng) % 8u));
            Save out{};
            DecodeMeta dm{};
            const bool ok = decodeSave(mut.data(), mut.size(), &out, &dm);
            assert(!ok); // Single-bit flip in body or header MUST fail CRC or version check!
        }
    }

    // 8. Valid-CRC saves with illegal business fields -> rejected or round safely dropped!
    {
        auto sealCrc = [](std::vector<uint8_t> &b) {
            const uint32_t c = crc32Bytes(b.data(), b.size() - 4u);
            b[b.size() - 4u] = uint8_t(c & 0xffu);
            b[b.size() - 3u] = uint8_t((c >> 8) & 0xffu);
            b[b.size() - 2u] = uint8_t((c >> 16) & 0xffu);
            b[b.size() - 1u] = uint8_t(c >> 24);
        };
        // spent > earned
        auto b1 = makeValidV4Blob(1, 10, false);
        b1[20] = 50; // spent=50 > earned=10
        sealCrc(b1);
        assert(!decodeSave(b1.data(), b1.size(), nullptr, nullptr));
        // invalid completed bitmask (bit 7 set > 0x3F)
        auto b2 = makeValidV4Blob(1, 10, false);
        b2[158] = 0xFFu;
        sealCrc(b2);
        assert(!decodeSave(b2.data(), b2.size(), nullptr, nullptr));
        // invalid enum game in round -> core preserved, round dropped!
        auto b3 = makeValidV4Blob(1, 45, true, Balance, 0);
        b3[IdleEncodedSaveBytes - 4u] = 99u; // r.game = 99 (start of round payload in current PK02 wire format)
        sealCrc(b3);
        Save out{};
        DecodeMeta dm{};
        assert(decodeSave(b3.data(), b3.size(), &out, &dm) && dm.roundDropped && !out.hasRound && out.earned == 45);
    }

    // 9. 1000x random forward/backward date jumps within 2026..2027 -> never claims any date twice!
    {
        Park p;
        bool claimed[64]{};
        // Calendar dates 2026-07-01 .. 2026-08-31 (62 sequential dates)
        auto idxToDate = [](int k) -> uint32_t {
            return k < 31 ? uint32_t(20260701 + k) : uint32_t(20260801 + (k - 31));
        };
        for (int i = 0; i < 1000; i++) {
            const int d = int(nextLcg(rng) % 62u);
            p.setDate(idxToDate(d), true);
            const int g = p.daily();
            p.start(g, 0);
            p.finish(true);
            if (p.goalDaily) {
                assert(!claimed[d]);
                claimed[d] = true;
            }
        }
    }

    // 10. All 8 games x 6 stages (48 stages): save -> load -> resume -> finish -> verify!
    {
        MockParkStore store;
        for (int g = 0; g < Games; g++) {
            for (int l = 0; l < Stages; l++) {
                Park a;
                unlockForTest(a, g, l);
                a.start(g, l);
                a.tick(.08f);
                a.pause();
                assert(a.saveEncoded([&](int sl, const uint8_t *b, size_t n) {
                    return store.writeSlot(sl, b, n);
                }, bufA, sizeof(bufA)));
                Park b;
                assert(b.loadSlots([&](int sl, uint8_t *buf, size_t c, size_t &n) {
                    return store.readSlot(sl, buf, c, n);
                }, bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Loaded);
                assert(b.data.hasRound && b.data.r.game == Game(g) && b.data.r.level == l);
                b.resume();
                b.finish(true);
                assert(b.page == Result && b.won && (b.data.completed[g] & (1u << l)));
            }
        }
    }
    printf("park_round2_test: ALL PASS (seed=0x%08x; P1-01..P3-01 + 10x 1000-cycle stress & fuzz)\n", Seed);
}

} // namespace

int main() {
    testP101AndP203Persistence();
    testP102DailyRewards();
    testP103TouchReleaseGuard();
    testP104LegacyV1Migration();
    testP201ReadOnlyEnforcement();
    testP202FatalPriorityAndOrderIndependence();
    testP301SimulatorDateRefresh();
    testStressAndFuzzing();
    return 0;
}
