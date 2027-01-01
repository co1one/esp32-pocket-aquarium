#include "../src/diagnostics.h"
#include "../src/park.h"
#include "../src/polaroid_store.h"
#include "../src/prop_sprite_data.h"
#include "../src/scene.h"
#include "../src/sleep_policy.h"
#include "../src/v4_sprite_data.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace aquarium;
using namespace aquarium::park;

static uint32_t ieeeCrc32(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int b = 0; b < 8; ++b) c = (c >> 1) ^ ((c & 1u) ? 0xEDB88320u : 0u);
    }
    return ~c;
}

static void testParkSfx() {
    Scene scene(88);
    auto tap = [&](Park &p, int x, int y) {
        p.touch(true, x, y, scene);
        p.touch(false, x, y, scene);
    };

    // UI navigation, locked tile, recalibration, shop low pearls & purchase
    {
        Park p;
        p.enter();
        p.consumeSound();
        // Tap locked game #4 (row 2, left) -> HuffPout
        tap(p, 40, 130);
        assert(p.consumeSound() == SoundEvent::HuffPout);
        assert(p.consumeSound() == SoundEvent::None);

        // Tap unlocked game #0 -> TurntableTick
        tap(p, 40, 55);
        assert(p.page == Levels);
        assert(p.consumeSound() == SoundEvent::TurntableTick);

        // Open Controls and recalibrate -> ChimeBell
        p.page = Controls;
        tap(p, 160, 165);
        assert(p.consumeSound() == SoundEvent::ChimeBell);

        // Shop: low pearls -> HuffPout; enough pearls -> LuckyPearl
        p.page = Shop;
        p.data.earned = 0;
        tap(p, 60, 75);
        assert(p.consumeSound() == SoundEvent::HuffPout);
        p.data.earned = 50;
        tap(p, 60, 75);
        assert(p.consumeSound() == SoundEvent::LuckyPearl);
    }

    // Gameplay SFX: Feed fast drop, match, miss; Coins hazard/coin/chest; Guard hit/shield/slow; Maze portal/key; Claw; Pairs; Balance; finish!
    {
        Park p;
        // Feed fast drop -> FlipWhoosh
        p.start(Feed, 0);
        p.consumeSound();
        tap(p, 160, 120);
        assert(p.consumeSound() == SoundEvent::FlipWhoosh);

        // Feed miss -> HuffPout
        p.data.r.y = Round::FeedMissY + 2.f;
        p.feed(0.02f);
        assert(p.consumeSound() == SoundEvent::HuffPout);

        // Guard damage -> PufferPuff
        p.data.completed[Feed] = 0x3Fu; // Unlock all 8 games
        p.start(Guard, 0);
        p.consumeSound();
        p.hit();
        assert(p.consumeSound() == SoundEvent::PufferPuff);

        // Maze L6 key pickup -> ChimeBell (once only!)
        p.data.completed[Maze] = 0x1Fu;
        p.start(Maze, 5);
        p.data.r.t = 1.0f;
        p.data.r.x = 221.f;
        p.data.r.y = 199.f;
        p.consumeSound();
        p.maze(0.f, 0.f);
        assert(p.data.r.hold >= 1.f);
        assert(p.consumeSound() == SoundEvent::ChimeBell);
        p.maze(0.f, 0.f);
        assert(p.consumeSound() == SoundEvent::None);

        // Maze L5 portal teleport -> VortexSwirl
        p.start(Maze, 4);
        p.data.r.t = 1.0f;
        p.data.r.x = 94.f;
        p.data.r.y = 142.f;
        p.consumeSound();
        p.maze(0.f, 0.f);
        assert(p.consumeSound() == SoundEvent::VortexSwirl);

        // Claw drop -> KeepyBoop, grab -> ClamOpen, collect -> BubblePop/LuckyPearl
        p.start(Claw, 0);
        p.consumeSound();
        tap(p, 160, 120);
        assert(p.consumeSound() == SoundEvent::KeepyBoop);
        p.data.r.x = p.data.r.a[0].x;
        p.data.r.y = Round::ClawBottomY;
        p.crane(0.016f);
        assert(p.consumeSound() == SoundEvent::ClamOpen);
        p.data.r.y = Round::ClawTopY;
        p.crane(0.016f);
        const SoundEvent colEv = p.consumeSound();
        assert(colEv == SoundEvent::BubblePop || colEv == SoundEvent::LuckyPearl);

        // Pairs flip -> TurntableTick, match -> BubblePop
        p.start(Pairs, 0);
        p.data.r.cards[0] = 0;
        p.data.r.cards[1] = 0;
        p.consumeSound();
        p.tapCard(20, 60);
        assert(p.consumeSound() == SoundEvent::TurntableTick);
        p.tapCard(180, 60);
        assert(p.consumeSound() == SoundEvent::TurntableTick);
        p.data.r.fx = 0.01f;
        p.step(0.02f);
        assert(p.consumeSound() == SoundEvent::BubblePop);

        // Balance whole-second pulse -> MusicNote2
        p.start(Balance, 0);
        p.data.r.hold = 0.99f;
        p.data.r.score = 0;
        p.data.r.x = p.data.r.nestX();
        p.data.r.y = p.data.r.nestY();
        p.consumeSound();
        p.step(0.02f);
        assert(p.data.r.score == 1);
        assert(p.consumeSound() == SoundEvent::MusicNote2);

        // Priority: finish(true) with daily bonus -> ChimeConcert; finish(false) -> CrabShy
        p.setDate(20260601u, TimeSource::NetworkTrusted);
        p.start(p.daily(), 0);
        p.playSound(SoundEvent::TurntableTick);
        p.finish(true);
        assert(p.goalDaily && p.consumeSound() == SoundEvent::ChimeConcert);

        p.start(Coins, 0);
        p.finish(false);
        assert(p.consumeSound() == SoundEvent::CrabShy);
    }
}

static void testUltraEcoImuFullOffPolicy() {
    SleepWakeController ctrl;
    assert(!ctrl.needsImuInScreenOff()); // Awake -> false

    // UltraEco + AutoIdle / ManualKey -> NO flip or knock wake -> QMI8658C full power-down (CTRL7=0x00)!
    ctrl.setWakePolicy(WakePolicy::UltraEco);
    ctrl.enterScreenOff(ScreenOffReason::AutoIdle, 1000u);
    assert(!ctrl.needsImuInScreenOff());
    ctrl.enterScreenOff(ScreenOffReason::ManualKey, 2000u);
    assert(!ctrl.needsImuInScreenOff());

    // UltraEco + FaceDown -> STILL needs accel for flip-wake!
    ctrl.enterScreenOff(ScreenOffReason::FaceDown, 3000u);
    assert(ctrl.needsImuInScreenOff());

    // LowBattery / Shutdown -> NEVER needs IMU regardless of policy!
    ctrl.setWakePolicy(WakePolicy::Sensitive);
    ctrl.enterScreenOff(ScreenOffReason::LowBattery, 4000u);
    assert(!ctrl.needsImuInScreenOff());
    ctrl.enterScreenOff(ScreenOffReason::Shutdown, 5000u);
    assert(!ctrl.needsImuInScreenOff());

    // Balanced + AutoIdle -> double-knock armed -> needs accel!
    ctrl.setWakePolicy(WakePolicy::Balanced);
    ctrl.enterScreenOff(ScreenOffReason::AutoIdle, 6000u);
    assert(ctrl.needsImuInScreenOff());
}

static void testBubbleCatFishCohesionAndVersion() {
    assert(std::strcmp(FirmwareVersion, "V43.9.4") == 0);
    DeviceHealthSnapshot snap{};
    assert(std::strcmp(snap.firmwareVersion, "V43.9.4") == 0);

    // 1. Daytime Bubble-Cat triggers curious FishMood::Question on nearby swimming fish!
    {
        Scene s(88);
        s.applyClockMinutes(690); // 11:30 AM daytime
        assert(s.spawnBubbleCat(1));
        for (int i = 0; i < 45; ++i) s.step(1.f / 30.f); // 1.5s: cat enters center, just before 1.6s curiosity cd expires
        float cx = 0.f, cy = 0.f;
        s.bubbleCatPosition(cx, cy);
        // Move other fish out of curiosity range so fish[0] is the sole nearby candidate,
        // while keeping fish[1] busy right next to the cat to verify busy fish don't mask eligible neighbors!
        for (int i = 1; i < s.activeFishCount; ++i) {
            s.fish[i].x = (cx > 160.f) ? 20.f : 300.f;
            s.fish[i].y = 185.f;
        }
        if (s.activeFishCount > 1) {
            s.fish[1].activity = FishActivity::Swim;
            s.fish[1].x = cx + 18.f;
            s.fish[1].y = cy;
            s.fish[1].mood = FishMood::Heart;
            s.fish[1].moodUntil = s.time + 5.f;
        }
        // Place fish[0] swimming calmly within curiosity range of Bubble-Cat
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].quirk = FishQuirk::None;
        s.fish[0].mood = FishMood::None;
        s.fish[0].moodUntil = -1.f;
        s.fish[0].scareUntil = -1.f;
        s.fish[0].x = cx + 48.f;
        s.fish[0].y = cy;
        for (int i = 0; i < 6; ++i) s.step(1.f / 30.f); // Cross 1.6s -> fires curiosity!
        assert(s.fish[0].mood == FishMood::Question);
        // Verify 5.5s cooldown prevents spamming another nearby calm fish immediately:
        if (s.activeFishCount > 2) {
            s.fish[2].activity = FishActivity::Swim;
            s.fish[2].quirk = FishQuirk::None;
            s.fish[2].mood = FishMood::None;
            s.fish[2].moodUntil = -1.f;
            s.fish[2].scareUntil = -1.f;
            s.fish[2].x = cx + 35.f;
            s.fish[2].y = cy;
            for (int i = 0; i < 6; ++i) s.step(1.f / 30.f);
            assert(s.fish[2].mood != FishMood::Question);
        }
    }

    // 2. Popping Bubble-Cat startles nearby swimming fish with FishMood::Surprised + radial dart!
    {
        Scene s(88);
        s.applyClockMinutes(690);
        assert(s.spawnBubbleCat(1));
        for (int i = 0; i < 60; ++i) s.step(1.f / 30.f);
        float cx = 0.f, cy = 0.f;
        s.bubbleCatPosition(cx, cy);
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = cx + 40.f;
        s.fish[0].y = cy;
        s.fish[0].vx = 0.f;
        // 3 quick pokes -> prePop -> pop
        for (int k = 0; k < 3; ++k) assert(s.tapBubbleCat(cx, cy));
        for (int i = 0; i < 15; ++i) s.step(1.f / 30.f);
        assert(s.bubbleCatPopped());
        assert(s.fish[0].mood == FishMood::Surprised);
        assert(s.fish[0].scareUntil > s.time);
        assert(s.fish[0].vx > 10.f);
    }
}

static void testBitExactPackedSprites() {
    // Verify prop_sprites & v4_sprites inflate losslessly to exact original CRC32!
    const uint32_t *propSlab = prop_sprites::ensurePropSpritesSlab();
    assert(propSlab != nullptr);
    const uint32_t propCrc = ieeeCrc32(reinterpret_cast<const uint8_t *>(propSlab), prop_sprites::RawBytes);
    assert(propCrc == prop_sprites::ExpectedRawCrc32);
    assert(prop_sprites::cave.pixels.get() == propSlab);
    assert(prop_sprites::cave.pixels == prop_sprites::cave.pixels);

    const uint32_t *v4Slab = v4_sprites::ensureV4SpritesSlab();
    assert(v4Slab != nullptr);
    const uint32_t v4Crc = ieeeCrc32(reinterpret_cast<const uint8_t *>(v4Slab), v4_sprites::RawBytes);
    assert(v4Crc == v4_sprites::ExpectedRawCrc32);
    assert(v4_sprites::lanternfish.pixels.get() == v4Slab);
    assert((v4_sprites::eel_spotted.pixels[14 * 16 + 7] >> 16) == 0xFu);

    // Runtime direct-pointer PropSprite wrapping still works identically (used by PreLitPropCache / propCache).
    uint32_t customBuf[4] = {0x11111111u, 0x22222222u, 0x33333333u, 0x44444444u};
    prop_sprites::PropSprite custom{2, 2, customBuf};
    assert(static_cast<const uint32_t *>(custom.pixels) == customBuf);
    assert(custom.pixels[2] == 0x33333333u);
}

int main() {
    testParkSfx();
    testUltraEcoImuFullOffPolicy();
    testBubbleCatFishCohesionAndVersion();
    testBitExactPackedSprites();
    std::puts("PASS round 10 Park SFX, UltraEco IMU off, Bubble-Cat fish cohesion, version & planar sprites");
    return 0;
}
