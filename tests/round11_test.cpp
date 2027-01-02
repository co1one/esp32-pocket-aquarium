#include "../src/fish_guide.h"
#include "../src/park.h"
#include "../src/rtc_clock_sync.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace aquarium;
using namespace aquarium::park;

static void testSerialClockSecondsParser() {
    SerialClockCommand cmd{};

    // Full date + seconds (new Web Flasher format)
    assert(parseSerialClockCommand("2027-01-01 13:45:27", cmd));
    assert(cmd.hasDate && cmd.year == 2027 && cmd.month == 1 && cmd.day == 1);
    assert(cmd.hour == 13 && cmd.minute == 45 && cmd.second == 27);

    // Leap day with max valid time
    assert(parseSerialClockCommand("2028-02-29 23:59:59", cmd));
    assert(cmd.hasDate && cmd.year == 2028 && cmd.month == 2 && cmd.day == 29);
    assert(cmd.hour == 23 && cmd.minute == 59 && cmd.second == 59);

    // Backward-compatible date without seconds (defaults to 0)
    assert(parseSerialClockCommand("2026-12-31 08:09", cmd));
    assert(cmd.hasDate && cmd.year == 2026 && cmd.month == 12 && cmd.day == 31);
    assert(cmd.hour == 8 && cmd.minute == 9 && cmd.second == 0);

    // Time-only with and without seconds
    assert(parseSerialClockCommand("07:30:42", cmd));
    assert(!cmd.hasDate && cmd.hour == 7 && cmd.minute == 30 && cmd.second == 42);
    assert(parseSerialClockCommand("21:05", cmd));
    assert(!cmd.hasDate && cmd.hour == 21 && cmd.minute == 5 && cmd.second == 0);

    // Reject invalid dates, invalid seconds, and trailing garbage
    assert(!parseSerialClockCommand("2027-02-29 12:00:00", cmd));
    assert(!parseSerialClockCommand("2027-01-01 12:00:60", cmd));
    assert(!parseSerialClockCommand("2027-01-01 24:00:00", cmd));
    assert(!parseSerialClockCommand("2027-01-01 12:00:00xyz", cmd));
    assert(!parseSerialClockCommand("", cmd));
    assert(!parseSerialClockCommand(nullptr, cmd));
}

static void testParkResultsBreakdownNewBestAndShopToggle() {
    Scene scene(1101u);
    Park p{};
    p.setDate(20270101u, TimeSource::NetworkTrusted);

    // 1. First win on daily challenge -> first(+6) + daily(+5) = 11, resultNewBest == true!
    const int dGame = p.daily();
    p.start(dGame, 0);
    p.data.r.t = 12.5f;
    p.data.r.score = p.data.r.target();
    p.finish(true);
    assert(p.page == Result && p.won && p.resultNewBest);
    assert(p.rewardFirst == 6 && p.rewardReplay == 0 && p.rewardDaily == 5 && p.rewardStreak == 0);
    assert(p.reward == int(p.rewardFirst + p.rewardReplay + p.rewardStreak + p.rewardDaily + p.rewardAch));

    // 2. Replay same stage with same score -> replay(+1), NOT new best!
    p.start(dGame, 0);
    p.data.r.t = 15.0f;
    p.data.r.score = p.data.r.target();
    p.finish(true);
    assert(p.won && p.rewardReplay == 1 && p.rewardFirst == 0 && p.rewardDaily == 0);
    if (dGame == Maze) assert(!p.resultNewBest); // 15.0s worse than 12.5s

    // 3. Third consecutive win triggers streak(+3)!
    p.start(Maze, 0);
    p.data.r.t = 9.0f;
    p.data.r.score = 1;
    p.finish(true);
    assert(p.won && p.rewardStreak == 3 && p.resultNewBest);
    assert(p.reward == int(p.rewardFirst + p.rewardReplay + p.rewardStreak + p.rewardDaily + p.rewardAch));

    // Faster Maze replay updates best and flags resultNewBest; slower does not
    p.start(Maze, 0);
    p.data.r.t = 7.2f;
    p.data.r.score = 1;
    p.finish(true);
    assert(p.won && p.resultNewBest && p.data.best[Maze][0] == 72);
    p.start(Maze, 0);
    p.data.r.t = 8.4f;
    p.data.r.score = 1;
    p.finish(true);
    assert(p.won && !p.resultNewBest && p.data.best[Maze][0] == 72);

    // 4. Purple Night Shop 2-step purchase & free Blue/Purple theme toggle (no extra pearl cost!)
    (void)p.consumeSound();
    p.data.earned = 100;
    p.data.spent = 0;
    p.page = Shop;
    p.shopInspect = -1;
    p.waitForRelease = false;
    p.held = false;
    assert(!p.purpleThemeActive());
    // Item 3 ("紫夜海景", price 22) is at shopButtons[3] = {164, 106, 150, 44}
    // 1st tap selects & previews description without spending pearls
    p.touch(true, 220, 120, scene);
    p.touch(false, 220, 120, scene);
    assert((p.data.owned & 8u) == 0u && p.data.spent == 0u && p.shopInspect == 3);
    assert(p.consumeSound() == SoundEvent::TurntableTick);
    // 2nd tap confirms purchase!
    p.touch(true, 220, 120, scene);
    p.touch(false, 220, 120, scene);
    assert((p.data.owned & 8u) != 0u);
    assert(p.data.spent == 22u);
    assert(p.purpleThemeActive());
    assert(p.shopInspect == 3);
    assert(p.consumeSound() == SoundEvent::LuckyPearl);

    // Tap again -> toggles back to Blue Sea without spending pearls!
    p.purpleThemeDirty = false;
    p.touch(true, 220, 120, scene);
    p.touch(false, 220, 120, scene);
    assert(p.data.spent == 22u);
    assert(!p.purpleThemeActive() && p.purpleThemeOff && p.purpleThemeDirty);
    assert(p.consumeSound() == SoundEvent::TurntableTick);

    // Tap again -> toggles back to Purple Night!
    p.touch(true, 220, 120, scene);
    p.touch(false, 220, 120, scene);
    assert(p.purpleThemeActive() && !p.purpleThemeOff);

    // Read-only mode refuses Shop theme toggling & spending!
    p.saveReadOnly = true;
    p.touch(true, 220, 120, scene);
    p.touch(false, 220, 120, scene);
    assert(p.purpleThemeActive());
    p.saveReadOnly = false;

    // 5. Cabinet tap inspection
    p.clearNotice();
    (void)p.consumeSound();
    p.page = Cabinet;
    p.cabinetInspect = -1;
    p.data.toys = (1u << 0) | (1u << 10);
    p.touch(true, 7 + 4 * 51 + 10, 44 + 57 + 15, scene); // Row 1, Col 4 -> idx 10 (Beluga)
    p.touch(false, 0, 0, scene);
    assert(p.cabinetInspect == 10);
    assert(p.consumeSound() == SoundEvent::TurntableTick);

    // 6. PK02 v7 wire format remains 100% unchanged and round-trips cleanly!
    uint8_t buf[MaxEncodedSaveBytes]{};
    const size_t n = encodeSave(p.data, buf, sizeof(buf));
    assert(n > 0 && n <= MaxEncodedSaveBytes);
    Save decoded{};
    assert(decodeSave(buf, n, &decoded));
    assert(decoded.owned == p.data.owned && decoded.best[Maze][0] == 72 && decoded.toys == p.data.toys);
}

static void testAllEightGamesVfxAndRenderSanity() {
    Scene scene(1102u);
    std::vector<uint16_t> fb(W * H, 0u);

    auto hasPopKind = [](const Park &p, Park::PopFxKind k) {
        for (const auto &fx : p.popFx)
            if (fx.kind == k) return true;
        return false;
    };

    // 1. Feed barrier hit & match PopFx
    {
        Park p{};
        p.data.completed[Feed] = 0x07u; // unlock L4 (idx 3) with barrier
        p.start(Feed, 3);
        p.data.r.t = 3.f;
        p.data.r.hold = 0.f;
        p.data.r.vy = Round::FeedDropSpeed;
        p.data.r.x = float(p.data.r.barrierX());
        p.data.r.y = 131.f;
        p.feed(0.016f);
        assert(p.feedBarrierHit && p.damageFlash > 0.f);
        p.draw(fb.data(), scene);
    }

    // 2. Maze L6 key -> DoorOpen PopFx + portal Ring PopFx + render
    {
        Park p{};
        p.data.completed[Maze] = 0x1Fu;
        p.start(Maze, 5);
        p.data.r.t = 1.5f;
        p.data.r.x = 94.f;
        p.data.r.y = 142.f;
        p.maze(0.f, 0.f);
        assert(hasPopKind(p, Park::PopFxKind::Ring));
        p.data.r.x = 221.f;
        p.data.r.y = 199.f;
        p.maze(0.f, 0.f);
        assert(p.data.r.hold >= 1.f && hasPopKind(p, Park::PopFxKind::DoorOpen));
        p.draw(fb.data(), scene);
    }

    // 3. Coins pickup PopFx (+1/+2/+5) + render
    {
        Park p{};
        p.start(Coins, 0);
        for (auto &a : p.data.r.a) { a.x = 300.f; a.y = 60.f; }
        p.data.r.a[0].x = p.data.r.x;
        p.data.r.a[0].y = p.data.r.y;
        p.data.r.a[0].kind = 9; // chest -> +5
        p.swim(0.016f);
        assert(hasPopKind(p, Park::PopFxKind::Plus5));
        p.draw(fb.data(), scene);
    }

    // 4. Grow crossing score 1 -> 2 triggers GrowUp PopFx + render
    {
        Park p{};
        p.data.completed[Feed] = 0x01u;
        p.start(Grow, 0);
        p.data.r.score = 1;
        for (auto &a : p.data.r.a) { a.x = 10.f; a.y = 60.f; }
        p.data.r.a[0].x = p.data.r.x;
        p.data.r.a[0].y = p.data.r.y;
        p.data.r.a[0].kind = 0; // small fish
        p.swim(0.016f);
        assert(p.data.r.score == 2 && hasPopKind(p, Park::PopFxKind::GrowUp));
        p.draw(fb.data(), scene);
    }

    // 5. Guard shark/net/shield/slow + expiring blink + damage vignette render
    {
        Park p{};
        p.data.completed[Feed] = 0x03u;
        p.start(Guard, 2);
        p.data.r.shield = 0.5f;
        p.data.r.slow = 0.4f;
        p.damageFlash = 0.3f;
        p.steer = true;
        p.held = true;
        p.tx = 220;
        p.ty = 150;
        p.draw(fb.data(), scene);
    }

    // 6. Claw miss -> Missed PopFx; first grab -> NewToy; duplicate -> Plus1; smooth clawOpenAnim
    {
        Park p{};
        p.data.completed[Feed] = 0x07u;
        p.start(Claw, 0);
        // Force miss: put claw far from nearest item
        p.data.r.x = 18.f;
        for (int i = 0; i < 6; ++i) p.data.r.a[i].x = 200.f + float(i * 15);
        p.data.r.claw = 1;
        p.data.r.y = Round::ClawBottomY;
        p.crane(0.016f);
        assert(p.clawLastMissed && hasPopKind(p, Park::PopFxKind::Missed));
        p.draw(fb.data(), scene);

        // Now grab item 0 (kind = 0, uncollected) and ascend to top
        p.data.r.claw = 2;
        p.data.r.item = 0;
        p.data.r.a[0].kind = 0;
        p.data.r.y = Round::ClawTopY;
        p.crane(0.016f);
        assert(p.clawLastNew && hasPopKind(p, Park::PopFxKind::NewToy));

        // Duplicate catch of kind = 0 -> clawLastNew == false, Plus1 PopFx
        p.clearPopFx();
        p.data.r.claw = 2;
        p.data.r.item = 0;
        p.data.r.a[0].kind = 0;
        p.data.r.y = Round::ClawTopY;
        p.crane(0.016f);
        assert(!p.clawLastNew && hasPopKind(p, Park::PopFxKind::Plus1));
        p.tick(0.1f);
        assert(p.clawOpenAnim >= 0.f && p.clawOpenAnim <= 1.f);
        p.draw(fb.data(), scene);
    }

    // 7. Pairs match/mismatch shake & Balance current streamlines + charging arc render
    {
        Park p{};
        p.data.completed[Feed] = 0x0Fu;
        p.start(Pairs, 0);
        p.data.r.first = 0;
        p.data.r.second = 1;
        p.data.r.fx = 0.35f;
        p.draw(fb.data(), scene);

        p.data.completed[Feed] = 0x1Fu;
        p.start(Balance, 0);
        p.data.r.x = p.data.r.nestX();
        p.data.r.y = p.data.r.nestY();
        p.data.r.hold = 1.65f;
        p.data.r.score = 1;
        p.draw(fb.data(), scene);
        // Verify non-empty framebuffer rendered cleanly
        size_t nonZero = 0;
        for (uint16_t px : fb) if (px) ++nonZero;
        assert(nonZero > W * H / 2);
    }

    // 8. Result (win with breakdown & new best + loss with game-specific tip), Shop, Cabinet render
    {
        Park p{};
        p.data.earned = 40;
        p.data.owned = 8; // purple theme
        p.start(Claw, 0);
        p.finish(false); // Claw loss -> must render clean without tilt-recalibrate tip
        p.draw(fb.data(), scene);
        p.page = Shop;
        p.shopInspect = 3;
        p.draw(fb.data(), scene);
        p.page = Cabinet;
        p.cabinetInspect = 10;
        p.draw(fb.data(), scene);
    }
}

static void testCameraButtonWithVisiblePopupInClockOnly() {
    // Regression: when Brightness/Volume popup keeps top HUD drawn while hudHidden=true,
    // tapping the visibly drawn Camera icon (x=79, y=21) must snap instead of opening Clock!
    FishGuide g;
    TouchPoint brightPt{18, 21};
    assert(g.sample(&brightPt, 100, false, true) == FishGuide::Action::None);
    for (int k = 0; k < 3; ++k) g.sample(nullptr, 130 + 20 * k, false, true);
    assert(g.activePopup() == FishGuide::Popup::Brightness);

    TouchPoint camPt{FishGuide::CameraX, FishGuide::CameraY};
    assert(g.sample(&camPt, 300, true, true) == FishGuide::Action::InstantSnap);
    assert(g.activePopup() == FishGuide::Popup::None);
    for (int k = 0; k < 3; ++k) assert(g.sample(nullptr, 340 + 20 * k, true, true) == FishGuide::Action::None);
}

int main() {
    testSerialClockSecondsParser();
    testCameraButtonWithVisiblePopupInClockOnly();
    testParkResultsBreakdownNewBestAndShopToggle();
    testAllEightGamesVfxAndRenderSanity();
    std::puts("PASS round 11 serial RTC seconds parser, Park HUD/results/shop/cabinet & 8-game VFX polish");
    return 0;
}
