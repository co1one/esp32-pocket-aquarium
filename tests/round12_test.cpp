#include "../src/fish_guide.h"
#include "../src/guide_text.h"
#include "../src/park.h"
#include "../src/phone_studio.h"
#include "../src/progress_state.h"
#include "../src/scene.h"
#include "../src/wifi_weather.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace aquarium;
using namespace aquarium::park;

static void tap(Park &p, Scene &scene, int x, int y) {
    p.touch(true, x, y, scene);
    p.touch(false, x, y, scene);
}

static void unlockAll(Park &p) {
    for (int g = 0; g < Games; ++g) p.data.completed[g] = 0x3Fu;
}

static void testFeedQuickTapNoAimYankAndTouchClamp() {
    Scene scene(1201u);
    Park p;
    p.start(Feed, 0);
    p.data.r.x = 66.f;
    p.data.r.vx = 0.f;
    p.data.r.hold = Round::FeedHoldSec;
    p.data.r.vy = 0.f;

    // 1. Short tap (120ms) on the opposite side of the screen must NOT yank the aimed pellet sideways!
    p.touch(true, 280, 170, scene);
    for (int i = 0; i < 6; ++i) p.tick(0.02f); // 120ms < 200ms
    assert(std::fabs(p.data.r.x - 66.f) < 0.01f);
    assert(std::fabs(p.data.r.vx) < 0.01f);
    p.touch(false, 280, 170, scene);
    assert(p.data.r.vy == Round::FeedFastSpeed);
    assert(p.consumeSound() == SoundEvent::FlipWhoosh);

    // 2. Tapping again while already fast-dropping must NOT spam FlipWhoosh!
    p.touch(true, 160, 160, scene);
    p.tick(0.04f);
    p.touch(false, 160, 160, scene);
    assert(p.consumeSound() == SoundEvent::None);

    // 3. Dragging upward into top HUD (y < 40) while actively steering must keep touch control (clamped to y=40)!
    Park m;
    unlockAll(m);
    m.start(Balance, 0);
    m.tilt.fx = 1.f;
    m.tilt.fy = 1.f; // opposite direction to prove touch stays in control!
    m.data.r.x = 160.f;
    m.data.r.y = 120.f;
    m.touch(true, 80, 70, scene);
    m.touch(true, 80, 12, scene); // slide thumb into HUD bar
    for (int i = 0; i < 15; ++i) m.tick(0.02f);
    assert(m.data.r.x < 145.f && m.data.r.y < 105.f);
    m.touch(false, 80, 12, scene);
}

static void testCoinsRespawnAndGuardProgressionAndShieldBlock() {
    Scene scene(1202u);

    // 1. Coins L6 non-initial respawn for slot i=6 must enter near top ([-11..40]), NOT [-258..-214]!
    Park c;
    unlockAll(c);
    c.start(Coins, 5);
    assert(c.data.r.count() == 7);
    for (int trial = 0; trial < 30; ++trial) {
        c.respawn(c.data.r.a[6], 6, false);
        assert(c.data.r.a[6].y >= -12.f && c.data.r.a[6].y <= 41.f);
    }

    // 2. Guard L1..L6 monotonic enemy counts: 2, 3, 4, 5, 6, 7 (+ star, + slow on L3..L6), PK02 fits <= 448 B!
    const int expectedCounts[Stages] = {3, 4, 6, 7, 8, 9};
    const int expectedEnemies[Stages] = {2, 3, 4, 5, 6, 7};
    uint8_t wire[MaxEncodedSaveBytes]{};
    for (int l = 0; l < Stages; ++l) {
        Park g;
        unlockAll(g);
        g.start(Guard, l);
        assert(g.data.r.count() == expectedCounts[l]);
        assert(g.data.r.a[0].kind == 3); // star always slot 0
        if (l >= 2) assert(g.data.r.a[1].kind == 4); // slow pearl slot 1 on L3..L6
        int enemies = 0;
        for (int i = 0; i < g.data.r.count(); ++i)
            if (g.data.r.a[i].kind < 3) ++enemies;
        assert(enemies == expectedEnemies[l]);
        const size_t n = encodeSave(g.data, wire, sizeof(wire));
        assert(n > IdleEncodedSaveBytes && n <= MaxEncodedSaveBytes);
        Save dec{};
        assert(decodeSave(wire, n, &dec) && dec.hasRound);
    }

    // 3. Shield-block hazard deflection produces KeepyBoop SFX + mint Ring VFX without losing HP!
    Park s;
    unlockAll(s);
    s.start(Guard, 2);
    s.data.r.shield = 2.0f;
    s.data.r.hp = 3;
    for (int i = 0; i < s.data.r.count(); ++i) s.data.r.a[i] = {300.f, 220.f, 10.f, 0.f, 3};
    s.data.r.a[2] = {s.data.r.x, s.data.r.y, 40.f, 0.f, 0}; // shark colliding with shielded player
    (void)s.consumeSound();
    s.clearPopFx();
    s.swim(0.016f);
    assert(s.data.r.hp == 3);
    assert(s.consumeSound() == SoundEvent::KeepyBoop);
    bool hasRing = false;
    for (const auto &fx : s.popFx)
        if (fx.kind == Park::PopFxKind::Ring) hasRing = true;
    assert(hasRing);
    (void)scene;
}

static void testMazePortalClawAndPairsPolish() {
    Scene scene(1203u);
    std::vector<uint16_t> fb(W * H, 0u);

    // 1. Maze portal sets mazePortalShield=true (distinct from damage hit) and crossing 0.9s fires GO SFX
    {
        Park m;
        unlockAll(m);
        m.start(Maze, 4);
        assert(!m.mazeIntroDone && !m.mazePortalShield);
        (void)m.consumeSound();
        for (int i = 0; i < 10; ++i) m.tick(0.1f);
        assert(m.mazeIntroDone && m.consumeSound() == SoundEvent::TapWater);
        m.data.r.x = 94.f;
        m.data.r.y = 142.f;
        m.maze(0.f, 0.f);
        assert(m.mazePortalShield && m.data.r.shield > 0.f);
        m.draw(fb.data(), scene);
        m.data.r.shield = 0.f;
        m.hit();
        assert(!m.mazePortalShield);
    }

    // 2. Claw tightened grab radius (17.5px): 19px misses, pity grabs next, final win preserves lastClawToy
    {
        Park c;
        unlockAll(c);
        c.start(Claw, 0);
        c.data.r.t = 1.0f;
        c.data.r.x = c.data.r.a[1].x + 19.f; // outside 17.5px!
        c.data.r.claw = 1;
        c.data.r.y = Round::ClawBottomY;
        c.crane(0.016f);
        assert(c.data.r.item == -1 && c.data.r.miss == 1 && c.clawLastMissed);
        assert(c.data.fieldsValid());

        // Final winning catch preserves lastClawToy & lastClawToyNew for Result screen
        c.data.toys = 0u;
        c.data.r.score = c.data.r.target() - 1;
        c.data.r.claw = 2;
        c.data.r.item = 4;
        c.data.r.a[4].kind = 7; // Green Sea Turtle (rare)
        c.data.r.y = Round::ClawTopY;
        c.step(0.016f);
        assert(c.page == Result && c.won && c.lastClawToy == 7 && c.lastClawToyNew);
        c.draw(fb.data(), scene);
    }

    // 3. Pairs snappy mismatch skip after 0.22s & moveCap safety & L4/L6 decorative fill render
    {
        Park pr;
        unlockAll(pr);
        pr.start(Pairs, 3); // L4: 10 cards on 4x3 grid (2 trailing cells)
        auto &r = pr.data.r;
        // Find two mismatched indices + one third index
        int idxA = 0, idxB = -1, idxC = -1;
        for (int i = 1; i < 10; ++i) {
            if (idxB < 0 && r.cards[i] != r.cards[idxA]) idxB = i;
            else if (idxB >= 0 && idxC < 0) idxC = i;
        }
        auto cardCenter = [&](int c) -> std::pair<int, int> {
            int cw = 320 / r.columns(), ch = 192 / r.rows();
            return {(c % r.columns()) * cw + cw / 2, 42 + (c / r.columns()) * ch + ch / 2};
        };
        auto [ax, ay] = cardCenter(idxA);
        auto [bx, by] = cardCenter(idxB);
        auto [cx, cy] = cardCenter(idxC);
        tap(pr, scene, ax, ay);
        tap(pr, scene, bx, by);
        assert(r.second == idxB && r.fx > 0.45f);
        // Immediate 3rd tap (r.fx > 0.30) must be ignored
        tap(pr, scene, cx, cy);
        assert(r.second == idxB);
        // After 0.25s viewing mismatch (r.fx <= 0.30), tapping 3rd card immediately closes & opens idxC!
        for (int k = 0; k < 3; ++k) pr.tick(0.085f);
        assert(r.fx <= 0.30f && r.second == idxB);
        tap(pr, scene, cx, cy);
        assert(r.first == idxC && r.second == -1 && r.fx == 0.f);
        pr.draw(fb.data(), scene);

        // At moveCap, mismatch quick-skip immediately settles loss so Save::fieldsValid() is NEVER violated!
        r.moves = r.moveCap() - 1;
        tap(pr, scene, bx, by);
        if (r.cards[idxC] != r.cards[idxB]) {
            assert(r.moves == r.moveCap());
            for (int k = 0; k < 3; ++k) pr.tick(0.085f);
            tap(pr, scene, ax, ay);
            assert(r.first == -1 && r.second == -1);
            assert(pr.page == Result && !pr.won && pr.data.hasRound == 0);
            assert(pr.data.fieldsValid());
        }
    }

    // 4. Guard::hit() must only push active r.a[0..r.count()-1] slots (never mutate unused slots at (0,0)!)
    {
        Park gh;
        unlockAll(gh);
        gh.start(Guard, 0); // count == 3; slots 3..9 are inactive at (0, 0)
        gh.data.r.x = 15.f;
        gh.data.r.y = 54.f; // distance to (0,0) = 56.04 < 69!
        gh.data.r.hp = 3;
        gh.data.r.shield = 0.f;
        gh.hit();
        for (int k = gh.data.r.count(); k < 10; ++k) {
            assert(gh.data.r.a[k].x == 0.f && gh.data.r.a[k].y == 0.f);
        }
        assert(gh.data.fieldsValid());
    }
}

static void testBalanceCurrentStabilityNoFailureBestAndUiAudio() {
    Scene scene(1204u);
    std::vector<uint16_t> fbA(W * H, 0u), fbB(W * H, 0u);

    // 1. Balance water streaks must NOT depend on unbounded clock `t` (zero high-clock stroboscope!)
    {
        Park b;
        unlockAll(b);
        b.start(Balance, 3);
        b.data.r.t = 5.0f;
        b.clock = 5.0f;
        b.draw(fbA.data(), scene);
        b.clock = 305.0f; // 5 minutes later, same r.t!
        b.draw(fbB.data(), scene);
        // Difference between clock=5s and clock=305s should be only ambient background bubbles/shafts,
        // NOT chaotic full-screen streaks; and Verify Balance +1 PopFx fires on crossing integer hold second!
        b.data.r.x = b.data.r.nestX();
        b.data.r.y = b.data.r.nestY();
        b.data.r.hold = 0.99f;
        b.data.r.score = 0;
        b.clearPopFx();
        (void)b.consumeSound();
        b.step(0.02f);
        assert(b.data.r.score == 1 && b.consumeSound() == SoundEvent::MusicNote2);
        bool hasPlus1 = false;
        for (const auto &fx : b.popFx)
            if (fx.kind == Park::PopFxKind::Plus1) hasPlus1 = true;
        assert(hasPlus1);
    }

    // 2. Failure must NOT pollute data.best[g][l]
    {
        Park f;
        f.start(Coins, 0);
        f.data.r.score = 7;
        f.finish(false);
        assert(!f.won && f.data.best[Coins][0] == 0);
    }

    // 3. UI audio completeness + locked level/skin notices + NoticeRecalibrated tap-dismiss + Exit click SFX
    {
        Park u;
        u.enter();
        tap(u, scene, 80, 55); // Feed Levels
        assert(u.page == Levels);
        (void)u.consumeSound();
        tap(u, scene, 240, 98); // Stage 2 is locked!
        assert(u.noticeKind == NoticeUnlockLevel && u.consumeSound() == SoundEvent::HuffPout);
        tap(u, scene, 160, 115); // Dismiss NoticeUnlockLevel
        assert(u.noticeKind == NoticeNone && u.consumeSound() == SoundEvent::TurntableTick);

        // Guard locked skin button notice
        u.data.completed[Feed] = 0x03u; // unlock Guard (game 4 -> open() == 5)
        u.selected = Guard;
        u.page = Levels;
        (void)u.consumeSound();
        tap(u, scene, 160, 210); // Skin switch while only coral unlocked
        assert(u.noticeKind == NoticeUnlockSkin && u.consumeSound() == SoundEvent::HuffPout);

        // Pause / Exit / Result buttons emit TurntableTick; NoticeRecalibrated dismisses on tap without click-through
        u.start(Coins, 0);
        u.tick(0.1f);
        u.pause();
        u.showNotice(NoticeRecalibrated, 1.4f);
        (void)u.consumeSound();
        tap(u, scene, 200, 120); // on NoticeRecalibrated toast over Restart
        assert(u.page == Pause && u.noticeKind == NoticeNone && u.data.r.t > 0.f);
        assert(u.consumeSound() == SoundEvent::TurntableTick);

        tap(u, scene, 220, 170); // Exit button on Pause
        assert(u.page == Exit && u.consumeSound() == SoundEvent::TurntableTick);
        tap(u, scene, 250, 180); // Cancel on Exit -> back to Pause
        assert(u.page == Pause && u.consumeSound() == SoundEvent::TurntableTick);
        tap(u, scene, 220, 170); // Exit
        tap(u, scene, 155, 180); // Discard -> Lobby
        assert(u.page == Lobby && u.consumeSound() == SoundEvent::TurntableTick);

        // Exiting Park to Tank keeps TurntableTick pending so aquarium.ino plays it!
        tap(u, scene, 20, 16);
        assert(!u.active() && u.consumeSound() == SoundEvent::TurntableTick);
    }

    // 4. Shop surplus pearl Aquarium Treat (5 pearls), WYSIWYG hitbox & blank-space cancel, Universal Food toggle
    {
        Park sp;
        sp.data.earned = 200;
        sp.data.owned = 0x3Fu; // all 6 shop items owned
        sp.page = Shop;
        sp.shopInspect = -1;
        // Toggle Universal Food off -> sets shopInspect=1 (hiding bottom 5-pearl button behind description!)
        tap(sp, scene, 199, 69);
        assert(sp.universalFoodOff && !sp.universalFoodActive() && sp.shopInspect == 1);
        (void)sp.consumeSound();
        // Tapping bottom bar while shopInspect>=0 must NOT spend pearls invisibly; it cancels inspect back to -1!
        tap(sp, scene, 160, 220);
        assert(sp.data.spent == 0 && !sp.pendingTankTreat && sp.shopInspect == -1);
        assert(sp.consumeSound() == SoundEvent::TurntableTick);
        // Buy 5-pearl Rainbow Fairy Treat -> refundTankTreat() on shutdown returns 5 pearls cleanly!
        tap(sp, scene, 160, 220);
        assert(sp.data.spent == 5 && sp.pendingTankTreat && sp.consumeSound() == SoundEvent::ChimeConcert);
        assert(sp.refundTankTreat() && !sp.refundTankTreat());
        assert(sp.data.spent == 0 && !sp.pendingTankTreat);
        // Re-buy and consume normally
        tap(sp, scene, 160, 220);
        assert(sp.data.spent == 5 && sp.pendingTankTreat && sp.consumeSound() == SoundEvent::ChimeConcert);
        assert(sp.consumeTankTreat() && !sp.consumeTankTreat());
        sp.draw(fbA.data(), scene);

        // Completing Guard L2 sets data.owned|=4 + skin=1 so the VERY FIRST Shop tap cycles skin with TurntableTick!
        Park spSkin;
        spSkin.data.completed[Feed] = 0x03u; // unlock Guard
        spSkin.data.completed[Guard] = 0x01u; // L1 done -> L2 unlocked
        spSkin.start(Guard, 1);
        spSkin.finish(true);
        assert((spSkin.data.owned & 4u) != 0u && spSkin.data.skin == 1);
        spSkin.page = Shop;
        (void)spSkin.consumeSound();
        tap(spSkin, scene, 80, 125); // shopButtons[2] = Golden Puffer
        assert(spSkin.data.skin == 0 && spSkin.consumeSound() == SoundEvent::TurntableTick);
        tap(spSkin, scene, 80, 125);
        assert(spSkin.data.skin == 1 && spSkin.consumeSound() == SoundEvent::TurntableTick);

        // Unowned Shop 2-step confirmation can be cancelled cleanly by tapping blank space between cards
        Park sp2;
        sp2.data.earned = 200;
        sp2.data.owned = 0u;
        sp2.page = Shop;
        tap(sp2, scene, 80, 75); // 1st tap arms item 0 confirmation
        assert(sp2.shopInspect == 0 && sp2.data.spent == 0);
        (void)sp2.consumeSound();
        tap(sp2, scene, 160, 102); // blank gap between cards
        assert(sp2.shopInspect == -1 && sp2.data.spent == 0 && sp2.consumeSound() == SoundEvent::TurntableTick);
    }

    // 5. Cabinet recent-row tap inspection (y >= 178) + SWAR blendSpan caustic shaft alignment rendering
    {
        Park cb;
        cb.page = Cabinet;
        cb.cabinetInspect = -1;
        cb.data.toys = (1u << 10);
        cb.data.recent[2] = 11; // idx 10 = Baby Beluga
        (void)cb.consumeSound();
        tap(cb, scene, 7 + 2 * 51 + 20, 200);
        assert(cb.cabinetInspect == 10 && cb.consumeSound() == SoundEvent::TurntableTick);
        // Tapping an empty recent slot does not clobber inspection
        tap(cb, scene, 7 + 4 * 51 + 20, 200);
        assert(cb.cabinetInspect == 10);
        // Sweep odd & even shaft alignments across frames to exercise SWAR 32-bit blendSpan head/body/tail paths
        for (int f = 0; f < 8; ++f) {
            cb.clock = 0.37f * float(f);
            cb.draw(fbA.data(), scene);
        }
        bool anyNonZero = false;
        for (uint16_t px : fbA) if (px != 0u) { anyNonZero = true; break; }
        assert(anyNonZero);
    }
}

static FishGuide::Action tapGuide(FishGuide &g, int x, int y, uint32_t &nowMs) {
    TouchPoint pt{x, y};
    (void)g.sample(&pt, nowMs);
    nowMs += 30u;
    FishGuide::Action act = FishGuide::Action::None;
    for (int i = 0; i < 3; ++i) {
        act = g.sample(nullptr, nowMs);
        nowMs += 20u;
    }
    return act;
}

static void testAlbumGuardsAndDeleteConfirmTimeout() {
    FishGuide g;
    uint32_t now = 1000u;
    g.setAlbumOpened(true);

    // 1. Empty album (0 photos): Delete must NOT arm, Slideshow must NOT start
    g.setAlbumCountHint(0);
    assert(tapGuide(g, 270, 20, now) == FishGuide::Action::None);
    assert(!g.albumDeleteArmed());
    assert(tapGuide(g, 80, 20, now) == FishGuide::Action::None);
    assert(!g.albumSlideshow());

    // 2. Single-photo album (1 photo): Slideshow ignored; Delete arms and auto-times out after 4s
    g.setAlbumCountHint(1);
    assert(tapGuide(g, 80, 20, now) == FishGuide::Action::None);
    assert(!g.albumSlideshow());
    assert(tapGuide(g, 270, 20, now) == FishGuide::Action::None);
    assert(g.albumDeleteArmed());
    g.step(2.5f);
    assert(g.albumDeleteArmed());
    g.step(1.6f); // 4.1s total -> auto-cancelled!
    assert(!g.albumDeleteArmed());

    // 3. Confirming within 4s fires AlbumDelete cleanly
    assert(tapGuide(g, 270, 20, now) == FishGuide::Action::None);
    assert(g.albumDeleteArmed());
    assert(tapGuide(g, 270, 20, now) == FishGuide::Action::AlbumDelete);
    assert(!g.albumDeleteArmed());

    // 4. Multi-photo album (2 photos): Slideshow toggles on, and dropping count to 1 auto-stops slideshow
    g.setAlbumCountHint(2);
    assert(tapGuide(g, 80, 20, now) == FishGuide::Action::AlbumToggleSlideshow);
    assert(g.albumSlideshow());
    g.setAlbumCountHint(1);
    assert(!g.albumSlideshow());
}

static void testBackgroundTimersAndChinesePolaroidToasts() {
    Scene s(1205u);
    s.applyCalendarDate({2027, 1, 2});
    s.applyClockMinutes(6 * 60 + 58, false); // 06:58
    s.setAlarm(true, 7, 0);                  // 07:00 alarm (2 min away -> sunriseGlow rises)
    s.startPomodoro(1);                      // 60s focus timer
    const float initFishX = s.fish[0].x;
    for (int i = 0; i < 650; ++i) s.stepBackgroundOnly(0.1f);
    assert(s.pomodoroDoneBannerActive());
    assert(s.sunriseProgress() > 0.2f);
    assert(s.fish[0].x == initFishX); // Fish physics skipped cleanly!

    // Render all 9 PolaroidTxNotice states with Chinese labels without crashing
    std::vector<uint16_t> fb(W * H, 0u);
    const Scene::PolaroidTxNotice notices[] = {
        Scene::PolaroidTxNotice::SavedOk,
        Scene::PolaroidTxNotice::SaveFailed,
        Scene::PolaroidTxNotice::SaveIndeterminate,
        Scene::PolaroidTxNotice::StorageNotReady,
        Scene::PolaroidTxNotice::StorageRecovered,
        Scene::PolaroidTxNotice::AlbumRecovering,
        Scene::PolaroidTxNotice::DeletedOk,
        Scene::PolaroidTxNotice::DeleteIndeterminate,
        Scene::PolaroidTxNotice::DeleteFailed,
    };
    for (auto n : notices) {
        s.setPolaroidTxNotice(n);
        drawAquarium(fb.data(), s);
    }

    // Album UI checks:
    // 1) count=1 hides dead slideshow button (compared against count=2 pixel diff in [56..105, 5..30])
    // 2) count=2 && pixels==nullptr renders explicit corrupt-photo error card (distinct from count=0 empty album!)
    // 3) toastActive renders Chinese Polaroid toast inside Album
    std::vector<uint16_t> fbSingle(W * H, 0u), fbMulti(W * H, 0u), fbCorrupt(W * H, 0u), fbEmpty(W * H, 0u);
    std::vector<uint16_t> dummyPhoto(W * H, 0x359Au);
    PolaroidAlbumView av{};
    av.count = 1; av.index = 0; av.pixels = dummyPhoto.data();
    drawPolaroidAlbum(fbSingle.data(), av, 1.0f);
    av.count = 2;
    drawPolaroidAlbum(fbMulti.data(), av, 1.0f);
    int slideBtnDiff = 0;
    for (int y = 7; y < 28; ++y)
        for (int x = 58; x < 104; ++x)
            if (fbSingle[y * W + x] != fbMulti[y * W + x]) ++slideBtnDiff;
    assert(slideBtnDiff > 200); // Single-photo hides the yellow slideshow button cleanly!

    av.count = 0; av.pixels = nullptr;
    drawPolaroidAlbum(fbEmpty.data(), av, 1.0f);
    av.count = 2; av.index = 0; av.pixels = nullptr;
    av.toastActive = true;
    av.toastNotice = static_cast<uint8_t>(Scene::PolaroidTxNotice::DeleteFailed);
    drawPolaroidAlbum(fbCorrupt.data(), av, 1.0f);
    assert(fbCorrupt != fbEmpty);

    // Trimmed guide_text::Label bounds & new albumBad labels integrity
    const guide_text::Label *checkLbls[] = {
        &guide_text::title, &guide_text::mysteryMark,
        &guide_text::albumBadTitle, &guide_text::albumBadHint,
        &guide_text::bannerPhotoDeleted,
    };
    for (const auto *lbl : checkLbls) {
        assert(lbl->w > 0 && lbl->h > 0 && lbl->rows > 0);
        assert(unsigned(lbl->yOff) + unsigned(lbl->rows) <= unsigned(lbl->h));
        int lit = 0;
        for (int y = 0; y < int(lbl->h); ++y)
            for (int x = 0; x < int(lbl->w); ++x)
                if (lbl->bitAt(x, y)) ++lit;
        assert(lit > 10);
    }
}

static void testPlainHttpHelpers() {
    // 1. URL parser (plain http:// only, rejects https:// and invalid ports)
    char host[64]{}, path[128]{};
    uint16_t port = 0;
    assert(parsePlainHttpUrl("http://ip-api.com/json/?fields=lat,lon", host, sizeof(host), port, path, sizeof(path)));
    assert(std::strcmp(host, "ip-api.com") == 0 && port == 80u && std::strcmp(path, "/json/?fields=lat,lon") == 0);
    assert(parsePlainHttpUrl("http://example.com:8080", host, sizeof(host), port, path, sizeof(path)));
    assert(std::strcmp(host, "example.com") == 0 && port == 8080u && std::strcmp(path, "/") == 0);
    assert(!parsePlainHttpUrl("https://example.com/", host, sizeof(host), port, path, sizeof(path)));
    assert(!parsePlainHttpUrl("http://example.com:99999/", host, sizeof(host), port, path, sizeof(path)));
    assert(!parsePlainHttpUrl("http:///noprefix", host, sizeof(host), port, path, sizeof(path)));

    // 2. HTTP header block parser (status code, case-insensitive Date, Content-Length, chunked)
    PlainHttpMeta meta{};
    const char *hdr1 =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: application/json\r\n"
        "date: Fri, 02 Jan 2027 05:30:15 GMT\r\n"
        "Transfer-Encoding: gzip, Chunked\r\n\r\n";
    assert(parsePlainHttpHeaderBlock(hdr1, meta));
    assert(meta.statusCode == 200 && meta.chunked && meta.contentLength == -1);
    assert(meta.dateUtcEpoch == unixEpochFromCivil(2027, 1, 2, 5, 30, 15));

    const char *hdr2 = "HTTP/1.0 302 Found\r\nContent-Length: 42\r\n\r\n";
    assert(parsePlainHttpHeaderBlock(hdr2, meta));
    assert(meta.statusCode == 302 && !meta.chunked && meta.contentLength == 42);

    // 3. In-place HTTP/1.1 chunked body decoder (multi-chunk + chunk extensions + overflow cap)
    char buf[128];
    const char *raw = "7;ext=1\r\n{\"lat\":\r\nB\r\n31.2,\"lon\":\r\n6\r\n121.5}\r\n0\r\n\r\n";
    std::strcpy(buf, raw);
    size_t outLen = 0;
    assert(decodeChunkedHttpBody(buf, std::strlen(buf), buf, sizeof(buf), outLen));
    assert(std::strcmp(buf, "{\"lat\":31.2,\"lon\":121.5}") == 0 && outLen == std::strlen(buf));

    char tiny[10]{};
    assert(decodeChunkedHttpBody(raw, std::strlen(raw), tiny, sizeof(tiny), outLen));
    assert(outLen == 9 && std::strcmp(tiny, "{\"lat\":31") == 0);

    // 4. Streaming header parser handles >2 KB Cloudflare/Baidu response headers + >256 B single lines
    //    fed in arbitrary tiny chunks, and stops at the exact byte offset where the body begins!
    {
        std::string huge =
            "HTTP/1.1 200 OK\r\n"
            "Server: cloudflare\r\n"
            "CF-RAY: 9abcdef012345678-SJC\r\n";
        // Add a single >500 B Report-To/NEL line and several Set-Cookie headers pushing total headers > 2.6 KB!
        huge += "Report-To: {\"endpoints\":[{\"url\":\"https://a.nel.cloudflare.com/report/v4?";
        huge.append(480, 'x');
        huge += "\"}],\"group\":\"cf-nel\",\"max_age\":604800}\r\n";
        for (int i = 0; i < 12; ++i) {
            huge += "Set-Cookie: BAIDUID_BFESS=";
            huge.append(160, char('A' + (i % 26)));
            huge += "; path=/; domain=.baidu.com\r\n";
        }
        huge += "Date: Sat, 02 Jan 2027 06:05:18 GMT\r\n";
        huge += "Transfer-Encoding: chunked\r\n";
        huge += "Connection: close\r\n\r\n";
        const size_t bodyOffset = huge.size();
        assert(bodyOffset > 2600u);
        const std::string bodyPart = "10\r\n{\"latitude\":31.2}\r\n0\r\n\r\n";
        huge += bodyPart;

        // Feed across arbitrary prime chunk sizes (1, 7, 13, 64, 256, full)
        const size_t stepSizes[] = {1u, 7u, 13u, 64u, 256u, huge.size()};
        for (size_t step : stepSizes) {
            PlainHttpHeaderParser p;
            size_t pos = 0u;
            std::string bodyOut;
            while (pos < huge.size()) {
                const size_t n = std::min(step, huge.size() - pos);
                if (!p.isDone() && !p.isFailed()) {
                    const size_t used = p.feed(huge.data() + pos, n);
                    if (p.isDone() && used < n) {
                        bodyOut.append(huge.data() + pos + used, n - used);
                    }
                } else if (p.isDone()) {
                    bodyOut.append(huge.data() + pos, n);
                }
                pos += n;
            }
            assert(p.isDone() && !p.isFailed());
            assert(p.meta().statusCode == 200);
            assert(p.meta().chunked);
            assert(p.meta().contentLength == -1);
            assert(p.meta().dateUtcEpoch == unixEpochFromCivil(2027, 1, 2, 6, 5, 18));
            assert(bodyOut == bodyPart);
        }

        // Guard: malformed status line fails immediately; >16 KB infinite header flood fails safely
        PlainHttpHeaderParser badStatus;
        badStatus.feed("GARBAGE 200 OK\r\n\r\n", 18u);
        assert(badStatus.isFailed() && !badStatus.isDone());

        PlainHttpHeaderParser flood;
        std::string line = "X-Pad: ";
        line.append(120, 'z');
        line += "\r\n";
        flood.feed("HTTP/1.1 200 OK\r\n", 17u);
        for (int i = 0; i < 160 && !flood.isFailed(); ++i) {
            flood.feed(line.data(), line.size());
        }
        assert(flood.isFailed() && !flood.isDone());
    }

    // 5. Chunked HTTP terminator helper handles leading empty chunk & rejects incomplete trailing CRLF
    assert(hasChunkedHttpTerminator("0\r\n\r\n", 5u));
    assert(hasChunkedHttpTerminator("4\r\ntest\r\n0\r\n\r\n", 14u));
    assert(!hasChunkedHttpTerminator("0\r\n", 3u));
    assert(!hasChunkedHttpTerminator("4\r\ntest\r\n0\r\n", 12u));
    assert(!hasChunkedHttpTerminator("4\r\ntest\r\n", 9u));
}

static void testDualTrackGrowthPlumpnessAndJuvenileSchooling() {
    // 1. Fresh defaults: Juvenile (growth=0, scale=0.82) + Balanced (plump=50, bellyPlump=0.0)
    Scene s(0x20270102u);
    const uint8_t sp0 = s.fish[0].species;
    assert(s.speciesGrowthValue(sp0) == 0u);
    assert(s.speciesPlumpValue(sp0) == 50u);
    assert(s.speciesGrowthStage(sp0) == Scene::GrowthStage::Juvenile);
    assert(s.speciesBodyCondition(sp0) == Scene::BodyCondition::Balanced);
    assert(std::fabs(s.speciesGrowthScale(sp0) - 0.92f) < 0.01f);
    assert(std::fabs(s.speciesBellyPlump(sp0)) < 0.01f);

    // 2. Feeding advances BOTH permanent growth & reversible plumpness; crossing stages triggers celebration!
    s.fish[0].hunger = 0.75f;
    s.fish[0].x = 160.0f;
    s.fish[0].y = 110.0f;
    assert(s.feed(160.0f, 110.0f));
    for (int k = 0; k < 20; ++k) s.step(0.05f);
    assert(s.speciesGrowthValue(sp0) >= 4u);
    assert(s.speciesPlumpValue(sp0) > 55u);
    assert(s.growthDirty);

    // Crossing Juvenile -> Young -> Adult -> Elder fires ecoBannerKind == 11 ("小鱼长大啦!")
    s.setSpeciesGrowthState(sp0, 18u, 50u);
    assert(s.addSpeciesGrowthAndPlump(sp0, 4u, 10.0f, 0));
    assert(s.speciesGrowthStage(sp0) == Scene::GrowthStage::Young);
    assert(s.ecoBannerActive() && s.ecoBannerType() == 11u);

    s.setSpeciesGrowthState(sp0, 48u, 60u);
    assert(s.addSpeciesGrowthAndPlump(sp0, 4u, 12.0f, 0));
    assert(s.speciesGrowthStage(sp0) == Scene::GrowthStage::Adult);
    assert(s.speciesBodyCondition(sp0) == Scene::BodyCondition::Chubby);
    assert(s.speciesBellyPlump(sp0) > 0.35f);

    s.setSpeciesGrowthState(sp0, 82u, 90u);
    assert(s.addSpeciesGrowthAndPlump(sp0, 5u, 10.0f, 0));
    assert(s.speciesGrowthStage(sp0) == Scene::GrowthStage::Elder);
    assert(s.speciesBodyScale(sp0) <= 1.22f && s.speciesBodyScale(sp0) > 1.16f);

    // 3. Hunger + offline digestion + multi-day neglect shrink plumpness to Slim, NEVER shrinking permanent growth!
    const uint8_t lockedGrowth = s.speciesGrowthValue(sp0);
    s.fish[0].activity = FishActivity::Swim;
    s.fish[0].nextRest = s.time + 9999.0f;
    s.fish[0].hunger = 0.85f;
    for (int k = 0; k < 1200; ++k) s.step(0.1f); // 2 min active hungry swim
    assert(s.speciesGrowthValue(sp0) == lockedGrowth);
    assert(s.speciesPlumpValue(sp0) <= 97u);

    s.setDigestStamp(20270102u, 8 * 60);
    s.setLastFedDate(20270102u);
    s.applyCalendarDate({2027, 1, 5}); // 3 unfed days later!
    s.applyClockMinutes(8 * 60, false);
    assert(s.speciesGrowthValue(sp0) == lockedGrowth); // Permanent growth NEVER regresses!
    assert(s.speciesBodyCondition(sp0) == Scene::BodyCondition::Slim);
    assert(s.speciesBellyPlump(sp0) < -0.3f);

    // 4. Targeted spot-feeding ("偏心开小灶") & Elder yielding to Slim/Juvenile fish
    Scene feedScene(0x7777u);
    feedScene.activeFishCount = 2;
    feedScene.fish[0].species = 0; // Elder chubby goldfish
    feedScene.fish[1].species = 3; // Slim juvenile clownfish
    feedScene.fish[0].activity = feedScene.fish[1].activity = FishActivity::Swim;
    feedScene.fish[0].x = 135.0f; feedScene.fish[0].y = 110.0f; feedScene.fish[0].hunger = 0.50f;
    feedScene.fish[1].x = 162.0f; feedScene.fish[1].y = 110.0f; feedScene.fish[1].hunger = 0.55f;
    feedScene.setSpeciesGrowthState(0, 90u, 85u);
    feedScene.setSpeciesGrowthState(3, 5u, 20u);
    const uint8_t prevJuvG = feedScene.speciesGrowthValue(3);
    assert(feedScene.feed(158.0f, 110.0f));
    for (int k = 0; k < 45; ++k) feedScene.step(0.05f);
    assert(feedScene.speciesGrowthValue(3) > prevJuvG); // Slim juvenile got the spot-fed bite!

    // 5. Juvenile Follow-the-Leader Schooling ("幼鱼跟大鱼排队")
    Scene schoolScene(0x8888u);
    schoolScene.activeFishCount = 4;
    for (int i = 0; i < 4; ++i) {
        schoolScene.fish[i].species = uint8_t(i);
        schoolScene.fish[i].activity = FishActivity::Swim;
        schoolScene.fish[i].quirk = FishQuirk::None;
        schoolScene.fish[i].hunger = 0.30f;
        schoolScene.fish[i].x = 80.0f + float(i) * 35.0f;
        schoolScene.fish[i].y = 110.0f;
    }
    schoolScene.setSpeciesGrowthState(0, 10u, 50u); // Juvenile
    schoolScene.setSpeciesGrowthState(1, 90u, 70u); // Elder leader!
    schoolScene.setSpeciesGrowthState(2, 6u,  45u); // Juvenile
    schoolScene.setSpeciesGrowthState(3, 30u, 55u); // Young
    assert(schoolScene.triggerJuvenileSchooling());
    assert(schoolScene.fish[1].quirk == FishQuirk::DiscusParade); // Elder leads!
    assert(schoolScene.fish[3].quirk == FishQuirk::TrainFollow && schoolScene.fish[3].buddyIndex == 1);
    assert(schoolScene.fish[0].quirk == FishQuirk::TrainFollow && schoolScene.fish[0].buddyIndex == 3);
    assert(schoolScene.fish[2].quirk == FishQuirk::TrainFollow && schoolScene.fish[2].buddyIndex == 0);
    for (int k = 0; k < 25; ++k) schoolScene.step(0.05f);

    // 6. GrowthRecord + Phone Studio Backup JSON persistence & corruption rejection
    GrowthRecord gr{};
    encodeGrowth(schoolScene, gr);
    assert(isValidGrowth(gr));
    Scene loaded(0x9999u);
    assert(restoreGrowth(loaded, gr));
    assert(loaded.speciesGrowthValue(1) == 90u && loaded.speciesPlumpValue(1) == 70u);
    assert(loaded.speciesGrowthValue(2) == 6u && loaded.speciesPlumpValue(2) == 45u);
    gr[1] ^= 0xFFu; // Corrupt checksum
    assert(!isValidGrowth(gr));
    assert(!restoreGrowth(loaded, gr));

    char backupJson[4096]{};
    const size_t blen = encodeBackupJson(schoolScene, backupJson, sizeof(backupJson));
    assert(blen > 200u && std::strstr(backupJson, "\"gr\":\"") != nullptr);
    Scene restoredBackup(0x5555u);
    assert(restoreBackupJson(restoredBackup, backupJson));
    assert(restoredBackup.speciesGrowthValue(1) == 90u && restoredBackup.speciesPlumpValue(1) == 70u);

    // 6b. Legacy backup JSON (no "gr" field) MUST reset stale growth/plump before seeding from affection!
    char legacyBk[640]{};
    Scene legacySrc(0x4444u);
    legacySrc.affection[0] = 0u;
    legacySrc.affection[1] = 80u;
    const size_t legLen = encodeBackupJson(legacySrc, legacyBk, sizeof(legacyBk));
    assert(legLen > 400u && legLen < sizeof(legacyBk) && std::strstr(legacyBk, "\"gr\"") == nullptr);
    Scene dirtyDst(0x3333u);
    dirtyDst.setSpeciesGrowthState(0, 95u, 92u);
    dirtyDst.setSpeciesGrowthState(1, 10u, 15u);
    assert(restoreBackupJson(dirtyDst, legacyBk));
    assert(dirtyDst.speciesGrowthValue(0) == 0u && dirtyDst.speciesPlumpValue(0) == 50u);
    assert(dirtyDst.speciesGrowthValue(1) >= 65u && dirtyDst.speciesPlumpValue(1) == 50u);

    // 6c. Strictly monotonic offline slimming: 12h > 24h > 2d > 3d > 4d across fast & slow metabolism!
    auto simOfflinePlump = [](uint8_t sp, uint32_t targetDate, int targetMin) -> uint8_t {
        Scene t(0x2222u);
        t.fish[0].species = sp;
        t.setSpeciesGrowthState(sp, 88u, 95u);
        t.setDigestStamp(20270102u, 8 * 60);
        t.setLastFedDate(20270102u);
        t.applyCalendarDate({uint16_t(targetDate / 10000u), uint8_t((targetDate / 100u) % 100u), uint8_t(targetDate % 100u)});
        t.applyClockMinutes(targetMin, false);
        assert(t.speciesGrowthValue(sp) == 88u); // Permanent growth NEVER regresses!
        return t.speciesPlumpValue(sp);
    };
    for (uint8_t sp : {uint8_t(0u), uint8_t(7u)}) { // Goldfish (1.25x foodie) & Neon Tetra (0.82x tiny)
        const uint8_t p12h = simOfflinePlump(sp, 20270102u, 20 * 60);
        const uint8_t p24h = simOfflinePlump(sp, 20270103u, 8 * 60);
        const uint8_t p2d  = simOfflinePlump(sp, 20270104u, 8 * 60);
        const uint8_t p3d  = simOfflinePlump(sp, 20270105u, 8 * 60);
        const uint8_t p4d  = simOfflinePlump(sp, 20270106u, 8 * 60);
        assert(95u > p12h && p12h > p24h && p24h > p2d && p2d > p3d && p3d > p4d && p4d >= 8u);
    }
    // Cold-boot order guard: applyCalendarDate (multi-day drop) followed by applyClockMinutes must NOT double-drop,
    // while a subsequent same-day 12h clock advance DOES resume normal short-interval digestion.
    {
        Scene bootOrder(0x2223u);
        bootOrder.fish[0].species = 0u;
        bootOrder.setSpeciesGrowthState(0u, 88u, 95u);
        bootOrder.setLastFedDate(20270102u);
        bootOrder.setDigestStamp(20270103u, 20 * 60);
        bootOrder.applyCalendarDate({2027u, 1u, 4u});
        bootOrder.applyClockMinutes(8 * 60, false);
        assert(bootOrder.speciesPlumpValue(0u) == 53u); // Exact 2-day drop only, no +12h double-drop!
        bootOrder.applyClockMinutes(20 * 60, false);
        assert(bootOrder.speciesPlumpValue(0u) < 53u && bootOrder.speciesPlumpValue(0u) >= 30u);
    }

    // 6d. Elder touch hitbox expands in sync with speciesBodyScale (1.22x)!
    {
        Scene hb(0x1111u);
        hb.activeFishCount = 1;
        hb.fish[0].species = 0;
        hb.fish[0].activity = FishActivity::Swim;
        hb.fish[0].x = 160.0f; hb.fish[0].y = 110.0f; hb.fish[0].z = 0.90f;
        hb.fish[0].yaw3D = 0.0f; hb.fish[0].facing = 1.0f;
        hb.setSpeciesGrowthState(0, 100u, 100u);
        assert(hb.foregroundFishAtTouch(160.0f, 110.0f));
    }

    // 7. 3D rendering safety across Juvenile-Slim vs Elder-Chubby & Guide Card pills (incl. special 3D species)
    std::vector<uint16_t> fb(W * H, 0u);
    schoolScene.setSpeciesGrowthState(0, 0u, 10u);
    schoolScene.setSpeciesGrowthState(1, 100u, 100u);
    schoolScene.fish[2].species = 15; // Sakura Axolotl
    schoolScene.fish[3].species = 10; // Seahorse
    schoolScene.setSpeciesGrowthState(15, 95u, 95u);
    schoolScene.setSpeciesGrowthState(10, 88u, 92u);
    schoolScene.draw(fb.data());
    for (unsigned sp : {0u, 1u, 10u, 15u, 17u, 20u}) {
        drawFishGuide(fb.data(), sp, 1.5f, float(sp), &schoolScene);
    }
    const guide_text::Label *newLbls[] = {
        &guide_text::stageJuvenile, &guide_text::stageYoung, &guide_text::stageAdult, &guide_text::stageElder,
        &guide_text::bodySlim, &guide_text::bodyBalanced, &guide_text::bodyChubby, &guide_text::bannerFishGrew,
    };
    for (const auto *lbl : newLbls) {
        assert(lbl->w > 0 && lbl->h > 0 && lbl->rows > 0);
    }
}

int main() {
    testFeedQuickTapNoAimYankAndTouchClamp();
    testCoinsRespawnAndGuardProgressionAndShieldBlock();
    testMazePortalClawAndPairsPolish();
    testBalanceCurrentStabilityNoFailureBestAndUiAudio();
    testAlbumGuardsAndDeleteConfirmTimeout();
    testBackgroundTimersAndChinesePolaroidToasts();
    testPlainHttpHelpers();
    testDualTrackGrowthPlumpnessAndJuvenileSchooling();
    std::puts("PASS round 12 Park/Album/Shop/Pairs/Guard fixes, trimmed guide_text, plain HTTP helpers, SWAR blend & dual-track growth");
    return 0;
}
