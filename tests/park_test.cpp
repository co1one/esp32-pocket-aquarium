#include "../src/park.h"
#include "../src/fish_guide.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace aquarium;
using namespace aquarium::park;
static Scene tank(55);
static void tap(Park &p, int x, int y) {
    p.touch(true, x, y, tank);
    p.touch(false, 0, 0, tank);
}
static void unlockForTest(Park &p, int game, int level) {
    const int needCleared = std::max(0, game - 2);
    for (int g = 0; g < 3 && p.data.cleared() < needCleared; g++)
        for (int l = 0; l < Stages && p.data.cleared() < needCleared; l++)
            p.data.completed[g] |= uint8_t(1u << l);
    for (int l = 0; l < level; l++)
        p.data.completed[game] |= uint8_t(1u << l);
    assert(p.data.coreValid() && game < p.data.open() && level < p.data.available(game));
}
static void settleTilt(Park &p, float x, float y, float z) {
    for (int i = 0; i < 6; i++)
        p.sensor(x, y, z, 0, .03f, true);
    assert(p.tilt.ready);
}
static void routes() {
    FishGuide guide;
    unsigned ms = 0;
    auto press = [&](TouchPoint pt) {
        guide.sample(&pt, ms += 30);
        guide.sample(nullptr, ms += 30);
        guide.sample(nullptr, ms += 30);
        return guide.sample(nullptr, ms += 30);
    };
    press({49, 21});
    assert(guide.settingsOpened());
    assert(press({294, 18}) == FishGuide::Action::OpenPark);
    Park p;
    p.enter();
    assert(p.data.open() == 3);
    tap(p, 226, 97);
    assert(p.page == Lobby && p.noticeKind == NoticeUnlockGames);
    std::vector<uint16_t> pixels(W * H);
    for (int i = 0; i < Games; i++)
        p.data.completed[i] = 63;
    for (int i = 0; i < Games; i++) {
        tap(p, 80 + i % 2 * 160, 55 + i / 2 * 39);
        assert(p.page == Levels && p.selected == i);
        tap(p, 80, 98);
        assert(p.playing());
        // P0-2: Only tilt games keep the screen awake without touch input.
        assert(p.motionGame() == (i != Pairs && i != Claw));
        tap(p, 280, 20);
        assert(p.page == Pause);
        float stopped = p.data.r.t;
        p.tick(.09f);
        assert(stopped == p.data.r.t);
        tap(p, 80, 175);
        assert(p.page == Controls);
        tap(p, 260, 90);
        assert(p.data.sensitivity == 2);
        tap(p, 125, 159);
        assert(p.page == Pause && p.noticeKind == NoticeRecalibrated);
        tap(p, 78, 100);
        assert(p.playing());
        p.tick(.1f);
        tap(p, 280, 20);
        tap(p, 220, 95);
        assert(p.playing() && p.data.r.t == 0);
        tap(p, 280, 20);
        tap(p, 240, 180);
        assert(p.page == Exit);
        tap(p, 36, 177);
        assert(p.page == Lobby && p.data.hasRound);
        tap(p, 280, 17);
        assert(p.page == Pause);
        tap(p, 229, 171);
        tap(p, 155, 180);
        assert(!p.data.hasRound && p.page == Lobby);
    }
    // P2-4: Cabinet back button returns to caller (Levels vs Profile).
    tap(p, 240, 133); // Claw
    assert(p.page == Levels && p.selected == Claw);
    tap(p, 160, 210);
    assert(p.page == Cabinet);
    tap(p, 20, 18);
    assert(p.page == Levels && p.selected == Claw);
    tap(p, 20, 18);
    assert(p.page == Lobby);
    tap(p, 50, 215);
    assert(p.page == Profile);
    tap(p, 160, 210);
    assert(p.page == Cabinet);
    tap(p, 20, 18);
    assert(p.page == Profile);

    for (int i = Lobby; i <= Replace; i++) {
        p.page = Page(i);
        p.draw(pixels.data(), tank);
    }
    for (int g = 0; g < Games; g++)
        for (int i = 0; i < Stages; i++) {
            p.start(g, i);
            assert(p.data.r.target() > 0);
            for (int step = 0; step < 35; step++) {
                p.tick(.08f);
                if (step % 10 == 0) p.draw(pixels.data(), tank);
            }
        }
}
static void tilt() {
    Park p;
    unlockForTest(p, Maze, 1);
    p.start(Maze, 1);
    settleTilt(p, 0, 0, -1);
    for (int i = 0; i < 300; i++)
        p.sensor(.02f, -.03f, -1, 1, .03f, true);
    assert(p.tilt.fx == 0 && p.tilt.fy == 0);
    for (int i = 0; i < 80; i++)
        p.sensor(.35f, -.36f, -.87f, 12, .03f, true);
    assert(p.tilt.fx > .8f && p.tilt.fy < -.8f);
    p.pause();
    p.sensor(1, 0, 0, 9, .03f, true);
    assert(!p.tilt.ready);
    p.resume();
    // P1-2: Press-frame high angular rate / held finger must NOT lock a skewed zero point.
    p.held = true;
    p.sensor(.25f, .18f, -.95f, 180.f, .03f, true);
    assert(!p.tilt.ready);
    p.held = false;
    p.sensor(.25f, .18f, -.95f, 180.f, .03f, true);
    assert(!p.tilt.ready);
    settleTilt(p, 0, 1, 0);
    // Upright (90 deg) tilted backward (z=-0.35) matches flat tilted backward (fy < -0.8f).
    for (int i = 0; i < 80; i++)
        p.sensor(-.25f, .9f, -.35f, 20, .03f, true);
    assert(p.tilt.fx < -.6f && p.tilt.fy < -.8f);

    // P0-1: Continuous 360-degree pitch polarity across 0..160 deg (zero 36->37 deg reversal).
    const float restAnglesDeg[] = {0.f, 20.f, 36.f, 37.f, 45.f, 60.f, 90.f, 120.f, 160.f};
    for (float deg : restAnglesDeg) {
        const float r0 = deg * 3.14159265f / 180.f;
        const float rBack = (deg - 15.f) * 3.14159265f / 180.f;
        const float rFwd = (deg + 15.f) * 3.14159265f / 180.f;
        Park q;
        q.start(Maze, 0);
        settleTilt(q, 0, sinf(r0), -cosf(r0));
        for (int i = 0; i < 60; i++)
            q.sensor(0, sinf(rBack), -cosf(rBack), 8, .03f, true);
        assert(q.tilt.fy < -.7f);
        for (int i = 0; i < 80; i++)
            q.sensor(0, sinf(rFwd), -cosf(rFwd), 8, .03f, true);
        assert(q.tilt.fy > .7f);
    }

    // B12: A single-frame IMU failure preserves existing rx/ry/rz calibration (never wipes zero point!);
    // sustained outage (>= 0.5s) transitions to touch fallback (!p.imu && p.tilt.unavailable && fx==fy==0).
    const float savedRx = p.tilt.rx, savedRy = p.tilt.ry, savedRz = p.tilt.rz;
    p.sensor(0, 0, 0, 0, .03f, false);
    assert(p.tilt.ready && p.tilt.rx == savedRx && p.tilt.ry == savedRy && p.tilt.rz == savedRz);
    for (int i = 0; i < 20; ++i) p.sensor(0, 0, 0, 0, .03f, false);
    assert(!p.imu && p.tilt.unavailable && p.tilt.fx == 0.f && p.tilt.fy == 0.f);
    assert(p.tilt.ready && p.tilt.rx == savedRx && p.tilt.ry == savedRy && p.tilt.rz == savedRz);
    p.start(Coins, 0);
    p.touch(true, 289, 135, tank);
    for (int i = 0; i < 12; i++)
        p.tick(.06f);
    assert(p.data.r.x > 220);
}
static void progress() {
    std::vector<uint8_t> slots[2];
    uint8_t bufA[LegacySaveV1Bytes]{}, bufB[LegacySaveV1Bytes]{};
    auto write = [&](int i, const uint8_t *buf, size_t len) {
        slots[i].assign(buf, buf + len);
        return true;
    };
    auto read = [&](int i, uint8_t *buf, size_t cap, size_t &outLen) -> SlotReadStatus {
        outLen = 0;
        if (slots[i].empty()) return SlotReadStatus::NotFound;
        if (slots[i].size() > cap) {
            outLen = slots[i].size();
            return SlotReadStatus::Oversized;
        }
        std::memcpy(buf, slots[i].data(), slots[i].size());
        outLen = slots[i].size();
        return SlotReadStatus::Ok;
    };

    Park p;
    p.setDate(20261230, true);
    int game = p.daily();
    p.start(game, 0);
    p.tick(.09f);
    p.pause();
    assert(p.saveEncoded(write, bufA, sizeof(bufA)));
    assert(slots[p.lastValidSlot].size() <= MaxEncodedSaveBytes);

    Park q;
    assert(q.loadSlots(read, bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Loaded);
    assert(q.data.hasRound && q.data.r.t == p.data.r.t);
    q.setDate(p.today, true);
    q.resume();
    q.finish(true);
    assert(q.data.earned == 11 && q.goalDaily);
    q.finish(true);
    assert(q.data.earned == 11);
    assert(!q.saveEncoded([](int, const uint8_t *, size_t) { return false; }, bufA, sizeof(bufA)));
    assert(q.saveError && q.dirty && q.saveEncoded(write, bufA, sizeof(bufA)));
    // Idle PK02 v6 save (hasRound == 0) stays compact (235 bytes vs 600 B V1).
    assert(slots[q.lastValidSlot].size() == IdleEncodedSaveBytes);

    Park a;
    assert(a.loadSlots(read, bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Loaded);
    a.setDate(q.today, true);
    assert(!a.data.hasRound);
    a.start(game, 0);
    a.finish(true);
    assert(a.reward == 1 && !a.goalDaily);

    // Corrupt latest slot CRC -> fall back cleanly to previous valid slot.
    slots[q.lastValidSlot].back() ^= 1;
    Park fallback;
    assert(fallback.loadSlots(read, bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Recovered && fallback.data.hasRound);

    for (int i = 0; i < Games; i++)
        for (int l = 0; l < Stages; l++) {
            a.start(i, l);
            a.finish(true);
        }
    assert(a.data.open() == 8 && a.data.cleared() == 48);
    assert(!a.saveEncoded([](int, const uint8_t *, size_t) { return false; }, bufA, sizeof(bufA)));
    a.sync(tank);
    assert(!tank.unlockedHidden);
    assert(a.saveEncoded(write, bufA, sizeof(bufA)));
    a.sync(tank);
    for (int i = 0; i < 4; i++)
        assert(tank.isUnlocked(speciesForHiddenSlot(i)));

    a.page = Shop;
    a.shopInspect = -1;
    // 1st tap selects & previews description without spending pearls; 2nd tap confirms purchase!
    tap(a, 199, 69);
    assert(a.shopInspect == 1 && a.data.spent == 0 && !a.dirty);
    tap(a, 199, 69); // Confirm Universal food (14 pearls)
    auto paid = a.data.spent;
    assert(a.dirty);
    assert(a.saveEncoded(write, bufA, sizeof(bufA)));
    // Tapping already-owned Universal food toggles runtime mode without dirtying PK02 Flash save.
    tap(a, 199, 69);
    assert(paid == 14 && a.data.spent == paid && !a.dirty && a.universalFoodOff && a.universalFoodDirty);
    tap(a, 199, 69);
    assert(!a.universalFoodOff && !a.dirty);

    Scene restored(55);
    Park b;
    assert(b.loadSlots(read, bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Loaded);
    b.sync(restored);
    assert(restored.unlockedHidden == 15 && b.data.spent == paid);

    // Legacy 600-byte V1 save migration.
    detail::LegacySaveV1 v1{};
    v1.seq = 7;
    v1.earned = 42;
    v1.spent = 10;
    v1.completed[Feed] = 3;
    v1.toys = 0x0015u;
    v1.crc = crc32Bytes(reinterpret_cast<const uint8_t *>(&v1), offsetof(detail::LegacySaveV1, crc));
    std::vector<uint8_t> legacySlots[2];
    legacySlots[1].assign(reinterpret_cast<const uint8_t *>(&v1),
                          reinterpret_cast<const uint8_t *>(&v1) + sizeof(v1));
    Park migrated;
    assert(migrated.loadSlots(
               [&](int i, uint8_t *buf, size_t cap, size_t &outLen) -> SlotReadStatus {
                   outLen = 0;
                   if (legacySlots[i].empty()) return SlotReadStatus::NotFound;
                   if (legacySlots[i].size() > cap) {
                       outLen = legacySlots[i].size();
                       return SlotReadStatus::Oversized;
                   }
                   std::memcpy(buf, legacySlots[i].data(), legacySlots[i].size());
                   outLen = legacySlots[i].size();
                   return SlotReadStatus::Ok;
               },
               bufA, bufB, sizeof(bufA)) == ParkLoadStatus::Recovered);
    assert(migrated.data.seq == 7 && migrated.data.earned == 42 && migrated.data.spent == 10 &&
           migrated.data.completed[Feed] == 3 && migrated.data.toys == 0x0015u && !migrated.isReadOnly());

    // Higher-version (version=7 > SaveVersionCurrent) PK02 save enters non-destructive read-only guard.
    std::vector<uint8_t> futureSlots[2];
    futureSlots[0] = slots[q.lastValidSlot];
    futureSlots[0][4] = uint8_t(SaveVersionCurrent + 1u); // version = 7 (> SaveVersionV6)
    futureSlots[0][5] = 0;
    Park futurePark;
    assert(futurePark.loadSlots(
               [&](int i, uint8_t *buf, size_t cap, size_t &outLen) -> SlotReadStatus {
                   outLen = 0;
                   if (futureSlots[i].empty()) return SlotReadStatus::NotFound;
                   if (futureSlots[i].size() > cap) {
                       outLen = futureSlots[i].size();
                       return SlotReadStatus::Oversized;
                   }
                   std::memcpy(buf, futureSlots[i].data(), futureSlots[i].size());
                   outLen = futureSlots[i].size();
                   return SlotReadStatus::Ok;
               },
               bufA, bufB, sizeof(bufA)) == ParkLoadStatus::UnsupportedVersion);
    assert(futurePark.isReadOnly());
    futurePark.mark();
    bool wroteFuture = false;
    assert(!futurePark.saveEncoded(
        [&](int, const uint8_t *, size_t) {
            wroteFuture = true;
            return true;
        },
        bufA, sizeof(bufA)));
    assert(!wroteFuture);
}
static void regressions() {
    // P0-3: Feed touch-drag from far side preserves 1.2s hold & reaches opposite fish; quick tap accelerates.
    {
        Park p;
        unlockForTest(p, Feed, 5);
        p.start(Feed, 5);
        auto &r = p.data.r;
        r.x = 20;
        r.food = 2;
        p.touch(true, 280, 190, tank);
        assert(r.vy == 0.f && r.hold > 1.0f);
        for (int i = 0; i < 120 && p.playing() && r.score == 0; i++) {
            p.touch(true, int(limit(r.a[2].x, 15, 305)), 190, tank);
            p.tick(.025f);
        }
        p.touch(false, 0, 0, tank);
        assert(r.score >= 1 && r.hp == 3);

        Park q;
        q.start(Feed, 0);
        q.touch(true, 160, 120, tank);
        q.tick(.06f);
        q.touch(false, 0, 0, tank);
        assert(q.data.r.vy == 143.f && q.data.r.hold == 0.f);

        // P2-4: Bottom miss sets r.last == -3 (not wrong-flavor -2).
        Park m;
        m.start(Feed, 0);
        m.data.r.x = 20;
        m.data.r.hold = 0;
        m.data.r.vy = 143;
        for (int i = 0; i < 120 && m.data.r.hp == 3; i++)
            m.tick(.025f);
        assert(m.data.r.hp == 2 && m.data.r.last == -3);
    }

    // P1-1: Hidden toys #11 (beluga) & #12 (seadragon) must differ visually from #05 (star) & #06 (scallop).
    {
        std::vector<uint16_t> f5(W * H), f11(W * H), f6(W * H), f12(W * H);
        auto renderRecent = [&](uint8_t recentId, std::vector<uint16_t> &fb) {
            Park p;
            p.page = Cabinet;
            p.data.recent[0] = recentId;
            p.draw(fb.data(), tank);
        };
        renderRecent(5, f5);
        renderRecent(11, f11);
        renderRecent(6, f6);
        renderRecent(12, f12);
        auto spriteDiffs = [](const std::vector<uint16_t> &a, const std::vector<uint16_t> &b) {
            int diff = 0;
            for (int y = 180; y <= 214; y++)
                for (int x = 12; x <= 51; x++)
                    if (a[y * W + x] != b[y * W + x]) ++diff;
            return diff;
        };
        assert(spriteDiffs(f5, f11) > 40);
        assert(spriteDiffs(f6, f12) > 40);
    }

    // P1-4: Claw 6th unique toy sets newFish == 2 (beluga) even when winning on the same grab.
    {
        Park p;
        unlockForTest(p, Claw, 0);
        p.data.toys = 0x1fu; // 5 toys collected
        p.start(Claw, 0);
        auto &r = p.data.r;
        r.score = r.target() - 1;
        r.a[0].kind = 5;
        r.claw = 2;
        r.y = 66;
        r.item = 0;
        p.tick(.05f);
        assert(p.page == Result && p.won && bits(p.data.toys) == 6 && (p.data.fish & 4) && p.newFish == 2);
    }

    // P1-5: Coins trash hit sets r.last == -1 (no "+5" popup); chest sets r.last == 5.
    {
        Park p;
        unlockForTest(p, Coins, 5);
        p.start(Coins, 5);
        auto &r = p.data.r;
        r.a[0] = {r.x, r.y, 60, 0, 0};
        p.tick(.016f);
        assert(r.hp == 2 && r.last == -1);
        r.a[1] = {r.x, r.y, 60, 0, 9};
        p.tick(.016f);
        assert(r.last == 5 && r.fx > 0.f);
    }

    // P1-6: Controls recalibration from Lobby shows NoticeRecalibrated, not NoticeUnlockGames; Shop clears on Back.
    {
        Park p;
        p.enter();
        tap(p, 260, 215); // Controls from Lobby
        assert(p.page == Controls);
        tap(p, 160, 165); // Recalibrate
        assert(p.page == Lobby && p.noticeKind == NoticeRecalibrated && p.notice > 0.f);
        tap(p, 160, 215); // Shop clears notice
        assert(p.page == Shop && p.noticeKind == NoticeNone);
        tap(p, 80, 75); // Buy with 0 pearls -> NoticeLowPearls
        assert(p.noticeKind == NoticeLowPearls);
        tap(p, 20, 18); // Back to Lobby clears notice
        assert(p.page == Lobby && p.noticeKind == NoticeNone);
    }

    // P1-7: Guard countdown equals survival target (12..32s), never 60s.
    {
        Park p;
        unlockForTest(p, Guard, Stages - 1);
        for (int l = 0; l < Stages; l++) {
            p.start(Guard, l);
            assert(p.data.r.seconds() == p.data.r.target());
        }
    }

    // P1-8: Off-screen Grow/Guard enemies cannot damage player at screen edge.
    {
        Park p;
        unlockForTest(p, Guard, 2);
        p.start(Guard, 2);
        auto &r = p.data.r;
        r.x = 15;
        r.y = 120;
        for (int i = 0; i < r.count(); i++)
            r.a[i] = {200, 200, 0, 0, 3};
        r.a[1] = {-5, 120, 10, 0, 0};
        p.tick(.016f);
        assert(r.hp == 3);
        r.a[1] = {5, 120, 10, 0, 0};
        p.tick(.016f);
        assert(r.hp == 2);
    }

    // P1-9: Future RTC date corrected backward by NTP unlocks daily challenge; month boundary doesn't skip.
    {
        Park p;
        p.setDate(20270101, false);
        p.start(p.daily(), 0);
        p.finish(true);
        assert(p.goalDaily && p.data.day == 20270101);
        p.setDate(20261230, true); // Trusted NTP pulls date back
        assert(p.dailyAvailable());
        p.start(p.daily(), 0);
        p.finish(true);
        assert(p.goalDaily && p.data.day == 20261230 && !p.dailyAvailable());

        Park d1, d2, d3;
        d1.setDate(20260430, true);
        d2.setDate(20260501, true);
        d3.setDate(20260502, true);
        assert((d1.daily() + 1) % 3 == d2.daily() && (d2.daily() + 1) % 3 == d3.daily());
    }

    // P1-11 & P2-3: Starlight jellyfish no double-charge on unsynced Scene; Guard skin=2 protected; replay banners cleared.
    {
        Park p;
        p.data.earned = 100;
        p.data.fish |= 1;
        p.page = Shop;
        Scene freshTank(77);
        assert(!freshTank.isUnlocked(14));
        tap(p, 240, 175); // Shop #5 Starlight Jellyfish
        assert(p.data.spent == 0 && (p.data.owned & 32));

        unlockForTest(p, Guard, Stages - 1);
        p.data.skin = 2;
        p.data.completed[Guard] = 63;
        tap(p, 80, 125); // Shop #2 Gold Puffer
        assert(p.data.skin == 2);
        p.start(Guard, 1);
        p.finish(true);
        assert(p.data.skin == 2 && p.unlockBanner == BannerNone);

        p.data.completed[Maze] = 63;
        p.data.fish |= 8;
        p.today = 20261230;
        p.data.day = 0;
        p.start(Maze, 2);
        p.finish(true);
        assert(p.newFish == -1 && p.unlockBanner == BannerNone);
    }

    // P2-1 & P2-4: Pairs bright-card spam does not dirty Flash; Maze intro zeroes velocity; portal safe; streak resets on restart.
    {
        Park p;
        unlockForTest(p, Pairs, 0);
        p.start(Pairs, 0);
        p.dirty = false;
        tap(p, 80, 80);
        tap(p, 240, 80);
        assert(p.data.r.second >= 0 && !p.dirty);
        tap(p, 80, 180);
        assert(!p.dirty);

        Park m;
        unlockForTest(m, Maze, 4);
        m.start(Maze, 4);
        m.tilt.fx = 1.f;
        m.tilt.fy = 1.f;
        m.tick(.5f);
        assert(m.data.r.vx == 0.f && m.data.r.vy == 0.f);
        m.data.r.t = 1.5f;
        m.data.r.x = 94;
        m.data.r.y = 142;
        m.tick(.016f);
        assert(m.data.r.x == 224.f && m.data.r.y == 62.f && m.data.r.shield >= .65f);
        assert(std::hypot(224.f - 208.f, 62.f - 128.f) > 54.f);

        Park s;
        unlockForTest(s, Coins, 1);
        s.data.streak = 2;
        s.start(Coins, 0);
        s.pause();
        tap(s, 220, 100); // Restart from Pause resets streak
        assert(s.data.streak == 0);
        s.data.streak = 2;
        s.pause();
        s.page = Replace;
        s.pending = 1;
        tap(s, 240, 180); // Start new round replacing active round resets streak
        assert(s.data.streak == 0);
    }
}
// Follow the actual geometry via the same drag target used on glass.
static void mazeRun(int level) {
    Park p;
    unlockForTest(p, Maze, level);
    p.start(Maze, level);
    auto &r = p.data.r;
    auto go = [&](int x, int y) {
        p.touch(true, x, y, tank);
        for (int i = 0; i < 240 && p.playing() && !near(x, y, r.x, r.y, 3); i++)
            p.tick(.025f);
    };
    if (level >= 4) {
        go(25, level == 4 ? 209 : 71);
        go(94, level == 4 ? 209 : 71);
        p.touch(true, 94, 142, tank);
        for (int i = 0; i < 240 && p.playing() && r.x < 180.f; i++)
            p.tick(.025f);
        assert(r.x >= 180.f);
        if (level == 5) {
            go(221, 199);
            go(225, 210);
            go(295, 210);
        } else {
            go(295, 62);
        }
    } else {
        for (int i = 0; i < r.walls(); i++) {
            int y = r.lower(i) ? 208 : 70;
            go(int(r.x), y);
            go(r.wallX(i) + 27, y);
        }
    }
    go(295, 134);
    if (!p.won) std::fprintf(stderr, "maze L%d end %.1f %.1f hp%d t%.1f\n", level + 1, r.x, r.y, r.hp, r.t);
    assert(p.won);
}
static void games() {
    for (int level = 0; level < Stages; level++) {
        mazeRun(level);
        Park p;
        for (int g = 0; g < Games; g++) p.data.completed[g] = 0x3Fu;
        p.start(Pairs, level);
        auto &r = p.data.r;
        for (int pair = 0; pair < r.target(); pair++) {
            for (int i = 0; i < 2 * r.target(); i++)
                if (r.cards[i] == pair)
                    tap(p, (2 * (i % r.columns()) + 1) * 160 / r.columns(),
                        42 + (2 * (i / r.columns()) + 1) * 96 / r.rows());
            for (int i = 0; i < 6; i++)
                p.tick(.1f);
        }
        assert(p.won && r.moves == r.target());
        p.start(Claw, level);
        for (int i = 0; i < 1200 && p.playing(); i++) {
            if (!r.claw) tap(p, 120, 90);
            p.tick(.025f);
        }
        assert(p.won && p.data.toys);
        p.start(Balance, level);
        for (int i = 0; i < 1000 && p.playing(); i++) {
            p.touch(true, int(r.nestX()), int(r.nestY()), tank);
            p.tick(.03f);
        }
        p.touch(false, 0, 0, tank);
        assert(p.won);
        p.start(Feed, level);
        for (int i = 0; i < 2600 && p.playing(); i++) {
            auto &f = r.a[r.food];
            int aim = int(f.x);
            if (level >= 3 && r.y < 145 && r.y > 72 && r.vy > 0.f) {
                float t = r.t + (132 - r.y) / r.vy;
                int bar = 160 + int(99 * sinf(t * 1.8f));
                if (abs(aim - bar) < 46) aim = bar + (aim < bar ? -46 : 46);
            }
            p.touch(true, int(limit(aim, 15, 305)), 190, tank);
            p.tick(.025f);
        }
        p.touch(false, 0, 0, tank);
        if (!p.won) fprintf(stderr, "feed %d: %d/%d\n", level, r.score, r.target());
        assert(p.won);
        p.start(Coins, level);
        for (int i = 0; i < 2300 && p.playing(); i++) {
            Actor *best = nullptr;
            for (int j = 0; j < r.count(); j++) {
                auto &a = r.a[j];
                if (a.kind && a.y < 218 && (!best || a.y > best->y)) best = &a;
            }
            if (best) p.touch(true, int(best->x), 190, tank);
            p.tick(.025f);
        }
        assert(p.won);
        p.touch(false, 0, 0, tank);
        p.start(Grow, level);
        for (int i = 0; i < 2300 && p.playing(); i++) {
            Actor *best = nullptr;
            float dist = 10000;
            for (int j = 0; j < r.count(); j++) {
                auto &a = r.a[j];
                float d = std::hypot(a.x - r.x, a.y - r.y);
                if (a.x >= 0.f && a.x <= 320.f && (a.kind == 0 || (a.kind == 1 && r.score >= 2)) && d < dist) {
                    best = &a;
                    dist = d;
                }
            }
            if (best) p.touch(true, int(limit(best->x, 10, 309)), int(best->y), tank);
            p.tick(.025f);
        }
        assert(p.won);
        p.touch(false, 0, 0, tank);
        p.start(Guard, level);
        for (int i = 0; i < 1600 && p.playing(); i++) {
            auto &star = r.a[0];
            p.touch(true, int(limit(star.x, 16, 304)), int(star.y), tank);
            p.tick(.025f);
        }
        assert(p.won);
    }
}
int main() {
    routes();
    tilt();
    progress();
    regressions();
    games();
    printf("park: navigation, controls, compact PK02 v6 persistence, regressions and 48 stages passed (%zu..%zu B wire)\n",
           IdleEncodedSaveBytes, MaxEncodedSaveBytes);
}
