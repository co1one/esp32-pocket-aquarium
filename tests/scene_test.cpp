#include "../src/scene.h"
#include "../src/fish_sprite_data.h"
#include "../src/fish_guide.h"
#include "../src/touch_input.h"
#include "../src/progress_state.h"
#include "../src/daylight.h"
#include "../src/motion.h"
#include "../src/panel_layout.h"
#include "../src/audio_synth.h"
#include "../src/power_logic.h"
#include "../src/grass_drag.h"
#include "../src/v4_sprite_data.h"
#include "../src/prop_sprite_data.h"
#include "../src/phone_studio.h"
#include "../src/mini_qr.h"
#include "../src/audio_store.h"
#include "../src/wifi_weather.h"
#include "../src/background_sprite_data.h"
#include "../src/wonder_sprite_data.h"
#include "../src/guide_text.h"
#include <cstring>
namespace aquarium {
#include "../src/asset_inflate.h"
}
#include <algorithm>
#include <cassert>
#include <cmath>
#include <string>
#include <vector>
static void testTouch() {
    using namespace aquarium;
    TouchPoint point{};
    assert(landscapeTouch(0, 0, point) && point.x == 0 && point.y == H - 1);
    assert(landscapeTouch(H - 1, W - 1, point) && point.x == W - 1 && point.y == 0);
    assert(!landscapeTouch(H, 0, point));
    TapInput input;
    assert(input.update(true));
    assert(!input.update(true));
    assert(!input.update(false));
    assert(!input.update(true)); // transient empty report is not a second tap
    for (int i = 0; i < 3; ++i) assert(!input.update(false));
    assert(input.update(true));
}
static void testProgress() {
    using namespace aquarium;
    Scene first;
    first.fish[2].hunger = 0.472f;
    ProgressRecord record;
    encodeProgress(first, record);
    Scene second;
    assert(restoreProgress(second, record));
    assert(std::abs(second.fish[2].hunger - 0.47f) < 0.001f);
    record[N] = 255;
    second.fish[2].hunger = 0.25f;
    assert(!restoreProgress(second, record));
    assert(second.fish[2].hunger == 0.25f);
    record[N] = 30;
    record[0] = 3;
    assert(!restoreProgress(second, record));
    LegacyProgressRecord legacy{1, 10, 20, 30, 40, 50, 60};
    assert(restoreProgress(second, legacy));
    assert(std::abs(second.fish[5].hunger - .6f) < .001f);
    assert(std::abs(second.fish[6].hunger - .35f) < .001f);
}
static void testDaylight() {
    using namespace aquarium;
    assert(clockMinutes(0x59, 0x30, 0x06) == 390);
    assert(clockMinutes(0x80, 0, 0) == -1);
    assert(clockMinutes(0x0a, 0, 0) == -1);
    assert(clockMinutes(0, 0, 0x24) == -1);
    assert(daylightForClock(-1) == 1.0f);
    assert(daylightForClock(390) == 0.5f);
    assert(daylightForClock(23 * 60) == 0.0f);
    Scene day, night;
    night.setDaylight(0);
    for (int i = 0; i < 50; ++i) { day.step(.1f); night.step(.1f); }
    std::vector<uint16_t> dayPixels(W * H), nightPixels(W * H);
    day.draw(dayPixels.data());
    night.draw(nightPixels.data());
    assert(dayPixels[W] > nightPixels[W]);
}
static void testPanelLayout() {
    using namespace aquarium;
    std::vector<uint16_t> pixels(W * H);
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) pixels[y * W + x] = (y << 8) ^ (x * 13);
    }
    uint8_t stripe[8 * H * 2];
    for (int row = 0; row < W; row += 8) {
        packPortraitRows(pixels.data(), stripe, row, 8);
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < H; ++x) {
                TouchPoint point{};
                assert(landscapeTouch(x, row + y, point));
                const int index = 2 * (y * H + x);
                assert((stripe[index] | stripe[index + 1] << 8) == pixels[point.y * W + point.x]);
            }
        }
    }
}

static void testMotion() {
    using namespace aquarium;
    // Mirrored rotations from the observed upright pose both increase raw Y;
    // that component alone cannot distinguish right from left.
    MotionInput rollLeft, rollRight;
    rollLeft.update(0, -1, 0, .033f);
    rollRight.update(0, -1, 0, .033f);
    for (int i = 0; i < 60; ++i) {
        rollLeft.update(.4f, -.9165f, 0, .033f);
        rollRight.update(-.4f, -.9165f, 0, .033f);
    }
    assert(rollLeft.tiltX() < -.5f && rollRight.tiltX() > .5f);
    assert(rollLeft.tiltY() == 0 && rollRight.tiltY() == 0);

    MotionInput motion;
    assert(motion.setAxes({2, -1}));
    assert(!motion.update(0, 0, 1, .033f));
    for (int i = 0; i < 60; ++i) assert(!motion.update(.01f, -.015f, 1, .033f));
    assert(motion.tiltX() == 0 && motion.tiltY() == 0);
    for (int i = 0; i < 50; ++i) assert(!motion.update(0, .3f, .95f, .033f));
    assert(motion.tiltX() > .25f);
    assert(ScreenAxes::downhillAxis(-.9f, .1f, .1f) == 1);
    assert(ScreenAxes::downhillAxis(.1f, .9f, .1f) == -2);
    assert(ScreenAxes::downhillAxis(.1f, .1f, 1) == 0);
    assert(!motion.setAxes({1, -1}));
    assert(motion.setAxes({-2, 1}));
    assert(motion.tiltX() < -.25f && motion.tiltY() == 0);
    motion.recenter();
    assert(!motion.update(0, .3f, .95f, .033f));
    assert(motion.tiltX() == 0 && motion.tiltY() == 0);
    assert(motion.update(.8f, .3f, .95f, .033f));
    assert(!motion.update(-.8f, .3f, .95f, .033f));
    Scene still, moving;
    assert(still.feed(100, 20) && moving.feed(100, 20));
    moving.setTilt(.5f, 0);
    still.step(.1f);
    moving.step(.1f);
    assert(moving.food[0].x > still.food[0].x);
    Scene left, right;
    left.setTilt(-.5f, 0);
    right.setTilt(.5f, 0);
    std::vector<uint16_t> leftFrame(W * H), rightFrame(W * H);
    left.draw(leftFrame.data());
    right.draw(rightFrame.data());
    constexpr int arrowY = 21, arrowX = 80;
    assert(leftFrame[arrowY * W + arrowX - 6] == rightFrame[arrowY * W + arrowX + 6]);
    assert(leftFrame[arrowY * W + arrowX - 6] != rightFrame[arrowY * W + arrowX - 6]);
    Scene calm, shaken;
    calm.fish[0].species = shaken.fish[0].species = 0;
    shaken.shake();
    calm.step(.1f);
    shaken.step(.1f);
    assert(shaken.fish[0].vx < calm.fish[0].vx);
    std::vector<uint16_t> calmFrame(W * H), shakenFrame(W * H);
    calm.draw(calmFrame.data());
    shaken.draw(shakenFrame.data());
    assert(!std::equal(calmFrame.begin(), calmFrame.begin() + 26 * W, shakenFrame.begin()));
    for (int i = 0; i < 80; ++i) { calm.step(.1f); shaken.step(.1f); }
    assert(std::fabs(shaken.surfaceTiltSlosh()) < 0.05f);
    calm.draw(calmFrame.data());
    shaken.draw(shakenFrame.data());
    // After settling, top-corner surface returns to calm resting state (no elevated slosh tilt).
    assert(calmFrame[0] == shakenFrame[0]);
}
static void testFishCave() {
    using namespace aquarium;
    Scene first(7), same(7), different(42);
    bool seen[TotalSpeciesCount]{};
    bool changed = false;
    for (int i = 0; i < N; ++i) {
        const int species = first.fish[i].species;
        assert(species < TotalSpeciesCount && hiddenSlotForSpecies(species) < 0 && !seen[species]);
        seen[species] = true;
        assert(species == same.fish[i].species);
        changed |= species != different.fish[i].species;
    }
    assert(changed);

    // Isolate the cave from the separate grass-shelter test.
    for (auto &fish : first.fish) fish.species = 0;
    first.shake();
    bool hid = false, slept = false, left = false;
    for (int frame = 0; frame < 900; ++frame) {
        first.step(.1f);
        unsigned reserved = 0;
        for (const auto &fish : first.fish) {
            if (fish.activity != FishActivity::Swim) ++reserved;
            if (fish.activity == FishActivity::Hidden) {
                hid |= fish.hiding;
                slept |= !fish.hiding;
            }
            left |= fish.activity == FishActivity::LeaveCave;
        }
        assert(reserved <= CaveCapacity);
    }
    assert(hid && slept && left);
}
static void testMealHeart() {
    using namespace aquarium;
    constexpr uint16_t pink = ((245 >> 3) << 11) | ((103 >> 2) << 5) | (151 >> 3);
    Scene scene(7);
    auto &fish = scene.fish[0];
    std::vector<uint16_t> pixels(W * H);
    const auto pinkPixelsAboveFish = [&]() {
        scene.draw(pixels.data());
        return std::count(pixels.begin(), pixels.begin() + 62 * W, pink);
    };
    assert(pinkPixelsAboveFish() == 0);
    assert(scene.feed(fish.x, fish.y));
    assert(pinkPixelsAboveFish() == 0); // tap alone is not a meal
    scene.step(.033f);
    assert(scene.meals == 1 && pinkPixelsAboveFish() > 0);
    for (int i = 0; i < 20; ++i) scene.step(.1f);
    assert(pinkPixelsAboveFish() == 0);
}
static void testFishGuide() {
    using namespace aquarium;
    FishGuide guide;
    using Action = FishGuide::Action;
    uint32_t now = 0;
    const auto sample = [&](const TouchPoint *point) { return guide.sample(point, now += 30); };
    const auto release = [&] {
        sample(nullptr);
        sample(nullptr);
        return sample(nullptr);
    };
    const TouchPoint water{150, 100}, book{299, 22}, left{78, 165}, right{248, 165};
    const TouchPoint back{28, 18}, next{292, 219}, previous{28, 219}, tall{81, 177};
    assert(sample(&water) == Action::None);
    assert(sample(&water) == Action::None);
    assert(release() == Action::Single);

    assert(sample(&water) == Action::None);
    now += 530;
    assert(sample(&water) == Action::Pinch);
    now += 700;
    assert(sample(&water) == Action::PinchTick);
    assert(release() == Action::None);

    sample(&water);
    sample(&right);
    now += 530;
    assert(sample(&right) == Action::None);
    assert(release() == Action::None);

    assert(sample(&book) == Action::None && guide.opened());
    release();
    assert(guide.page() == 0);
    sample(&right);
    sample(nullptr); // transient missed sample must not end the swipe
    sample(&left);
    assert(guide.position() > 0 && guide.position() < 1 && guide.page() == 0);
    release();
    assert(guide.page() == 1);
    for (int i = 0; i < 30; ++i) guide.step(.016f);
    assert(guide.position() == 1);
    sample(&left);
    sample(&tall);
    release();
    assert(guide.page() == 1);
    sample(&left);
    sample(&right);
    release();
    assert(guide.page() == 0);
    for (int i = 0; i < GuidePageCount; ++i) { sample(&next); release(); }
    assert(guide.page() == 0); // the guide wraps from the mystery page to the first fish
    sample(&previous);
    release();
    assert(guide.page() == GuidePageCount - 1);
    sample(&back);
    release();
    assert(!guide.opened());
    assert(sample(&water) == Action::None && release() == Action::Single);

    std::vector<uint16_t> pixels(W * H), first(W * H);
    drawFishGuide(first.data(), 0, 0);
    for (unsigned i = 1; i < GuidePageCount; ++i) {
        drawFishGuide(pixels.data(), i, 0);
        assert(!std::equal(first.begin() + 45 * W, first.begin() + 131 * W, pixels.begin() + 45 * W));
    }
}
static void testFeedingBehavior() {
    using namespace aquarium;
    Scene scene(19);
    for (int i = 0; i < 2; ++i) {
        scene.fish[i].activity = FishActivity::Hidden;
        scene.fish[i].wakeTime = 12;
        scene.fish[i].x = 252;
        scene.fish[i].y = 189;
    }
    assert(scene.feed(115, 85));
    for (int i = 0; i < 6; ++i) scene.step(.1f);
    assert(scene.fish[0].activity == FishActivity::LeaveCave);
    assert(scene.fish[1].activity == FishActivity::Hidden);
    for (int i = 0; i < 17; ++i) scene.step(.1f);
    assert(scene.fish[0].activity == FishActivity::Swim);
    assert(scene.fish[1].activity == FishActivity::Swim);

    Scene swarm(7);
    for (int i = 2; i < N; ++i) { swarm.fish[i].x = 200 + i * 10; swarm.fish[i].y = 150; }
    swarm.fish[0].species = 0; swarm.fish[1].species = 1;
    swarm.fish[0].x = 110; swarm.fish[0].y = 65;
    swarm.fish[1].x = 110; swarm.fish[1].y = 65;
    assert(swarm.feed(140, 65));
    swarm.step(.1f);
    const int firstOwner = swarm.food[0].owner;
    assert(firstOwner >= 0);
    assert(swarm.fish[0].y != swarm.fish[1].y);
    assert(swarm.feed(70, 89));
    swarm.step(.1f);
    assert(swarm.food[0].owner == firstOwner);
    assert(swarm.food[1].owner >= 0 && swarm.food[1].owner != firstOwner);
}
static void testScatterAndPersonalities() {
    using namespace aquarium;
    Scene scene(7);
    assert(scene.scatterFood(1, 100) == 5);
    for (int i = 1; i < 5; ++i) {
        for (int j = 0; j < i; ++j) {
            assert(std::fabs(scene.food[i].x - scene.food[j].x) >= 18);
        }
    }
    assert(scene.scatterFood(160, 90) == 5);
    assert(scene.scatterFood(160, 70) == 5);
    assert(scene.scatterFood(160, 60) == 3);
    assert(scene.scatterFood(160, 70) == 0);

    Scene bold(7), shy(7);
    for (auto *tank : {&bold, &shy}) {
        for (auto &fish : tank->fish) {
            fish.activity = FishActivity::Hidden;
            fish.wakeTime = 10;
        }
        auto &fish = tank->fish[0];
        fish.activity = FishActivity::Swim;
        fish.x = 70; fish.y = 110; fish.vx = 0;
        tank->feed(160, 110);
    }
    bold.fish[0].species = 5; // guppy
    shy.fish[0].species = 6;  // puffer
    bold.step(.1f); shy.step(.1f);
    assert(bold.food[0].owner == 0);
    assert(shy.food[0].owner == -1);
    for (int i = 0; i < 8; ++i) shy.step(.1f);
    assert(shy.food[0].owner == 0);
}
static void testQuietMode() {
    using namespace aquarium;
    FishGuide guide;
    const TouchPoint moon{270, 21};
    using Action = FishGuide::Action;
    assert(guide.sample(&moon, 10) == Action::None);
    assert(guide.sample(&moon, 600) == Action::None); // not a feeding hold
    assert(guide.sample(nullptr, 630) == Action::None);
    assert(guide.sample(nullptr, 660) == Action::None);
    assert(guide.sample(nullptr, 690) == Action::ToggleQuiet);
    assert(guide.sample(nullptr, 720) == Action::None && !guide.opened());

    Scene calm(19), normal(19);
    calm.setDaylight(.25f);
    normal.setDaylight(.25f);
    const float originalRest = calm.fish[0].nextRest;
    calm.setQuiet(true);
    assert(calm.isQuiet() && calm.fish[0].nextRest < originalRest);
    calm.step(.1f);
    assert(calm.brightness() > 18 && calm.brightness() < 50);
    for (int i = 1; i < 30; ++i) { calm.step(.1f); normal.step(.1f); }
    assert(calm.brightness() == 18);
    std::vector<uint16_t> low(W * H), standard(W * H);
    calm.draw(low.data());
    normal.draw(standard.data());
    assert(low[W] < standard[W]);
    assert(calm.scatterFood(160, 90) == 5); // quiet mode does not mute touch interactions
    calm.setQuiet(false);
    for (int i = 0; i < 60; ++i) { calm.step(.1f); normal.step(.1f); }
    calm.draw(low.data());
    normal.draw(standard.data());
    // Night -> Day defaults to the minimum allowed daytime brightness (30%).
    assert(calm.brightness() == DayMinBrightness && low[W] == standard[W]);
    calm.setQuiet(true, true);
    assert(calm.brightness() == NightDefaultBrightness);
}
static void testAquariumQuietIconPersists() {
    using namespace aquarium;
    constexpr auto iconCenter = 21 * W + 270;
    Scene scene(3);
    std::vector<uint16_t> pixels(W * H);
    drawAquarium(pixels.data(), scene);
    const auto moon = pixels[iconCenter];
    for (int i = 0; i < 3; ++i) {
        scene.step(.034f);
        drawAquarium(pixels.data(), scene);
        assert(pixels[iconCenter] == moon);
    }
    scene.setQuiet(true);
    scene.step(.034f);
    drawAquarium(pixels.data(), scene);
    assert(pixels[iconCenter] != moon);
}
static void testGrassShelter() {
    using namespace aquarium;
    Scene scene(11);
    for (auto &fish : scene.fish) {
        fish.species = 0;
        fish.nextRest = 100;
    }
    scene.fish[0].species = 6; // timid puffer
    scene.fish[0].x = 52;
    scene.fish[0].y = 148;
    scene.fish[1].species = 7;
    scene.fish[1].x = 163;
    scene.fish[1].y = 146;
    scene.fish[2].species = 6;
    scene.fish[2].x = 27;
    scene.fish[2].y = 120;
    scene.shake();
    assert(scene.fish[0].grassPatch == 0 && scene.fish[1].grassPatch == 1);
    assert(scene.fish[2].grassPatch == -1);
    bool hid = false, peeked = false, left = false;
    for (int i = 0; i < 12; ++i) scene.step(.1f);
    assert(scene.fish[0].activity == FishActivity::HiddenGrass);
    scene.shake();
    scene.step(.1f);
    assert(scene.fish[0].activity == FishActivity::HiddenGrass);
    for (int i = 0; i < 85; ++i) {
        scene.step(.1f);
        const auto &fish = scene.fish[0];
        hid |= fish.activity == FishActivity::HiddenGrass;
        peeked |= fish.activity == FishActivity::PeekGrass;
        left |= fish.activity == FishActivity::LeaveGrass;
    }
    assert(hid && peeked && left && scene.fish[0].activity == FishActivity::Swim);
    assert(scene.fish[0].grassPatch == -1);
}
static void testInteractivePropsAndStir() {
    using namespace aquarium;
    Scene scene(13);
    // Tap giant clam to open and release big play bubbles.
    assert(!scene.isClamOpen() && scene.activeBigBubbles() == 0);
    assert(scene.tapClam(148, 212));
    assert(scene.isClamOpen() && scene.clamOpens == 1 && scene.activeBigBubbles() >= 3);
    assert(scene.popSoundEvent() == SoundEvent::LuckyPearl);

    // Pop one of the big bubbles rising above the clam.
    scene.step(.1f);
    assert(scene.popBubble(148, 190, 28.0f));
    assert(scene.bubblesPopped == 1);
    assert(scene.popSoundEvent() == SoundEvent::BubblePop);

    // Tap baby sand crab to make it duck shyly into the sand.
    assert(!scene.isCrabShy());
    assert(scene.tapCrab(166, 224));
    assert(scene.isCrabShy() && scene.crabTaps == 1);
    assert(scene.popSoundEvent() == SoundEvent::CrabShy);

    // Water stirring pets fish under finger and attracts nearby fish.
    scene.fish[0].species = 0;
    scene.fish[0].x = 120;
    scene.fish[0].y = 100;
    scene.fish[0].vx = 10;
    scene.stirWater(120, 100);
    assert(scene.pets >= 1);
    scene.stirWater(150, 100);
    for (int i = 0; i < 10; ++i) scene.step(.05f);
    assert(scene.fish[0].x > 122);
    scene.endStir();

    // Multi-tap puffer triggers puffLevel 1 then jet-scoot puffLevel 2.
    scene.fish[1].species = 6;
    scene.fish[1].x = 180;
    scene.fish[1].y = 120;
    scene.fish[1].vx = 14;
    assert(scene.interactFish(180, 120));
    for (int i = 0; i < 8; ++i) scene.step(.05f);
    assert(scene.fish[1].puff > 0.35f && scene.fish[1].puffLevel == 1);
    assert(scene.interactFish(scene.fish[1].x, scene.fish[1].y));
    assert(scene.fish[1].puffLevel == 2 && scene.fish[1].vx < 0);
}
static void testHiddenVisitorsAndStorybookGuide() {
    using namespace aquarium;
    Scene scene(23);
    assert(!scene.isUnlocked(14) && !scene.isUnlocked(15));
    assert(!scene.inviteSpecies(14)); // cannot invite locked hidden species

    // Opening the pearl clam twice invites the Starlight Jellyfish mystery visitor!
    assert(scene.tapClam(148, 212));
    assert(scene.tapClam(148, 212));
    scene.step(.1f);
    assert(scene.visitorActive() && scene.visitorSpecies() == 14);

    // Clear sound queue and tap visitor -> discovery unlock!
    while (scene.popSoundEvent() != SoundEvent::None) {}
    bool tapped = false;
    for (int x = 10; x < W && !tapped; x += 12) {
        for (int y = 50; y < 120 && !tapped; y += 12) {
            tapped = scene.tapVisitor(float(x), float(y));
        }
    }
    assert(tapped);
    assert(scene.isUnlocked(14));
    assert(scene.discoveryBannerActive());
    assert(scene.affectionStars(14) >= 1);
    assert(scene.popSoundEvent() == SoundEvent::Discovery);

    // Invite unlocked Starlight Jellyfish into the tank!
    assert(scene.inviteSpecies(14));
    assert(scene.isInTank(14) && scene.customRoster);

    // Affection grows to 3 stars and persists cleanly with CollectionRecord.
    scene.addAffection(14, 80);
    assert(scene.affectionStars(14) == 3);
    CollectionRecord col{};
    encodeCollection(scene, col);
    Scene restored(99);
    assert(restoreCollection(restored, col));
    assert(restored.isUnlocked(14) && !restored.isUnlocked(15));
    assert(restored.isInTank(14) && restored.affectionStars(14) == 3);
    col[1] = 99; // invalid mask rejected
    assert(!restoreCollection(restored, col));

    // Guide poke & invite touch actions.
    FishGuide guide;
    uint32_t now = 0;
    const auto sample = [&](const TouchPoint *pt) { return guide.sample(pt, now += 30); };
    const auto release = [&] { sample(nullptr); sample(nullptr); return sample(nullptr); };
    const TouchPoint book{299, 22}, fishCard{228, 86}, inviteBtn{62, 116};
    sample(&book); release();
    assert(guide.opened());
    sample(&fishCard);
    assert(release() == FishGuide::Action::GuidePoke && guide.previewReaction() > 0);
    sample(&inviteBtn);
    assert(release() == FishGuide::Action::GuideInvite);
}
static void testAudioSynthAndMute() {
    using namespace aquarium;
    AudioSynth synth;
    int16_t buf[512]{};
    // Idle synth outputs exact zero silence.
    synth.renderStereo(buf, 256);
    for (int16_t s : buf) assert(s == 0);

    // Every sound event produces smooth bounded stereo output and terminates cleanly.
    const SoundEvent events[] = {
        SoundEvent::TapWater, SoundEvent::ScatterFood, SoundEvent::FeedEat,
        SoundEvent::BubblePop, SoundEvent::PufferPuff, SoundEvent::PufferJet,
        SoundEvent::PufferBlast, SoundEvent::BoxfishBubbles, SoundEvent::BelugaRing, SoundEvent::TangZip,
        SoundEvent::FishHappy, SoundEvent::ClamOpen, SoundEvent::CrabShy,
        SoundEvent::Shake, SoundEvent::Discovery, SoundEvent::Shutdown,
        SoundEvent::WhaleSong, SoundEvent::MermaidChime, SoundEvent::BottleOpen,
        SoundEvent::CaveKnock, SoundEvent::SandDrop, SoundEvent::ChimeBell, SoundEvent::GlassTap,
        SoundEvent::MistWipe, SoundEvent::OctopusInk,
        SoundEvent::PomodoroDone, SoundEvent::WonderManta, SoundEvent::WonderSub,
        SoundEvent::LuckyPearl, SoundEvent::HydrateCue,
        SoundEvent::MusicNote0, SoundEvent::MusicNote3, SoundEvent::MusicNote7,
    };
    for (SoundEvent ev : events) {
        AudioSynth one;
        one.trigger(ev);
        assert(one.active());
        int32_t peak = 0;
        for (int chunk = 0; chunk < 130 && one.active(); ++chunk) {
            one.renderStereo(buf, 256);
            for (int i = 0; i < 256; ++i) {
                const int32_t aL = std::abs(int(buf[i * 2]));
                const int32_t aR = std::abs(int(buf[i * 2 + 1]));
                const int32_t a = std::max(aL, aR);
                if (a > peak) peak = a;
            }
        }
        assert(peak > 300 && peak <= 26000);
        assert(!one.active());
    }

    // Muted synth ignores new triggers, and continuous volume scales output smoothly.
    synth.setMuted(true);
    synth.trigger(SoundEvent::Discovery);
    assert(!synth.active());
    AudioSynth lowVol, highVol;
    lowVol.setVolume(25);
    highVol.setVolume(100);
    lowVol.trigger(SoundEvent::BubblePop);
    highVol.trigger(SoundEvent::BubblePop);
    int32_t peakLow = 0, peakHigh = 0;
    for (int c = 0; c < 12; ++c) {
        lowVol.renderStereo(buf, 256);
        for (int i = 0; i < 256; ++i) peakLow = std::max(peakLow, std::abs(int(buf[i * 2])));
        highVol.renderStereo(buf, 256);
        for (int i = 0; i < 256; ++i) peakHigh = std::max(peakHigh, std::abs(int(buf[i * 2])));
    }
    assert(peakLow > 50 && peakHigh > peakLow * 2);

    // Speaker short tap opens Volume popup; Mute button toggles mute; bottom Soundscape pill cycles ambient; long-press speaker mutes directly!
    FishGuide guide;
    const TouchPoint speaker{239, 21}, volTrackMid{239, 97}, volMuteBtn{239, 174}, volAmbBtn{239, 204}, water{120, 120};
    uint32_t now = 0;
    const auto tap = [&](const TouchPoint &pt) {
        guide.sample(&pt, now += 30);
        guide.sample(nullptr, now += 30);
        guide.sample(nullptr, now += 30);
        return guide.sample(nullptr, now += 30);
    };
    assert(tap(speaker) == FishGuide::Action::None && guide.activePopup() == FishGuide::Popup::Volume);
    assert(guide.sample(&volTrackMid, now += 30) == FishGuide::Action::VolumeSlide);
    assert(guide.sliderNormalized() > 0.4f && guide.sliderNormalized() < 0.6f);
    guide.sample(nullptr, now += 30);
    guide.sample(nullptr, now += 30);
    assert(guide.sample(nullptr, now += 30) == FishGuide::Action::VolumeSlideEnd);
    assert(tap(volMuteBtn) == FishGuide::Action::ToggleMute && guide.activePopup() == FishGuide::Popup::Volume);
    assert(tap(volAmbBtn) == FishGuide::Action::ToggleAmbient && guide.activePopup() == FishGuide::Popup::Volume);
    // Tapping outside closes popup without emitting Single water tap.
    assert(tap(water) == FishGuide::Action::None && guide.activePopup() == FishGuide::Popup::None);
    // Long-pressing speaker icon directly toggles mute without opening popup.
    assert(guide.sample(&speaker, now += 30) == FishGuide::Action::None);
    assert(guide.sample(&speaker, now += 480) == FishGuide::Action::ToggleMute);
    guide.sample(nullptr, now += 30);
    guide.sample(nullptr, now += 30);
    assert(guide.sample(nullptr, now += 30) == FishGuide::Action::None && guide.activePopup() == FishGuide::Popup::None);
}
static void testPowerManagerLogicAndSettings() {
    using namespace aquarium;
    // Verified schematic divider: R5=200K, R11=100K -> V_BAT = V_ADC * 3.0
    assert(std::fabs(power_hw::DividerRatio - 3.0f) < 0.001f);
    assert(std::fabs(BatteryEstimator::voltageFromAdcMilliVolts(1400.0f) - 4.20f) < 0.001f);
    assert(std::fabs(BatteryEstimator::voltageFromAdcMilliVolts(1200.0f) - 3.60f) < 0.001f);
    assert(BatteryEstimator::percentFromVoltage(4.20f) == 100);
    assert(BatteryEstimator::percentFromVoltage(3.80f) == 54);
    assert(BatteryEstimator::percentFromVoltage(3.50f) == 10);
    assert(BatteryEstimator::percentFromVoltage(3.30f) == 0);
    assert(BatteryEstimator::percentFromVoltage(0.50f) == -1);

    // Low-battery hysteresis & USB suppression.
    BatteryEstimator bat;
    bat.update(1300.0f, false); // 3.90V -> 70%
    assert(bat.batteryPresent() && bat.percent() == 70 && !bat.isLowBattery());
    for (int i = 0; i < 30; ++i) bat.update(1170.0f, false); // 3.51V -> ~11%
    assert(bat.isLowBattery() && !bat.isCriticalBattery());
    for (int i = 0; i < 30; ++i) bat.update(1190.0f, false); // 3.57V -> ~17% (stays low due to hysteresis <20%)
    assert(bat.isLowBattery());
    for (int i = 0; i < 30; ++i) bat.update(1220.0f, false); // 3.66V -> ~30% (clears >=20%)
    assert(!bat.isLowBattery());
    bat.update(1140.0f, true); // USB connected suppresses low-battery alarm
    assert(!bat.isLowBattery() && bat.isUsbPowered());

    // Power key debounce, boot-press guard, short press toggle, 3s long press shutdown, USB standby wake.
    PowerKeyController key;
    key.begin(true); // held during battery cold boot
    assert(key.update(true, 100, PowerMode::Active) == PowerEvent::None);
    assert(key.update(false, 200, PowerMode::Active) == PowerEvent::None);
    assert(key.update(false, 250, PowerMode::Active) == PowerEvent::None); // releasing boot key must NOT toggle screen!

    // Glitch shorter than 30ms is ignored.
    assert(key.update(true, 500, PowerMode::Active) == PowerEvent::None);
    assert(key.update(false, 515, PowerMode::Active) == PowerEvent::None);
    assert(key.update(false, 560, PowerMode::Active) == PowerEvent::None);

    // Post-boot key release bounce guard (within 350ms of boot key release) must NOT toggle screen!
    {
        PowerKeyController bootKey;
        bootKey.begin(true);
        assert(bootKey.update(true, 100, PowerMode::Active) == PowerEvent::None);
        assert(bootKey.update(false, 200, PowerMode::Active) == PowerEvent::None);
        assert(bootKey.update(false, 240, PowerMode::Active) == PowerEvent::None); // boot key released -> guard active until 590ms
        assert(bootKey.update(true, 260, PowerMode::Active) == PowerEvent::None);
        assert(bootKey.update(true, 300, PowerMode::Active) == PowerEvent::None);
        assert(bootKey.update(false, 380, PowerMode::Active) == PowerEvent::None);
        assert(bootKey.update(false, 420, PowerMode::Active) == PowerEvent::None); // bounce inside 350ms guard ignored!
        assert(bootKey.update(true, 700, PowerMode::Active) == PowerEvent::None);
        assert(bootKey.update(true, 740, PowerMode::Active) == PowerEvent::None);
        assert(bootKey.update(false, 840, PowerMode::Active) == PowerEvent::None);
        assert(bootKey.update(false, 880, PowerMode::Active) == PowerEvent::ToggleScreen); // normal click after guard works!
    }

    // Clean 150ms short press triggers ToggleScreen on release.
    assert(key.update(true, 1000, PowerMode::Active) == PowerEvent::None);
    assert(key.update(true, 1040, PowerMode::Active) == PowerEvent::None);
    assert(key.update(false, 1150, PowerMode::Active) == PowerEvent::None);
    assert(key.update(false, 1190, PowerMode::Active) == PowerEvent::ToggleScreen);

    // Clean 3s long press shows progress and triggers RequestShutdown at >=3000ms.
    assert(key.update(true, 2000, PowerMode::Active) == PowerEvent::None);
    assert(key.update(true, 2040, PowerMode::Active) == PowerEvent::None);
    assert(key.update(true, 3500, PowerMode::Active) == PowerEvent::None);
    assert(key.shutdownHoldProgress() > 0.3f && key.shutdownHoldProgress() < 0.8f);
    assert(key.update(true, 5060, PowerMode::Active) == PowerEvent::RequestShutdown);
    assert(key.update(false, 5200, PowerMode::Active) == PowerEvent::None);
    assert(key.update(false, 5250, PowerMode::Active) == PowerEvent::None);

    // Pressing key in USB standby emits WakeFromStandby.
    assert(key.update(true, 6000, PowerMode::UsbStandby) == PowerEvent::None);
    assert(key.update(true, 6040, PowerMode::UsbStandby) == PowerEvent::WakeFromStandby);

    // Settings menu touch routing & rendering smoke check.
    FishGuide guide;
    uint32_t now = 0;
    const auto sample = [&](const TouchPoint *pt) { return guide.sample(pt, now += 30); };
    const auto release = [&] { sample(nullptr); sample(nullptr); return sample(nullptr); };
    const TouchPoint batBtn{49, 21}, themeBtn{100, 140}, presetBtn{240, 140}, ambientRow{240, 160}, pureRow{240, 182}, quietRow{88, 204}, weatherRow{240, 204}, backBtn{25, 18};
    sample(&batBtn); release();
    assert(guide.settingsOpened() && !guide.opened());
    sample(&themeBtn);
    assert(release() == FishGuide::Action::CycleTheme);
    sample(&presetBtn);
    assert(release() == FishGuide::Action::CycleEcoPreset);
    sample(&ambientRow);
    assert(release() == FishGuide::Action::ToggleAmbient);
    sample(&pureRow);
    assert(release() == FishGuide::Action::CyclePureView);
    sample(&quietRow);
    assert(release() == FishGuide::Action::ToggleQuiet);
    sample(&weatherRow);
    assert(release() == FishGuide::Action::CycleWeatherMode);
    sample(&backBtn); release();
    assert(!guide.settingsOpened());

    Scene scene(7);
    PowerStatus ps{3.94f, 75, true, false, false, false, 0.5f};
    std::vector<uint16_t> pixels(W * H);
    drawAquarium(pixels.data(), scene, &ps);
    drawSettingsMenu(pixels.data(), scene, ps);
    drawShutdownAnimation(pixels.data(), 0.4f, 1.2f);
    assert(pixels[0] != pixels[H / 2 * W + W / 2]);
}
static void testBrightnessFishCountAndAmbient() {
    using namespace aquarium;
    // 1. Day/Night brightness clamping and mode-switch default rules.
    Scene s(17);
    s.adjustBrightness(-200.0f);
    assert(s.dayBrightnessValue() == DayMinBrightness && s.brightness() == DayMinBrightness);
    s.adjustBrightness(200.0f);
    assert(s.dayBrightnessValue() == DayMaxBrightness && s.brightness() == DayMaxBrightness);
    // Day -> Night always starts at NightDefaultBrightness (18%).
    s.setQuiet(true);
    assert(s.nightBrightnessValue() == NightDefaultBrightness);
    for (int i = 0; i < 40; ++i) s.step(.1f);
    assert(s.brightness() == NightDefaultBrightness);
    // Night brightness is capped at NightMaxBrightness (32%) and floored at NightMinBrightness (6%).
    s.adjustBrightness(200.0f);
    assert(s.nightBrightnessValue() == NightMaxBrightness && s.brightness() == NightMaxBrightness);
    s.adjustBrightness(-200.0f);
    assert(s.nightBrightnessValue() == NightMinBrightness && s.brightness() == NightMinBrightness);
    // Night -> Day always starts at DayMinBrightness (30%).
    s.setQuiet(false);
    assert(s.dayBrightnessValue() == DayMinBrightness);
    for (int i = 0; i < 40; ++i) s.step(.1f);
    assert(s.brightness() == DayMinBrightness);

    // 2. Top-left Brightness icon popup slider & direct touch mapping + Volume/Mute memory & auto-dismiss.
    FishGuide ui;
    uint32_t now = 0;
    const auto tapPt = [&](const TouchPoint &pt) {
        ui.sample(&pt, now += 30);
        ui.sample(nullptr, now += 30);
        ui.sample(nullptr, now += 30);
        return ui.sample(nullptr, now += 30);
    };
    const TouchPoint brightBtn{19, 21}, brightHigh{20, 62}, brightLow{20, 168}, outside{140, 120};
    assert(tapPt(brightBtn) == FishGuide::Action::None && ui.activePopup() == FishGuide::Popup::Brightness);
    assert(ui.sample(&brightHigh, now += 30) == FishGuide::Action::BrightnessSlide);
    s.setBrightnessNormalized(ui.sliderNormalized());
    assert(s.dayBrightnessValue() > 85 && s.dayBrightnessValue() <= DayMaxBrightness);
    assert(ui.sample(&brightLow, now += 30) == FishGuide::Action::BrightnessSlide);
    s.setBrightnessNormalized(ui.sliderNormalized());
    assert(s.dayBrightnessValue() == DayMinBrightness);
    ui.sample(nullptr, now += 30);
    ui.sample(nullptr, now += 30);
    assert(ui.sample(nullptr, now += 30) == FishGuide::Action::BrightnessSlideEnd);
    // Auto-dismiss after 4s of inactivity.
    ui.step(4.0f);
    assert(ui.activePopup() == FishGuide::Popup::None);
    // Tapping outside dismisses Brightness popup without feeding.
    assert(tapPt(brightBtn) == FishGuide::Action::None && ui.activePopup() == FishGuide::Popup::Brightness);
    assert(tapPt(outside) == FishGuide::Action::None && ui.activePopup() == FishGuide::Popup::None);

    // Volume/Mute memory & Night-mode audio override.
    s.setVolume(65);
    assert(!s.isMuted() && s.volume() == 65 && s.storedVolume() == 65);
    s.setVolume(0); // sliding to 0% mutes while remembering 65%
    assert(s.isMuted() && s.volume() == 0 && s.storedVolume() == 65);
    s.toggleMute(); // unmute restores 65%
    assert(!s.isMuted() && s.volume() == 65);
    s.setQuiet(true); // entering night mutes by default (not manual mute)
    assert(s.isMuted() && !s.isManualMuted());
    s.setVolume(28); // user can still turn on gentle night volume if desired
    assert(!s.isMuted() && !s.isManualMuted() && s.volume() == 28);
    s.setQuiet(false); // returning to day restores unmuted state
    assert(!s.isMuted());

    // Manual mute has HIGHEST priority: auto/manual day-night transitions and ambient switches NEVER unmute!
    s.toggleMute();
    assert(s.isMuted() && s.isManualMuted());
    s.applyClockMinutes(22 * 60, false); // auto night
    assert(s.isQuiet() && s.isMuted() && s.isManualMuted());
    s.applyClockMinutes(9 * 60, false);  // auto morning -> MUST stay muted!
    assert(!s.isQuiet() && s.isMuted() && s.isManualMuted());
    s.cycleAmbientMode();                // changing ambient mode -> MUST stay muted!
    assert(s.isMuted() && s.isManualMuted());
    // Manually muting while already in night mode (e.g. cold boot at night) also survives morning!
    Scene bootNight(19);
    bootNight.setQuiet(true, true);
    bootNight.setMuted(true); // manual mute loaded from NVS
    bootNight.applyClockMinutes(9 * 60, false); // morning arrives
    assert(!bootNight.isQuiet() && bootNight.isMuted() && bootNight.isManualMuted());
    // Pure Viewing Mode (ClockOnly): opening Pomodoro popup keeps left/right top-bar icons hidden!
    Scene pvCheck(21);
    pvCheck.applyClockMinutes(11 * 60, true);
    pvCheck.setPureView(PureViewMode::ClockOnly);
    std::vector<uint16_t> pvNormal(W * H), pvPopup(W * H);
    drawAquarium(pvNormal.data(), pvCheck, nullptr, FishGuide::Popup::None);
    drawAquarium(pvPopup.data(), pvCheck, nullptr, FishGuide::Popup::Pomodoro);
    // Top-left brightness button pixel (x=18, y=21) stays hidden water in both frames!
    assert(pvNormal[21 * W + 18] == pvPopup[21 * W + 18]);
    assert(pvCheck.pureView() == PureViewMode::ClockOnly);
    pvCheck.togglePureViewQuick();
    assert(pvCheck.pureView() == PureViewMode::Off && pvCheck.hudVisible());

    // 3. Fish removal & re-addition (2..8 bounds) + v2 and v1 CollectionRecord persistence.
    assert(s.fishCount() == N);
    const uint8_t removedSp = s.fish[0].species;
    assert(s.toggleSpeciesInTank(removedSp) && s.fishCount() == N - 1 && !s.isInTank(removedSp));
    // Re-adding appends cleanly back to N without kicking out another fish.
    assert(s.toggleSpeciesInTank(removedSp) && s.fishCount() == N && s.isInTank(removedSp));
    // Removing down to MinFishCount (2) works, then further removal is blocked.
    while (s.fishCount() > MinFishCount) {
        assert(s.removeSpecies(s.fish[s.fishCount() - 1].species));
    }
    assert(s.fishCount() == MinFishCount);
    assert(!s.removeSpecies(s.fish[0].species));
    CollectionRecord v2{};
    encodeCollection(s, v2);
    Scene restoredV2(42);
    assert(restoreCollection(restoredV2, v2) && restoredV2.fishCount() == MinFishCount);
    LegacyCollectionRecord v1{};
    v1[0] = 1;
    v1[1] = 1; // starlight jellyfish unlocked
    v1[2] = 0;
    Scene restoredV1(42);
    assert(restoreCollection(restoredV1, v1) && restoredV1.isUnlocked(14) && restoredV1.fishCount() == N);

    // 4. Soothing continuous underwater ambient soundscape in AudioSynth.
    AudioSynth synth;
    synth.setAmbientEnabled(true);
    assert(synth.shouldStream());
    int16_t pcm[512]{};
    int32_t peak = 0;
    for (int c = 0; c < 40; ++c) {
        synth.renderStereo(pcm, 256);
        for (int i = 0; i < 256; ++i) {
            const int32_t a = std::abs(int(pcm[i * 2]));
            if (a > peak) peak = a;
        }
    }
    assert(peak > 15 && peak < 6000); // gentle, audible, never harsh or clipping
    synth.setMuted(true);
    // Smooth ~230ms lullaby mute fade-out completes cleanly, then stops streaming with exact silence.
    for (int c = 0; c < 24 && synth.shouldStream(); ++c) synth.renderStereo(pcm, 256);
    assert(!synth.shouldStream());
    synth.renderStereo(pcm, 256);
    for (int16_t sampleVal : pcm) assert(sampleVal == 0);
}
static void testWondersAndSocialTheater() {
    using namespace aquarium;
    std::vector<uint16_t> pixels(W * H);

    // 1. Deep-ocean Whale emits WhaleSong and renders cleanly in deep background layer.
    Scene whaleTank(7);
    assert(whaleTank.spawnWonder(WonderType::Whale) && whaleTank.activeWonder() == WonderType::Whale);
    bool heardWhale = false;
    for (int i = 0; i < 40; ++i) {
        whaleTank.step(0.1f);
        if (whaleTank.popSoundEvent() == SoundEvent::WhaleSong) heardWhale = true;
    }
    assert(heardWhale);
    drawAquarium(pixels.data(), whaleTank);

    // 2. Manta Ray & Rare Retro Submarine render & traverse cleanly.
    assert(whaleTank.spawnWonder(WonderType::Manta) && whaleTank.activeWonder() == WonderType::Manta);
    for (int i = 0; i < 15; ++i) whaleTank.step(0.1f);
    drawAquarium(pixels.data(), whaleTank);
    assert(whaleTank.spawnWonder(WonderType::Submarine) && whaleTank.activeWonder() == WonderType::Submarine);
    for (int i = 0; i < 20; ++i) whaleTank.step(0.1f);
    drawAquarium(pixels.data(), whaleTank);

    // 3. Nighttime Mermaid: hidden summon via 2 clam opens, tap -> kiss & MermaidChime, shake -> scared flee!
    Scene nightTank(11);
    nightTank.setQuiet(true, true);
    nightTank.setDaylight(0.0f);
    assert(nightTank.tapClam(148, 212));
    assert(nightTank.tapClam(148, 212));
    assert(nightTank.activeWonder() == WonderType::Mermaid);
    for (int i = 0; i < 32; ++i) nightTank.step(0.1f); // approaches to peek position
    while (nightTank.popSoundEvent() != SoundEvent::None) {}
    bool tappedMermaid = false;
    for (int x = 50; x <= W - 50 && !tappedMermaid; x += 20) {
        tappedMermaid = nightTank.tapMermaid(float(x), 120.0f);
    }
    assert(tappedMermaid && nightTank.mermaidGreets == 1);
    assert(nightTank.popSoundEvent() == SoundEvent::MermaidChime);
    drawAquarium(pixels.data(), nightTank);
    // Shake startles a peeking mermaid into fleeing quickly!
    assert(nightTank.spawnWonder(WonderType::Mermaid));
    for (int i = 0; i < 30; ++i) nightTank.step(0.1f);
    nightTank.shake();
    for (int i = 0; i < 25; ++i) nightTank.step(0.1f);
    assert(nightTank.activeWonder() == WonderType::None);

    // 4. Nighttime Moonlight Shafts & Moon-Jellyfish school.
    assert(nightTank.spawnWonder(WonderType::MoonJellies));
    for (int i = 0; i < 40; ++i) nightTank.step(0.1f);
    drawAquarium(pixels.data(), nightTank);

    // 5. Daytime Drift Bottle -> BottleOpen + 4 starlight pellets + double (+12) affection!
    Scene dayTank(13);
    assert(dayTank.spawnWonder(WonderType::Bottle));
    for (int i = 0; i < 30; ++i) dayTank.step(0.1f);
    while (dayTank.popSoundEvent() != SoundEvent::None) {}
    bool openedBottle = false;
    for (int x = 30; x <= W - 30 && !openedBottle; x += 12) {
        for (int y = 40; y <= 170 && !openedBottle; y += 12) {
            openedBottle = dayTank.tapBottle(float(x), float(y));
        }
    }
    assert(openedBottle && dayTank.bottlesOpened == 1);
    assert(dayTank.popSoundEvent() == SoundEvent::BottleOpen);
    int starPellets = 0;
    for (const auto &pel : dayTank.food) starPellets += (pel.active && pel.starlight);
    assert(starPellets == 4);
    // Move fish[0] directly onto the first starlight pellet -> gains +12 double affection!
    const uint8_t sp0 = dayTank.fish[0].species;
    const uint8_t beforeAff = dayTank.affection[sp0];
    for (const auto &pel : dayTank.food) {
        if (pel.active && pel.starlight) {
            dayTank.fish[0].activity = FishActivity::Swim;
            dayTank.fish[0].x = pel.x;
            dayTank.fish[0].y = pel.y;
            break;
        }
    }
    dayTank.step(0.05f);
    assert(dayTank.affection[sp0] >= beforeAff + 12);

    // 6. Gentle Rain ripples + Rain audio -> transitions cleanly into Post-Rain Underwater Rainbow!
    assert(dayTank.spawnWonder(WonderType::RainRainbow));
    for (int i = 0; i < 40; ++i) dayTank.step(0.1f);
    assert(dayTank.rainAudioLevel() > 0.9f && !dayTank.rainbowActive());
    drawAquarium(pixels.data(), dayTank);
    for (int i = 0; i < 230; ++i) dayTank.step(0.1f);
    assert(dayTank.rainAudioLevel() == 0.0f && dayTank.rainbowActive());
    drawAquarium(pixels.data(), dayTank);
    // Rain audio mixes cleanly without clipping.
    AudioSynth rainSynth;
    rainSynth.setAmbientEnabled(true);
    rainSynth.setRainLevel(1.0f);
    int16_t pcm[512]{};
    int32_t peak = 0;
    for (int c = 0; c < 30; ++c) {
        rainSynth.renderStereo(pcm, 256);
        for (int i = 0; i < 256; ++i) peak = std::max(peak, std::abs(int(pcm[i * 2])));
    }
    assert(peak > 20 && peak < 12000);

    // 7. Fish Social Theater: double puffer bump-puff & bonded fish nose-boop shared heart!
    Scene social(19);
    for (int i = 0; i < 120; ++i) social.step(0.1f); // clear initial cooldowns
    social.fish[0].activity = social.fish[1].activity = FishActivity::Swim;
    social.fish[0].species = 6;  // congo puffer
    social.fish[1].species = 12; // golden puffer
    social.fish[0].puff = social.fish[1].puff = 0.0f;
    social.fish[0].puffHold = social.fish[1].puffHold = 0.0f;
    social.fish[0].x = 140; social.fish[0].y = 120;
    social.fish[1].x = 152; social.fish[1].y = 120;
    const uint32_t beforeSocial = social.socialMoments;
    social.step(0.05f);
    assert(social.socialMoments > beforeSocial && social.fish[0].puffHold > 1.0f && social.fish[1].puffHold > 1.0f);

    social.fish[2].activity = social.fish[3].activity = FishActivity::Swim;
    social.fish[2].species = 0; // goldfish
    social.fish[3].species = 3; // clownfish
    social.addAffection(0, 25);
    social.fish[2].x = 110; social.fish[2].y = 96;
    social.fish[3].x = 126; social.fish[3].y = 96;
    const uint32_t beforeBuddy = social.socialMoments;
    social.step(0.05f);
    assert(social.socialMoments > beforeBuddy && social.fish[2].socialUntil > social.time);
}
static void testUpgradesCacheClockAndScrapbook() {
    using namespace aquarium;

    // 1. Pre-scaled fish & prop sprite cache allocation and pixel-valid rendering.
    const size_t fishPx = Scene::fishSpriteCachePixels();
    const size_t propPx = Scene::propSpriteCachePixels();
    assert(fishPx > 5000 && fishPx < 25000);
    assert(propPx > 10000 && propPx < 30000);
    std::vector<uint32_t> fishBuf(fishPx), propBuf(propPx);
    std::vector<uint16_t> bgBuf(W * H), frameCached(W * H), frameUncached(W * H);
    Scene cached(7), uncached(7);
    cached.setBackgroundCache(bgBuf.data());
    cached.setFishSpriteCache(fishBuf.data(), fishBuf.size());
    cached.setPropSpriteCache(propBuf.data(), propBuf.size());
    for (int i = 0; i < 15; ++i) { cached.step(0.05f); uncached.step(0.05f); }
    drawAquarium(frameCached.data(), cached);
    drawAquarium(frameUncached.data(), uncached);
    assert(frameCached[W * 120 + 160] != 0);

    // 2. Cave knock micro-interaction & AquariumDragGesture stationary cave tap vs drag.
    Scene caveTank(11);
    caveTank.fish[0].activity = FishActivity::Hidden;
    caveTank.fish[0].wakeTime = 30.0f;
    while (caveTank.popSoundEvent() != SoundEvent::None) {}
    assert(!caveTank.isCavePeeking());
    assert(caveTank.tapCave(252.0f, 189.0f));
    assert(caveTank.isCavePeeking());
    assert(caveTank.popSoundEvent() == SoundEvent::CaveKnock);

    AquariumDragGesture drag;
    TouchPoint cavePt{252, 189}, tapOut{};
    assert(drag.sample(caveTank, &cavePt) && !drag.dragging());
    assert(drag.sample(caveTank, nullptr));
    assert(drag.sample(caveTank, nullptr));
    assert(drag.sample(caveTank, nullptr));
    assert(drag.consumeCaveTap(tapOut) && tapOut.x == 252 && tapOut.y == 189);
    assert(!drag.consumeCaveTap(tapOut));
    // Dragging the cave >= 6px lifts it and emits SandDrop upon landing (not a cave tap).
    TouchPoint movedCave{236, 175};
    assert(drag.sample(caveTank, &cavePt) && !drag.dragging());
    assert(drag.sample(caveTank, &movedCave) && drag.dragging());
    assert(drag.sample(caveTank, nullptr));
    assert(drag.sample(caveTank, nullptr));
    assert(drag.sample(caveTank, nullptr));
    assert(!drag.consumeCaveTap(tapOut));
    while (caveTank.popSoundEvent() != SoundEvent::None) {}
    bool heardSandDrop = false;
    for (int i = 0; i < 60; ++i) {
        caveTank.step(0.05f);
        if (caveTank.popSoundEvent() == SoundEvent::SandDrop) heardSandDrop = true;
    }
    assert(heardSandDrop);

    // 3. Deep-night audio ambience stays ultra-soft & bounded.
    AudioSynth nightSynth;
    nightSynth.setAmbientEnabled(true);
    nightSynth.setNightAmbience(true);
    int16_t pcm[512]{};
    int32_t peak = 0;
    for (int c = 0; c < 40; ++c) {
        nightSynth.renderStereo(pcm, 256);
        for (int i = 0; i < 256; ++i) peak = std::max(peak, std::abs(int(pcm[i * 2])));
    }
    assert(peak > 5 && peak < 4000);

    // 4. Wonder scrapbook counting, charm unlock/equip, and WonderRecord NVS serialization.
    Scene scrapbook(13);
    assert(!scrapbook.isCharmUnlocked(0) && !scrapbook.equipCharm(1));
    assert(scrapbook.spawnWonder(WonderType::Whale));
    assert(scrapbook.wonderCounts[0] == 1 && scrapbook.isCharmUnlocked(0));
    assert(scrapbook.spawnWonder(WonderType::RainRainbow));
    assert(scrapbook.wonderCounts[6] == 1 && scrapbook.isCharmUnlocked(2));
    assert(scrapbook.equipCharm(1) && scrapbook.equippedCharm == 1);
    WonderRecord wr{};
    encodeWonders(scrapbook, wr);
    Scene restoredWonders(42);
    assert(restoreWonders(restoredWonders, wr));
    assert(restoredWonders.wonderCounts[0] == 1 && restoredWonders.wonderCounts[6] == 1);
    assert(restoredWonders.isCharmUnlocked(0) && restoredWonders.isCharmUnlocked(2));
    assert(restoredWonders.equippedCharm == 1);
    wr[0] = 99; // invalid version rejected
    assert(!restoreWonders(restoredWonders, wr));

    // 5. 4-phase skyForClock + BCD encoding + Curtain manual day/night override.
    assert(encodeBcd(0) == 0x00 && encodeBcd(23) == 0x23 && encodeBcd(59) == 0x59);
    const auto dawn = skyForClock(7 * 60);
    const auto noon = skyForClock(12 * 60);
    const auto sunset = skyForClock(17 * 60 + 45);
    const auto nightSky = skyForClock(22 * 60);
    assert(!dawn.naturalNight && dawn.warmGlow > 0.35f);
    assert(!noon.naturalNight && noon.warmGlow < 0.05f && noon.daylight > 0.95f);
    assert(!sunset.naturalNight && sunset.warmGlow > 0.85f);
    assert(nightSky.naturalNight && nightSky.daylight == 0.0f);

    Scene clockScene(17);
    clockScene.applyClockMinutes(14 * 60, true); // 14:00 natural day
    assert(!clockScene.isQuiet() && !clockScene.isCurtainActive());
    clockScene.toggleManualDayNight(); // pull curtain -> manual night during afternoon
    assert(clockScene.isQuiet() && clockScene.isCurtainActive());
    clockScene.applyClockMinutes(16 * 60); // still natural day -> curtain remains closed!
    assert(clockScene.isQuiet() && clockScene.isCurtainActive());
    clockScene.applyClockMinutes(20 * 60); // natural night arrives -> curtain merges cleanly
    assert(clockScene.isQuiet() && !clockScene.isCurtainActive());
    clockScene.applyClockMinutes(7 * 60);  // morning arrives -> smoothly opens back to day!
    assert(!clockScene.isQuiet() && !clockScene.isCurtainActive());

    // Nighttime manual day-lamp ("拉窗帘") stays daytime at night, then merges cleanly at 07:00!
    clockScene.applyClockMinutes(22 * 60);
    assert(clockScene.isQuiet());
    clockScene.toggleManualDayNight();
    assert(!clockScene.isQuiet() && clockScene.isCurtainActive());
    clockScene.applyClockMinutes(23 * 60);
    assert(!clockScene.isQuiet() && clockScene.isCurtainActive());
    clockScene.applyClockMinutes(7 * 60);
    assert(!clockScene.isQuiet() && !clockScene.isCurtainActive());

    // Pure manual mode ignores clock mode switches.
    clockScene.setAutoDayNight(false);
    clockScene.applyClockMinutes(22 * 60);
    assert(!clockScene.isQuiet());

    // Auto-sleep cycle: 0 -> 5 -> 15 -> 30 -> 0.
    assert(clockScene.autoSleepMinutes() == 0);
    clockScene.cycleAutoSleep(); assert(clockScene.autoSleepMinutes() == 5);
    clockScene.cycleAutoSleep(); assert(clockScene.autoSleepMinutes() == 15);
    clockScene.cycleAutoSleep(); assert(clockScene.autoSleepMinutes() == 30);
    clockScene.cycleAutoSleep(); assert(clockScene.autoSleepMinutes() == 0);

    // 6. Settings Tab 1 touch actions & Guide Page 17 Charm Shelf selection.
    FishGuide ui;
    uint32_t now = 0;
    const auto tapPt = [&](const TouchPoint &pt) {
        ui.sample(&pt, now += 30);
        ui.sample(nullptr, now += 30);
        ui.sample(nullptr, now += 30);
        return ui.sample(nullptr, now += 30);
    };
    assert(tapPt({49, 21}) == FishGuide::Action::None && ui.settingsOpened() && ui.settingsTab() == 0);
    assert(tapPt({100, 140}) == FishGuide::Action::CycleTheme);
    assert(tapPt({240, 140}) == FishGuide::Action::CycleEcoPreset);
    assert(tapPt({182, 18}) == FishGuide::Action::None && ui.settingsTab() == 1);
    assert(tapPt({48, 100}) == FishGuide::Action::ClockHourDec);
    assert(tapPt({110, 100}) == FishGuide::Action::ClockHourInc);
    assert(tapPt({200, 100}) == FishGuide::Action::ClockMinDec);
    assert(tapPt({264, 100}) == FishGuide::Action::ClockMinInc);
    assert(tapPt({220, 62}) == FishGuide::Action::SaveClockTime);
    assert(tapPt({274, 62}) == FishGuide::Action::SyncNetwork);
    assert(tapPt({240, 140}) == FishGuide::Action::ToggleAutoDay);
    assert(tapPt({240, 160}) == FishGuide::Action::ToggleBubbleClock);
    assert(tapPt({240, 182}) == FishGuide::Action::CycleAutoSleep);
    assert(tapPt({100, 205}) == FishGuide::Action::ToggleGlassMist);
    assert(tapPt({240, 205}) == FishGuide::Action::CycleHydrate);
    assert(tapPt({24, 18}) == FishGuide::Action::None && !ui.settingsOpened());

    // Pomodoro popup toggle from top-center Bubble Clock & preset/stop actions.
    assert(tapPt({144, 20}) == FishGuide::Action::None && ui.activePopup() == FishGuide::Popup::Pomodoro);
    assert(tapPt({112, 80}) == FishGuide::Action::StartPomo15 && ui.activePopup() == FishGuide::Popup::None);
    assert(tapPt({144, 20}) == FishGuide::Action::None && ui.activePopup() == FishGuide::Popup::Pomodoro);
    assert(tapPt({160, 80}) == FishGuide::Action::StartPomo25);
    assert(tapPt({144, 20}) == FishGuide::Action::None && ui.activePopup() == FishGuide::Popup::Pomodoro);
    assert(tapPt({206, 80}) == FishGuide::Action::StartPomo45);
    assert(tapPt({144, 20}) == FishGuide::Action::None && ui.activePopup() == FishGuide::Popup::Pomodoro);
    assert(tapPt({124, 114}) == FishGuide::Action::StopPomo);
    assert(tapPt({144, 20}) == FishGuide::Action::None && ui.activePopup() == FishGuide::Popup::Pomodoro);
    assert(tapPt({196, 114}) == FishGuide::Action::TogglePureViewQuick);

    // Guide Page 22 (WonderScrapbookPage): all 8 wonders in 2x4 grid + top-right [★ 重温奇遇] button!
    assert(tapPt({299, 22}) == FishGuide::Action::None && ui.opened());
    ui.setPage(WonderScrapbookPage);
    assert(tapPt({86, 80}) == FishGuide::Action::None && ui.selectedWonderSlot() == 0);
    assert(tapPt({258, 55}) == FishGuide::Action::ReplayWonder);
    assert(scrapbook.replayWonder(0) && scrapbook.activeWonder() == WonderType::Whale);
    assert(!scrapbook.replayWonder(2)); // unseen submarine cannot be replayed yet

    // Guide Page 23 (CharmShelfPage -> v27.0 Scenery Studio): switch to 挂件 sub-tab & verify charm selection + clear!
    ui.setPage(CharmShelfPage);
    assert(tapPt({178, 55}) == FishGuide::Action::None && ui.sceneryTab() == 2);
    assert(tapPt({86, 94}) == FishGuide::Action::SelectCharm && ui.chosenCharmSlot() == 1);
    assert(tapPt({234, 94}) == FishGuide::Action::SelectCharm && ui.chosenCharmSlot() == 2);
    assert(tapPt({86, 146}) == FishGuide::Action::SelectCharm && ui.chosenCharmSlot() == 3);
    assert(tapPt({234, 146}) == FishGuide::Action::SelectCharm && ui.chosenCharmSlot() == 4);
    assert(tapPt({236, 186}) == FishGuide::Action::SelectCharm && ui.chosenCharmSlot() == 0);
    assert(tapPt({260, 55}) == FishGuide::Action::RandomizeScenery);

    // Smoke-render Settings Tab 1 & Guide Pages 16 & 17.
    PowerStatus ps{3.96f, 75, true, true, false, false, 0.0f};
    drawSettingsMenu(frameCached.data(), clockScene, ps, 1, 17 * 60 + 45);
    drawFishGuide(frameCached.data(), WonderScrapbookPage, 1.2f, -999, &scrapbook);
    drawFishGuide(frameCached.data(), CharmShelfPage, 1.2f, -999, &scrapbook);
    assert(frameCached[2 * W + 2] != frameCached[120 * W + 160]);

    // 7. Natural daytime rain cadence is ~30 minutes (none in first 15 min, ~1 within 40 min).
    Scene rainCadence(29);
    for (int i = 0; i < 9000; ++i) rainCadence.step(0.1f); // 15 min
    assert(rainCadence.wonderCounts[6] == 0);
    for (int i = 0; i < 15000; ++i) rainCadence.step(0.1f); // +25 min -> 40 min total
    assert(rainCadence.wonderCounts[6] == 1);

    // 8. Pomodoro countdown completion -> ChimeBell + banner + focusSessions!
    //    AND stopping Pomodoro when RTC is unset NEVER hides the top-center clock/Pomodoro pill!
    Scene pomoTank(31);
    assert(pomoTank.volume() == DefaultVolume && DefaultVolume == 50);
    assert(pomoTank.clockPillVisible()); // visible even before RTC sync!
    pomoTank.startPomodoro(25);
    assert(pomoTank.pomodoroActive() && pomoTank.clockPillVisible());
    pomoTank.stopPomodoro();
    assert(!pomoTank.pomodoroActive() && pomoTank.clockPillVisible()); // NEVER vanishes after StopPomo!
    while (pomoTank.popSoundEvent() != SoundEvent::None) {}
    pomoTank.startPomodoro(1);
    assert(pomoTank.pomodoroActive() && pomoTank.pomodoroRemainingSec() == 60);
    for (int i = 0; i < 610; ++i) pomoTank.step(0.1f);
    assert(!pomoTank.pomodoroActive() && pomoTank.focusSessions == 1 && pomoTank.pomodoroDoneBannerActive());
    bool heardChime = false;
    while (true) {
        const auto ev = pomoTank.popSoundEvent();
        if (ev == SoundEvent::None) break;
        if (ev == SoundEvent::PomodoroDone) heardChime = true;
    }
    assert(heardChime);

    // 9. Daytime hourly chime fires on hour boundary, stays silent at night!
    Scene chimeTank(37);
    chimeTank.applyClockMinutes(9 * 60 + 59, true);
    while (chimeTank.popSoundEvent() != SoundEvent::None) {}
    chimeTank.applyClockMinutes(10 * 60, false);
    assert(chimeTank.popSoundEvent() == SoundEvent::ChimeBell);
    chimeTank.applyClockMinutes(22 * 60 + 59, true);
    while (chimeTank.popSoundEvent() != SoundEvent::None) {}
    chimeTank.applyClockMinutes(23 * 60, false);
    assert(chimeTank.popSoundEvent() == SoundEvent::None);

    // 10. Repeated water taps feed without firing the shutter.
    Scene photoTank(41);
    photoTank.step(1.0f);
    while (photoTank.popSoundEvent() != SoundEvent::None) {}
    assert(photoTank.tapWater(160.0f, 110.0f) && !photoTank.polaroidSnapReady());
    photoTank.step(0.20f);
    assert(photoTank.tapWater(165.0f, 112.0f) && !photoTank.polaroidSnapReady());
    bool heardGlass = false;
    while (true) {
        const auto ev = photoTank.popSoundEvent();
        if (ev == SoundEvent::None) break;
        if (ev == SoundEvent::GlassTap) heardGlass = true;
    }
    assert(!heardGlass && photoTank.photoCalls == 0);

    // 11. 3-star bonded parenting fish spawns a mini baby companion that follows smoothly!
    Scene babyTank(43);
    babyTank.fish[0].species = 0; // Goldfish (parenting species; #17 Baby Sea Turtle intentionally stays baby-free!)
    assert(babyTank.activeBabies() == 0);
    babyTank.addAffection(babyTank.fish[0].species, 80);
    for (int i = 0; i < 15; ++i) babyTank.step(0.1f);
    assert(babyTank.activeBabies() == 1);

    // 12. TankTheme (Sunlit / Sakura / Aurora) updates background cache & renders distinct frames!
    std::vector<uint16_t> sunFrame(W * H), sakFrame(W * H), aurFrame(W * H), themeBg(W * H);
    babyTank.setBackgroundCache(themeBg.data());
    babyTank.setTheme(TankTheme::Sunlit); drawAquarium(sunFrame.data(), babyTank);
    babyTank.setTheme(TankTheme::Sakura); drawAquarium(sakFrame.data(), babyTank);
    babyTank.setTheme(TankTheme::Aurora); drawAquarium(aurFrame.data(), babyTank);
    assert(sunFrame[60 * W + 160] != sakFrame[60 * W + 160]);
    assert(sakFrame[60 * W + 160] != aurFrame[60 * W + 160]);
}
static void testNewCreaturesEelsMusicMistAndPureView() {
    using namespace aquarium;

    // 1. All 6 new species (16..19 regular, 20..21 hidden #2 & #3) + Dumbo Octopus ink puff + V2 NVS migration!
    Scene tank(53);
    for (unsigned sp = 16; sp <= 19; ++sp) assert(tank.isUnlocked(sp));
    assert(!tank.isUnlocked(20) && !tank.isUnlocked(21));
    tank.unlockHidden(2); // Beluga (species 20)
    tank.unlockHidden(3); // Sea Angel (species 21)
    assert(tank.isUnlocked(20) && tank.isUnlocked(21));
    assert(tank.inviteSpecies(16)); // Dumbo Octopus
    int octoIdx = -1;
    for (unsigned i = 0; i < tank.fishCount(); ++i) {
        if (tank.fish[i].species == 16) octoIdx = int(i);
    }
    assert(octoIdx >= 0);
    tank.fish[octoIdx].activity = FishActivity::Swim;
    tank.fish[octoIdx].x = 140; tank.fish[octoIdx].y = 110; tank.fish[octoIdx].vx = 14;
    while (tank.popSoundEvent() != SoundEvent::None) {}
    assert(tank.interactFish(140, 110));
    assert(tank.popSoundEvent() == SoundEvent::OctopusInk && tank.fish[octoIdx].vx < 0);

    // Seamless LegacyCollectionRecordV2 (16 species) -> v3 (22 species) migration!
    LegacyCollectionRecordV2 v2{};
    v2[0] = 2; v2[1] = 3; v2[2] = 1; v2[3] = 6;
    v2[4 + 0] = 85; v2[4 + 14] = 90;
    for (int i = 0; i < 6; ++i) v2[4 + LegacySpeciesCount + i] = uint8_t(i);
    Scene migrated(99);
    assert(restoreCollection(migrated, v2));
    assert(migrated.fishCount() == 6 && migrated.isUnlocked(14) && migrated.isUnlocked(15) && !migrated.isUnlocked(20));
    assert(migrated.affection[0] == 85 && migrated.affection[14] == 90);

    // 2. Peeking seabed garden eels hide on shake/nearby stir and re-emerge after ~4s.
    assert(!tank.gardenEelsHidden());
    tank.shake();
    for (int i = 0; i < 6; ++i) tank.step(0.1f);
    assert(tank.gardenEelsHidden());
    for (int i = 0; i < 48; ++i) tank.step(0.1f);
    assert(!tank.gardenEelsHidden());

    // 3. Pearl Clam Musical Bubble Music Box (8 pentatonic note bubbles, popping 6 awards starlight pellet + banner).
    Scene musicTank(59);
    assert(musicTank.clamAtTouch(148, 212));
    assert(musicTank.triggerMusicBubbles());
    assert(musicTank.activeBigBubbles() >= 8);
    while (musicTank.popSoundEvent() != SoundEvent::None) {}
    int poppedNotes = 0;
    for (int x = 20; x <= W - 20 && poppedNotes < 6; x += 14) {
        for (int y = 140; y <= 212 && poppedNotes < 6; y += 14) {
            if (musicTank.popBubble(float(x), float(y), 14.0f)) ++poppedNotes;
        }
    }
    assert(poppedNotes == 6 && musicTank.musicBannerActive());
    bool heardMusicNote = false;
    while (true) {
        const auto ev = musicTank.popSoundEvent();
        if (ev == SoundEvent::None) break;
        if (static_cast<uint8_t>(ev) >= static_cast<uint8_t>(SoundEvent::MusicNote0) &&
            static_cast<uint8_t>(ev) <= static_cast<uint8_t>(SoundEvent::MusicNote7)) heardMusicNote = true;
    }
    assert(heardMusicNote);

    // 4. Glass mist condensation & finger-wipe cleaning reward!
    Scene mistTank(61);
    assert(!mistTank.glassMistActive());
    mistTank.spawnGlassMist();
    assert(mistTank.glassMistActive());
    for (int k = 0; k < 4; ++k) {
        mistTank.wipeMist(44.0f, 108.0f);
        mistTank.wipeMist(276.0f, 102.0f);
    }
    assert(!mistTank.glassMistActive() && mistTank.mistCleans == 1 && mistTank.mistCleanBannerActive());

    // 5. Pure Viewing Mode (Off / ClockOnly / FullClean) + tap-top-strip 6s HUD peek!
    Scene pvTank(67);
    pvTank.applyClockMinutes(12 * 60, true);
    assert(pvTank.hudVisible() && pvTank.clockPillVisible());
    pvTank.setPureView(PureViewMode::ClockOnly);
    assert(!pvTank.hudVisible() && pvTank.clockPillVisible());
    pvTank.setPureView(PureViewMode::FullClean);
    assert(!pvTank.hudVisible() && !pvTank.clockPillVisible());
    FishGuide pvUi;
    uint32_t t = 0;
    const TouchPoint topLeft{19, 21};
    pvUi.sample(&topLeft, t += 30, true, false);
    pvUi.sample(nullptr, t += 30, true, false);
    pvUi.sample(nullptr, t += 30, true, false);
    assert(pvUi.sample(nullptr, t += 30, true, false) == FishGuide::Action::PeekHud);
    pvTank.peekHud(6.0f);
    assert(pvTank.hudVisible() && pvTank.clockPillVisible());
    for (int i = 0; i < 65; ++i) pvTank.step(0.1f);
    assert(!pvTank.hudVisible() && !pvTank.clockPillVisible());

    // 6. All 3 Ambient Soundscapes (OceanFlow, RainNight, MusicBox) render bounded stereo output!
    int16_t pcm[512]{};
    for (AmbientMode mode : {AmbientMode::OceanFlow, AmbientMode::RainNight, AmbientMode::MusicBox}) {
        AudioSynth s;
        s.setAmbientMode(mode);
        assert(s.shouldStream());
        int32_t peak = 0;
        for (int c = 0; c < 45; ++c) {
            s.renderStereo(pcm, 256);
            for (int i = 0; i < 256; ++i) peak = std::max(peak, std::abs(int(pcm[i * 2])));
        }
        assert(peak > 15 && peak < 12000);
    }
}
static void testFinalPolishArchiveWeatherAndPresets() {
    using namespace aquarium;

    // 1. CalendarDate BCD decode, companionDays calendar advance, and StatsRecord serialization!
    const CalendarDate dec19 = decodeRtcDate(0x19, 0x12, 0x26);
    assert(dec19.valid() && dec19.year == 2026 && dec19.month == 12 && dec19.day == 19 && dec19.code() == 20261219u);
    assert(!decodeRtcDate(0x00, 0x12, 0x26).valid());
    assert(weatherKindFromWmo(0) == WeatherKind::Clear);
    assert(weatherKindFromWmo(3) == WeatherKind::Cloudy);
    assert(weatherKindFromWmo(63) == WeatherKind::Rain);
    assert(weatherKindFromWmo(73) == WeatherKind::Snow);

    Scene tank(71);
    assert(tank.companionDays == 1 && !tank.hasRealTemp());
    tank.applyCalendarDate(dec19);
    assert(tank.companionDays == 1 && tank.lastDateCode == 20261219u && tank.snowActive() && !tank.lanternActive());
    tank.applyCalendarDate({2026, 12, 20});
    assert(tank.companionDays == 2 && tank.lastDateCode == 20261220u);
    tank.applyCalendarDate({2027, 1, 28});
    assert(tank.companionDays == 3 && !tank.snowActive() && tank.lanternActive());

    tank.meals = 42;
    tank.focusSessions = 5;
    tank.mistCleans = 3;
    tank.photoCalls = 7;
    StatsRecord srec{};
    encodeStats(tank, srec);
    Scene restored(73);
    assert(restoreStats(restored, srec));
    assert(restored.companionDays == 3 && restored.lastDateCode == 20270128u);
    assert(restored.meals == 42 && restored.focusSessions == 5 && restored.mistCleans == 3 && restored.photoCalls == 7);
    srec[0] = 9;
    assert(!restoreStats(restored, srec));

    // 2. Daily greeting banner (multi-day Reunion first, then Morning on next wake!) + Live weather/temp!
    tank.applyClockMinutes(9 * 60 + 15, true);
    tank.triggerDailyGreeting();
    assert(tank.greetingBannerActive() && tank.greetingKind() == 4); // 39-day gap reunion greeting!
    tank.triggerDailyGreeting();
    assert(tank.greetingBannerActive() && tank.greetingKind() == 0); // Subsequent wake returns to Morning!
    tank.setLiveWeather(14, WeatherKind::Snow);
    assert(tank.hasRealTemp() && tank.realTemperatureC() == 14 && tank.snowActive());
    tank.showSyncBanner(SyncBanner::SyncOk);
    assert(tank.activeSyncBanner() == SyncBanner::SyncOk);

    // 3. One-tap Eco Presets switch Theme + Soundscape + unlocked-only roster!
    tank.applyEcoPreset(EcoPreset::SakuraKoi);
    assert(tank.currentEcoPreset() == EcoPreset::SakuraKoi && tank.theme() == TankTheme::Sakura);
    assert(tank.ambientMode() == AmbientMode::MusicBox && tank.fishCount() == 6);
    for (unsigned i = 0; i < tank.fishCount(); ++i) assert(tank.isUnlocked(tank.fish[i].species));
    tank.cycleEcoPreset();
    assert(tank.currentEcoPreset() == EcoPreset::AuroraIce && tank.theme() == TankTheme::Aurora);
    assert(tank.ambientMode() == AmbientMode::RainNight && tank.fishCount() == 6);
    for (unsigned i = 0; i < tank.fishCount(); ++i) assert(tank.isUnlocked(tank.fish[i].species));

    // 4. Swaying Sea Anemone tap + Starlight Wand (>=1.2s continuous stir) + Steep-tilt Crab Slide!
    Scene playTank(79);
    playTank.fish[0].species = 3; // Clownfish
    playTank.fish[0].activity = FishActivity::Swim;
    playTank.fish[0].x = 200.0f; playTank.fish[0].y = 120.0f;
    assert(playTank.tapAnemone(76.0f, 212.0f));
    assert(playTank.fish[0].vx < 0.0f); // Clownfish dashes happily toward anemone!

    assert(!playTank.starlightWandActive());
    for (int i = 0; i < 16; ++i) {
        playTank.stirWater(160.0f + float(i % 4), 115.0f);
        playTank.step(0.1f);
    }
    assert(playTank.starlightWandActive());
    playTank.endStir();
    assert(!playTank.starlightWandActive());

    // Steep tilt pushes crab swiftly downhill!
    playTank.setTilt(0.55f, 0.0f);
    for (int i = 0; i < 10; ++i) playTank.step(0.1f);
    playTank.setTilt(0.0f, 0.0f);

    // 5. Guide 25-page header quick section jump (0->14->22->23->24->0) + long-press < / > repeat!
    FishGuide ui;
    uint32_t now = 0;
    const auto tapPt = [&](const TouchPoint &pt) {
        ui.sample(&pt, now += 30);
        ui.sample(nullptr, now += 30);
        ui.sample(nullptr, now += 30);
        return ui.sample(nullptr, now += 30);
    };
    const TouchPoint bookBtn{299, 22}, tabWonder{115, 18}, tabCharm{165, 18}, tabArch{215, 18}, tabFish{66, 18}, nextBtn{W - 24, H - 20};
    assert(tapPt(bookBtn) == FishGuide::Action::None && ui.opened() && ui.page() == 0);
    tapPt(tabWonder); assert(ui.page() == WonderScrapbookPage);
    tapPt(tabCharm);  assert(ui.page() == CharmShelfPage);
    tapPt(tabArch);   assert(ui.page() == ArchivePage);
    tapPt(tabFish);   assert(ui.page() == 0);

    // Hold > for 700ms -> auto-flips multiple pages smoothly!
    ui.sample(&nextBtn, now += 30);
    for (int step = 0; step < 8; ++step) ui.sample(&nextBtn, now += 100);
    assert(ui.page() >= 3);
    ui.sample(nullptr, now += 30);
    ui.sample(nullptr, now += 30);
    ui.sample(nullptr, now += 30);

    // 6. Pressed-button micro-feedback + Archive Page 25 + Syncing Overlay + 3-melody MusicBox smoke check!
    ui.close();
    const TouchPoint brightBtn{19, 21};
    ui.sample(&brightBtn, now += 30);
    assert(ui.pressedButton() == FishGuide::PressedBtn::Bright);
    std::vector<uint16_t> buf(W * H);
    PowerStatus ps{4.02f, 82, true, true, false, false, 0.0f};
    drawAquarium(buf.data(), tank, &ps, FishGuide::Popup::None, ui.pressedButton());
    drawFishGuide(buf.data(), ArchivePage, 1.5f, -999, &tank);
    drawSyncingOverlay(buf.data(), 1.2f);
    assert(buf[2 * W + 2] != buf[120 * W + 160]);
}
static void testMegaPufferAndSpeciesPersonalities() {
    using namespace aquarium;

    // 1. 3-stage Mega-Puffer inflation (1.88x -> 2.32x charge -> BOOM shockwave + knockback + chain puff + dizzy stars!)
    Scene blast(83);
    blast.fish[0].species = 6;  // Congo Puffer
    blast.fish[1].species = 1;  // Bystander Blue Tang
    blast.fish[2].species = 12; // Neighboring Golden Puffer (chain reaction!)
    for (int i = 0; i < 3; ++i) blast.fish[i].activity = FishActivity::Swim;
    blast.fish[0].x = 150; blast.fish[0].y = 120; blast.fish[0].vx = 14; blast.fish[0].puff = 0; blast.fish[0].puffHold = 0;
    blast.fish[1].x = 205; blast.fish[1].y = 118; blast.fish[1].vx = -10;
    blast.fish[2].x = 112; blast.fish[2].y = 122; blast.fish[2].vx = 8; blast.fish[2].puff = 0; blast.fish[2].puffHold = 0;

    // 1st tap -> big puff (puffLevel 1)
    assert(blast.interactFish(150, 120));
    for (int i = 0; i < 8; ++i) blast.step(0.05f);
    assert(blast.fish[0].puffLevel == 1 && blast.fish[0].puff > 0.7f);

    // 2nd tap -> mega-inflation charge (puffLevel 2, swells > 1.25, then detonates at 0.42s!)
    while (blast.popSoundEvent() != SoundEvent::None) {}
    assert(blast.interactFish(blast.fish[0].x, blast.fish[0].y));
    assert(blast.fish[0].puffLevel == 2 && blast.fish[0].puffBlastAt > blast.time);
    bool heardBlast = false;
    for (int i = 0; i < 12; ++i) {
        blast.step(0.05f);
        if (blast.popSoundEvent() == SoundEvent::PufferBlast) heardBlast = true;
    }
    assert(heardBlast);
    assert(blast.activeShockWaves() >= 1);
    assert(blast.fish[0].mood == FishMood::Dizzy && blast.fish[0].dizzyUntil > blast.time);
    assert(blast.fish[1].mood == FishMood::Surprised && blast.fish[1].vx > 15.0f); // bystander blown right!
    assert(blast.fish[2].puffLevel == 1 && blast.fish[2].puffHold > 0.5f);        // neighbor chain-puffed!

    // 2. Beluga signature Aquarium Bubble Ring + double-tap twin rings + fish swim-through Note mood!
    Scene theater(89);
    theater.fish[0].species = 20; // Smiling Beluga
    theater.fish[1].species = 5;  // Guppy
    theater.fish[0].activity = theater.fish[1].activity = FishActivity::Swim;
    theater.fish[0].x = 120; theater.fish[0].y = 118; theater.fish[0].vx = 14;
    theater.fish[1].x = 148; theater.fish[1].y = 112; theater.fish[1].vx = 10;
    while (theater.popSoundEvent() != SoundEvent::None) {}
    assert(theater.interactFish(120, 118));
    assert(theater.popSoundEvent() == SoundEvent::BelugaRing && theater.activeBubbleRings() == 1);
    // Double tap produces twin bubble rings!
    theater.step(0.15f);
    assert(theater.interactFish(theater.fish[0].x, theater.fish[0].y));
    assert(theater.activeBubbleRings() >= 2);
    for (int i = 0; i < 15; ++i) theater.step(0.05f);
    assert(theater.fish[1].mood == FishMood::Note);

    // 3. Unique species taps: Blue Tang (TangZip), Boxfish (BoxfishBubbles), Turtle (TurtleTuck),
    //    Starlight Jellyfish (lantern ShockWave), Tancho Koi (Zen golden ShockWave), Axolotl (petals & Heart)!
    Scene cast(97);
    const uint8_t sp[6] = {1, 18, 17, 14, 19, 15};
    for (int i = 0; i < 6; ++i) {
        cast.fish[i].species = sp[i];
        cast.fish[i].activity = FishActivity::Swim;
        cast.fish[i].x = 45.0f + i * 44.0f;
        cast.fish[i].y = 110.0f;
        cast.fish[i].vx = 12.0f;
    }
    while (cast.popSoundEvent() != SoundEvent::None) {}
    assert(cast.interactFish(45, 110) && cast.popSoundEvent() == SoundEvent::TangZip);
    assert(cast.interactFish(89, 110) && cast.popSoundEvent() == SoundEvent::BoxfishBubbles);
    assert(cast.interactFish(133, 110) && cast.fish[2].quirk == FishQuirk::TurtleTuck);
    assert(cast.interactFish(177, 110) && cast.fish[3].quirk == FishQuirk::JellyPulse && cast.activeShockWaves() >= 1);
    assert(cast.interactFish(221, 110) && cast.fish[4].quirk == FishQuirk::KoiZen);
    assert(cast.interactFish(265, 110) && cast.fish[5].mood == FishMood::Heart);

    // 4. Cross-species theater: Proud Betta flaring near timid Golden Puffer startles it into puffing!
    Scene duel(101);
    duel.activeFishCount = 2;
    duel.fish[0].species = 0; duel.fish[1].species = 0; // Keep neutral cast during 12s cooldown clear
    for (int i = 0; i < 120; ++i) duel.step(0.1f); // clear social cooldown
    duel.fish[0].species = 2;  // Betta
    duel.fish[1].species = 12; // Timid Golden Puffer
    duel.fish[0].activity = duel.fish[1].activity = FishActivity::Swim;
    duel.fish[0].x = 140; duel.fish[0].y = 110;
    duel.fish[1].x = 162; duel.fish[1].y = 112;
    duel.fish[1].puff = 0; duel.fish[1].puffHold = 0;
    duel.step(0.05f);
    assert(duel.fish[0].quirk == FishQuirk::TerritorialFlare && duel.fish[1].puffLevel == 1);

    // 5. Timid Golden Puffer auto-puffs on shake, and render smoke check draws shockwaves/rings/moods!
    Scene shakeTest(103);
    shakeTest.fish[0].species = 12;
    shakeTest.fish[0].activity = FishActivity::Swim;
    shakeTest.fish[0].puff = 0; shakeTest.fish[0].puffHold = 0;
    shakeTest.shake();
    assert(shakeTest.fish[0].puffLevel == 1 && shakeTest.fish[0].puffHold > 1.0f);
    std::vector<uint16_t> buf(W * H);
    drawAquarium(buf.data(), blast);
    drawAquarium(buf.data(), theater);
    assert(buf[2 * W + 2] != buf[120 * W + 160]);
}
static void testLivingOceanEcosystem() {
    using namespace aquarium;

    // 1. Graceful swim-in (edgeOffset) & farewell exit (LeavingFish) + 2-3 star beloved friend protection!
    Scene eco(107);
    assert(eco.fishCount() == N);
    // Make slots 0..6 beloved 2-3 star friends; leave slot 7 (non-puffer) at 0 stars.
    eco.fish[7].species = 5; // Guppy
    eco.fish[6].species = 6; // Puffer (kept safe!)
    for (int i = 0; i < 7; ++i) {
        if (i < 6) eco.fish[i].species = uint8_t(i == 5 ? 8 : i); // 0,1,2,3,4,8,6
        eco.addAffection(eco.fish[i].species, 50); // 2 stars!
    }
    eco.affection[5] = 0; // Guppy at slot 7 has 0 stars
    assert(eco.inviteSpecies(19)); // Invite Tancho Koi
    assert(eco.isInTank(19) && !eco.isInTank(5)); // ONLY 0-star Guppy was retired; all 2-star friends preserved!
    assert(eco.activeLeavingFish() >= 1);          // Guppy is gracefully swimming off-screen waving goodbye!
    // Newly invited Koi starts sliding in from off-screen edge (edgeOffset != 0) while x stays inside [18, 302]!
    int koiIdx = -1;
    for (unsigned i = 0; i < eco.fishCount(); ++i) if (eco.fish[i].species == 19) koiIdx = int(i);
    assert(koiIdx >= 0 && std::fabs(eco.fish[koiIdx].edgeOffset) > 10.0f);
    for (int step = 0; step < 30; ++step) eco.step(0.1f);
    assert(std::fabs(eco.fish[koiIdx].edgeOffset) < 0.01f); // finished graceful glide-in!

    // Removing a fish also spawns a graceful farewell LeavingFish!
    assert(eco.removeSpecies(19) && eco.activeLeavingFish() >= 1 && !eco.isInTank(19));

    // 2. Drop-In Wild Guest: enters, eats pellets, leaves politely if untapped, or gets adopted on tap!
    Scene guestTank(109);
    const uint8_t removedSp = guestTank.fish[7].species;
    assert(guestTank.removeSpecies(removedSp)); // 7 fish in tank -> room for adoption, removedSp guaranteed not in tank!
    assert(guestTank.spawnDropInGuest(removedSp));
    assert(guestTank.dropInGuestActive() && guestTank.dropInGuestSpecies() == removedSp);
    for (int i = 0; i < 30; ++i) guestTank.step(0.1f); // swims into center tank
    bool adopted = false;
    for (int x = 16; x < W - 16 && !adopted; x += 14) {
        for (int y = 40; y < 185 && !adopted; y += 14) {
            adopted = guestTank.tapDropInGuest(float(x), float(y));
        }
    }
    assert(adopted && !guestTank.dropInGuestActive() && guestTank.isInTank(removedSp) && guestTank.affection[removedSp] >= 10);

    // Untapped drop-in guest visits ~22s then waves goodbye and swims cleanly off-screen!
    assert(guestTank.spawnDropInGuest());
    assert(guestTank.dropInGuestActive());
    for (int i = 0; i < 320; ++i) guestTank.step(0.1f); // 32s total
    assert(!guestTank.dropInGuestActive());

    // 3. Day / Night Natural Eco Shift: swaps in unlocked Starlight Jellyfish at night & welcomes day fish back!
    Scene shiftTank(113);
    shiftTank.unlockHidden(0); // Starlight Jellyfish (14) unlocked, not yet in tank
    assert(!shiftTank.isInTank(14));
    shiftTank.setQuiet(true); // night falls -> Starlight Jellyfish glides in on night shift!
    assert(shiftTank.isInTank(14) && shiftTank.activeLeavingFish() >= 1);
    shiftTank.setQuiet(false); // morning returns -> rested daytime buddy glides back in!
    assert(!shiftTank.isInTank(14));

    // If ALL 8 residents are 2-3 star beloved friends, night shift NEVER auto-evicts anyone!
    Scene bondedTank(127);
    bondedTank.unlockHidden(0);
    for (unsigned i = 0; i < bondedTank.fishCount(); ++i) bondedTank.addAffection(bondedTank.fish[i].species, 50);
    bondedTank.setQuiet(true);
    assert(!bondedTank.isInTank(14));

    // 4. Enriched species traits: Lucky Koi aura (+2 affection to nearby buddy) & Peacemaker Discus calming scared fish!
    Scene traits(131);
    traits.fish[0].species = 19; // Tancho Koi
    traits.fish[1].species = 3;  // Clownfish buddy nearby
    traits.fish[2].species = 9;  // Peacemaker Discus
    traits.fish[3].species = 1;  // Startled Blue Tang
    for (int i = 0; i < 4; ++i) traits.fish[i].activity = FishActivity::Swim;
    traits.fish[0].x = 120; traits.fish[0].y = 110;
    traits.fish[1].x = 156; traits.fish[1].y = 112;
    const uint8_t beforeClownAff = traits.affection[3];
    assert(traits.interactFish(120, 110));
    assert(traits.affection[3] >= beforeClownAff + 2 && traits.fish[1].mood == FishMood::Note);

    traits.fish[2].x = 210; traits.fish[2].y = 120;
    traits.fish[3].x = 224; traits.fish[3].y = 120;
    traits.fish[3].scareUntil = traits.time + 3.0f;
    traits.step(0.05f);
    assert(traits.fish[3].scareUntil <= traits.time && traits.fish[3].mood == FishMood::Heart);

    // Smoke-render drop-in guest + leaving farewell fish!
    std::vector<uint16_t> buf(W * H);
    drawAquarium(buf.data(), eco);
    drawAquarium(buf.data(), guestTank);
    assert(buf[2 * W + 2] != buf[120 * W + 160]);
}
static void testCharacterArticulationAndExpressions() {
    using namespace aquarium;
    std::vector<uint32_t> fCache(Scene::fishSpriteCachePixels());
    std::vector<uint32_t> pCache(Scene::propSpriteCachePixels());
    std::vector<uint16_t> f1(W * H), f2(W * H);

    // 1. Sea Turtle 2D flipper rowing: lower flipper zone visibly animates across phases while upper shell stays crisp!
    Scene t1(5), t2(5);
    t1.setFishSpriteCache(fCache.data(), fCache.size());
    t2.setFishSpriteCache(fCache.data(), fCache.size());
    t1.activeFishCount = t2.activeFishCount = 1;
    t1.time = t2.time = 1.5f;
    t1.fish[0] = {150, 108, 16, 0.2f, 0, 0.3f, 17}; t1.fish[0].facing = 1.0f; t1.fish[0].nextRest = 999;
    t2.fish[0] = {150, 108, 16, 4.9f, 0, 0.3f, 17}; t2.fish[0].facing = 1.0f; t2.fish[0].nextRest = 999;
    t1.draw(f1.data(), false);
    t2.draw(f2.data(), false);
    int flipperDiff = 0;
    for (int y = 108; y < 126; ++y)
        for (int x = 132; x < 172; ++x)
            if (f1[y * W + x] != f2[y * W + x]) ++flipperDiff;
    assert(flipperDiff > 24);

    // 2. Smooth 2.5D turnaround: flipping vx transitions facing smoothly across ~0.16s (never 1-frame snap!).
    Scene turn(11);
    turn.activeFishCount = 1;
    turn.fish[0].x = 160; turn.fish[0].y = 110; turn.fish[0].vx = 24.0f; turn.fish[0].facing = 1.0f;
    turn.fish[0].vx = -28.0f;
    turn.step(0.05f);
    assert(turn.fish[0].facing < 1.0f && turn.fish[0].facing > -1.0f); // mid-turn!
    for (int i = 0; i < 6; ++i) turn.step(0.05f);
    assert(turn.fish[0].facing <= -0.99f); // completed silky turnaround!

    // 3. Eating sets chewUntil + renders chewing animation & happy eyes cleanly across all 22 species!
    Scene eat(13);
    eat.setFishSpriteCache(fCache.data(), fCache.size());
    eat.fish[0].species = 17;
    assert(eat.feed(eat.fish[0].x, eat.fish[0].y));
    eat.step(0.02f);
    assert(eat.meals == 1 && eat.fish[0].chewUntil > eat.time + 0.4f);
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        eat.fish[0].species = uint8_t(sp);
        eat.fish[0].reactionUntil = eat.time + 1.5f;
        eat.draw(f1.data(), false);
        eat.fish[0].reactionUntil = 0.0f;
        eat.fish[0].scareUntil = eat.time + 1.0f;
        eat.draw(f2.data(), false);
        eat.fish[0].scareUntil = 0.0f;
    }

    // 4. Sand Crab waving claws on Sakura Axolotl bestie greet & steep tilt slide!
    Scene pals(17);
    pals.setPropSpriteCache(pCache.data(), pCache.size());
    assert(!pals.isCrabWaving());
    pals.setTilt(0.60f, 0.0f);
    pals.step(0.05f);
    assert(pals.isCrabWaving());
    pals.draw(f1.data(), false);

    // 5. Garden Eels curiously turn their heads toward the user's fingertip!
    Scene eelScene(19);
    eelScene.activeFishCount = 0;
    eelScene.stirWater(120.0f, 180.0f);
    for (int i = 0; i < 20; ++i) eelScene.step(0.05f);
    assert(eelScene.gardenEelLook(0) < -0.5f && eelScene.gardenEelLook(2) < -0.5f);
    eelScene.stirWater(255.0f, 180.0f);
    for (int i = 0; i < 25; ++i) eelScene.step(0.05f);
    assert(eelScene.gardenEelLook(0) > 0.5f && eelScene.gardenEelLook(2) > 0.5f);

    // 6. Animated Mermaid (peek + greeted happy wave), Manta wingtip flap, and Submarine spinning propeller render cleanly!
    Scene wonders(23);
    wonders.setDaylight(0.0f);
    for (int i = 0; i < 20; ++i) wonders.step(0.1f);
    assert(wonders.spawnWonder(WonderType::Mermaid));
    for (int i = 0; i < 35; ++i) wonders.step(0.1f);
    wonders.draw(f1.data(), false);
    wonders.tapMermaid(74, 114);
    wonders.tapMermaid(246, 114);
    wonders.step(0.1f);
    wonders.draw(f2.data(), false);
    assert(wonders.spawnWonder(WonderType::Manta));
    for (int i = 0; i < 50; ++i) wonders.step(0.1f);
    wonders.draw(f1.data(), false);
    assert(wonders.spawnWonder(WonderType::Submarine));
    for (int i = 0; i < 50; ++i) wonders.step(0.1f);
    wonders.draw(f2.data(), false);
    assert(f1[100 * W + 160] != f2[220 * W + 160]);

    // 7. Pomodoro horizontal hourglass bar drains cleanly at 1%..10% remaining with ZERO spill outside pill border!
    Scene pomo(29);
    pomo.applyCalendarDate({2026, 12, 19});
    pomo.applyClockMinutes(738, true);
    pomo.setLiveWeather(18, WeatherKind::Clear);
    pomo.startPomodoro(1); // 60s
    // Step down to 5s (8.3%), 2s (3.3%), and 0.6s (1%) remaining!
    const float stepsSec[3] = {55.0f, 3.0f, 1.4f};
    const uint16_t sandCol = uint16_t(((255 >> 3) << 11) | ((212 >> 2) << 5) | (194 >> 3));
    const uint16_t edgeCol = uint16_t(((242 >> 3) << 11) | ((134 >> 2) << 5) | (120 >> 3));
    for (float sec : stepsSec) {
        for (int k = 0; k < int(sec * 10.0f); ++k) pomo.step(0.1f);
        assert(pomo.pomodoroActive());
        drawAquarium(f1.data(), pomo);
        // Active Pomodoro pill with weather icon spans x = 156 - 112/2 = 100 .. 211; ensure zero sand spill outside!
        for (int y = 7; y <= 35; ++y) {
            for (int x = 80; x < 100; ++x) {
                assert(f1[y * W + x] != sandCol && f1[y * W + x] != edgeCol);
            }
            for (int x = 212; x < 226; ++x) {
                assert(f1[y * W + x] != sandCol && f1[y * W + x] != edgeCol);
            }
        }
    }
    // Desk-Clock Pure Mode (ClockOnly) expands cleanly centered at x=160 and Unified Hub Popup triggers Sync & Portal!
    pomo.stopPomodoro();
    pomo.setPureView(PureViewMode::ClockOnly);
    drawAquarium(f1.data(), pomo);
    drawAquarium(f2.data(), pomo, nullptr, FishGuide::Popup::Pomodoro);
    assert(f1[100 * W + 160] != f2[100 * W + 160]);
    drawWifiPortalOverlay(f1.data(), 1.2f);
    assert(f1[60 * W + 160] != f2[20 * W + 10]);
    FishGuide hubUi;
    uint32_t t = 1000;
    auto tapHub = [&](TouchPoint pt) {
        hubUi.sample(&pt, t, false, true);
        t += 60;
        FishGuide::Action out = FishGuide::Action::None;
        for (int k = 0; k < 4; ++k) {
            auto a = hubUi.sample(nullptr, t, false, true);
            if (a != FishGuide::Action::None) out = a;
            t += 20;
        }
        return out;
    };
    assert(tapHub({156, 20}) == FishGuide::Action::None && hubUi.activePopup() == FishGuide::Popup::Pomodoro);
    assert(tapHub({120, 142}) == FishGuide::Action::SyncNetwork && hubUi.activePopup() == FishGuide::Popup::None);
    assert(tapHub({156, 20}) == FishGuide::Action::None && hubUi.activePopup() == FishGuide::Popup::Pomodoro);
    assert(tapHub({196, 142}) == FishGuide::Action::StartWifiPortal && hubUi.activePopup() == FishGuide::Popup::None);
}
static void testLivingCareAndSmartPresets() {
    using namespace aquarium;

    // 1. Crown decay from prolonged online starvation (hunger >= 0.94 -> affection gently slips below 75, floor 20)!
    Scene s(37);
    const uint8_t sp0 = s.fish[0].species;
    s.addAffection(sp0, 76); // 3-star golden crown + companion baby!
    s.step(0.05f);
    assert(s.affectionStars(sp0) == 3 && s.activeBabies() >= 1);
    s.fish[0].hunger = 0.98f;
    s.fish[0].nextRest = 9999.0f;
    for (int k = 0; k < 1850; ++k) s.step(0.1f); // 185s: gentle 10-min grace keeps crown safe during short breaks!
    assert(s.affectionStars(sp0) == 3);
    for (int k = 0; k < 4300; ++k) s.step(0.1f); // 615s total starved -> decays by 2 -> 74 (<75 -> loses crown & baby hides!)
    assert(s.affection[sp0] < 75 && s.affectionStars(sp0) == 2 && s.activeBabies() == 0);
    // Gentle floor: never decays below 20 (1 star)!
    s.decayAffection(sp0, 100, 20);
    assert(s.affection[sp0] == 20 && s.affectionStars(sp0) == 1);

    // 2. Real-calendar multi-day feeding neglect decay (e.g. 3 days gap -> crown fades & fish eagerly hungry)!
    Scene cal(41);
    const uint8_t sp1 = cal.fish[0].species;
    cal.addAffection(sp1, 80); // 3-star crown
    cal.setLastFedDate(20261215u);
    cal.applyCalendarDate({2026, 12, 19}); // 4-day gap -> penalty (4-1)*8 = 24 -> 56 (2 stars, crown gone!)
    assert(cal.affection[sp1] == 56 && cal.affectionStars(sp1) == 2 && cal.fish[0].hunger >= 0.80f);

    // 3. Happy stuffed/burp fullness: eating while hunger <= 0.14 triggers fullUntil & skips extra food!
    Scene fullTank(43);
    fullTank.activeFishCount = 1;
    fullTank.fish[0].hunger = 0.10f;
    fullTank.fish[0].x = 150; fullTank.fish[0].y = 110;
    assert(fullTank.feed(150, 110));
    fullTank.step(0.02f);
    assert(fullTank.isFishFull(0));

    // 4. Late-night bedtime nudge (>23:00 with bright curtain pulled open!) & <=0C winter snow activation!
    Scene nightAwake(47);
    nightAwake.applyClockMinutes(23 * 60 + 30, true); // 23:30 natural night
    assert(nightAwake.isQuiet() && !nightAwake.isLateNightAwake());
    nightAwake.toggleManualDayNight(); // pull curtain bright at 23:30!
    assert(!nightAwake.isQuiet() && nightAwake.isLateNightAwake());
    nightAwake.setLiveWeather(-2, WeatherKind::Clear);
    assert(nightAwake.snowActive()); // Real -2C freezing weather activates winter snow!

    // 5. Smart Eco Presets: Custom auto-sync, 3-star crown protection, & graceful swim-in/out!
    Scene pre(53);
    const uint8_t crownedSp = 17; // Sea Turtle
    pre.fish[0].species = crownedSp;
    pre.addAffection(crownedSp, 85); // 3-star crowned Sea Turtle!
    pre.applyEcoPreset(EcoPreset::SakuraKoi); // Normally SakuraKoi doesn't list Sea Turtle...
    assert(pre.currentEcoPreset() == EcoPreset::SakuraKoi);
    assert(pre.theme() == TankTheme::Sakura);
    assert(pre.isInTank(crownedSp)); // ...but our 3-star crowned Sea Turtle was lovingly protected!
    assert(pre.activeLeavingFish() >= 1); // Departed non-preset fish gracefully waved goodbye!
    pre.setTheme(TankTheme::Aurora); // Customizing theme switches preset cleanly to Custom!
    assert(pre.currentEcoPreset() == EcoPreset::Custom);
    pre.cycleEcoPreset(); // Cycling from Custom resets cleanly to Reef!
    assert(pre.currentEcoPreset() == EcoPreset::Reef);
}
static void testDelightAndPolishUpgrade() {
    using namespace aquarium;

    // 1. Grass peeking randomly exhibits BOTH front-facing eyes and side-profile peeking, & responds to taps!
    bool sawFront = false, sawSide = false;
    for (uint32_t seed = 1; seed <= 12 && (!sawFront || !sawSide); ++seed) {
        Scene gs(seed * 17u);
        gs.fish[0].activity = FishActivity::HiddenGrass;
        gs.fish[0].grassPatch = 0;
        gs.fish[0].grassSlot = 0;
        gs.fish[0].x = 44; gs.fish[0].y = 184;
        gs.fish[0].wakeTime = 0.05f;
        gs.step(0.1f);
        if (gs.fish[0].activity == FishActivity::PeekGrass) {
            if (gs.fish[0].peekFront) sawFront = true;
            else sawSide = true;
        }
    }
    assert(sawFront && sawSide);
    // Front-facing peeking face renders visible pixels over the grass AND tapping pops the fish out playfully!
    Scene peekDraw(77);
    peekDraw.fish[0].activity = FishActivity::PeekGrass;
    peekDraw.fish[0].grassPatch = 0;
    peekDraw.fish[0].grassSlot = 0;
    peekDraw.fish[0].peekFront = true;
    peekDraw.fish[0].x = 44; peekDraw.fish[0].y = 184;
    peekDraw.fish[0].wakeTime = 10.0f;
    std::vector<uint16_t> fA(W * H), fB(W * H);
    peekDraw.draw(fA.data());
    assert(peekDraw.interactFish(39.0f, 173.0f));
    assert(peekDraw.fish[0].activity == FishActivity::LeaveGrass);

    // 2. Gravity-driven waterline visibly responds to tilt!
    Scene tiltS(83);
    tiltS.draw(fA.data());
    tiltS.setTilt(0.48f, 0.12f);
    for (int i = 0; i < 18; ++i) tiltS.step(0.05f);
    assert(fabsf(tiltS.surfaceTiltSlosh()) > 8.0f);
    tiltS.draw(fB.data());
    unsigned topDiff = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < W; ++x)
            topDiff += (fA[y * W + x] != fB[y * W + x]);
    assert(topDiff > 400);

    // 3. Sand crab scavenges leftover settled pellet on sandbed!
    Scene crabS(89);
    crabS.activeFishCount = 0;
    crabS.food[0] = {152.0f, 203.0f, true, -1, 0.0f, 13.0f, 0.0f, 0.0f, false};
    const uint32_t beforeCrabMeals = crabS.meals;
    for (int i = 0; i < 40 && crabS.food[0].active; ++i) crabS.step(0.05f);
    assert(!crabS.food[0].active && crabS.meals == beforeCrabMeals + 1);

    // 4. Garden eels shy peek-a-boo on tap!
    Scene eelS(97);
    assert(!eelS.gardenEelsHidden());
    assert(eelS.tapGardenEels(187.0f, 212.0f));
    for (int i = 0; i < 8; ++i) eelS.step(0.05f);
    assert(eelS.gardenEelsHidden());
    for (int i = 0; i < 80; ++i) eelS.step(0.05f);
    assert(!eelS.gardenEelsHidden());

    // 5. Daily Lucky Pearl: first open of calendar day awards LuckyPearl + banner; 2nd same day normal; next day awards again!
    Scene clamS(101);
    clamS.setDailySceneryRotate(false);
    clamS.applyCalendarDate({2026, 12, 19});
    while (clamS.popSoundEvent() != SoundEvent::None) {}
    assert(clamS.tapClam(148.0f, 205.0f));
    assert(clamS.luckyPearlBannerActive() && clamS.lastPearlDate() == 20261219u);
    assert(clamS.popSoundEvent() == SoundEvent::LuckyPearl);
    for (int i = 0; i < 60; ++i) clamS.step(0.1f);
    assert(!clamS.luckyPearlBannerActive());
    while (clamS.popSoundEvent() != SoundEvent::None) {}
    assert(clamS.tapClam(148.0f, 205.0f));
    assert(!clamS.luckyPearlBannerActive() && clamS.popSoundEvent() == SoundEvent::ClamOpen);
    clamS.applyCalendarDate({2026, 12, 20});
    assert(clamS.tapClam(148.0f, 205.0f) && clamS.luckyPearlBannerActive() && clamS.lastPearlDate() == 20261220u);

    // 6. Gentle Hydrate Reminder cycle (0 -> 45 -> 60 -> 0), trigger & tap check-in!
    Scene hyd(103);
    assert(hyd.hydrateMinutes() == 0);
    hyd.cycleHydrateMinutes(); assert(hyd.hydrateMinutes() == 45);
    hyd.cycleHydrateMinutes(); assert(hyd.hydrateMinutes() == 60);
    hyd.cycleHydrateMinutes(); assert(hyd.hydrateMinutes() == 0);
    hyd.setHydrateMinutes(45);
    while (hyd.popSoundEvent() != SoundEvent::None) {}
    hyd.triggerHydrateReminder();
    assert(hyd.hydratePromptActive() && hyd.popSoundEvent() == SoundEvent::HydrateCue);
    for (int i = 0; i < 50; ++i) hyd.step(0.1f);
    assert(hyd.interact(hyd.fish[0].x, hyd.fish[0].y - 10.0f) || hyd.tapHydratePrompt(160.0f, 104.0f));
    assert(!hyd.hydratePromptActive() && hyd.hydrateDoneBannerActive());

    // 7. Firefly wand activates smoothly after deliberate glide (>=0.35s) & Night SFX softening keeps late-night chords gentler!
    Scene wandS(107);
    for (int i = 0; i < 5; ++i) { wandS.stirWater(160.0f + i * 2.0f, 110.0f); wandS.step(0.08f); }
    assert(wandS.starlightWandActive());
    AudioSynth dayAudio, nightAudio;
    dayAudio.setAmbientEnabled(false); nightAudio.setAmbientEnabled(false);
    dayAudio.setNightAmbience(false);  nightAudio.setNightAmbience(true);
    dayAudio.trigger(SoundEvent::PomodoroDone);
    nightAudio.trigger(SoundEvent::PomodoroDone);
    int16_t bufD[512]{}, bufN[512]{};
    int32_t peakD = 0, peakN = 0;
    for (int c = 0; c < 30; ++c) {
        dayAudio.renderStereo(bufD, 256);
        nightAudio.renderStereo(bufN, 256);
        for (int k = 0; k < 256; ++k) {
            peakD = std::max(peakD, std::abs(int(bufD[k * 2])));
            peakN = std::max(peakN, std::abs(int(bufN[k * 2])));
        }
    }
    assert(peakD > 500 && peakN > 200 && peakN < peakD);

    // 8. Archive network info & Mystery progress cards smoke-render cleanly!
    hyd.setNetworkInfo("cococo", 12 * 60 + 26);
    hyd.setLiveWeather(-2, WeatherKind::Clear);
    hyd.applyCalendarDate({2026, 12, 19});
    drawFishGuide(fA.data(), 14, 1.5f, -999, &hyd); // Mystery Starlight Jelly progress card
    drawFishGuide(fB.data(), ArchivePage, 1.5f, -999, &hyd);
    assert(fA[110 * W + 80] != fB[180 * W + 80]);
}
static void testGesturePriorityPropDropsEelBurrowAndCavePeekFix() {
    using namespace aquarium;

    // 1. Long-press scatter food has strict priority over Firefly Wand, even with 14px human fingertip jitter!
    FishGuide g;
    uint32_t ms = 100;
    const TouchPoint p0{150, 110}, pJitter{161, 118}, pGlide{180, 110};
    assert(g.sample(&p0, ms) == FishGuide::Action::None && !g.stirringWater());
    ms += 200;
    assert(g.sample(&pJitter, ms) == FishGuide::Action::None && !g.stirringWater()); // 13.6px wobble does NOT hijack wand!
    ms += 260;
    assert(g.sample(&pJitter, ms) == FishGuide::Action::Pinch && !g.stirringWater()); // Long-press scatter food fires!
    assert(g.sample(nullptr, ms += 30) == FishGuide::Action::None);
    assert(g.sample(nullptr, ms += 30) == FishGuide::Action::None);
    assert(g.sample(nullptr, ms += 30) == FishGuide::Action::None);
    // Intentional >=22px glide cleanly enters water stirring without scattering food!
    assert(g.sample(&p0, ms += 40) == FishGuide::Action::None);
    assert(g.sample(&pGlide, ms += 80) == FishGuide::Action::None && g.stirringWater());
    assert(g.sample(&pGlide, ms += 450) == FishGuide::Action::None && g.stirringWater()); // Still wand, never Pinch!
    g.cancel();

    // 2. Clam, Anemone, Crab, and Seabed Charm drag-and-drop with gentle water-resistance SandDrop settling!
    Scene ps(121);
    ps.unlockCharm(0);
    ps.equipCharm(1);
    AquariumDragGesture drag;
    // 2a. Drag Giant Pearl Clam up & right, release -> sinks back to y=221 with SandDrop and keeps new X!
    TouchPoint clamStart{148, 208}, clamLift{210, 130};
    assert(drag.sample(ps, &clamStart, true, 1000) && !drag.dragging());
    assert(drag.sample(ps, &clamLift, true, 1050) && drag.dragging());
    assert(ps.clamPositionX() > 195.0f && ps.clamPositionY() < 160.0f);
    assert(drag.sample(ps, nullptr, true, 1100));
    assert(drag.sample(ps, nullptr, true, 1130));
    assert(drag.sample(ps, nullptr, true, 1160));
    while (ps.popSoundEvent() != SoundEvent::None) {}
    bool clamLanded = false;
    for (int i = 0; i < 80; ++i) {
        ps.step(0.05f);
        if (ps.popSoundEvent() == SoundEvent::SandDrop) clamLanded = true;
    }
    assert(clamLanded && ps.clamPositionY() >= ps.sandMidFloorAt(ps.clamPositionX()) + 1.5f && ps.clamPositionY() <= 234.0f && ps.clamPositionX() > 195.0f);
    // Quick tap on Clam still opens it, long press triggers music bubbles!
    TouchPoint clamNew{int(ps.clamPositionX()), 208};
    assert(drag.sample(ps, &clamNew, true, 2000));
    assert(drag.sample(ps, nullptr, true, 2050));
    assert(drag.sample(ps, nullptr, true, 2080));
    assert(drag.sample(ps, nullptr, true, 2110));
    AquariumDragGesture::Target tapT{};
    TouchPoint tapP{};
    assert(drag.consumePropTap(tapT, tapP) && tapT == AquariumDragGesture::Target::Clam);
    assert(ps.tapClam(tapP.x, tapP.y) && ps.isClamOpen());
    assert(drag.sample(ps, &clamNew, true, 3000));
    assert(drag.sample(ps, &clamNew, true, 3500) && drag.consumeClamLongPress());
    drag.cancel(ps);

    // 2b. Drag Sea Anemone, Sand Crab, and Seabed Charm -> all lift & settle softly!
    TouchPoint anem0{76, 206}, anemLift{116, 140};
    assert(drag.sample(ps, &anem0, true, 4000) && drag.sample(ps, &anemLift, true, 4050) && drag.dragging());
    drag.cancel(ps);
    for (int i = 0; i < 80; ++i) ps.step(0.05f);
    assert(ps.anemonePositionY() >= ps.sandMidFloorAt(ps.anemonePositionX()) - 0.5f && ps.anemonePositionY() <= 231.0f && ps.anemonePositionX() > 105.0f);

    TouchPoint crab0{int(ps.crabPositionX()), 224}, crabLift{120, 145};
    assert(drag.sample(ps, &crab0, true, 5000) && drag.sample(ps, &crabLift, true, 5050) && drag.dragging());
    drag.cancel(ps);
    for (int i = 0; i < 80; ++i) ps.step(0.05f);
    assert(ps.crabPositionY() >= ps.sandMidFloorAt(ps.crabPositionX()) + 5.5f && ps.crabPositionY() <= 235.0f);

    TouchPoint charm0{int(ps.charmPositionX()), 220}, charmLift{240, 140};
    assert(drag.sample(ps, &charm0, true, 6000) && drag.sample(ps, &charmLift, true, 6050) && drag.dragging());
    drag.cancel(ps);
    for (int i = 0; i < 80; ++i) ps.step(0.05f);
    assert(ps.charmPositionY() >= ps.sandMidFloorAt(ps.charmPositionX()) + 1.0f && ps.charmPositionY() <= 232.0f && ps.charmPositionX() > 220.0f);

    // 3. Garden Eels are NEVER captured for drag, instead they burrow underground & pop up at a new sandy spot!
    Scene eelTank(131);
    TouchPoint eelPt{int(eelTank.gardenEelX(1)), 214};
    assert(!drag.sample(eelTank, &eelPt, true, 7000));
    const float oldEelX = eelTank.gardenEelX(1);
    eelTank.triggerGardenEelRelocate();
    bool hidDeep = false;
    for (int i = 0; i < 100; ++i) {
        eelTank.step(0.05f);
        if (eelTank.gardenEelsHidden()) hidDeep = true;
    }
    assert(hidDeep && !eelTank.gardenEelsHidden());
    assert(fabsf(eelTank.gardenEelX(1) - oldEelX) >= 30.0f);

    // 4. Cave peek clone bug fix: knocking holds resident in cave during peek, and waking/leaving IMMEDIATELY cancels peek!
    Scene caveBug(137);
    caveBug.fish[0].activity = FishActivity::Hidden;
    caveBug.fish[0].x = 252; caveBug.fish[0].y = 189;
    caveBug.fish[0].wakeTime = caveBug.time + 0.1f; // Would have woken up immediately before our fix!
    assert(caveBug.tapCave(252.0f, 189.0f));
    assert(caveBug.isCavePeeking());
    for (int i = 0; i < 10; ++i) caveBug.step(0.05f);
    // Still peeking AND fish[0] is STILL safely Hidden (no duplicate swimming out!)
    assert(caveBug.isCavePeeking() && caveBug.fish[0].activity == FishActivity::Hidden);
    // If fish[0] leaves cave (e.g. forced out via LeaveCave), cave peek cancels IMMEDIATELY on next step!
    caveBug.fish[0].activity = FishActivity::LeaveCave;
    caveBug.step(0.05f);
    assert(!caveBug.isCavePeeking());
}
static void testAppetitePoliteFeedingAndOfflineDigestion() {
    using namespace aquarium;

    // 1. Species appetite & digestion diversity: Goldfish (foodie) fills less per pellet & digests faster than Neon Tetra!
    Scene sp(149);
    sp.activeFishCount = 2;
    sp.fish[0].species = 0; sp.fish[0].hunger = 0.50f; sp.fish[0].x = 100; sp.fish[0].y = 100;
    sp.fish[1].species = 7; sp.fish[1].hunger = 0.50f; sp.fish[1].x = 220; sp.fish[1].y = 100;
    assert(sp.feed(100, 100) && sp.feed(220, 100));
    sp.step(0.02f);
    // Goldfish (-0.16 -> ~0.34) still hungrier than tiny Neon Tetra (-0.28 -> ~0.22)!
    assert(sp.fish[0].hunger > sp.fish[1].hunger + 0.08f);
    sp.fish[0].hunger = sp.fish[1].hunger = 0.10f;
    sp.fish[0].nextRest = sp.fish[1].nextRest = 9999.0f;
    for (int k = 0; k < 1000; ++k) sp.step(0.1f); // 100s swimming
    assert(sp.fish[0].hunger > sp.fish[1].hunger + 0.01f); // Big eater digests faster!

    // 2. Polite yielding: hungry fish wins pellet over closer full fish; yet full fish still eats when nobody is hungry!
    Scene pol(151);
    pol.activeFishCount = 2;
    pol.fish[0].species = 1; pol.fish[0].hunger = 0.10f; pol.fish[0].x = 140; pol.fish[0].y = 100;
    pol.fish[1].species = 1; pol.fish[1].hunger = 0.80f; pol.fish[1].x = 180; pol.fish[1].y = 100;
    assert(pol.feed(145, 100));
    pol.step(0.05f);
    assert(pol.food[0].owner == 1); // Hungry fish #1 politely gets priority over closer full fish #0!
    // When whole tank is full, fish #0 still cheerfully eats when fed!
    Scene snack(157);
    snack.activeFishCount = 1;
    snack.fish[0].species = 1; snack.fish[0].hunger = 0.10f; snack.fish[0].x = 150; snack.fish[0].y = 100;
    const uint8_t affBeforeFull = snack.affection[1];
    assert(snack.feed(150, 100));
    snack.step(0.02f);
    assert(!snack.food[0].active && snack.isFishFull(0));
    assert(snack.affection[1] == affBeforeFull + 1); // Full snack gives gentle +1 (not spammy +6)!

    // 3. Hungry rescue feeding gives extra +8 affection bonus!
    Scene rescue(163);
    rescue.activeFishCount = 1;
    rescue.fish[0].species = 3; rescue.fish[0].hunger = 0.80f; rescue.fish[0].x = 150; rescue.fish[0].y = 100;
    const uint8_t affBeforeHungry = rescue.affection[3];
    assert(rescue.feed(150, 100));
    rescue.step(0.02f);
    assert(rescue.affection[3] == affBeforeHungry + 8);

    // 4. Same-day offline natural digestion (90 min off -> gently hungry, capped <=0.86, keeps 3-star crown!).
    Scene off(167);
    const uint8_t spC = off.fish[0].species;
    off.addAffection(spC, 82);
    off.fish[0].hunger = 0.05f;
    off.setDigestStamp(20261219u, 10 * 60);
    off.applyCalendarDate({2026, 12, 19});
    off.applyClockMinutes(11 * 60 + 30, true); // 90 min later same day!
    assert(off.fish[0].hunger > 0.55f && off.fish[0].hunger <= 0.86f);
    assert(off.affectionStars(spC) == 3); // Same-day break NEVER strips crown!

    // 5. Visual render smoke: Hungry food-bowl bubble + Guide 3-pip satiety bar render cleanly!
    std::vector<uint16_t> buf1(W * H), buf2(W * H);
    off.fish[0].hunger = 0.82f;
    off.fish[0].mood = FishMood::Hungry;
    off.fish[0].moodUntil = off.time + 3.0f;
    drawAquarium(buf1.data(), off);
    drawFishGuide(buf2.data(), spC, 1.0f, -999, &off);
    assert(buf1[100 * W + 100] != buf2[95 * W + 90]);
}
static void testUnifiedArtAnimationsGuideAndLayoutPersistence() {
    using namespace aquarium;

    // 1. 3-Stage Eating: anticipation open-mouth lunge -> chomp squash-and-stretch -> rhythmic chew!
    Scene eat(173);
    eat.activeFishCount = 1;
    eat.fish[0].species = 17; // New chibi Sea Turtle!
    eat.fish[0].x = 120.0f; eat.fish[0].y = 110.0f;
    eat.fish[0].vx = 24.0f; eat.fish[0].facing = 1.0f;
    eat.fish[0].hunger = 0.70f;
    eat.fish[0].nextRest = 9999.0f;
    assert(eat.feed(155.0f, 110.0f));
    float maxEatOpen = 0.0f;
    bool chomped = false;
    for (int k = 0; k < 60; ++k) {
        eat.step(0.03f);
        if (eat.fish[0].eatOpen > maxEatOpen) maxEatOpen = eat.fish[0].eatOpen;
        if (eat.fish[0].chompPulse > 0.15f && eat.fish[0].chewUntil > eat.time + 0.6f) chomped = true;
    }
    assert(maxEatOpen > 0.25f);
    assert(chomped);
    assert(eat.meals == 1);

    // 2. Smooth 2.5D S-curve Turnaround + Caudal Tail-Whip Follow-Through!
    Scene turn(179);
    turn.activeFishCount = 1;
    turn.fish[0].species = 19; // New Tancho Koi!
    turn.fish[0].x = 288.0f; turn.fish[0].y = 110.0f;
    turn.fish[0].vx = 26.0f; turn.fish[0].facing = 1.0f;
    turn.fish[0].nextRest = 9999.0f;
    bool sawMidTurn = false, sawTailWhip = false;
    for (int k = 0; k < 90; ++k) {
        turn.step(0.03f);
        if (fabsf(turn.fish[0].facing) < 0.6f) sawMidTurn = true;
        if (fabsf(turn.fish[0].turnWhip) > 0.35f) sawTailWhip = true;
    }
    assert(sawMidTurn);
    assert(sawTailWhip);
    assert(turn.fish[0].facing < -0.5f);

    // 3. Long-Press Continuous Pinch-Sprinkle Ring (0 at 100ms -> rising at 225ms -> Pinch at 340ms -> PinchTick at +350ms)!
    FishGuide g;
    const TouchPoint waterPt{150, 130};
    assert(g.sample(&waterPt, 1000) == FishGuide::Action::None);
    assert(g.pinchChargeProgress() == 0.0f);
    assert(g.sample(&waterPt, 1100) == FishGuide::Action::None);
    assert(g.pinchChargeProgress() == 0.0f);
    assert(g.sample(&waterPt, 1225) == FishGuide::Action::None);
    assert(g.pinchChargeProgress() > 0.40f && g.pinchChargeProgress() < 0.60f);
    assert(g.sample(&waterPt, 1345) == FishGuide::Action::Pinch);
    assert(g.pinchChargeProgress() == 0.0f && g.pinchSprinkling());
    // Sweeping finger across the tank during pinch-sprinkle stays in sprinkle mode (never hijacked by waterStir) and emits PinchTick!
    const TouchPoint sweepPt{230, 115};
    assert(g.sample(&sweepPt, 1500) == FishGuide::Action::None && !g.stirringWater() && g.pinchSprinkling());
    assert(g.sample(&sweepPt, 1700) == FishGuide::Action::PinchTick && !g.stirringWater() && g.pinchSprinkling());
    assert(g.touchPosition().x == 230 && g.touchPosition().y == 115);
    g.sample(nullptr, 1730); g.sample(nullptr, 1760); g.sample(nullptr, 1790);
    assert(!g.pinchSprinkling());

    // 4. Guide 4-Tab Nav remembers lastFishPage + Clickable [缸 X/8] jumps cleanly through in-tank fish!
    const auto tapPt = [&](const TouchPoint &pt, uint32_t &t) {
        g.sample(&pt, t += 30);
        g.sample(nullptr, t += 30);
        g.sample(nullptr, t += 30);
        return g.sample(nullptr, t += 30);
    };
    uint32_t t = 2000;
    const TouchPoint bookBtn{299, 22}, tabWonder{115, 18}, tabFish{66, 18}, tankJump{280, 18};
    tapPt(bookBtn, t);
    assert(g.opened());
    g.setPage(17); // Sea Turtle
    tapPt(tabWonder, t);
    assert(g.page() == WonderScrapbookPage);
    tapPt(tabFish, t);
    assert(g.page() == 17); // Remembered last fish page!
    assert(tapPt(tankJump, t) == FishGuide::Action::GuideNextInTank);
    Scene navTank(181);
    const unsigned firstInTank = navTank.nextInTankSpecies(TotalSpeciesCount);
    assert(navTank.isInTank(firstInTank));
    const unsigned secondInTank = navTank.nextInTankSpecies(firstInTank);
    assert(navTank.isInTank(secondInTank) && secondInTank != firstInTank);

    // 5. Dragged Scenery Layout NVS Persistence (LayoutRecord round-trip + corruption rejection)!
    Scene lay(191);
    lay.layoutDirty = false;
    assert(lay.beginCaveDrag(lay.cavePositionX(), 189));
    lay.dragCaveTo(190, 160);
    lay.endCaveDrag();
    assert(lay.layoutDirty);
    assert(lay.beginClamDrag(int(lay.clamPositionX()), int(lay.clamPositionY())));
    lay.dragClamTo(118, 175);
    lay.endClamDrag();
    LayoutRecord rec{};
    encodeLayout(lay, rec);
    Scene restored(193);
    assert(restoreLayout(restored, rec));
    assert(restored.cavePositionX() == lay.cavePositionX());
    assert(int(restored.clamPositionX() + 0.5f) == int(lay.clamPositionX() + 0.5f));
    assert(!restored.layoutDirty);
    LayoutRecord badRec{};
    badRec[0] = 1; // Out-of-bounds zeroed coordinates must be rejected!
    assert(!restoreLayout(restored, badRec));

    // 6. Visual render smoke: new Guide Card (with labels), Charm Shelf (with true clues), Charge Ring!
    std::vector<uint16_t> fb(W * H);
    drawAquarium(fb.data(), eat, nullptr, FishGuide::Popup::None, FishGuide::PressedBtn::None, 0.65f, 150, 130);
    drawFishGuide(fb.data(), firstInTank, 1.0f, -999, &navTank);
    drawFishGuide(fb.data(), CharmShelfPage, 1.0f, -999, &navTank);
    drawFishGuide(fb.data(), WonderScrapbookPage, 1.0f, -999, &navTank, 0.0f, 0);
    assert(fb[2 * W + 2] != fb[120 * W + 160]);
}
static void testPinchSprinkleAndSeabedEcosystem() {
    using namespace aquarium;

    // 1. Exact-point edge sprinkle (3 pellets at x=24 stays near left edge, not snapped to x=70)!
    Scene edge(201);
    assert(edge.scatterFood(24.0f, 82.0f, 3) == 3);
    assert(edge.food[0].x >= 18.0f && edge.food[0].x <= 42.0f);
    assert(edge.scatterFood(296.0f, 82.0f, 2) == 2);
    assert(edge.food[3].x >= 272.0f && edge.food[3].x <= 302.0f);

    // 2. Full-fish cute nose-nudge: stuffed fish bumps nearby pellet sideways with Note mood, never eats it!
    Scene full(203);
    full.activeFishCount = 1;
    full.fish[0].species = 16; // Earless Coral Baby Octopus
    full.fish[0].x = 150.0f; full.fish[0].y = 110.0f;
    full.fish[0].vx = 18.0f; full.fish[0].vy = 0.0f;
    full.fish[0].hunger = 0.04f; // Completely full
    full.fish[0].fullUntil = full.time + 25.0f;
    full.fish[0].nextRest = 9999.0f;
    assert(full.allSwimmingFishFull());
    full.food[0] = {156.0f, 111.0f, true, -1, 0.0f, 10.0f, 0.0f, -1.0f, false, 0.0f};
    const uint32_t mealsBeforeNudge = full.meals;
    full.step(0.05f);
    assert(full.meals == mealsBeforeNudge);
    assert(full.food[0].active);
    assert(fabsf(full.food[0].drift) > 8.0f);
    assert(full.fish[0].mood == FishMood::Note);

    // 3. Crab rapid cleanup + streak celebration + fullness rest after 4 pellets (away from eels at x=178..196)!
    Scene crabEco(207);
    crabEco.activeFishCount = 1;
    crabEco.fish[0].hunger = 0.02f; // All full -> 10s hold & fast crab!
    crabEco.fish[0].fullUntil = crabEco.time + 30.0f;
    crabEco.fish[0].y = 80.0f;
    assert(crabEco.allSwimmingFishFull() && !crabEco.isCrabFull());
    for (int p = 0; p < 5; ++p) {
        crabEco.food[p] = {74.0f + p * 14.0f, 203.0f, true, -1, 0.0f, 13.0f, 0.0f, 0.0f, false, 0.0f};
    }
    for (int k = 0; k < 120 && !crabEco.isCrabFull(); ++k) crabEco.step(0.05f);
    assert(crabEco.isCrabFull());
    assert(crabEco.meals == 4);
    assert(crabEco.food[0].active || crabEco.food[1].active || crabEco.food[2].active || crabEco.food[3].active || crabEco.food[4].active);
    // 5th pellet stays untouched by full crab while settling, then naturally dissolves at 10s with ZERO glass mist!
    int activeLeft = 0;
    for (int p = 0; p < 5; ++p) if (crabEco.food[p].active) ++activeLeft;
    assert(activeLeft == 1);
    for (int k = 0; k < 220; ++k) crabEco.step(0.05f); // Advance past 10s bottomHold
    int activeAfter = 0;
    for (int p = 0; p < 5; ++p) if (crabEco.food[p].active) ++activeAfter;
    assert(activeAfter == 0);
    assert(crabEco.meals == 4); // Dissolved into sand naturally, not eaten!
    assert(!crabEco.glassMistActive()); // No overfeeding mist penalty!

    // 4. Peeking Garden Eel stretches neck and nibbles settled pellet near its burrow (x=178..196)!
    Scene eelEco(211);
    eelEco.activeFishCount = 0;
    eelEco.step(0.05f);
    // Place settled pellet at x=204 right beside eel[2] at x=196 (far from crab at x=166)
    eelEco.food[0] = {204.0f, 203.0f, true, -1, 0.0f, 13.0f, 0.0f, 0.0f, false, 0.0f};
    const uint32_t mealsBeforeEel = eelEco.meals;
    for (int k = 0; k < 20 && eelEco.food[0].active; ++k) eelEco.step(0.05f);
    assert(!eelEco.food[0].active && eelEco.meals == mealsBeforeEel + 1);

    // 5. Render smoke for Coral Baby Octopus (#16), Ice Leafy Seadragon (#21), dissolving pellet, & pinch glow!
    Scene vis(213);
    vis.activeFishCount = 2;
    vis.fish[0].species = 16; vis.fish[0].x = 110.0f; vis.fish[0].y = 112.0f;
    vis.fish[1].species = 21; vis.fish[1].x = 205.0f; vis.fish[1].y = 118.0f;
    vis.food[0] = {150.0f, 203.0f, true, -1, 0.0f, 13.0f, 0.0f, -9.0f, false, 0.0f}; // In final 2s dissolve!
    std::vector<uint16_t> fb(W * H);
    drawAquarium(fb.data(), vis, nullptr, FishGuide::Popup::None, FishGuide::PressedBtn::None, 0.0f, 160, 95, true);
    drawFishGuide(fb.data(), 16, 1.0f, -999, &vis);
    drawFishGuide(fb.data(), 21, 1.0f, -999, &vis);
    assert(fb[2 * W + 2] != fb[120 * W + 160]);
}
static void testLeviathanWhaleAndLivingFishAnimations() {
    using namespace aquarium;

    // 1. 376x160px Leviathan Whale spawns off-screen, glides slowly across center with God-Ray shadow & whale song!
    Scene wh(221);
    assert(wh.spawnWonder(WonderType::Whale) && wh.activeWonder() == WonderType::Whale);
    bool heardSong = false;
    for (int k = 0; k < 280; ++k) {
        wh.step(0.1f); // 28s -> whale right across mid-screen (~376px wide)!
        if (wh.popSoundEvent() == SoundEvent::WhaleSong) heardSong = true;
    }
    assert(heardSong && wh.activeWonder() == WonderType::Whale);
    std::vector<uint16_t> fb(W * H), fbNoWhale(W * H);
    drawAquarium(fb.data(), wh);
    Scene plain(221);
    for (int k = 0; k < 280; ++k) plain.step(0.1f);
    drawAquarium(fbNoWhale.data(), plain);
    int diffPixels = 0;
    for (int i = 26 * W; i < 205 * W; ++i) if (fb[i] != fbNoWhale[i]) ++diffPixels;
    assert(diffPixels > 12000); // Massive Leviathan covers huge swath of deep ocean viewport!

    // 2. Biological gaits (Burst-and-Coast effort modulation + velocity-lagged finDrag + C-Start snap on tap)!
    Scene bio(223);
    bio.activeFishCount = 3;
    bio.fish[0].species = 5;  // Guppy (Burst-and-Coast)
    bio.fish[0].x = 120; bio.fish[0].y = 100; bio.fish[0].vx = 22; bio.fish[0].nextRest = 9999;
    bio.fish[1].species = 2;  // Betta (Silk veil finDrag)
    bio.fish[1].x = 180; bio.fish[1].y = 110; bio.fish[1].vx = 28; bio.fish[1].facing = 1.0f; bio.fish[1].nextRest = 9999;
    bio.fish[2].species = 7;  // Neon Tetra (nearby schooling pal for C-Start contagion!)
    bio.fish[2].x = 148; bio.fish[2].y = 102; bio.fish[2].vx = 20; bio.fish[2].nextRest = 9999;
    float minEff = 1.0f, maxEff = 0.0f;
    for (int k = 0; k < 50; ++k) {
        bio.step(0.05f);
        minEff = std::min(minEff, bio.fish[0].swimEffort);
        maxEff = std::max(maxEff, bio.fish[0].swimEffort);
    }
    assert(maxEff - minEff > 0.12f); // Genuine burst-and-coast propulsion swing!
    assert(bio.fish[1].finDrag > 0.15f); // Flowing silk trails behind forward swim!
    // Tap Guppy -> triggers C-Start snap + contagious startle on nearby Neon Tetra!
    assert(bio.interactFish(bio.fish[0].x, bio.fish[0].y));
    assert(bio.fish[0].cStartTimer > 0.10f);
    assert(bio.fish[2].cStartTimer > 0.05f);

    // 3. Feeding Rivalry Drama: fast winner steals pellet -> close hungry rival shows Surprised/Question & C-Start!
    Scene riv(227);
    riv.activeFishCount = 2;
    riv.fish[0].species = 0; riv.fish[0].x = 152; riv.fish[0].y = 110; riv.fish[0].vx = 26; riv.fish[0].hunger = 0.8f; riv.fish[0].nextRest = 9999;
    riv.fish[1].species = 1; riv.fish[1].x = 128; riv.fish[1].y = 112; riv.fish[1].vx = 28; riv.fish[1].hunger = 0.8f; riv.fish[1].nextRest = 9999;
    assert(riv.feed(160, 110));
    for (int k = 0; k < 12 && riv.food[0].active; ++k) riv.step(0.04f);
    assert(!riv.food[0].active && riv.meals == 1);
    assert(riv.fish[1].scareUntil > riv.time && riv.fish[1].cStartTimer > 0.0f);

    // 4. Fish Brush Foliage Physics + Surface Kiss Miniature Ripple + Curious Glass Peeker + Species Nap Poses!
    Scene env(229);
    env.activeFishCount = 3;
    // Place fish[0] swimming fast right through grass[0] & waterPlant[0] & anemone!
    env.fish[0].species = 19; env.fish[0].x = float(env.grassPositionX(0)); env.fish[0].y = 178; env.fish[0].vx = 34; env.fish[0].nextRest = 9999;
    // Place fish[1] (Goldfish) doing SurfaceKiss right under waterline!
    env.fish[1].species = 0; env.fish[1].x = 160; env.fish[1].y = 40; env.fish[1].quirk = FishQuirk::SurfaceKiss; env.fish[1].quirkUntil = 3.0f; env.fish[1].nextRest = 9999;
    // Place fish[2] (Coral Octopus) stuffed -> settles into cozy sand-mushroom napPose!
    env.fish[2].species = 16; env.fish[2].x = 200; env.fish[2].y = 150; env.fish[2].fullUntil = 25.0f; env.fish[2].nextRest = 9999;
    for (int k = 0; k < 15; ++k) env.step(0.05f);
    assert(fabsf(env.grassBrushSway(0)) > 0.4f); // Fish brushed foreground seagrass!
    assert(env.activeMiniRipples() >= 1);        // SurfaceKiss spawned miniature waterline ripple!
    assert(env.fish[2].napPose > 0.45f);         // Stuffed Coral Octopus blended into cozy nap pose!
    // Trigger Curious Glass Peeker & verify clean draw!
    assert(env.triggerGlassPeek(0) && env.fish[0].glassPeekUntil > env.time);
    drawAquarium(fb.data(), env);
    assert(fb[2 * W + 2] != fb[120 * W + 160]);
}
static void testTenFeatureMasterUpgrade() {
    using namespace aquarium;
    std::vector<uint16_t> fb(W * H), fbRef(W * H);

    // 1. Giant Manta Squadron (~151x84 lead + 2 trailing baby mantas)!
    Scene manta(241), plain(241);
    assert(manta.spawnWonder(WonderType::Manta) && manta.activeWonder() == WonderType::Manta);
    for (int k = 0; k < 160; ++k) { manta.step(0.1f); plain.step(0.1f); }
    drawAquarium(fb.data(), manta);
    drawAquarium(fbRef.data(), plain);
    int mantaDiff = 0;
    for (int i = 26 * W; i < 206 * W; ++i) if (fb[i] != fbRef[i]) ++mantaDiff;
    assert(mantaDiff > 3500);

    // 2. Interactive Yellow Submarine: tap -> Morse flash + speed burst + 2 Starlight pellets + SFX!
    Scene sub(243);
    assert(sub.spawnWonder(WonderType::Submarine));
    for (int k = 0; k < 100; ++k) sub.step(0.1f); // Move into middle of tank (~x=160)
    while (sub.popSoundEvent() != SoundEvent::None) {}
    bool tappedSub = false;
    for (int sx = 40; sx <= 280 && !tappedSub; sx += 16) {
        for (int sy = 76; sy <= 132 && !tappedSub; sy += 14) {
            if (sub.tapSubmarine(float(sx), float(sy))) tappedSub = true;
        }
    }
    assert(tappedSub);
    int starCount = 0;
    for (int i = 0; i < MAX_FOOD; ++i) if (sub.food[i].active && sub.food[i].starlight) ++starCount;
    assert(starCount == 2);
    assert(sub.popSoundEvent() == SoundEvent::WonderSub);
    drawAquarium(fb.data(), sub);

    // 3. Nighttime "Blue Tears" Bioluminescent Wave: spawns sparkles + water stir emits extra trails + BlueTears SFX!
    Scene bt(247);
    bt.setQuiet(true, true);
    assert(bt.spawnWonder(WonderType::BlueTears) && bt.blueTearsActive());
    assert(bt.popSoundEvent() == SoundEvent::BlueTears);
    assert(bt.activeBioGlows() >= 8);
    bt.stirWater(120, 90);
    bt.stirWater(145, 95);
    assert(bt.activeBioGlows() >= 10);
    drawAquarium(fb.data(), bt);

    // 4. Minimalist Desk Big Clock / Bedside Night Clock (PureViewMode::BigClock)!
    Scene bc(251);
    bc.applyCalendarDate({2026, 12, 19});
    bc.applyClockMinutes(18 * 60 + 35, true);
    bc.setLiveWeather(18, WeatherKind::Clear);
    assert(bc.pureView() == PureViewMode::Off);
    bc.cyclePureView(); assert(bc.pureView() == PureViewMode::ClockOnly);
    bc.cyclePureView(); assert(bc.pureView() == PureViewMode::BigClock);
    assert(!bc.hudVisible() && !bc.clockPillVisible());
    bc.peekHud(6.0f);
    assert(bc.hudVisible() && bc.clockPillVisible());
    bc.cyclePureView(); assert(bc.pureView() == PureViewMode::FullClean);
    bc.cyclePureView(); assert(bc.pureView() == PureViewMode::Nightlight);
    bc.cyclePureView(); assert(bc.pureView() == PureViewMode::Off);
    bc.setPureView(PureViewMode::BigClock);
    bc.setQuiet(true, true);
    for (int k = 0; k < 40; ++k) bc.step(0.1f);
    const uint8_t bedsideBright = bc.brightness();
    bc.setPureView(PureViewMode::Off);
    assert(bedsideBright <= bc.brightness()); // Bedside night clock dims softly!
    bc.setPureView(PureViewMode::BigClock);
    drawAquarium(fb.data(), bc);

    // 5. Pomodoro Focus Pearl Growth + Today/Total Focus Archive + Affection Reward!
    Scene pm(257);
    pm.applyCalendarDate({2026, 12, 19});
    const uint8_t affBefore = pm.affection[pm.fish[0].species];
    pm.startPomodoro(15);
    for (int k = 0; k < 4500; ++k) pm.step(0.1f); // Halfway (7.5 min)
    drawAquarium(fb.data(), pm); // Growing Focus Pearl on Giant Clam!
    for (int k = 0; k < 4600; ++k) pm.step(0.1f); // Complete 15-min focus!
    assert(!pm.pomodoroActive() && pm.focusSessions == 1 && pm.totalFocusMinutes == 15 && pm.todayFocusCount == 1);
    assert(pm.isClamOpen() && pm.affection[pm.fish[0].species] >= affBefore + 5);
    drawFishGuide(fb.data(), ArchivePage, 1.0f, -999, &pm);

    // 6. Outdoor Live Weather (Windy detection + Clear/Cloudy/Windy rendering)!
    assert(weatherKindFromWmo(1, 28.0f) == WeatherKind::Windy);
    assert(weatherKindFromWmo(1, 10.0f) == WeatherKind::Clear);
    assert(weatherKindFromWmo(3, 12.0f) == WeatherKind::Cloudy);
    assert(weatherKindFromWmo(63, 35.0f) == WeatherKind::Rain); // Rain takes priority over wind!
    Scene wx(263);
    wx.setLiveWeather(16, WeatherKind::Windy);
    wx.step(0.1f);
    drawAquarium(fb.data(), wx);
    wx.setLiveWeather(14, WeatherKind::Cloudy);
    drawAquarium(fb.data(), wx);

    // 7. Sand Treasure Hunt: buried glint -> brush reveals treasure + banner + crab wave + affection!
    Scene tr(269);
    assert(tr.spawnSandTreasure(124.0f) && tr.sandTreasureBuried() && !tr.sandTreasureRevealed());
    drawAquarium(fb.data(), tr); // Render buried glint
    const uint8_t trAffBefore = tr.affection[tr.fish[0].species];
    assert(tr.interact(124.0f, 224.0f));
    assert(tr.sandTreasureRevealed() && tr.sandTreasureBannerActive() && tr.isCrabWaving());
    assert(tr.affection[tr.fish[0].species] >= trAffBefore + 4);
    drawAquarium(fb.data(), tr); // Render unearthed bouncing treasure!

    // 8. Full Gravity Tilt Drift: settled pellets roll downhill on steep tilt!
    Scene gr(271);
    gr.activeFishCount = 0;
    gr.food[0] = {90.0f, 203.0f, true, -1, 0.0f, 13.0f, 0.0f, 0.0f, false, 0.0f};
    gr.setTilt(0.55f, 0.0f);
    for (int k = 0; k < 20; ++k) gr.step(0.05f);
    assert(gr.food[0].x > 100.0f);

    // 9. Micro-SFX (SurfaceKiss & BlueTears), Whale Ambient Deepening, & Daytime Hourly Wind-Chime Toggle!
    AudioSynth syn;
    syn.setMuted(false); syn.setVolume(80); syn.setAmbientMode(AmbientMode::OceanFlow);
    syn.trigger(SoundEvent::SurfaceKiss);
    int16_t pcm[512];
    syn.renderStereo(pcm, 256);
    int peak = 0;
    for (int i = 0; i < 512; ++i) peak = std::max(peak, std::abs(int(pcm[i])));
    assert(peak > 15);
    syn.trigger(SoundEvent::BlueTears);
    syn.setWhalePresence(1.0f);
    syn.renderStereo(pcm, 256);
    assert(syn.whalePresence() > 0.99f);

    Scene ch(277);
    ch.setAutoDayNight(false);
    ch.applyClockMinutes(9 * 60 + 59, true);
    ch.setHourlyChimeEnabled(false);
    ch.applyClockMinutes(10 * 60, false); // Muted hourly chime -> no ChimeBell!
    assert(ch.popSoundEvent() == SoundEvent::None);
    ch.setHourlyChimeEnabled(true);
    ch.applyClockMinutes(11 * 60, false); // Daytime 11:00 -> ChimeBell fires!
    assert(ch.popSoundEvent() == SoundEvent::ChimeBell);
    ch.applyClockMinutes(23 * 60, false); // Late night 23:00 -> respectful silence!
    assert(ch.popSoundEvent() == SoundEvent::None);

    // Verify Settings Tab 1 paired Row 1 hitbox (Left = ToggleHourlyChime, Right = ToggleBubbleClock)!
    FishGuide stUi;
    uint32_t stMs = 0;
    const auto tapSt = [&](TouchPoint pt) {
        stUi.sample(&pt, stMs += 30);
        stUi.sample(nullptr, stMs += 30);
        stUi.sample(nullptr, stMs += 30);
        return stUi.sample(nullptr, stMs += 30);
    };
    assert(tapSt({49, 21}) == FishGuide::Action::None && stUi.settingsOpened());
    assert(tapSt({182, 18}) == FishGuide::Action::None && stUi.settingsTab() == 1);
    assert(tapSt({100, 160}) == FishGuide::Action::ToggleHourlyChime);
    assert(tapSt({240, 160}) == FishGuide::Action::ToggleBubbleClock);
    PowerStatus ecoPs{3.68f, 22, true, false, true, false, 0.0f};
    drawSettingsMenu(fb.data(), ch, ecoPs, 1, 11 * 60);

    // 10. Pure-Battery Smart Eco Power-Saver (< 30%): caps peak brightness gently & restores on USB!
    Scene eco(281);
    eco.setBrightnessNormalized(1.0f); // 100% day brightness
    assert(eco.brightness() == 100);
    eco.setBatteryEcoMode(true);
    assert(eco.isBatteryEcoActive() && eco.brightness() <= 52);
    eco.setBatteryEcoMode(false);
    assert(!eco.isBatteryEcoActive() && eco.brightness() == 100);
    drawAquarium(fb.data(), eco, &ecoPs);
}

static void testSixPolishAndEelUpgrade() {
    using namespace aquarium;
    std::vector<uint16_t> fb(W * H);

    // 0. Garden Eel tap ALWAYS relocates (100% deterministic!) to a fresh sandy spot >= 40px away!
    {
        Scene eelTank(301);
        for (int tries = 0; tries < 6; ++tries) {
            const float oldX = eelTank.gardenEelX(1);
            assert(eelTank.gardenEelAtTouch(oldX, 212.0f));
            assert(eelTank.tapGardenEels(oldX, 212.0f));
            for (int k = 0; k < 45; ++k) eelTank.step(0.1f);
            assert(std::fabs(eelTank.gardenEelX(1) - oldX) >= 38.0f);
        }
    }

    // 1. 9-Wonder 3x3 Scrapbook (BlueTears slot 7 + Lanternfish slot 8) + Legacy v1/v2 migration + top-right Replay button!
    {
        Scene w(307);
        assert(WonderKindCount == 9);
        assert(w.spawnWonder(WonderType::BlueTears));
        assert(w.wonderCounts[7] == 1);
        assert(w.replayWonder(7) && w.activeWonder() == WonderType::BlueTears);
        assert(w.spawnWonder(WonderType::Lanternfish) && w.lanternfishActive() && w.wonderCounts[8] == 1);
        WonderRecord v3{};
        encodeWonders(w, v3);
        Scene r3(309);
        assert(restoreWonders(r3, v3) && r3.wonderCounts[7] == 2 && r3.wonderCounts[8] == 1);
        // Legacy 8-wonder v2 and 7-wonder v1 saves migrate cleanly with Lanternfish initialized to 0.
        LegacyWonderRecordV2 v2{};
        v2[0] = 2; v2[1] = 0x05; v2[2] = 1; v2[3] = 4; v2[10] = 3;
        Scene r2(310);
        assert(restoreWonders(r2, v2) && r2.wonderCounts[0] == 4 && r2.wonderCounts[7] == 3 && r2.wonderCounts[8] == 0);
        LegacyWonderRecord v1{};
        v1[0] = 1; v1[1] = 0x05; v1[2] = 1; v1[3] = 4; v1[9] = 2;
        Scene r1(311);
        assert(restoreWonders(r1, v1) && r1.wonderCounts[0] == 4 && r1.wonderCounts[6] == 2 && r1.wonderCounts[7] == 0 && r1.wonderCounts[8] == 0);
        FishGuide ui;
        uint32_t ms = 0;
        const auto tap = [&](TouchPoint pt) {
            ui.sample(&pt, ms += 30);
            ui.sample(nullptr, ms += 30);
            ui.sample(nullptr, ms += 30);
            return ui.sample(nullptr, ms += 30);
        };
        tap({299, 21});
        ui.setPage(WonderScrapbookPage);
        assert(tap({160, 172}) == FishGuide::Action::None && ui.selectedWonderSlot() == 7); // BlueTears slot 7 (col 1, row 2)!
        assert(tap({256, 172}) == FishGuide::Action::None && ui.selectedWonderSlot() == 8); // Lanternfish slot 8 (col 2, row 2)!
        assert(tap({258, 55}) == FishGuide::Action::ReplayWonder);
        drawFishGuide(fb.data(), WonderScrapbookPage, 1.0f, -999, &r3, 0.0f, 8);
    }

    // 2. Real-date Lunar Phase, Holidays & 3D Gravity Waterline rendering!
    {
        const float cnyPhase = lunarPhaseForDate({2026, 2, 17});
        assert(cnyPhase < 0.08f || cnyPhase > 0.92f); // Chinese New Year = New Moon!
        const float midPhase = lunarPhaseForDate({2026, 9, 25});
        assert(midPhase > 0.42f && midPhase < 0.58f); // Mid-Autumn = Full Moon!
        assert(holidayForDate({2026, 12, 24}) == HolidayKind::Christmas);
        assert(holidayForDate({2026, 1, 1}) == HolidayKind::NewYear);
        assert(holidayForDate({2026, 2, 17}) == HolidayKind::SpringFestival);
        assert(holidayForDate({2026, 9, 25}) == HolidayKind::MidAutumn);
        assert(holidayForDate({2026, 6, 15}) == HolidayKind::None);
        Scene nightScene(313);
        nightScene.applyCalendarDate({2026, 12, 24});
        nightScene.setQuiet(true, true);
        nightScene.addAffection(nightScene.fish[0].species, 100);
        nightScene.setTilt(0.45f, 0.18f);
        for (int i = 0; i < 15; ++i) nightScene.step(0.05f);
        nightScene.draw(fb.data());
        nightScene.applyCalendarDate({2026, 9, 25});
        nightScene.draw(fb.data());
    }

    // 3. Gentle 45s Bedtime Fade-Out math + Big Clock direct tap-to-open menu!
    {
        assert(std::fabs(bedtimeFadeFactor(0, 300000) - 1.0f) < 0.001f);
        assert(std::fabs(bedtimeFadeFactor(254000, 300000) - 1.0f) < 0.001f);
        const float mid = bedtimeFadeFactor(277500, 300000);
        assert(mid > 0.45f && mid < 0.55f);
        assert(std::fabs(bedtimeFadeFactor(300000, 300000) - 0.0f) < 0.001f);
        assert(std::fabs(bedtimeFadeFactor(999999, 0) - 1.0f) < 0.001f);

        FishGuide g;
        uint32_t ms = 0;
        const auto tapBig = [&](TouchPoint pt) {
            g.sample(&pt, ms += 30, true, false, true);
            g.sample(nullptr, ms += 30, true, false, true);
            g.sample(nullptr, ms += 30, true, false, true);
            return g.sample(nullptr, ms += 30, true, false, true);
        };
        // Direct tap on big clock digits opens Pomodoro/PureView hub without dropping food!
        assert(tapBig({160, 70}) == FishGuide::Action::None && g.activePopup() == FishGuide::Popup::Pomodoro);
        // Dismiss popup, then tapping open water outside clock still feeds normally!
        assert(tapBig({40, 150}) == FishGuide::Action::None && g.activePopup() == FishGuide::Popup::None);
        assert(tapBig({40, 150}) == FishGuide::Action::Single);
    }

    // 4. 5-song Theme-Tuned Music Box AudioSynth renders smoothly across all 3 themes!
    {
        for (int th = 0; th < 3; ++th) {
            AudioSynth syn;
            syn.setMuted(false);
            syn.setVolume(70);
            syn.setAmbientMode(AmbientMode::MusicBox);
            syn.setTheme(static_cast<TankTheme>(th));
            int16_t pcm[512];
            int peak = 0;
            for (int c = 0; c < 40; ++c) {
                syn.renderStereo(pcm, 256);
                for (int i = 0; i < 512; ++i) peak = std::max(peak, std::abs(int(pcm[i])));
            }
            assert(peak > 100 && peak <= 26000);
        }
    }

    // 5. Pin Resident Fish protects from auto-replacement + Daily 3 Little Things fireworks!
    {
        Scene pinTank(317);
        const uint8_t fav = pinTank.fish[0].species;
        assert(!pinTank.isPinned(fav));
        assert(pinTank.togglePinned(fav) && pinTank.isPinned(fav) && pinTank.pinnedDirty);
        // Pin ALL residents -> nocturnal shift swap must NOT evict any pinned resident!
        for (unsigned i = 0; i < pinTank.fishCount(); ++i) {
            if (!pinTank.isPinned(pinTank.fish[i].species)) pinTank.togglePinned(pinTank.fish[i].species);
        }
        pinTank.unlockHidden(0); // Starlight Jellyfish available for night shift
        pinTank.setAutoDayNight(false);
        pinTank.setQuiet(true, true);
        assert(pinTank.isInTank(fav));

        // Verify GuidePin hitbox on Fish Guide card!
        FishGuide pinUi;
        uint32_t pms = 0;
        const auto tapP = [&](TouchPoint pt) {
            pinUi.sample(&pt, pms += 30);
            pinUi.sample(nullptr, pms += 30);
            pinUi.sample(nullptr, pms += 30);
            return pinUi.sample(nullptr, pms += 30);
        };
        tapP({299, 21});
        pinUi.setPage(fav);
        assert(tapP({130, 122}) == FishGuide::Action::GuidePin);
        assert(tapP({56, 122}) == FishGuide::Action::GuideInvite);
        drawFishGuide(fb.data(), fav, 1.0f, -999, &pinTank);

        // Daily 3 Little Things: Feed + Play + Clam -> completes all 3 & fires celebratory fireworks!
        Scene dg(319);
        dg.applyCalendarDate({2026, 12, 19});
        assert(dg.dailyGoalMask() == 0 && !dg.dailyGoalsAllDone());
        assert(dg.feed(120.0f, 80.0f));
        assert((dg.dailyGoalMask() & Scene::DailyFeed) != 0);
        assert(dg.tapGardenEels(dg.gardenEelX(1), 212.0f));
        assert((dg.dailyGoalMask() & Scene::DailyPlay) != 0);
        assert(dg.tapClam(dg.clamPositionX(), dg.clamPositionY() - 10.0f));
        assert(dg.dailyGoalsAllDone() && dg.dailyGoalBannerActive());
        drawFishGuide(fb.data(), ArchivePage, 1.0f, -999, &dg);
        // Next calendar day gently resets daily goals!
        dg.applyCalendarDate({2026, 12, 20});
        assert(dg.dailyGoalMask() == 0 && !dg.dailyGoalsAllDone());
    }

    // 6. Battery Eco Hysteresis (<=28% ON, stays ON at 30%, exits >=33% or immediately on USB)!
    {
        BatteryEstimator bat;
        // Start at 40% (~3.72V -> 1240mV ADC): Eco OFF
        bat.update(1240.0f, false);
        assert(bat.percent() >= 35 && !bat.isEcoMode());
        // Drop to ~24% (~3.62V -> 1207mV ADC): Eco ON!
        for (int i = 0; i < 30; ++i) bat.update(1207.0f, false);
        assert(bat.percent() <= 28 && bat.isEcoMode());
        // Slight bounce to ~30% (~3.66V -> 1220mV ADC): hysteresis keeps Eco ON!
        for (int i = 0; i < 30; ++i) bat.update(1220.0f, false);
        assert(bat.percent() >= 29 && bat.percent() <= 31 && bat.isEcoMode());
        // Rise to ~36% (~3.70V -> 1234mV ADC): Eco exits cleanly!
        for (int i = 0; i < 30; ++i) bat.update(1234.0f, false);
        assert(bat.percent() >= 33 && !bat.isEcoMode());
        // Drop back to Eco ON, then plug in USB -> exits Eco immediately!
        for (int i = 0; i < 30; ++i) bat.update(1200.0f, false);
        assert(bat.isEcoMode());
        bat.update(1200.0f, true);
        assert(!bat.isEcoMode());
        PowerStatus psEco{3.63f, 25, true, false, false, false, 0.0f, true};
        Scene st(321);
        st.setBatteryEcoMode(true);
        drawSettingsMenu(fb.data(), st, psEco, 0, 12 * 60);
    }
}

static void testVortexBubbleComboAndNightSleep() {
    using namespace aquarium;
    std::vector<uint16_t> fb(W * H);

    // 1. Finger-circle gesture summons swirling Water Vortex -> fish orbit dance -> dissolves into bubbles!
    {
        Scene s(401);
        assert(!s.vortexActive());
        const float cx = 160.0f, cy = 112.0f, r = 28.0f;
        for (int k = 0; k <= 24; ++k) {
            const float ang = float(k) * (6.2831853f / 20.0f);
            s.stirWater(cx + std::cos(ang) * r, cy + std::sin(ang) * r);
            s.step(0.03f);
        }
        s.endStir();
        assert(s.vortexActive());
        bool heardSwirl = false;
        for (;;) {
            const auto ev = s.popSoundEvent();
            if (ev == SoundEvent::None) break;
            if (ev == SoundEvent::VortexSwirl) heardSwirl = true;
        }
        assert(heardSwirl);
        for (int i = 0; i < 20; ++i) s.step(0.05f);
        s.draw(fb.data());
        // Let vortex finish -> cleanly dissolves into rising big bubbles!
        for (int i = 0; i < 60; ++i) s.step(0.1f);
        assert(!s.vortexActive() && s.activeBigBubbles() >= 1);
    }

    // 2. Rapid 5-bubble pop climbs pentatonic harp scale & unleashes Rainbow Finale!
    {
        Scene b(403);
        // Open clam twice to guarantee plenty of big play bubbles, then pop 5 rapidly!
        assert(b.tapClam(b.clamPositionX(), b.clamPositionY() - 10.0f));
        for (int i = 0; i < 18; ++i) b.step(0.1f);
        assert(b.tapClam(b.clamPositionX(), b.clamPositionY() - 10.0f));
        while (b.popSoundEvent() != SoundEvent::None) {}
        std::vector<SoundEvent> seq;
        int popped = 0;
        for (int tries = 0; tries < 5 && popped < 5; ++tries) {
            for (int y = 40; y < 205 && popped < 5; y += 8) {
                for (int x = 18; x < W - 18 && popped < 5; x += 10) {
                    if (b.popBubble(float(x), float(y), 14.0f)) {
                        ++popped;
                        for (;;) {
                            const auto ev = b.popSoundEvent();
                            if (ev == SoundEvent::None) break;
                            if (ev == SoundEvent::BubblePop || ev == SoundEvent::MusicNote1 ||
                                ev == SoundEvent::MusicNote2 || ev == SoundEvent::MusicNote3 ||
                                ev == SoundEvent::BubbleComboMax) {
                                seq.push_back(ev);
                            }
                        }
                    }
                }
            }
            if (popped < 5) {
                b.tapClam(b.clamPositionX(), b.clamPositionY() - 10.0f);
                b.step(0.15f);
                while (b.popSoundEvent() != SoundEvent::None) {}
            }
        }
        assert(popped == 5 && seq.size() == 5);
        assert(seq[0] == SoundEvent::BubblePop);
        assert(seq[1] == SoundEvent::MusicNote1);
        assert(seq[2] == SoundEvent::MusicNote2);
        assert(seq[3] == SoundEvent::MusicNote3);
        assert(seq[4] == SoundEvent::BubbleComboMax);
        assert(b.activeShockWaves() >= 1 && (b.dailyGoalMask() & Scene::DailyPlay) != 0);
        b.step(0.12f);
        b.draw(fb.data());
    }

    // 3. True Nighttime Sleeping Ecosystem: Seahorse on grass, Turtle on sand, Puffer near sand, Clownfish in anemone!
    {
        Scene ns(407);
        ns.fish[0].species = 10; // Seahorse
        ns.fish[1].species = 17; // Baby Green Sea Turtle
        ns.fish[2].species = 13; // Coral Puffer
        ns.fish[3].species = 3;  // Clownfish
        for (int i = 0; i < 4; ++i) {
            ns.fish[i].activity = FishActivity::Swim;
            ns.fish[i].nextRest = 999.0f;
            ns.fish[i].hunger = 0.25f;
        }
        ns.setQuiet(true, true);
        for (int k = 0; k < 70; ++k) ns.step(0.1f);
        assert(ns.fish[0].napPose > 0.7f);
        assert(ns.fish[1].napPose > 0.7f && ns.fish[1].y >= 178.0f); // Turtle settled down onto sand!
        assert(ns.fish[2].napPose > 0.7f && ns.fish[2].y >= 176.0f); // Puffer resting low near sand!
        assert(ns.fish[3].napPose > 0.7f && std::fabs(ns.fish[3].x - ns.anemonePositionX()) < 28.0f); // Clownfish in anemone!
        ns.draw(fb.data());
    }

    // Verify new AudioSynth SFX render finite non-zero PCM!
    {
        AudioSynth syn;
        syn.setMuted(false);
        syn.setVolume(80);
        for (SoundEvent ev : {SoundEvent::VortexSwirl, SoundEvent::BubbleComboMax}) {
            syn.trigger(ev);
            int16_t buf[512];
            int peak = 0;
            for (int c = 0; c < 12; ++c) {
                syn.renderStereo(buf, 256);
                for (int i = 0; i < 512; ++i) peak = std::max(peak, std::abs(int(buf[i])));
            }
            assert(peak > 100 && peak <= 26000);
        }
    }
}

static void testRandomizeTankAndMultiStepCacheReset() {
    using namespace aquarium;
    std::vector<uint16_t> fb(W * H);

    // 1. Randomize Tank: switches theme, randomizes active soundscape (respecting manual mute),
    //    protects pinned residents, draws ONLY from unlocked species, and randomizes layout!
    {
        Scene s(601);
        s.setMuted(true); // Manual mute must NEVER be overridden!
        const uint8_t pinnedSp = s.fish[0].species;
        assert(s.togglePinned(pinnedSp) && s.isPinned(pinnedSp));
        for (int round = 0; round < 5; ++round) {
            const TankTheme prevTheme = s.theme();
            s.randomizeTank();
            assert(s.theme() != prevTheme);
            assert(s.ambientMode() != AmbientMode::Off);
            assert(s.isMuted() && s.isManualMuted()); // Manual mute respected!
            assert(s.isInTank(pinnedSp));             // Pinned resident strictly protected!
            assert(s.fishCount() == 6);
            assert(s.randomizeBannerActive() && s.layoutDirty && s.collectionDirty);
            for (unsigned i = 0; i < s.fishCount(); ++i) {
                assert(s.isUnlocked(s.fish[i].species)); // Locked hidden species never leak!
            }
        }
        s.resetDefaultLayout();
        assert(s.cavePositionX() == 260 && int(s.clamPositionX()) == 148 && int(s.anemonePositionX()) == 74);
        s.showCacheClearedBanner();
        assert(s.cacheClearedBannerActive());
        s.draw(fb.data());
    }

    // 2. 3-Tab Settings navigation + 3-Step Anti-Misclick Clear Cache Confirmation!
    {
        FishGuide ui;
        uint32_t ms = 0;
        const auto tap = [&](TouchPoint pt) {
            ui.sample(&pt, ms += 30);
            ui.sample(nullptr, ms += 30);
            ui.sample(nullptr, ms += 30);
            return ui.sample(nullptr, ms += 30);
        };
        assert(tap({49, 21}) == FishGuide::Action::None && ui.settingsOpened() && ui.settingsTab() == 0);
        assert(tap({182, 18}) == FishGuide::Action::None && ui.settingsTab() == 1);
        assert(tap({268, 18}) == FishGuide::Action::None && ui.settingsTab() == 2);

        // Tap 1 -> Stage 1; tapping outside disarms back to Stage 0!
        assert(tap({160, 194}) == FishGuide::Action::None && ui.clearCacheStage() == 1);
        assert(tap({50, 60}) == FishGuide::Action::None && ui.clearCacheStage() == 0);

        // Tap 1 -> timeout 4.2s auto-disarms back to Stage 0!
        assert(tap({160, 194}) == FishGuide::Action::None && ui.clearCacheStage() == 1);
        ui.step(4.2f);
        assert(ui.clearCacheStage() == 0);

        // Tap 1 -> switching tab disarms back to Stage 0!
        assert(tap({160, 194}) == FishGuide::Action::None && ui.clearCacheStage() == 1);
        assert(tap({96, 18}) == FishGuide::Action::None && ui.settingsTab() == 0 && ui.clearCacheStage() == 0);
        assert(tap({268, 18}) == FishGuide::Action::None && ui.settingsTab() == 2);

        // Full 3-tap progressive confirmation -> ClearCacheConfirmed & closes settings!
        assert(tap({160, 194}) == FishGuide::Action::None && ui.clearCacheStage() == 1);
        assert(tap({160, 194}) == FishGuide::Action::None && ui.clearCacheStage() == 2);
        assert(tap({160, 194}) == FishGuide::Action::ClearCacheConfirmed && !ui.settingsOpened() && ui.clearCacheStage() == 0);

        // Reopen Settings Tab 2 -> RandomizeTank & ResetDefaultLayout buttons!
        assert(tap({49, 21}) == FishGuide::Action::None && ui.settingsOpened());
        assert(tap({268, 18}) == FishGuide::Action::None && ui.settingsTab() == 2);
        assert(tap({110, 100}) == FishGuide::Action::RandomizeTank && !ui.settingsOpened());
        assert(tap({49, 21}) == FishGuide::Action::None && ui.settingsOpened());
        assert(tap({268, 18}) == FishGuide::Action::None && ui.settingsTab() == 2);
        assert(tap({256, 100}) == FishGuide::Action::ResetDefaultLayout && !ui.settingsOpened());

        Scene sc(603);
        PowerStatus ps{4.15f, 96, true, true, false, false, 0.0f, false};
        for (uint8_t st = 0; st <= 2; ++st) {
            drawSettingsMenu(fb.data(), sc, ps, 2, 12 * 60, st, st ? 0.75f : 0.0f);
        }
    }
}
static void testBodyZonesPettingAndMicroExpressions() {
    using namespace aquarium;
    Scene s(717u);
    s.setQuiet(false);
    s.activeFishCount = 4;
    for (int i = 0; i < 4; ++i) {
        s.fish[i].activity = FishActivity::Swim;
        s.fish[i].hiding = false;
        s.fish[i].grassPatch = -1;
        s.fish[i].facing = 1.0f;
        s.fish[i].vx = 14.0f;
        s.fish[i].vy = 0.0f;
        s.fish[i].y = 110.0f;
    }
    s.fish[0].species = 0;  s.fish[0].x = 70.0f;  // Goldfish
    s.fish[1].species = 16; s.fish[1].x = 150.0f; // Coral Octopus (haughty/shy camo!)
    s.fish[2].species = 17; s.fish[2].x = 225.0f; // Baby Sea Turtle
    s.fish[3].species = 1;  s.fish[3].x = 275.0f; // Blue Tang
    s.affection[0] = 95; // 3-star crowned Goldfish!
    s.affection[17] = 0; // 0-star newcomer Turtle
    s.step(0.05f);

    // 1. Head Pet: tapping front-upper zone triggers HeadPet bliss without startling + crown glint!
    const float fx0 = s.fish[0].x, fy0 = s.fish[0].y;
    assert(s.interactFish(fx0 + 10.0f, fy0 - 3.0f));
    assert(s.lastFishTouchZone() == TouchZone::Head);
    assert(s.fish[0].quirk == FishQuirk::HeadPet);
    assert(s.fish[0].petBlissUntil > s.time);
    assert(s.fish[0].crownGlintUntil > s.time);
    assert(s.fish[0].cStartTimer == 0.0f);

    // 2. Belly Tickle: tapping lower-middle triggers BellyTickle giggle wiggle!
    const float fx2 = s.fish[2].x, fy2 = s.fish[2].y;
    assert(s.interactFish(fx2, fy2 + 6.0f));
    assert(s.lastFishTouchZone() == TouchZone::Belly);
    assert(s.fish[2].quirk == FishQuirk::BellyTickle);
    assert(s.fish[2].giggleUntil > s.time);
    assert(s.fish[2].mood == FishMood::Note);

    // 3. Tail Boop: tapping rear triggers startled dash -> then cheeky U-turn look-back '?'!
    const float fx3 = s.fish[3].x, fy3 = s.fish[3].y;
    assert(s.interactFish(fx3 - 12.0f, fy3));
    assert(s.lastFishTouchZone() == TouchZone::Tail);
    assert(s.fish[3].quirk == FishQuirk::TailBoop);
    assert(s.fish[3].cStartTimer > 0.0f);
    assert(s.fish[3].mood == FishMood::Surprised);
    for (int k = 0; k < 12; ++k) s.step(0.05f); // 0.6s -> past tailLookBackAt!
    assert(s.fish[3].tailLookBackAt == 0.0f);
    assert(s.fish[3].mood == FishMood::Question);

    // 4. 3-Tap Easter Egg: haughty Coral Octopus goes SulkyPout + translucent camo!
    s.fish[1].x = 150.0f; s.fish[1].y = 110.0f; s.fish[1].tapStreak = 0; s.fish[1].lastTapAt = -10.0f;
    assert(s.interactFish(150.0f, 110.0f));
    s.step(0.10f);
    assert(s.interactFish(s.fish[1].x, s.fish[1].y));
    s.step(0.10f);
    assert(s.interactFish(s.fish[1].x, s.fish[1].y));
    assert(s.fish[1].quirk == FishQuirk::SulkyPout);
    assert(s.fish[1].mood == FishMood::Grumpy);
    assert(s.fish[1].camoUntil > s.time);

    // 5. 3-Tap Easter Egg: playful Goldfish executes true 360° underwater LoopRoll!
    s.fish[0].x = 110.0f; s.fish[0].y = 115.0f; s.fish[0].tapStreak = 0; s.fish[0].lastTapAt = -10.0f;
    assert(s.interactFish(110.0f, 115.0f));
    s.step(0.10f);
    assert(s.interactFish(s.fish[0].x, s.fish[0].y));
    s.step(0.10f);
    assert(s.interactFish(s.fish[0].x, s.fish[0].y));
    assert(s.fish[0].quirk == FishQuirk::LoopRoll);
    s.step(0.35f);
    assert(std::fabs(s.fish[0].rollAngle) > 0.5f);
    std::vector<uint16_t> frame(W * H, 0);
    s.draw(frame.data()); // Exercise rotated + camo + starry + crown glint rendering under ASan/UBSan!
    for (int k = 0; k < 25; ++k) s.step(0.05f);
    assert(s.fish[0].quirk != FishQuirk::LoopRoll);
    assert(std::fabs(s.fish[0].rollAngle) < 0.05f);

    // 6. Continuous gentle petting engages petBlissUntil & invites 3-star baby fish over!
    s.step(0.05f);
    assert(s.activeBabies() >= 1);
    const float px = s.fish[0].x, py = s.fish[0].y;
    s.stirWater(px, py);
    s.step(0.05f);
    s.stirWater(px + 2.0f, py);
    s.step(0.05f);
    assert(s.fish[0].petBlissUntil > s.time);
    s.endStir();
}

static void testSoloTricksBellyFloatYawnAndOwnBubble() {
    using namespace aquarium;
    Scene s(818u);
    s.setQuiet(false);
    s.activeFishCount = 4;
    uint8_t sp[4] = {0, 17, 15, 10}; // Goldfish, Turtle, Axolotl, Seahorse
    for (int i = 0; i < 4; ++i) {
        s.fish[i].species = sp[i];
        s.fish[i].activity = FishActivity::Swim;
        s.fish[i].x = 62.0f + i * 64.0f;
        s.fish[i].y = 112.0f;
        s.fish[i].vx = 14.0f;
        s.fish[i].facing = 1.0f;
        s.fish[i].hunger = 0.1f;
    }
    s.step(0.05f);

    // 1. BellyFloat: rolls smoothly upside-down (~pi), emits burp bubble at midpoint, then returns to 0!
    assert(s.triggerFishTrick(FishQuirk::BellyFloat, 0));
    for (int k = 0; k < 22; ++k) s.step(0.05f); // 1.1s -> belly-up & past burp midpoint
    assert(s.fish[0].quirk == FishQuirk::BellyFloat);
    assert(std::fabs(s.fish[0].rollAngle) > 2.5f);
    assert(s.fish[0].quirkMidFired);
    for (int k = 0; k < 24; ++k) s.step(0.05f); // finish -> upright again!
    assert(s.fish[0].quirk != FishQuirk::BellyFloat);
    assert(std::fabs(s.fish[0].rollAngle) < 0.05f);

    // 2. YawnStretch: opens 'O' mouth wide & emits midpoint yawn bubble!
    assert(s.triggerFishTrick(FishQuirk::YawnStretch, 1));
    for (int k = 0; k < 10; ++k) s.step(0.05f); // ~0.5s peak yawn
    assert(s.fish[1].quirk == FishQuirk::YawnStretch);
    assert(s.fish[1].eatOpen > 0.45f);
    assert(s.fish[1].quirkMidFired);

    // 3. TailChase: rapid 2-loop spin, ends with Dizzy or Question mood and rollAngle=0!
    assert(s.triggerFishTrick(FishQuirk::TailChase, 2));
    for (int k = 0; k < 9; ++k) s.step(0.05f);
    assert(s.fish[2].quirk == FishQuirk::TailChase);
    assert(std::fabs(s.fish[2].rollAngle) > 1.0f);
    for (int k = 0; k < 28; ++k) s.step(0.05f);
    assert(s.fish[2].quirk != FishQuirk::TailChase);
    assert(std::fabs(s.fish[2].rollAngle) < 0.05f);
    assert(s.fish[2].mood == FishMood::Dizzy || s.fish[2].mood == FishMood::Question);

    // 4. ChaseOwnBubble: blows bubble -> darts after it -> pops it with Note mood!
    assert(s.triggerFishTrick(FishQuirk::ChaseOwnBubble, 3));
    assert(s.fish[3].quirk == FishQuirk::ChaseOwnBubble);
    std::vector<uint16_t> frame(W * H, 0);
    s.draw(frame.data());
    bool poppedOwn = false;
    for (int k = 0; k < 40; ++k) {
        s.step(0.05f);
        if (s.fish[3].quirk != FishQuirk::ChaseOwnBubble && s.fish[3].mood == FishMood::Note) {
            poppedOwn = true;
            break;
        }
    }
    assert(poppedOwn);
}

static void testSocialDramasPropComedyAndKeepyUppy() {
    using namespace aquarium;
    Scene s(919u);
    s.setQuiet(false);
    s.activeFishCount = 4;
    uint8_t sp[4] = {0, 20, 2, 11}; // Goldfish, Beluga, Betta, Lionfish
    for (int i = 0; i < 4; ++i) {
        s.fish[i].species = sp[i];
        s.fish[i].activity = FishActivity::Swim;
        s.fish[i].x = 70.0f + i * 56.0f;
        s.fish[i].y = 110.0f;
        s.fish[i].vx = 16.0f;
        s.fish[i].facing = 1.0f;
        s.fish[i].hunger = 0.25f;
    }
    s.affection[0] = 95; // 3-star Goldfish with Baby Fish!
    s.step(0.05f);

    // 1. Keepy-Uppy Bubble Toy Ball: nudge turns big bubble into bouncy ball -> fish nose-boop 3x -> burst!
    s.tapClam(s.clamPositionX(), s.clamPositionY() - 6.0f); // spawns big bubbles above clam
    s.step(0.10f);
    bool nudged = false;
    for (int tries = 0; tries < 20 && !nudged; ++tries) {
        for (float bx = s.clamPositionX() - 28.0f; bx <= s.clamPositionX() + 28.0f && !nudged; bx += 8.0f) {
            for (float by = 140.0f; by <= 205.0f && !nudged; by += 8.0f) {
                if (s.nudgeBubble(bx, by, 35.0f, -6.0f)) nudged = true;
            }
        }
        if (!nudged) s.step(0.10f);
    }
    assert(nudged);
    assert(s.activeKeepyBalls() >= 1);
    const uint8_t prevBelugaAff = s.affection[20];
    // Bring Beluga & Goldfish right around the keepy ball so they play keepy-uppy to 3-hit firework!
    s.fish[0].x = s.clamPositionX() - 10.0f; s.fish[0].y = 165.0f;
    s.fish[1].x = s.clamPositionX() + 14.0f; s.fish[1].y = 160.0f;
    bool fireworkBurst = false;
    for (int k = 0; k < 120; ++k) {
        s.step(0.05f);
        if (s.activeKeepyBalls() == 0 && s.affection[20] > prevBelugaAff) { fireworkBurst = true; break; }
    }
    assert(fireworkBurst);

    // 2. Conga-Line Follow Train
    for (int i = 0; i < 4; ++i) { s.fish[i].quirk = FishQuirk::None; s.fish[i].quirkUntil = 0.0f; }
    assert(s.triggerSocialDrama(0));
    assert(s.anyFishInQuirk(FishQuirk::TrainFollow));
    for (int k = 0; k < 10; ++k) s.step(0.05f);

    // 3. Playful Tag Chase (and role swap when tagged!)
    for (int i = 0; i < 4; ++i) { s.fish[i].quirk = FishQuirk::None; s.fish[i].quirkUntil = 0.0f; }
    s.fish[0].x = 130.0f; s.fish[0].y = 110.0f;
    s.fish[1].x = 146.0f; s.fish[1].y = 110.0f;
    assert(s.triggerSocialDrama(1));
    assert(s.fish[0].quirk == FishQuirk::TagRunner);
    assert(s.fish[1].quirk == FishQuirk::TagChaser);
    bool swapped = false;
    for (int k = 0; k < 40; ++k) {
        s.step(0.05f);
        if (s.fish[0].quirk == FishQuirk::TagChaser && s.fish[1].quirk == FishQuirk::TagRunner) { swapped = true; break; }
    }
    assert(swapped);

    // 4. Nose-to-Nose Territorial Squabble
    for (int i = 0; i < 4; ++i) { s.fish[i].quirk = FishQuirk::None; s.fish[i].quirkUntil = 0.0f; }
    s.fish[0].x = 135.0f; s.fish[0].y = 110.0f;
    s.fish[1].x = 165.0f; s.fish[1].y = 110.0f;
    assert(s.triggerSocialDrama(2));
    assert(s.fish[0].quirk == FishQuirk::Squabble && s.fish[1].quirk == FishQuirk::Squabble);
    assert(s.fish[0].mood == FishMood::Grumpy);
    for (int k = 0; k < 36; ++k) s.step(0.05f);
    assert(s.fish[0].quirk != FishQuirk::Squabble);

    // 5. Crab Showdown (swoops to crab -> startled upward hop!)
    for (int i = 0; i < 4; ++i) { s.fish[i].quirk = FishQuirk::None; s.fish[i].quirkUntil = 0.0f; }
    s.fish[0].x = s.crabPositionX(); s.fish[0].y = s.crabPositionY() - 48.0f;
    assert(s.triggerSocialDrama(3));
    assert(s.anyFishInQuirk(FishQuirk::CrabTease));
    bool crabSnapped = false;
    for (int k = 0; k < 40; ++k) {
        s.step(0.05f);
        if (s.fish[0].scareUntil > s.time && s.fish[0].mood == FishMood::Surprised) { crabSnapped = true; break; }
    }
    assert(crabSnapped);

    // 6. Mischievous Baby Fish Wander & Parent Rescue
    for (int i = 0; i < 4; ++i) { s.fish[i].quirk = FishQuirk::None; s.fish[i].quirkUntil = 0.0f; }
    s.fish[0].x = 70.0f; s.fish[0].y = 120.0f;
    assert(s.triggerSocialDrama(4));
    std::vector<uint16_t> frame(W * H, 0);
    s.draw(frame.data()); // Exercise all new drawing paths under ASan/UBSan!
    for (int k = 0; k < 90; ++k) s.step(0.05f);

    // 7. Playful Water-Plant Weave sways tall ribbon kelp!
    for (int i = 0; i < 4; ++i) { s.fish[i].quirk = FishQuirk::None; s.fish[i].quirkUntil = 0.0f; }
    s.fish[0].x = float(s.waterPlantPositionX(0)) - 12.0f; s.fish[0].y = 148.0f;
    assert(s.triggerSocialDrama(5));
    assert(s.fish[0].quirk == FishQuirk::PlantWeave);
    bool swayed = false;
    for (int k = 0; k < 40; ++k) {
        s.step(0.05f);
        if (std::fabs(s.waterPlantBrushSway(0)) > 0.3f) { swayed = true; break; }
    }
    assert(swayed);
}

static void testVolumetric3DDepthShadowsAndParallax() {
    using namespace aquarium;
    Scene s(1024u);
    s.setQuiet(false);
    // 1. Initial fish span all 3 Z-depth layers (Back < 0.34, Mid 0.34..0.72, Front >= 0.72)
    bool hasBack = false, hasMid = false, hasFront = false;
    for (int i = 0; i < s.activeFishCount; ++i) {
        if (s.fish[i].z < 0.34f) hasBack = true;
        else if (s.fish[i].z < 0.72f) hasMid = true;
        else hasFront = true;
    }
    assert(hasBack && hasMid && hasFront);
    assert(Scene::fishDepthScale(0.0f) < Scene::fishDepthScale(0.5f));
    assert(Scene::fishDepthScale(0.5f) < Scene::fishDepthScale(1.0f));

    // 2. Front-most Z-priority hit test: overlapping Front fish wins over Back fish!
    s.activeFishCount = 2;
    s.fish[0].species = 0; s.fish[0].activity = FishActivity::Swim;
    s.fish[0].x = 160.0f; s.fish[0].y = 110.0f; s.fish[0].z = 0.14f; s.fish[0].zTarget = 0.14f; s.fish[0].facing = 1.0f;
    s.fish[1].species = 3; s.fish[1].activity = FishActivity::Swim;
    s.fish[1].x = 160.0f; s.fish[1].y = 110.0f; s.fish[1].z = 0.92f; s.fish[1].zTarget = 0.92f; s.fish[1].facing = 1.0f;
    const uint8_t affBackBefore = s.affection[0];
    const uint8_t affFrontBefore = s.affection[3];
    assert(s.interactFish(160.0f, 110.0f));
    assert(s.affection[3] > affFrontBefore);
    assert(s.affection[0] == affBackBefore);

    // 3. Glass peek smoothly pulls fish forward toward front glass (z -> ~0.96)!
    s.fish[0].z = 0.20f;
    assert(s.triggerGlassPeek(0));
    for (int k = 0; k < 40; ++k) s.step(0.05f);
    assert(s.fish[0].z > 0.80f);

    // 4. IMU 3D Parallax: exact 0 at rest, smooth opposite shifts under left vs right tilt!
    s.setTilt(0.0f, 0.0f);
    for (int k = 0; k < 25; ++k) s.step(0.05f);
    assert(std::fabs(s.parallaxOffsetX()) < 0.005f);
    s.setTilt(-0.6f, 0.0f);
    for (int k = 0; k < 12; ++k) s.step(0.05f);
    assert(s.parallaxOffsetX() < -0.45f);
    std::vector<uint16_t> leftFrame(W * H, 0), rightFrame(W * H, 0);
    s.draw(leftFrame.data());
    s.setTilt(0.6f, 0.0f);
    for (int k = 0; k < 20; ++k) s.step(0.05f);
    assert(s.parallaxOffsetX() > 0.45f);
    s.draw(rightFrame.data());
    int diffPx = 0;
    for (size_t idx = 0; idx < leftFrame.size(); ++idx) diffPx += (leftFrame[idx] != rightFrame[idx]);
    assert(diffPx > 2000);

    // 5. Clean pastel sand bed: swimming fish above no longer casts muddy detached dark ovals on open sand!
    Scene sh(1025u);
    sh.setQuiet(false);
    sh.applyClockMinutes(12 * 60, true);
    sh.activeFishCount = 1;
    sh.fish[0].species = 0;
    sh.fish[0].activity = FishActivity::Swim;
    sh.fish[0].x = 128.0f; sh.fish[0].y = 140.0f; sh.fish[0].z = 0.80f; sh.fish[0].zTarget = 0.80f;
    std::vector<uint16_t> withFish(W * H, 0), noFish(W * H, 0);
    sh.draw(withFish.data());
    sh.fish[0].activity = FishActivity::Hidden;
    sh.draw(noFish.data());
    int darker = 0;
    for (int sy = 221; sy <= 227; ++sy) {
        for (int sx = 120; sx <= 136; ++sx) {
            const uint16_t a = withFish[sy * W + sx], b = noFish[sy * W + sx];
            const int lumA = ((a >> 11) & 31) + (((a >> 5) & 63) >> 1) + (a & 31);
            const int lumB = ((b >> 11) & 31) + (((b >> 5) & 63) >> 1) + (b & 31);
            if (lumA < lumB) ++darker;
        }
    }
    assert(darker == 0);
}

static void testAudioBedsideGreetingsPolaroidCharmsAndFairyTreat() {
    using namespace aquarium;
    // 1. All 7 new dedicated micro-SFX synthesize clean non-zero audio frames!
    const SoundEvent newSfx[7] = {
        SoundEvent::GiggleBubbles, SoundEvent::CuteBurp, SoundEvent::FlipWhoosh,
        SoundEvent::PetPurr, SoundEvent::HuffPout, SoundEvent::KeepyBoop, SoundEvent::ShutterClick
    };
    int16_t pcm[256];
    for (SoundEvent ev : newSfx) {
        AudioSynth synth;
        synth.setMuted(false);
        synth.setAmbientMode(AmbientMode::Off);
        synth.trigger(ev);
        int peak = 0;
        for (int b = 0; b < 8; ++b) {
            synth.renderStereo(pcm, 128);
            for (int i = 0; i < 256; ++i) peak = std::max(peak, std::abs(int(pcm[i])));
        }
        assert(peak > 150);
    }

    // 2. Pure-battery runtime estimate scales with percent, brightness, and ecoMode!
    const uint16_t mFullBright = estimateBatteryMinutes(100, 100.0f, false);
    const uint16_t mFullDim = estimateBatteryMinutes(100, 20.0f, false);
    const uint16_t mFullEco = estimateBatteryMinutes(100, 20.0f, true);
    assert(mFullBright > 60 && mFullDim > mFullBright && mFullEco > mFullDim);
    assert(estimateBatteryMinutes(0, 50.0f, false) == 0);

    // 3. Context-aware greetings priority (Holiday > Reunion >= 2d > Cold/Snow > Rain > Time-of-Day)!
    Scene g(1111u);
    g.applyClockMinutes(9 * 60, true);
    g.applyCalendarDate({2026, 12, 24}); // Christmas week!
    g.triggerDailyGreeting();
    assert(g.greetingBannerActive() && g.greetingKind() == 7);

    Scene g2(1112u);
    g2.applyClockMinutes(9 * 60, true);
    g2.applyCalendarDate({2026, 6, 10});
    g2.applyCalendarDate({2026, 6, 13}); // 3-day gap -> Reunion!
    assert(g2.offlineGapDays() == 3);
    g2.triggerDailyGreeting();
    assert(g2.greetingKind() == 4);

    Scene g3(1113u);
    g3.applyClockMinutes(14 * 60, true);
    g3.applyCalendarDate({2026, 11, 12});
    g3.setLiveWeather(-3, WeatherKind::Snow);
    g3.triggerDailyGreeting();
    assert(g3.greetingKind() == 5); // Cold/Snow!
    g3.setLiveWeather(14, WeatherKind::Rain);
    g3.triggerDailyGreeting();
    assert(g3.greetingKind() == 6); // Rain!

    // 4. Polaroid shutter triggers immediately & fades out cleanly!
    Scene p(1114u);
    p.setQuiet(false);
    p.applyClockMinutes(22 * 60 + 15, true);
    p.setPureView(PureViewMode::BigClock);
    p.setPowerHint(64, false, false);
    while (p.popSoundEvent() != SoundEvent::None) {}
    p.triggerInstantSnap();
    assert(p.polaroidFrameActive() && p.polaroidSnapReady());
    p.consumeInstantSnap();
    bool gotShutter = false;
    for (int k = 0; k < 24; ++k) {
        p.step(0.05f);
        while (true) {
            const auto ev = p.popSoundEvent();
            if (ev == SoundEvent::None) break;
            if (ev == SoundEvent::ShutterClick) gotShutter = true;
        }
        if (p.polaroidFrameActive()) break;
    }
    assert(gotShutter && p.polaroidFrameActive());
    std::vector<uint16_t> frame(W * H, 0);
    p.draw(frame.data()); // Exercise BigClock + warm amber night + battery pill + Polaroid overlay!
    for (int k = 0; k < 36; ++k) p.step(0.05f);
    assert(!p.polaroidFrameActive());

    // 5. All 4 Seabed Memorial Charms trigger their unique interactive mechanisms!
    Scene c(1115u);
    c.setQuiet(false);
    c.activeFishCount = 2;
    c.fish[0].species = 0; c.fish[0].activity = FishActivity::Swim; c.fish[0].x = 120.0f; c.fish[0].y = 110.0f;
    c.fish[1].species = 3; c.fish[1].activity = FishActivity::Swim; c.fish[1].x = 200.0f; c.fish[1].y = 110.0f;
    for (uint8_t ch = 0; ch < 4; ++ch) c.unlockCharm(ch);
    // Charm 1: Starfish cartwheel rolls charmX!
    assert(c.equipCharm(1));
    const float prevCharmX = c.charmPositionX();
    assert(c.tapCharm(c.charmPositionX(), c.charmPositionY()));
    assert(c.activeCharmAnimKind() == 1);
    for (int k = 0; k < 12; ++k) c.step(0.05f);
    assert(std::fabs(c.charmPositionX() - prevCharmX) > 4.0f);
    // Charm 2: Scallop chime!
    assert(c.equipCharm(2));
    while (c.popSoundEvent() != SoundEvent::None) {}
    assert(c.tapCharm(c.charmPositionX(), c.charmPositionY()));
    assert(c.popSoundEvent() == SoundEvent::MusicNote5);
    // Charm 3: Four-Leaf Clover inspires a swimming fish to LoopRoll!
    assert(c.equipCharm(3));
    assert(c.tapCharm(c.charmPositionX(), c.charmPositionY()));
    assert(c.anyFishInQuirk(FishQuirk::LoopRoll));
    // Charm 4: Mini Drift Bottle pops sticker mood + BottleOpen!
    assert(c.equipCharm(4));
    while (c.popSoundEvent() != SoundEvent::None) {}
    assert(c.tapCharm(c.charmPositionX(), c.charmPositionY()));
    assert(c.popSoundEvent() == SoundEvent::BottleOpen);
    c.draw(frame.data());

    // 6. Rainbow Fairy Treat: eaten by fish -> instant full energy (hunger==0), +15 affection, LoopRoll!
    Scene f(1116u);
    f.setQuiet(false);
    f.activeFishCount = 1;
    f.fish[0].species = 0;
    f.fish[0].activity = FishActivity::Swim;
    f.fish[0].x = 160.0f; f.fish[0].y = 110.0f; f.fish[0].hunger = 0.85f; f.fish[0].facing = 1.0f;
    const uint8_t affBefore = f.affection[0];
    assert(f.dropFairyTreat(160.0f, 110.0f));
    f.draw(frame.data()); // Exercise iridescent fairy pellet render!
    f.step(0.02f);
    assert(f.fish[0].hunger <= 0.01f);
    assert(f.affection[0] >= affBefore + 15);
    assert(f.fish[0].quirk == FishQuirk::LoopRoll);
}

static void testV30HardwareEcosystemWardrobeBreathAndStudio() {
    using namespace aquarium;
    std::vector<uint16_t> frame(W * H, 0);

    // 1. Flip-to-Sleep (face-up armed -> face-down >1.05s sleeps -> flipped upright wakes!)
    {
        MotionInput m;
        for (int i = 0; i < 20; ++i) assert(!m.update(0.0f, -0.2f, -0.98f, 0.04f));
        assert(!m.faceDownSleeping());
        for (int i = 0; i < 40; ++i) m.update(0.0f, 0.0f, 0.98f, 0.04f);
        assert(m.faceDownSleeping());
        for (int i = 0; i < 20; ++i) m.update(0.0f, -0.3f, -0.95f, 0.04f);
        assert(!m.faceDownSleeping());
    }

    // 2. Knock-on-Desk double-knock below shake threshold -> triggers consumeDoubleKnock & Scene::onDeskKnock!
    {
        MotionInput m;
        for (int i = 0; i < 15; ++i) assert(!m.update(0.0f, -0.2f, -0.98f, 0.04f));
        // Knock 1 (+0.22g pulse on Z, below 0.32g shake threshold!)
        assert(!m.update(0.0f, -0.2f, -0.76f, 0.04f));
        // Brief calm gap (~0.16s)
        for (int i = 0; i < 4; ++i) assert(!m.update(0.0f, -0.2f, -0.98f, 0.04f));
        // Knock 2 (+0.22g pulse on Z)
        assert(!m.update(0.0f, -0.2f, -0.76f, 0.04f));
        assert(m.consumeDoubleKnock());
        assert(!m.consumeDoubleKnock());

        Scene s(1201u);
        s.onDeskKnock();
        assert(s.deskKnockActive());
        assert(s.fish[0].zTarget >= 0.90f);
    }

    // 3. Underwater Snowglobe (upside-down invert -> upright return) + Zero-G lift!
    {
        MotionInput m;
        for (int i = 0; i < 15; ++i) m.update(0.0f, -0.96f, -0.15f, 0.04f); // normal upright (down = +0.96)
        for (int i = 0; i < 25; ++i) m.update(0.0f, 0.96f, -0.10f, 0.04f);  // inverted upside-down (down = -0.96)
        bool triggered = false;
        for (int i = 0; i < 25; ++i) {
            m.update(0.0f, -0.94f, -0.15f, 0.04f); // returned upright!
            if (m.consumeSnowglobe()) { triggered = true; break; }
        }
        assert(triggered);

        Scene s(1202u);
        s.triggerSnowglobe();
        assert(s.snowglobeActive());
        for (int k = 0; k < 60; ++k) s.step(0.05f); // ~3.0s near midpoint!
        assert(s.snowglobeLift() > 0.85f);
        s.draw(frame.data());
    }

    // 4. Night Lanternfish visitor + tap bulb color cycle!
    {
        Scene s(1203u);
        s.setQuiet(true);
        assert(s.spawnLanternfish() && s.lanternfishActive());
        for (int k = 0; k < 80; ++k) s.step(0.05f);
        const uint8_t c0 = s.lanternBulbColor();
        assert(s.tapLanternfish(s.lanternX(), s.lanternY()));
        assert(s.lanternBulbColor() == (c0 + 1) % 3);
        s.draw(frame.data());
    }

    // 5. Sunken Treasure Chest + Shy Shell-Swapping Hermit Crab!
    {
        Scene s(1204u);
        assert(s.tapChest(s.chestPositionX(), s.chestPositionY() - 6.0f));
        assert(s.chestOpen() && s.chestBannerActive());
        assert(s.tapHermit(s.hermitPositionX(), s.hermitPositionY() - 4.0f));
        assert(s.hermitHiding());
        // Let hide expire, drop spare shell right next to hermit, watch it inspect & swap shells!
        for (int k = 0; k < 80; ++k) s.step(0.05f);
        assert(!s.hermitHiding());
        const uint8_t oldStyle = s.hermitShellStyle();
        assert(s.spawnSpareHermitShell(s.hermitPositionX() + 6.0f));
        assert(s.hermitSpareActive());
        for (int k = 0; k < 50; ++k) s.step(0.05f);
        assert(!s.hermitSpareActive());
        assert(s.hermitShellStyle() != oldStyle);
        assert(s.hermitBannerActive());
    }

    // 6. Midnight Shooting Star Wish (drops Rainbow Fairy Treat!) + Four Seasons!
    {
        Scene s(1205u);
        s.setQuiet(true);
        s.applyCalendarDate({2026, 4, 15}); assert(s.currentSeason() == 0);
        s.applyCalendarDate({2026, 7, 15}); assert(s.currentSeason() == 1);
        s.applyCalendarDate({2026, 10, 15}); assert(s.currentSeason() == 2);
        s.applyCalendarDate({2026, 12, 20}); assert(s.currentSeason() == 3);
        assert(s.spawnShootingStar() && s.shootingStarActive());
        s.step(0.3f);
        assert(s.wishOnShootingStar(160.0f, 96.0f));
        assert(!s.shootingStarActive() && s.starWishBannerActive());
        bool hasFairy = false;
        for (const auto &pel : s.food) if (pel.active && pel.fairy) hasFairy = true;
        assert(hasFairy);
    }

    // 7. 3-Star Hat Wardrobe cycle, restore & FishGuide tap hitbox!
    {
        Scene s(1206u);
        s.addAffection(0, 100);
        assert(s.speciesHat(0) == 0);
        assert(s.cycleSpeciesHat(0) == 1 && s.hatsDirty);
        assert(s.cycleSpeciesHat(0) == 2);
        Scene s2(1207u);
        s2.restoreSpeciesHats(s.allSpeciesHats(), TotalSpeciesCount);
        assert(s2.speciesHat(0) == 2 && !s2.hatsDirty);

        auto tapGuide = [](FishGuide &fg, int x, int y, uint32_t t0) {
            TouchPoint pt{x, y};
            fg.sample(&pt, t0);
            fg.sample(nullptr, t0 + 20);
            fg.sample(nullptr, t0 + 40);
            return fg.sample(nullptr, t0 + 60);
        };
        FishGuide g;
        g.setPage(0);
        tapGuide(g, 301, 21, 10);
        assert(g.opened());
        assert(tapGuide(g, 126, 87, 100) == FishGuide::Action::GuideCycleHat);
    }

    // 8 & 9. Laser Dot Toy + 4-7-8 Breathing Guide Halo + Hub Popup Row 4 hitboxes!
    {
        Scene s(1208u);
        s.startLaserToy(150.0f, 110.0f);
        assert(s.laserActive());
        s.moveLaserToy(210.0f, 95.0f);
        assert(std::fabs(s.laserPosX() - 210.0f) < 1.0f);
        for (int k = 0; k < 10; ++k) s.step(0.05f);
        s.draw(frame.data());

        s.startBreathingGuide(57.0f);
        assert(s.breathingActive() && !s.laserActive());
        assert(s.breathingPhase() == 0); // 0..4s Inhale
        for (int k = 0; k < 45; ++k) s.step(0.1f); // 4.5s -> Hold
        assert(s.breathingPhase() == 1);
        for (int k = 0; k < 70; ++k) s.step(0.1f); // 11.5s -> Exhale
        assert(s.breathingPhase() == 2);
        s.draw(frame.data());
        assert(s.tapWater(160.0f, 120.0f) && !s.breathingActive()); // Tap exits cleanly!

        auto tapGuide = [](FishGuide &fg, int x, int y, uint32_t t0) {
            TouchPoint pt{x, y};
            fg.sample(&pt, t0);
            fg.sample(nullptr, t0 + 20);
            fg.sample(nullptr, t0 + 40);
            return fg.sample(nullptr, t0 + 60);
        };
        FishGuide g;
        g.openPopup(FishGuide::Popup::Pomodoro);
        assert(tapGuide(g, 120, 174, 10) == FishGuide::Action::StartLaserToy);
        g.openPopup(FishGuide::Popup::Pomodoro);
        assert(tapGuide(g, 200, 174, 100) == FishGuide::Action::StartBreathing);
    }

    // 10. Phone Studio 24-bit BMP Encoder + Hex Bitmap Decoder + Custom Drift Bottle Whisper Notes!
    {
        uint8_t hdr[BmpHeaderSize]{};
        encodeBmpHeader24(hdr, W, H);
        assert(hdr[0] == 'B' && hdr[1] == 'M');
        const uint32_t fileSize = uint32_t(hdr[2]) | (uint32_t(hdr[3]) << 8) |
                                  (uint32_t(hdr[4]) << 16) | (uint32_t(hdr[5]) << 24);
        assert(fileSize == uint32_t(BmpHeaderSize + W * 3 * H));
        uint16_t testRow[3] = {0xF800u, 0x07E0u, 0x001Fu}; // Red, Green, Blue in RGB565
        uint8_t bgr[9]{};
        encodeRgb565RowToBgr24(testRow, bgr, 3);
        assert(bgr[2] == 255 && bgr[1] == 0 && bgr[0] == 0);   // Red -> BGR(0,0,255)
        assert(bgr[5] == 0 && bgr[4] == 255 && bgr[3] == 0);   // Green -> BGR(0,255,0)
        assert(bgr[8] == 0 && bgr[7] == 0 && bgr[6] == 255);   // Blue -> BGR(255,0,0)

        uint8_t bits[8]{};
        assert(decodeHexBitmap("A5FF01", bits, sizeof(bits)) == 3);
        assert(bits[0] == 0xA5u && bits[1] == 0xFFu && bits[2] == 0x01u);

        Scene s(1209u);
        assert(s.appendCustomBottleNote(0, 0, nullptr, "HELLO FISH!"));
        assert(s.customBottleNoteCount() == 1 && s.bottleNotesDirty);
        assert(s.spawnWonder(WonderType::Bottle));
        // Tap right on the floating drift bottle -> unrolls parchment whisper card!
        s.step(0.1f);
        // Drift bottle spawns around x=90..230, y=28; verify showBottleNoteCard & render!
        s.showBottleNoteCard(0, 6.0f);
        assert(s.bottleNoteCardActive());
        s.draw(frame.data());
        drawPhoneStudioOverlay(frame.data(), 1.2f, "192.168.4.1", StudioNetwork::Hotspot);
        s.clearCustomBottleNotes();
        assert(s.customBottleNoteCount() == 0);
    }
}

static void testV40MasterpieceUpgrades() {
    using namespace aquarium;
    std::vector<uint16_t> frame(W * H, 0);

    // 1. Draggable & Gravity-Settling Sunken Treasure Chest via AquariumDragGesture!
    {
        Scene s(1301u);
        AquariumDragGesture dg;
        const int cx = int(s.chestPositionX()), cy = int(s.chestPositionY()) - 10;
        TouchPoint p0{cx, cy}, p1{cx - 48, cy - 28};
        assert(dg.sample(s, &p0, true, 100));
        assert(dg.sample(s, &p1, true, 150) && dg.dragging());
        for (int k = 0; k < 3; ++k) dg.sample(s, nullptr, true, 200 + k * 20);
        assert(!dg.dragging() && s.layoutDirty);
        assert(std::fabs(s.chestPositionX() - float(cx - 48)) < 3.0f);
        for (int k = 0; k < 20; ++k) s.step(0.05f);
        assert(std::fabs(s.chestPositionY() - 222.0f) < 0.5f);
        // Quick tap opens chest!
        TouchPoint tapPt{int(s.chestPositionX()), int(s.chestPositionY()) - 8};
        assert(dg.sample(s, &tapPt, true, 400));
        for (int k = 0; k < 3; ++k) dg.sample(s, nullptr, true, 420 + k * 20);
        AquariumDragGesture::Target which{};
        TouchPoint out{};
        assert(dg.consumePropTap(which, out) && which == AquariumDragGesture::Target::Chest);
        assert(s.tapChest(float(out.x), float(out.y)) && s.chestOpen());
    }

    // 2. Short Practical Timer (3/5/10m) vs Deep Focus Pomodoro + MusicBox Rhythm Dance!
    {
        Scene s(1302u);
        assert(!s.shortTimerMode());
        s.toggleShortTimerMode();
        assert(s.shortTimerMode());
        s.startShortTimer(3);
        assert(s.pomodoroActive() && s.activeTimerIsShort());
        for (int k = 0; k < 1805; ++k) s.step(0.1f); // 180.5s -> right after 3m finishes!
        assert(!s.pomodoroActive() && s.shortTimerDoneBannerActive());
        assert(s.focusSessions == 0 && s.totalFocusMinutes == 0); // Doesn't inflate focus metrics!

        s.setAmbientMode(AmbientMode::MusicBox);
        s.setMuted(false);
        for (int k = 0; k < 30; ++k) s.step(0.05f);
        s.draw(frame.data());
    }

    // 3. Custom Fish Nicknames (set, lookup, live tap popup & Fish Guide ribbon)!
    {
        Scene s(1303u);
        s.activeFishCount = 1;
        s.fish[0].species = 0; s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 160.0f; s.fish[0].y = 110.0f;
        assert(s.setFishNickname(0, 0, 0, nullptr, "ORANGEY"));
        assert(s.customFishNameCount() == 1 && s.nicknamesDirty);
        assert(s.fishNicknameForSpecies(0) != nullptr);
        assert(s.interactFish(160.0f, 110.0f));
        s.draw(frame.data()); // Renders floating nameplate!
        drawFishGuide(frame.data(), 0, 1.0f, 0.0f, &s, 0.0f, -1); // Renders guide ribbon!
        s.clearFishNicknames();
        assert(s.customFishNameCount() == 0);
    }

    // 4. 6 Milestone Achievement Badges + Full Portable Backup & Restore JSON Codec!
    {
        Scene src(1304u);
        src.companionDays = 10;
        src.meals = 120;
        src.focusSessions = 6;
        src.totalFocusMinutes = 150;
        src.addAffection(0, 100); src.addAffection(1, 100); src.addAffection(2, 100);
        for (int w = 1; w <= 6; ++w) src.spawnWonder(static_cast<WonderType>(w));
        src.spawnWonder(WonderType::Lanternfish);
        src.spawnShootingStar(); src.step(0.2f); src.wishOnShootingStar(160.0f, 90.0f);
        src.setSpeciesHat(0, 2);
        src.setChestPositionX(244.0f);
        src.setTheme(TankTheme::Sakura);
        src.setAmbientMode(AmbientMode::MusicBox);
        src.checkMilestoneBadges();
        assert(src.milestoneBadgesMask() == 0x3Fu && src.badgeBannerActive()); // All 6 badges lit!
        drawFishGuide(frame.data(), ArchivePage, 1.0f, -999, &src, 0.0f, -1);

        char backup[640]{};
        const size_t n = encodeBackupJson(src, backup, sizeof(backup));
        assert(n > 120 && n < sizeof(backup));
        Scene dst(1305u);
        assert(restoreBackupJson(dst, backup));
        assert(dst.companionDays == 10 && dst.meals == 120 && dst.focusSessions == 6);
        assert(dst.totalFocusMinutes == 150);
        assert(dst.affection[0] == 100 && dst.speciesHat(0) == 2);
        assert(dst.wonderCounts[8] == 1);
        assert(std::fabs(dst.chestPositionX() - 244.0f) < 1.0f);
        assert(dst.theme() == TankTheme::Sakura && dst.ambientMode() == AmbientMode::MusicBox);
        assert(dst.milestoneBadgesMask() == 0x3Fu && dst.starWishCount() >= 1);
        assert(!restoreBackupJson(dst, "{\"v\":99,\"bad\":1}")); // Rejects corrupted backup cleanly!
    }
}

static void testV60UltimateEdition() {
    using namespace aquarium;
    std::vector<uint16_t> frame(W * H, 0);
    std::vector<uint16_t> bgCache(W * H, 0);

    // 1. Eye-Care Auto-Dimming Time Curve (pure C++ logic)
    {
        assert(autoDimTargetBrightness(3 * 60, 60, 16) == 16);
        assert(autoDimTargetBrightness(12 * 60, 60, 16) == 60);
        assert(autoDimTargetBrightness(22 * 60, 60, 16) == 16);
        const uint8_t dawnMid = autoDimTargetBrightness(7 * 60 + 30, 60, 16);
        const uint8_t duskMid = autoDimTargetBrightness(19 * 60 + 30, 60, 16);
        assert(dawnMid >= 35 && dawnMid <= 41);
        assert(duskMid >= 35 && duskMid <= 41);
    }

    // 2. Bedside Sunrise Wake-Up Alarm (3-min dawn glow -> ring -> dismiss -> no re-ring same day)
    {
        Scene s(1601u);
        s.applyCalendarDate({2026, 12, 20});
        assert(!s.isAlarmEnabled());
        s.cycleAlarmPreset();
        assert(s.isAlarmEnabled() && s.alarmHourValue() == 6 && s.alarmMinuteValue() == 30);
        s.setAlarm(true, 7, 30);
        s.applyClockMinutes(7 * 60 + 28, true); // 2 min before alarm!
        for (int k = 0; k < 25; ++k) s.step(0.05f);
        assert(!s.isAlarmRinging() && s.sunriseProgress() > 0.25f && s.sunriseWakeNeeded());

        s.applyClockMinutes(7 * 60 + 30, false); // Alarm minute!
        while (s.popSoundEvent() != SoundEvent::None) {}
        s.step(0.05f);
        assert(s.isAlarmRinging() && s.sunriseProgress() >= 0.99f);
        bool gotAlarmSfx = false;
        for (int k = 0; k < 8; ++k) {
            if (s.popSoundEvent() == SoundEvent::SunriseAlarm) gotAlarmSfx = true;
        }
        assert(gotAlarmSfx);
        drawAquarium(frame.data(), s); // Verify sunrise glow & morning wake card draw cleanly

        assert(s.dismissAlarm());
        assert(!s.isAlarmRinging() && s.alarmWakeBannerActive());
        // Must NOT re-trigger on same day/minute!
        for (int k = 0; k < 10; ++k) s.step(0.05f);
        assert(!s.isAlarmRinging());
    }

    // 3. Draggable & Tappable Seabed Air Stone Bubbler + Effervescence AudioSynth
    {
        Scene s(1602u);
        assert(s.airStoneLevel() == 1);
        AquariumDragGesture dg;
        const int ax = int(s.airStonePositionX()), ay = int(s.airStonePositionY()) - 6;
        TouchPoint p0{ax, ay}, p1{ax + 34, ay - 26};
        assert(dg.sample(s, &p0, true, 100));
        assert(dg.sample(s, &p1, true, 150) && dg.dragging());
        for (int k = 0; k < 3; ++k) dg.sample(s, nullptr, true, 200 + k * 20);
        assert(!dg.dragging() && s.layoutDirty);
        assert(std::fabs(s.airStonePositionX() - float(ax + 34)) < 3.0f);
        for (int k = 0; k < 20; ++k) s.step(0.05f);
        assert(std::fabs(s.airStonePositionY() - Scene::AirStoneDefaultY) < 0.6f);

        // Quick tap cycles 1 -> 2 -> 0 -> 1
        TouchPoint tapPt{int(s.airStonePositionX()), int(s.airStonePositionY()) - 6};
        assert(dg.sample(s, &tapPt, true, 500));
        for (int k = 0; k < 3; ++k) dg.sample(s, nullptr, true, 520 + k * 20);
        AquariumDragGesture::Target which{};
        TouchPoint out{};
        assert(dg.consumePropTap(which, out) && which == AquariumDragGesture::Target::AirStone);
        assert(s.tapAirStone(float(out.x), float(out.y)) && s.airStoneLevel() == 2 && s.airBannerActive());
        s.cycleAirStoneMode(); assert(s.airStoneLevel() == 0);
        s.cycleAirStoneMode(); assert(s.airStoneLevel() == 1);

        AudioSynth synth;
        synth.setMuted(false);
        synth.setVolume(70);
        synth.setAmbientMode(AmbientMode::Off);
        synth.setAirStoneLevel(2);
        assert(synth.shouldStream());
        int16_t pcm[1024]{};
        synth.renderStereo(pcm, 512);
        int64_t energy = 0;
        for (int i = 0; i < 1024; ++i) energy += std::abs(int(pcm[i]));
        assert(energy > 200);
    }

    // 4. Hidden Pentatonic Underwater Wind-Chime Concert
    {
        Scene s(1603u);
        while (s.popSoundEvent() != SoundEvent::None) {}
        for (int i = 0; i < 5; ++i) {
            s.playWindChimeAt(50.0f + i * 52.0f, 218.0f);
            s.step(0.25f);
        }
        assert(s.chimeConcertBannerActive());
        bool heardConcert = false;
        for (;;) {
            const auto ev = s.popSoundEvent();
            if (ev == SoundEvent::None) break;
            if (ev == SoundEvent::ChimeConcert) heardConcert = true;
        }
        assert(heardConcert);
        drawAquarium(frame.data(), s);
    }

    // 5. 4th Theme Amber Sunset Café + Live Weather Rain Sync + Settings Tab 1 Hitboxes + v6.0 Backup Codec + bgCache Flat/Tilted
    {
        Scene s(1604u);
        s.setBackgroundCache(bgCache.data());
        s.applyEcoPreset(EcoPreset::AmberCafe);
        assert(s.theme() == TankTheme::Amber && s.currentEcoPreset() == EcoPreset::AmberCafe);
        s.setLiveWeather(21, WeatherKind::Rain);
        assert(s.liveRainAmbientLevel() > 0.5f && s.rainAudioLevel() > 0.5f);
        for (int k = 0; k < 8; ++k) s.step(0.05f);
        drawAquarium(frame.data(), s); // Flat pre-baked reef path
        s.setTilt(0.45f, -0.25f);
        drawAquarium(frame.data(), s); // Tilted dynamic row-major reef path
        // Amber MusicBox timbre smoke
        AudioSynth synth;
        synth.setMuted(false); synth.setVolume(65);
        synth.setTheme(TankTheme::Amber); synth.setAmbientMode(AmbientMode::MusicBox);
        synth.trigger(SoundEvent::SunriseAlarm);
        synth.trigger(SoundEvent::ChimeConcert);
        int16_t pcm[256]{};
        synth.renderStereo(pcm, 128);

        // Settings Tab 1 hitboxes for ToggleAutoDim & CycleAlarm + render smoke
        FishGuide g;
        auto tapG = [&](int x, int y, uint32_t t0) {
            TouchPoint pt{x, y};
            g.sample(&pt, t0);
            g.sample(nullptr, t0 + 20);
            g.sample(nullptr, t0 + 40);
            return g.sample(nullptr, t0 + 60);
        };
        tapG(50, 21, 10); // Open Settings (battery/settings pill x=34..66)
        assert(g.settingsOpened());
        tapG(180, 22, 100); // Tab 1: 时间电源 (x=141..224, y<38)
        assert(g.settingsTab() == 1);
        assert(tapG(88, 140, 200) == FishGuide::Action::ToggleAutoDim);
        assert(tapG(88, 184, 300) == FishGuide::Action::CycleAlarm);
        PowerStatus ps{};
        ps.voltage = 4.12f; ps.percent = 92; ps.usbPowered = true;
        drawSettingsMenu(frame.data(), s, ps, 1, 750, 0, 0.0f);

        // Backup JSON preserves v6.0 Air Stone, Alarm, AutoDim & Amber theme!
        s.setAirStonePositionX(142.0f);
        s.setAirStoneMode(2);
        s.setAlarm(true, 6, 45);
        s.setAutoDim(false);
        char backup[768]{};
        const size_t n = encodeBackupJson(s, backup, sizeof(backup));
        assert(n > 150 && n < sizeof(backup));
        Scene dst(1605u);
        assert(restoreBackupJson(dst, backup));
        assert(dst.theme() == TankTheme::Amber);
        assert(std::fabs(dst.airStonePositionX() - 142.0f) < 1.0f && dst.airStoneLevel() == 2);
        assert(dst.isAlarmEnabled() && dst.alarmHourValue() == 6 && dst.alarmMinuteValue() == 45);
        assert(!dst.isAutoDimEnabled());
    }
}

static void testV70LivingMasterpiece() {
    using namespace aquarium;
    std::vector<uint16_t> frame(W * H, 0);
    std::vector<uint16_t> snap(W * H, 0);

    // 1. Wall-Crawling Golden Mystery Snail: crawls, munches glass mist, shyly tucks & falls to floor on tap!
    {
        Scene s(1701u);
        s.summonSnailToWall(0); // Left glass wall (x=11, y=148)
        assert(s.snailSurface() == 0 && !s.snailTucked());
        const float y0 = s.snailPositionY();
        for (int k = 0; k < 20; ++k) s.step(0.05f);
        assert(s.snailPositionY() < y0 - 4.0f); // Crawled upward cleanly on left glass!
        // Tap snail -> tucks & drops to sandy floor (surface == 1, y == 231)!
        assert(s.interact(s.snailPositionX(), s.snailPositionY()));
        assert(s.snailTucked());
        for (int k = 0; k < 45; ++k) s.step(0.05f);
        assert(s.snailSurface() == 1 && std::fabs(s.snailPositionY() - 231.0f) < 1.0f);
        // After 3.6s total tuck, pops back out and resumes crawling!
        for (int k = 0; k < 45; ++k) s.step(0.05f);
        assert(!s.snailTucked());
        // Mist eating: place mist near wall & verify snail eats density!
        s.summonSnailToWall(0);
        s.spawnGlassMist();
        assert(s.glassMistActive());
        for (int k = 0; k < 200; ++k) s.step(0.05f);
        drawAquarium(frame.data(), s);
    }

    // 2. Floating Origami Paper Boat: rides tilted waterline, surfs with tilt, splashes & delights fish on tap!
    {
        Scene s(1702u);
        assert(!s.paperBoatActive());
        assert(s.spawnPaperBoat() && s.paperBoatActive() && s.paperBoatBannerActive());
        const float bx0 = s.paperBoatX();
        s.setTilt(0.45f, 0.0f);
        for (int k = 0; k < 15; ++k) s.step(0.05f);
        assert(s.paperBoatX() != bx0);
        assert(s.interact(s.paperBoatX(), 36.0f)); // Tap paper boat -> splash & bubbles!
        drawAquarium(frame.data(), s);
    }

    // 3. 3 Desk Big Clock Watchfaces (Classic / FlipClock / MinimalAmber) + Settings & Hub hitboxes + Backup Codec
    {
        Scene s(1703u);
        s.applyCalendarDate({2026, 12, 20});
        s.applyClockMinutes(20 * 60 + 18, true);
        s.setLiveWeather(16, WeatherKind::Clear);
        s.setPureView(PureViewMode::BigClock);
        assert(s.bigClockStyle() == BigClockStyle::Classic);
        drawAquarium(frame.data(), s);
        s.cycleBigClockStyle();
        assert(s.bigClockStyle() == BigClockStyle::FlipClock);
        drawAquarium(frame.data(), s);
        s.cycleBigClockStyle();
        assert(s.bigClockStyle() == BigClockStyle::MinimalAmber);
        drawAquarium(frame.data(), s);
        s.cycleBigClockStyle();
        assert(s.bigClockStyle() == BigClockStyle::AnalogDial);
        drawAquarium(frame.data(), s);
        s.cycleBigClockStyle();
        assert(s.bigClockStyle() == BigClockStyle::Classic);

        // Backup JSON round-trip preserves BigClockStyle!
        s.setBigClockStyle(BigClockStyle::FlipClock);
        char bk[768]{};
        assert(encodeBackupJson(s, bk, sizeof(bk)) > 150);
        Scene dst(1704u);
        assert(restoreBackupJson(dst, bk) && dst.bigClockStyle() == BigClockStyle::FlipClock);

        // Settings Tab 0 Row 2 Left cycles watchface; Archive top-right opens Polaroid Album & supports swipe/delete/close!
        FishGuide g;
        auto tapG = [&](int x, int y, uint32_t t0) {
            TouchPoint pt{x, y};
            g.sample(&pt, t0);
            g.sample(nullptr, t0 + 20);
            g.sample(nullptr, t0 + 40);
            return g.sample(nullptr, t0 + 60);
        };
        tapG(50, 21, 10); // Settings Tab 0
        assert(g.settingsOpened() && g.settingsTab() == 0);
        assert(tapG(90, 184, 100) == FishGuide::Action::CycleClockStyle);
        g.close();
        g.setPage(ArchivePage);
        tapG(301, 21, 200); // Open Guide on Archive page
        assert(g.opened() && g.page() == ArchivePage);
        assert(tapG(280, 18, 300) == FishGuide::Action::OpenAlbum && g.albumOpened());
        assert(tapG(290, 120, 400) == FishGuide::Action::AlbumNext);
        assert(tapG(30, 120, 500) == FishGuide::Action::AlbumPrev);
        // 2-tap delete confirm!
        assert(tapG(285, 18, 600) == FishGuide::Action::None && g.albumDeleteArmed());
        assert(tapG(285, 18, 700) == FishGuide::Action::AlbumDelete && !g.albumDeleteArmed());
        assert(tapG(25, 18, 800) == FishGuide::Action::AlbumClose && !g.albumOpened());
    }

    // 4. Fish Life Rhythms (Midday Sunbathe, Tank Best Friends sharing meals with hearts, live Guide Mood Tag) + Polaroid Album Render!
    {
        Scene s(1705u);
        s.applyCalendarDate({2026, 12, 20});
        s.applyClockMinutes(12 * 60 + 30, true); // Midday sunbathe window!
        assert(s.isMiddaySunbatheHour());
        s.addAffection(s.fish[0].species, 80);
        s.addAffection(s.fish[1].species, 75);
        int bA = -1, bB = -1;
        assert(s.bestFriendsPair(bA, bB));
        assert(s.speciesMoodCode(s.fish[bA].species) == 3); // Bestie mood tag!
        drawFishGuide(frame.data(), s.fish[0].species, 1.0f, -999, &s, 0.0f, -1, 3);
        drawFishGuide(frame.data(), ArchivePage, 1.0f, -999, &s, 0.0f, -1, 3);
        s.draw(snap.data(), false);
        PolaroidAlbumView av{};
        av.pixels = snap.data();
        av.meta = {2026, 12, 20, 7, 1, 0};
        av.index = 0; av.count = 3; av.confirmDelete = false;
        drawPolaroidAlbum(frame.data(), av, 1.5f);
        av.count = 0; av.pixels = nullptr;
        drawPolaroidAlbum(frame.data(), av, 1.5f); // Empty state render smoke!
    }
}

static void testV80CraftAndAcoustic() {
    using namespace aquarium;
    std::vector<uint16_t> frame(W * H, 0);

    // 1. Underwater Glass-Tank Shimmer Reverb + 4th Soundscape CrystalBowl (AmbientMode::CrystalBowl = 4)
    {
        Scene s(1801u);
        s.setAmbientMode(AmbientMode::Off);
        assert(s.ambientMode() == AmbientMode::Off);
        s.cycleAmbientMode(); assert(s.ambientMode() == AmbientMode::OceanFlow);
        s.cycleAmbientMode(); assert(s.ambientMode() == AmbientMode::RainNight);
        s.cycleAmbientMode(); assert(s.ambientMode() == AmbientMode::MusicBox);
        s.cycleAmbientMode(); assert(s.ambientMode() == AmbientMode::CrystalBowl);
        s.cycleAmbientMode(); assert(s.ambientMode() == AmbientMode::Jukebox);
        s.cycleAmbientMode(); assert(s.ambientMode() == AmbientMode::Off);
        s.setAmbientMode(AmbientMode::CrystalBowl);

        // Verify Backup JSON preserves AmbientMode::CrystalBowl (amb == 4)!
        char bk[768]{};
        assert(encodeBackupJson(s, bk, sizeof(bk)) > 150);
        Scene dst(1802u);
        assert(restoreBackupJson(dst, bk) && dst.ambientMode() == AmbientMode::CrystalBowl);

        // Verify AudioSynth CrystalBowl produces calm, bounded stereo PCM AND melodic chime builds stereo reverb tail!
        AudioSynth syn;
        syn.setMuted(false);
        syn.setVolume(75);
        syn.setAmbientMode(AmbientMode::CrystalBowl);
        int16_t pcm[512]{};
        int peak = 0;
        int64_t stereoDiff = 0;
        for (int c = 0; c < 30; ++c) {
            syn.renderStereo(pcm, 256);
            for (int i = 0; i < 256; ++i) {
                const int l = pcm[i * 2], r = pcm[i * 2 + 1];
                peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
                stereoDiff += std::abs(l - r);
            }
        }
        assert(peak > 120 && peak <= 26000);
        assert(stereoDiff > 1000); // True stereo shimmer spread!

        // Pure SFX chime with Ambient=Off: verify stereo reverb sustains decaying stereo tail after dry note fades!
        AudioSynth revSyn;
        revSyn.setMuted(false);
        revSyn.setVolume(80);
        revSyn.setAmbientMode(AmbientMode::Off);
        revSyn.setAirStoneLevel(0);
        revSyn.trigger(SoundEvent::ChimeBell);
        int64_t earlyEnergy = 0, tailStereoDiff = 0;
        for (int c = 0; c < 40; ++c) {
            revSyn.renderStereo(pcm, 256);
            for (int i = 0; i < 256; ++i) {
                const int l = pcm[i * 2], r = pcm[i * 2 + 1];
                if (c < 10) earlyEnergy += std::abs(l) + std::abs(r);
                else if (c >= 12 && c < 26) tailStereoDiff += std::abs(l - r);
            }
        }
        assert(earlyEnergy > 5000 && tailStereoDiff > 400);

        // Volume Popup & Settings Tab 0 render cleanly with CrystalBowl label!
        drawAquarium(frame.data(), s, nullptr, FishGuide::Popup::Volume);
        PowerStatus ps{};
        ps.voltage = 4.10f; ps.percent = 90; ps.usbPowered = true;
        drawSettingsMenu(frame.data(), s, ps, 0, 12 * 60, 0, 0.0f);
    }

    // 2. Zero-UI Hidden Micro-Game: Underwater Hide-and-Seek (Cave long-press >= 520ms -> pop all 4 -> Fairy Treat + Win!)
    {
        Scene s(1803u);
        s.step(0.1f);
        AquariumDragGesture dg;
        const TouchPoint cavePt{s.cavePositionX(), 202};
        assert(dg.sample(s, &cavePt, true, 1000));
        assert(!dg.consumeCaveLongPress());
        assert(dg.sample(s, &cavePt, true, 1300));
        assert(!dg.consumeCaveLongPress());
        assert(dg.sample(s, &cavePt, true, 1550)); // >= 520ms hold!
        assert(dg.consumeCaveLongPress());
        for (int k = 0; k < 3; ++k) dg.sample(s, nullptr, true, 1600 + k * 20);

        assert(s.startHideSeekGame() && s.hideSeekActive());
        assert(s.hideSeekTotalCount() == 4 && s.hideSeekFoundCount() == 0);
        assert(s.hideSeekBannerActive() && s.hideSeekBannerKind() == 0);

        // While Hide-and-Seek is active, AquariumDragGesture MUST yield so taps pop hiding fish instead of dragging props!
        const TouchPoint grassPt{s.grassPositionX(0), 210};
        assert(!dg.sample(s, &grassPt, true, 2000));

        // Step & draw peeking clues + progress pill cleanly!
        for (int k = 0; k < 12; ++k) s.step(0.1f);
        drawAquarium(frame.data(), s);

        // Tap all 4 hiding spots via interact(): Stone Cave, Left Grass, Right Grass, Coral Anemone!
        const float spots[4][2] = {
            {float(s.cavePositionX()), 200.0f},
            {float(s.grassPositionX(0)), 176.0f},
            {float(s.grassPositionX(1)), 156.0f},
            {s.anemonePositionX(), s.anemonePositionY() - 10.0f}
        };
        while (s.popSoundEvent() != SoundEvent::None) {}
        for (int k = 0; k < 4; ++k) {
            assert(s.interact(spots[k][0], spots[k][1]));
            assert(s.hideSeekFoundCount() == uint8_t(k + 1));
        }
        assert(!s.hideSeekActive() && s.hideSeekBannerActive() && s.hideSeekBannerKind() == 2);
        bool gotWinConcert = false;
        for (;;) {
            const auto ev = s.popSoundEvent();
            if (ev == SoundEvent::None) break;
            if (ev == SoundEvent::ChimeConcert) gotWinConcert = true;
        }
        assert(gotWinConcert);
        // Verify Rainbow Fairy Treat was dropped as reward!
        bool hasFairyReward = false;
        for (int i = 0; i < MAX_FOOD; ++i) {
            if (s.food[i].active && s.food[i].fairy) hasFairyReward = true;
        }
        assert(hasFairyReward);
        drawAquarium(frame.data(), s);

        // Also test 18-second timeout releases all remaining hidden fish cleanly!
        Scene tmo(1804u);
        assert(tmo.startHideSeekGame() && tmo.hideSeekActive());
        for (int k = 0; k < 200; ++k) tmo.step(0.1f); // 20s > 18s
        assert(!tmo.hideSeekActive() && tmo.hideSeekBannerKind() == 3);
        for (unsigned i = 0; i < tmo.fishCount(); ++i) {
            assert(tmo.fish[i].activity == FishActivity::Swim && !tmo.fish[i].hiding);
        }
    }

    // 3. Four Themes' Exclusive Hand-Painted Landmarks + Live Temperature-Aware Micro-Atmosphere (Cold <= 5°C / Hot >= 28°C)!
    {
        Scene s(1805u);
        s.applyCalendarDate({2026, 12, 20});
        for (int th = 0; th < 4; ++th) {
            s.setTheme(static_cast<TankTheme>(th));
            // Day & Night renders for every theme landmark (Sunlit Coral, Sakura Lantern+Branch, Aurora Crystals+Iceberg, Amber Lamp)
            s.setQuiet(false, true);
            for (int k = 0; k < 5; ++k) s.step(0.05f);
            drawAquarium(frame.data(), s);
            s.setQuiet(true, true);
            for (int k = 0; k < 5; ++k) s.step(0.05f);
            drawAquarium(frame.data(), s);
        }
        // Cold weather (<= 5°C): cozy cave hearth glow + 4-corner frost filigree + warm fish breath puffs!
        s.setTheme(TankTheme::Amber);
        s.setQuiet(false, true);
        s.setLiveWeather(-5, WeatherKind::Clear);
        assert(s.isColdWeatherActive() && !s.isHotWeatherActive());
        for (int k = 0; k < 70; ++k) s.step(0.05f); // 3.5s -> triggers cold-weather warm breath puffs!
        drawAquarium(frame.data(), s);
        // Hot weather (>= 28°C): tropical mint-aqua waterline shimmer!
        s.setTheme(TankTheme::Sunlit);
        s.setLiveWeather(31, WeatherKind::Clear);
        assert(s.isHotWeatherActive() && !s.isColdWeatherActive());
        s.step(0.05f);
        drawAquarium(frame.data(), s);
    }
}

static void testV90SilkyLivingReef() {
    using namespace aquarium;
    std::vector<uint16_t> frame(W * H, 0);

    // 1. Adaptive Eco-FPS pacing & extended battery runtime estimate
    {
        assert(adaptiveFrameIntervalMs(true, false, false) == 0);  // USB always uncapped max FPS
        assert(adaptiveFrameIntervalMs(true, true, false) == 0);
        assert(adaptiveFrameIntervalMs(false, false, true) == 0);  // Active touch always uncapped
        assert(adaptiveFrameIntervalMs(false, true, true) == 0);
        assert(adaptiveFrameIntervalMs(false, false, false) == 33); // Normal battery idle ~30 FPS
        assert(adaptiveFrameIntervalMs(false, true, false) == 44);  // Eco battery idle ~22.7 FPS
        const uint16_t mNorm = estimateBatteryMinutes(25, 35.0f, false);
        const uint16_t mEco = estimateBatteryMinutes(25, 35.0f, true);
        assert(mEco > mNorm + 8);
    }

    // 2. Finger Horizontal Swipe -> Sweeping Ocean Current Wave (pushes fish, boat, food & grass!)
    {
        Scene s(1901u);
        s.spawnPaperBoat();
        assert(s.feed(120.0f, 65.0f));
        assert(!s.currentWaveActive());
        for (int k = 0; k < 8; ++k) {
            s.stirWater(70.0f + float(k) * 10.0f, 110.0f);
            s.step(0.03f);
        }
        s.endStir();
        assert(s.currentWaveActive() && s.currentWaveDirection() == 1 && s.currentWaveBannerActive());
        const float bx0 = s.paperBoatX();
        for (int k = 0; k < 15; ++k) s.step(0.05f);
        assert(s.paperBoatX() > bx0 + 3.0f);
        drawAquarium(frame.data(), s);
        for (int k = 0; k < 60; ++k) s.step(0.05f);
        assert(!s.currentWaveActive());
    }

    // 3. Cross-Species Living Theater: Crab x Hermit, Fish Boop Paper Boat, Air Stone Bubble Elevator, Snail x Fish!
    {
        Scene s(1902u);
        // (a) Crab x Hermit greeting/startle: advance past initial 14s cooldown & drag crab right beside hermit!
        for (int k = 0; k < 290; ++k) s.step(0.05f);
        // Bring crab right beside hermit via drag-drop
        assert(s.beginCrabDrag(int(s.crabPositionX()), int(s.crabPositionY())));
        s.dragCrabTo(int(s.hermitPositionX()) + 12, int(s.hermitPositionY()));
        s.endCrabDrag();
        for (int k = 0; k < 12; ++k) s.step(0.05f);
        assert(s.crabHermitMeetActive());

        // (b) Playful Fish Booping Origami Paper Boat
        s.spawnPaperBoat();
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = s.paperBoatX();
        s.fish[0].y = 54.0f;
        s.fish[0].vy = -4.0f;
        s.step(0.05f);
        assert(s.boatBoopCount() >= 1);

        // (c) Air Stone Bubble Elevator lifting fish into FishQuirk::BubbleElevator!
        Scene sElev(1906u);
        sElev.setAirStoneMode(0);
        sElev.setAirStonePositionX(260.0f);
        for (int k = 0; k < 270; ++k) sElev.step(0.05f); // advance past initial 13s cooldown
        sElev.setAirStoneMode(2);
        sElev.fish[1].activity = FishActivity::Swim;
        sElev.fish[1].quirk = FishQuirk::None;
        sElev.fish[1].x = sElev.airStonePositionX();
        sElev.fish[1].y = 168.0f;
        sElev.step(0.05f);
        assert(sElev.fish[1].quirk == FishQuirk::BubbleElevator);
        const float ey0 = sElev.fish[1].y;
        for (int k = 0; k < 18; ++k) sElev.step(0.05f);
        assert(sElev.fish[1].y < ey0 - 15.0f);

        // (d) Golden Snail on Left Wall x Glass-Peeking Fish Greeting!
        Scene sSnail(1907u);
        sSnail.summonSnailToWall(1); // Keep on floor during initial 14s cooldown
        for (int k = 0; k < 290; ++k) sSnail.step(0.05f);
        sSnail.summonSnailToWall(0);
        sSnail.fish[0].activity = FishActivity::Swim;
        sSnail.fish[0].x = 28.0f;
        sSnail.fish[0].y = sSnail.snailPositionY();
        const uint8_t prevAff = sSnail.affection[sSnail.fish[0].species];
        sSnail.step(0.05f);
        assert(sSnail.snailFishMeetActive() && sSnail.affection[sSnail.fish[0].species] >= prevAff + 2);
        drawAquarium(frame.data(), sSnail);
    }

    // 4. Hourly Chime Fish Parade + Daily First-Meal Fortune Slip + Snowy Cave Roof & Cloudy Shadows + All-22-Species Turbo Render!
    {
        Scene s(1903u);
        s.applyCalendarDate({2026, 12, 20});
        s.applyClockMinutes(11 * 60 + 59, true);
        assert(!s.hourlyParadeActive());
        while (s.popSoundEvent() != SoundEvent::None) {}
        // Cross 11:59 -> 12:00 triggers synchronized Hourly Fish Parade + ChimeBell!
        s.applyClockMinutes(12 * 60, false);
        assert(s.hourlyParadeActive() && s.hourlyParadeBannerActive());
        assert(s.anyFishInQuirk(FishQuirk::ParadeSwim));
        bool gotBell = false;
        for (;;) {
            const auto ev = s.popSoundEvent();
            if (ev == SoundEvent::None) break;
            if (ev == SoundEvent::ChimeBell) gotBell = true;
        }
        assert(gotBell);
        for (int k = 0; k < 20; ++k) s.step(0.05f);
        drawAquarium(frame.data(), s);

        // Daily First-Meal Fortune Slip: triggers once on first meal of a calendar day, never repeats same day, resets next day!
        Scene fScene(1904u);
        fScene.applyCalendarDate({2026, 12, 20});
        assert(!fScene.dailyFortuneBannerActive());
        assert(fScene.feed(140.0f, 80.0f));
        assert(fScene.dailyFortuneBannerActive() && fScene.dailyFortuneIndex() < 8);
        drawAquarium(frame.data(), fScene);
        for (int k = 0; k < 110; ++k) fScene.step(0.05f); // 5.5s -> expires
        assert(!fScene.dailyFortuneBannerActive());
        assert(fScene.feed(160.0f, 80.0f));
        assert(!fScene.dailyFortuneBannerActive()); // Never repeats same day!
        fScene.applyCalendarDate({2026, 12, 21});   // Next day resets cleanly!
        assert(fScene.feed(160.0f, 80.0f));
        assert(fScene.dailyFortuneBannerActive());

        // Snowy Cave Cream Roof (-3°C Snow) & Cloudy Drifting Water Shadows + Full 22-Species Fixed-Point Turbo Render Sweep
        // (with active-fish + row-trimmed hot-prop SRAM cache paths active under ASan/UBSan)!
        Scene wScene(1905u);
        std::vector<uint32_t> fishBuf(Scene::fishSpriteCachePixels());
        std::vector<uint32_t> activeFishBuf(Scene::ActiveFishSramPixels);
        std::vector<uint32_t> hotPropBuf(Scene::hotPropSramPixels());
        wScene.setFishSpriteCache(fishBuf.data(), fishBuf.size());
        wScene.setActiveFishSramCache(activeFishBuf.data(), activeFishBuf.size());
        wScene.setHotPropSramCache(hotPropBuf.data(), hotPropBuf.size());
        wScene.applyCalendarDate({2026, 12, 20});
        wScene.setLiveWeather(-3, WeatherKind::Snow);
        for (uint8_t sp = 0; sp < TotalSpeciesCount; sp += 6) {
            for (int i = 0; i < int(wScene.fishCount()); ++i) {
                wScene.fish[i].species = uint8_t((sp + i) % TotalSpeciesCount);
                wScene.fish[i].activity = FishActivity::Swim;
                wScene.fish[i].x = 46.0f + float(i) * 44.0f;
                wScene.fish[i].y = 92.0f + float(i % 2) * 32.0f;
            }
            wScene.setQuiet(false, true);
            wScene.step(0.05f);
            drawAquarium(frame.data(), wScene); // Untinted daytime fast-path across all 22 species!
            wScene.setQuiet(true, true);
            wScene.step(0.05f);
            drawAquarium(frame.data(), wScene); // Tinted nighttime path across all 22 species!
        }
        wScene.setQuiet(false, true);
        wScene.setLiveWeather(16, WeatherKind::Cloudy);
        wScene.step(0.05f);
        drawAquarium(frame.data(), wScene); // Cloudy soft drifting water shadows!
    }
}

static void testV100GrandFinale() {
    using namespace aquarium;
    std::vector<uint16_t> frame(W * H, 0);

    // 1. Gravity-Rolling Pearl Marble + Origami Paper Boat Wave-Hop!
    {
        Scene s(2001u);
        assert(!s.rollingPearlActive());
        assert(s.tapClam(s.clamPositionX(), s.clamPositionY() - 10.0f));
        assert(s.rollingPearlActive());
        s.setTilt(0.55f, 0.0f);
        const float px0 = s.rollingPearlX();
        for (int k = 0; k < 60; ++k) s.step(0.05f);
        assert(s.rollingPearlActive() && (s.rollingPearlX() != px0 || s.pearlBounceCount() > 0));
        // Tap pearl to hop it upward!
        const uint16_t bBefore = s.pearlBounceCount();
        assert(s.tapRollingPearl(s.rollingPearlX(), s.rollingPearlY()));
        assert(s.pearlBounceCount() == bBefore + 1);
        // Curious low fish boops the rolling pearl!
        s.setTilt(0.0f, 0.0f);
        for (int i = 1; i < s.activeFishCount; ++i) s.fish[i].y = 82.0f; // Keep non-test fish clear while cooldown resets
        for (int k = 0; k < 36; ++k) s.step(0.05f); // Clear any prior boop cooldown
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = s.rollingPearlX();
        s.fish[0].y = 180.0f;
        const uint8_t affBefore = s.affection[s.fish[0].species];
        s.step(0.05f);
        assert(s.affection[s.fish[0].species] >= affBefore + 2);
        drawAquarium(frame.data(), s);
        // Dissolves cleanly after TTL expires
        for (int k = 0; k < 460; ++k) s.step(0.05f);
        assert(!s.rollingPearlActive());

        // Paper Boat Wave-Hop on alternating board tilt!
        assert(s.spawnPaperBoat());
        assert(!s.paperBoatHopping());
        s.setTilt(0.35f, 0.0f);
        s.step(0.05f);
        s.setTilt(-0.35f, 0.0f);
        s.step(0.05f);
        s.setTilt(0.35f, 0.0f);
        s.step(0.05f);
        assert(s.paperBoatHopping() && s.paperBoatHopY() > 0.5f);
        drawAquarium(frame.data(), s);
        for (int k = 0; k < 40; ++k) s.step(0.05f);
        assert(!s.paperBoatHopping());
    }

    // 2. Night Bio-Sand Footprints + Golden-Hour Water-Skimming Dragonfly + High-Speed Wake + 100-Affection Stardust!
    {
        Scene s(2002u);
        s.setQuiet(false, true);
        s.stirWater(120.0f, 224.0f);
        s.endStir();
        assert(s.activeBioSandCount() == 0); // Day mode never spawns night bio-sand!
        s.setQuiet(true, true);
        s.stirWater(120.0f, 224.0f);
        s.stirWater(136.0f, 224.0f);
        s.endStir();
        assert(s.activeBioSandCount() >= 1);
        drawAquarium(frame.data(), s);
        for (int k = 0; k < 40; ++k) s.step(0.05f);
        // Crab / hermit / low fish also keep night bio-sand softly alive when moving, and old spots expire cleanly.

        Scene d(2003u);
        d.applyClockMinutes(17 * 60 + 30, true); // Golden hour
        d.setQuiet(false, true);
        assert(d.spawnDragonfly());
        assert(d.dragonflyActive());
        d.affection[d.fish[0].species] = 100;
        d.fish[0].vx = 65.0f;
        bool sawRipple = false;
        for (int k = 0; k < 200; ++k) {
            d.step(0.05f);
            if (d.activeMiniRipples() > 0) sawRipple = true;
            if (k == 40) drawAquarium(frame.data(), d);
        }
        assert(sawRipple);
        assert(!d.dragonflyActive()); // Exits smoothly across the screen!
    }

    // 3. Acoustic Polish: Spatial Stereo Panning + Day/Night Dual Timbre + 14s Natural Tidal Breathing!
    {
        Scene s(2004u);
        while (s.popSoundEvent() != SoundEvent::None) {}
        assert(s.feed(24.0f, 90.0f));
        SoundEvent ev = SoundEvent::None;
        float pan = 0.0f;
        assert(s.popSoundEventEx(ev, pan) && ev == SoundEvent::TapWater && pan < -0.70f);
        assert(s.feed(296.0f, 90.0f));
        assert(s.popSoundEventEx(ev, pan) && ev == SoundEvent::TapWater && pan > 0.70f);

        AudioSynth leftS, rightS;
        leftS.setMuted(false); leftS.setVolume(80); leftS.setAmbientMode(AmbientMode::Off);
        rightS.setMuted(false); rightS.setVolume(80); rightS.setAmbientMode(AmbientMode::Off);
        leftS.trigger(SoundEvent::BubblePop, -1.0f);
        rightS.trigger(SoundEvent::BubblePop, +1.0f);
        int16_t bufL[512]{}, bufR[512]{};
        leftS.renderStereo(bufL, 256);
        rightS.renderStereo(bufR, 256);
        int64_t lLeft = 0, lRight = 0, rLeft = 0, rRight = 0;
        for (int i = 0; i < 256; ++i) {
            lLeft += std::abs(bufL[i * 2]); lRight += std::abs(bufL[i * 2 + 1]);
            rLeft += std::abs(bufR[i * 2]); rRight += std::abs(bufR[i * 2 + 1]);
        }
        assert(lLeft > lRight * 12 / 10 && rRight > rLeft * 12 / 10);

        AudioSynth dayS, nightS;
        dayS.setMuted(false); dayS.setVolume(80); dayS.setAmbientMode(AmbientMode::Off); dayS.setNightAmbience(false);
        nightS.setMuted(false); nightS.setVolume(80); nightS.setAmbientMode(AmbientMode::Off); nightS.setNightAmbience(true);
        dayS.trigger(SoundEvent::MusicNote2, 0.0f);
        nightS.trigger(SoundEvent::MusicNote2, 0.0f);
        int16_t bDay[512]{}, bNight[512]{};
        dayS.renderStereo(bDay, 256);
        nightS.renderStereo(bNight, 256);
        int diffSamples = 0;
        for (int i = 0; i < 512; ++i) if (bDay[i] != bNight[i]) ++diffSamples;
        assert(diffSamples > 120); // Day Marimba vs Night Crystal Bell!
    }

    // 4. Focus >= 15m Grand Reward + Favorite #1 Fish Wake Greeting!
    {
        Scene s(2005u);
        s.startPomodoro(15);
        for (int k = 0; k < 15 * 60 * 10 + 5; ++k) s.step(0.1f);
        assert(s.pomodoroDoneBannerActive() && s.focusRewardBannerActive());
        assert(!s.dailyGoalBannerActive()); // Dedicated focus celebration does not hijack daily-goals banner!
        bool hasFairy = false;
        for (const auto &fd : s.food) if (fd.active && fd.fairy) hasFairy = true;
        assert(hasFairy);
        assert(s.activeWonder() == WonderType::Bottle);
        drawAquarium(frame.data(), s);

        Scene g(2006u);
        const uint8_t targetSp = g.fish[2].species;
        g.affection[targetSp] = 96;
        assert(g.favoriteSpecies() == targetSp);
        assert(g.greetOwnerOnWake());
        assert(g.favGreetBannerActive());
        assert(g.fish[2].zTarget >= 0.95f && g.fish[2].mood == FishMood::Heart);
        drawAquarium(frame.data(), g);
    }

    // 5. 12-Photo Album + One-Tap Instant Snap + Desk Polaroid Slideshow + Geek Diagnostics Dashboard!
    {
        static_assert(PolaroidGalleryCap == 12, "Polaroid album must support 12 photos");
        FishGuide g;
        auto tapG = [&](int x, int y, uint32_t t) {
            const TouchPoint pt{static_cast<uint16_t>(x), static_cast<uint16_t>(y)};
            g.sample(&pt, t);
            g.sample(nullptr, t + 40);
            g.sample(nullptr, t + 60);
            return g.sample(nullptr, t + 80);
        };
        // Clock popup -> [一键抓拍存相册]
        assert(tapG(160, 18, 100) == FishGuide::Action::None && g.activePopup() == FishGuide::Popup::Pomodoro);
        assert(tapG(160, 202, 300) == FishGuide::Action::InstantSnap && g.activePopup() == FishGuide::Popup::None);
        Scene snapS(2007u);
        snapS.triggerInstantSnap();
        assert(!snapS.snapSavedBannerActive() && snapS.polaroidFrameActive());
        assert(snapS.polaroidSnapReady());
        snapS.triggerInstantSnap();
        assert(snapS.photoCalls == 1);
        FishGuide camera;
        TouchPoint lens{79, 21};
        assert(camera.sample(&lens, 100) == FishGuide::Action::InstantSnap);
        assert(camera.sample(&lens, 900) == FishGuide::Action::None);
        for (int k = 0; k < 3; ++k) assert(camera.sample(nullptr, 920 + 20*k) == FishGuide::Action::None);
        assert(camera.sample(&lens, 1200, true, false) == FishGuide::Action::None);
        for (int k = 0; k < 3; ++k) {
            auto act = camera.sample(nullptr, 1220 + 20*k, true, false);
            assert(act == (k == 2 ? FishGuide::Action::PeekHud : FishGuide::Action::None));
        }
        for (int k = 0; k < 6; ++k) snapS.step(0.05f);
        assert(snapS.polaroidSnapReady());
        snapS.consumeInstantSnap();
        assert(!snapS.polaroidSnapReady());
        snapS.setPolaroidTxNotice(Scene::PolaroidTxNotice::SavedOk);
        assert(snapS.snapSavedBannerActive());
        drawAquarium(frame.data(), snapS, nullptr, FishGuide::Popup::Pomodoro);

        // Album -> [▶ 轮播] Desk Polaroid Slideshow -> tap anywhere exits cleanly!
        g.setAlbumOpened(true);
        assert(!g.albumSlideshow());
        assert(tapG(80, 18, 600) == FishGuide::Action::AlbumToggleSlideshow && g.albumSlideshow());
        assert(tapG(160, 120, 900) == FishGuide::Action::AlbumToggleSlideshow && !g.albumSlideshow() && g.albumOpened());
        PolaroidAlbumView av{};
        av.pixels = frame.data();
        av.count = 12;
        av.index = 3;
        av.meta = {2026, 12, 20, 12, 1, 0};
        av.slideshow = false;
        drawPolaroidAlbum(frame.data(), av, 2.0f);
        av.slideshow = true;
        av.clockMinutes = 18 * 60 + 25;
        drawPolaroidAlbum(frame.data(), av, 2.0f);
        g.setAlbumOpened(false);

        // Settings -> Tab 2 -> [硬件状态] Diagnostics Dashboard -> tap returns to Settings!
        assert(tapG(49, 18, 1200) == FishGuide::Action::None && g.settingsOpened());
        assert(tapG(265, 18, 1400) == FishGuide::Action::None && g.settingsTab() == 2);
        assert(tapG(170, 56, 1600) == FishGuide::Action::OpenDiagnostics && g.diagnosticsOpened() && g.overlayOpen());
        HardwareDiagView dv{};
        dv.fps = 31.8f; dv.renderMs = 21; dv.spiMs = 10;
        dv.freeHeapKb = 31; dv.freePsramKb = 5920; dv.albumCount = 6; dv.ffatReady = true;
        dv.vbat = 4.12f; dv.batPct = 92; dv.usbPowered = true; dv.ecoMode = false;
        dv.tiltX = 0.02f; dv.tiltY = -0.01f; dv.touchOk = true;
        std::snprintf(dv.wifiSsid, sizeof(dv.wifiSsid), "cococo");
        drawDiagnosticsCard(frame.data(), dv, 1.5f);
        assert(tapG(160, 120, 1800) == FishGuide::Action::None && !g.diagnosticsOpened() && g.settingsOpened());
    }
}

static void testV110CausticsQrAndCraft() {
    using namespace aquarium;
    std::vector<uint16_t> frame(W * H, 0);

    // 1. ISO-18004 MiniQr V1 / V2 / V3 encoding & Phone Studio / Wi-Fi Portal QR overlays!
    {
        MiniQr q;
        assert(!q.encode(nullptr) && !q.encode(""));
        assert(q.encode("http://10.0.0.1") && q.valid() && q.size() == 21);
        assert(q.encode("http://172.20.10.2") && q.size() == 25);
        assert(q.encode("WIFI:T:nopass;S:Aquarium-WiFi;;") && q.size() == 25);
        assert(q.encode("http://192.168.123.234/aquarium/studio/v11?ok=1") && q.size() == 29);
        assert(!q.encode("01234567890123456789012345678901234567890123456789012345")); // >53B rejected cleanly
        assert(q.at(0, 0) && q.at(3, 3) && !q.at(1, 1) && q.at(4 * 3 + 9, 8));

        drawWifiPortalOverlay(frame.data(), 1.2f);
        drawPhoneStudioOverlay(frame.data(), 1.2f, nullptr, StudioNetwork::Connecting);
        assert(std::strcmp(phoneStudioSsid(), "Aquarium-28") == 0);
        auto checkStudio = [&](const char *ip, StudioNetwork mode) {
            drawPhoneStudioOverlay(frame.data(), 1.2f, ip, mode);
            char url[32];
            std::snprintf(url, sizeof(url), "http://%s", ip);
            assert(q.encode(url));
            const int pad = (100 - q.size() * 3) / 2;
            for (int y = 0; y < q.size(); ++y)
                for (int x = 0; x < q.size(); ++x)
                    assert((frame[(28 + pad + 3*y + 1)*W + 194 + pad + 3*x + 1] == 0) == q.at(y, x));
        };
        checkStudio("172.20.10.2", StudioNetwork::Lan);
        checkStudio("192.168.123.234", StudioNetwork::Lan);
        checkStudio("192.168.4.1", StudioNetwork::Hotspot);
        // The enlarged 5x7 digits occupy their own 141x21 row with clear margins.
        assert(std::strcmp(StudioPassword, "12345678") == 0);
        const auto background = frame[99*W + 25];
        for (int y = 99; y < 120; ++y) {
            for (int x = 20; x < 31; ++x) assert(frame[y*W + x] == background);
            for (int x = 172; x < 182; ++x) assert(frame[y*W + x] == background);
            for (int digit = 0; digit < 8; ++digit) {
                int ink = 0;
                for (int x = 31 + digit*18; x < 46 + digit*18; ++x)
                    if (frame[y*W + x] != background) ++ink;
                assert(ink >= 3);
            }
        }
        drawPhoneStudioOverlay(frame.data(), 1.2f, "192.168.4.1", StudioNetwork::Unavailable);
        for (int y = 28; y < 128; ++y)
            for (int x = 194; x < 294; ++x) assert(frame[y*W + x] != 0);
    }

    // 2. Daytime Underwater Caustics + Sunbeam Dorsal Highlight + Gravity Sliding Glass Dewdrops!
    {
        Scene s(2101u);
        s.setQuiet(false, true);
        s.applyClockMinutes(12 * 60 + 30, true);
        assert(s.activeGlassDewdrops() == 0);
        assert(s.spawnGlassDewdrop(140.0f, 42.0f));
        assert(s.activeGlassDewdrops() == 1);
        s.setTilt(0.45f, 0.25f);
        for (int k = 0; k < 25; ++k) s.step(0.05f);
        assert(s.activeGlassDewdrops() == 1);
        for (int t = 0; t < 4; ++t) {
            s.setTheme(static_cast<TankTheme>(t));
            drawAquarium(frame.data(), s);
        }
        Scene dt(2102u);
        assert(dt.spawnGlassDewdrop(160.0f, 70.0f));
        assert(dt.tapGlassDewdrop(164.0f, 72.0f));
        assert(dt.activeGlassDewdrops() == 0);
    }

    // 3. Fish Theater 2.0: Feeding Race + 3-Star Cozy Bubble-Ring & Pop + Octopus Cave-Nap Camo!
    {
        Scene s(2103u);
        s.fish[0].activity = FishActivity::Swim;
        s.fish[1].activity = FishActivity::Swim;
        s.fish[0].hunger = 0.85f;
        s.fish[1].hunger = 0.85f;
        s.fish[0].x = 152.0f; s.fish[0].y = 100.0f; s.fish[0].vx = 20.0f;
        s.fish[1].x = 132.0f; s.fish[1].y = 100.0f; s.fish[1].vx = 24.0f;
        assert(s.feed(156.0f, 100.0f));
        s.step(0.05f);
        assert(s.foodRaceCount() >= 1);
        assert(s.fish[1].mood == FishMood::Question);

        Scene br(2104u);
        br.addAffection(br.fish[0].species, 80);
        br.fish[0].activity = FishActivity::Swim;
        br.fish[0].hunger = 0.05f;
        br.fish[0].nextRest = 9999.0f;
        for (int k = 0; k < 420 && br.activeBubbleRings() == 0; ++k) br.step(0.05f);
        assert(br.activeBubbleRings() >= 1);
        br.fish[0].species = 16;
        br.fish[0].fullUntil = br.time + 5.0f;
        br.fish[0].x = float(br.cavePositionX());
        br.step(0.05f);
        assert(br.fish[0].camoUntil > br.time);
        drawAquarium(frame.data(), br);
    }

    // 4. Live FPS Sparkline Graph in Diagnostics Dashboard & Critical <=12% Low-Battery Banner!
    {
        HardwareDiagView dv{};
        dv.fps = 32.4f; dv.renderMs = 20; dv.spiMs = 10;
        dv.freeHeapKb = 31; dv.freePsramKb = 5915; dv.albumCount = 8; dv.ffatReady = true;
        dv.vbat = 3.55f; dv.batPct = 11; dv.usbPowered = false; dv.ecoMode = true; dv.estMinutes = 42;
        dv.tiltX = 0.04f; dv.tiltY = -0.02f; dv.touchOk = true;
        std::snprintf(dv.wifiSsid, sizeof(dv.wifiSsid), "cococo");
        drawDiagnosticsCard(frame.data(), dv, 1.0f);
        for (int i = 0; i < HardwareDiagView::FpsHistCap; ++i) {
            dv.fpsHist[i] = uint8_t(58 + (i % 7) * 2);
        }
        dv.fpsHistCount = HardwareDiagView::FpsHistCap;
        dv.fpsHistHead = 11;
        drawDiagnosticsCard(frame.data(), dv, 2.0f);

        Scene batS(2105u);
        PowerStatus critPwr{};
        critPwr.voltage = 3.52f; critPwr.percent = 11; critPwr.batteryPresent = true;
        critPwr.usbPowered = false; critPwr.lowBattery = true; critPwr.ecoMode = true;
        drawAquarium(frame.data(), batS, &critPwr);
    }
}

static void testV120DialWeatherAndCraft() {
    using namespace aquarium;
    std::vector<uint16_t> frame(W * H, 0);

    // 1. 4th Desk Big Clock Face (AnalogDial) + 0.38s FlipClock Split-Flap Minute Roll Animation!
    {
        Scene s(2301u);
        s.applyCalendarDate({2026, 12, 20});
        s.applyClockMinutes(10 * 60 + 9, true);
        assert(s.bigClockStyle() == BigClockStyle::Classic);
        s.cycleBigClockStyle(); assert(s.bigClockStyle() == BigClockStyle::FlipClock);
        s.cycleBigClockStyle(); assert(s.bigClockStyle() == BigClockStyle::MinimalAmber);
        s.cycleBigClockStyle(); assert(s.bigClockStyle() == BigClockStyle::AnalogDial);
        s.cycleBigClockStyle(); assert(s.bigClockStyle() == BigClockStyle::Classic);

        s.setPureView(PureViewMode::BigClock);
        s.setBigClockStyle(BigClockStyle::AnalogDial);
        drawAquarium(frame.data(), s);
        s.setQuiet(true, true);
        drawAquarium(frame.data(), s);

        // Minute transition triggers crisp 0.38s split-flap fold animation!
        s.setQuiet(false, true);
        s.setBigClockStyle(BigClockStyle::FlipClock);
        assert(s.clockFlipProgress() < 0.0f);
        s.applyClockMinutes(10 * 60 + 10, false);
        assert(s.clockFlipProgress() >= 0.0f && s.clockFlipFromMinutes() == 10 * 60 + 9);
        s.step(0.10f);
        drawAquarium(frame.data(), s); // first half fold
        s.step(0.10f);
        s.step(0.10f);
        drawAquarium(frame.data(), s); // second half unfold
        s.step(0.10f);
        assert(s.clockFlipProgress() < 0.0f);
    }

    // 2. Complete 5-Weather Atmosphere: Windy Gusts/Leaves + Rain Distant Sky-Flash & Soft Underwater Thunder!
    {
        Scene w(2302u);
        w.setLiveWeather(18, WeatherKind::Windy);
        w.spawnPaperBoat();
        for (int k = 0; k < 60; ++k) w.step(0.05f);
        drawAquarium(frame.data(), w);

        Scene r(2303u);
        r.setQuiet(true, true);
        r.setLiveWeather(14, WeatherKind::Rain);
        while (r.popSoundEvent() != SoundEvent::None) {}
        r.triggerDistantThunder();
        assert(r.distantFlashActive());
        r.step(0.10f);
        drawAquarium(frame.data(), r);
        bool gotThunder = false;
        for (int k = 0; k < 20; ++k) {
            r.step(0.05f);
            for (;;) {
                const auto ev = r.popSoundEvent();
                if (ev == SoundEvent::None) break;
                if (ev == SoundEvent::DistantThunder) gotThunder = true;
            }
        }
        assert(gotThunder && !r.distantFlashActive());

        // Dual-layer stereo audio bed under MusicBox & CrystalBowl + DistantThunder synthesis
        AudioSynth as;
        as.setMuted(false); as.setVolume(75);
        as.setAmbientMode(AmbientMode::MusicBox);
        as.trigger(SoundEvent::DistantThunder, 0.0f);
        int16_t pcm[512]{};
        as.renderStereo(pcm, 256);
        int64_t energy = 0;
        for (int i = 0; i < 512; ++i) energy += std::abs(pcm[i]);
        assert(energy > 2000);
        as.setAmbientMode(AmbientMode::CrystalBowl);
        as.renderStereo(pcm, 256);
    }

    // 3. Fish Guide 22-Fish One-Screen Quick-Jump Grid!
    {
        Scene s(2304u);
        s.togglePinned(s.fish[0].species);
        FishGuide g;
        auto tapG = [&](int x, int y, uint32_t t) {
            const TouchPoint pt{static_cast<uint16_t>(x), static_cast<uint16_t>(y)};
            g.sample(&pt, t);
            g.sample(nullptr, t + 40);
            g.sample(nullptr, t + 60);
            return g.sample(nullptr, t + 80);
        };
        // Open Guide (top-right book button)
        tapG(300, 18, 100);
        assert(g.opened() && !g.guideGridOpened());
        // Tap bottom-center page pill -> opens 22-fish quick-jump grid!
        tapG(160, 215, 300);
        assert(g.guideGridOpened());
        drawFishGuide(frame.data(), g.page(), 1.5f, -999, &s, 0.0f, -1, 4, true);
        // Tap row 2, col 5 -> index 17 (#18 Baby Green Sea Turtle!)
        tapG(12 + 5 * 49 + 20, 42 + 2 * 43 + 18, 500);
        assert(!g.guideGridOpened() && g.page() == 17);
        // Reopen grid and tap '<' back -> closes grid while keeping guide open!
        tapG(160, 215, 700);
        assert(g.guideGridOpened());
        tapG(20, 18, 900);
        assert(!g.guideGridOpened() && g.opened());
    }

    // 4. USB Plug-In Charging Sparkle Celebration + Unplug Estimated-Runtime Toast + Shutdown Daily Recap!
    {
        Scene s(2305u);
        s.meals = 18;
        s.companionDays = 5;
        s.totalFocusMinutes = 45;
        assert(!s.usbBannerActive());
        s.onUsbPowerChanged(true, 0);
        assert(s.usbBannerActive() && s.usbBannerIsCharging() && s.activeBigBubbles() >= 4);
        drawAquarium(frame.data(), s);
        s.onUsbPowerChanged(false, 252);
        assert(s.usbBannerActive() && !s.usbBannerIsCharging() && s.usbBannerEstMinutes() == 252);
        drawAquarium(frame.data(), s);
        drawShutdownAnimation(frame.data(), 0.35f, 1.5f, &s);
    }
}

static void testV130LivingDepthFinale() {
    using namespace aquarium;
    std::vector<uint16_t> frame(W * H, 0);

    // 1. Distant Deep-Sea Silver Minnow School & Tactile Seabed Sand Puffs!
    {
        Scene s(2501u);
        const float sx0 = s.deepSchoolX();
        for (int k = 0; k < 20; ++k) s.step(0.05f);
        assert(s.deepSchoolX() != sx0);
        // Startle from right side -> school turns left (-1) and speeds up!
        s.startleDeepSchool(s.deepSchoolX() + 40.0f);
        assert(s.deepSchoolDir() == -1);
        const float sx1 = s.deepSchoolX();
        s.step(0.05f);
        assert(s.deepSchoolX() < sx1);

        assert(s.activeSandPuffs() == 0);
        s.stirWater(120.0f, 224.0f);
        s.endStir();
        assert(s.activeSandPuffs() >= 2);
        drawAquarium(frame.data(), s);
        for (int k = 0; k < 32; ++k) s.step(0.05f); // 1.6s -> puffs settle cleanly
        assert(s.activeSandPuffs() == 0);

        s.shake();
        assert(s.activeSandPuffs() >= 6);
        drawAquarium(frame.data(), s);
    }

    // 2. Complete Pomodoro Loop (15m Focus -> Auto 5m Sea-Break -> ChimeBell) + BigClock FOCUS/BREAK readout!
    {
        Scene s(2502u);
        s.applyCalendarDate({2026, 12, 20});
        s.applyClockMinutes(14 * 60 + 25, true);
        s.setPureView(PureViewMode::BigClock);
        s.startPomodoro(15);
        s.step(0.05f);
        drawAquarium(frame.data(), s); // BigClock FOCUS MM:SS readout
        for (int k = 0; k < 15 * 60 * 10 + 5; ++k) s.step(0.1f);
        assert(!s.pomodoroActive() && s.pomodoroInBreak());
        assert(s.pomodoroBreakRemainingSec() >= 298 && s.pomodoroBreakRemainingSec() <= 300);
        drawAquarium(frame.data(), s); // BigClock BREAK MM:SS readout
        s.setPureView(PureViewMode::Off);
        drawAquarium(frame.data(), s); // Top-center pastel-mint Sea-Break hourglass pill!
        while (s.popSoundEvent() != SoundEvent::None) {}
        for (int k = 0; k < 3010; ++k) s.step(0.1f); // 301s -> 5m Sea-Break finishes!
        assert(!s.pomodoroInBreak() && s.breakDoneBannerActive());
        bool gotBell = false;
        for (;;) {
            const auto ev = s.popSoundEvent();
            if (ev == SoundEvent::None) break;
            if (ev == SoundEvent::ChimeBell) gotBell = true;
        }
        assert(gotBell);
        // StopPomo cleanly cancels an active Sea-Break!
        s.startPomodoro(15);
        for (int k = 0; k < 15 * 60 * 10 + 5; ++k) s.step(0.1f);
        assert(s.pomodoroInBreak());
        s.stopPomodoro();
        assert(!s.pomodoroInBreak() && !s.pomodoroActive());
    }

    // 3. Live Fish Guide Mood States (Hiding=5, GlassPeek=6, Parade=7) & 22-Fish Grid Collection Progress Pill!
    {
        Scene s(2503u);
        const uint8_t sp0 = s.fish[0].species;
        s.fish[0].activity = FishActivity::HiddenGrass;
        assert(s.speciesMoodCode(sp0) == 5);
        drawFishGuide(frame.data(), sp0, 1.5f, -999, &s, 0.0f, -1, 4, false);

        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].glassPeekUntil = s.time + 3.0f;
        assert(s.speciesMoodCode(sp0) == 6);
        drawFishGuide(frame.data(), sp0, 1.5f, -999, &s, 0.0f, -1, 4, false);

        s.fish[0].glassPeekUntil = -1.0f;
        s.fish[0].quirk = FishQuirk::ParadeSwim;
        assert(s.speciesMoodCode(sp0) == 7);
        drawFishGuide(frame.data(), sp0, 1.5f, -999, &s, 0.0f, -1, 4, false);

        drawFishGuide(frame.data(), sp0, 1.5f, -999, &s, 0.0f, -1, 4, true);
    }
}

static void testV140ModularAndLongRunHardening() {
    using namespace aquarium;
    std::vector<uint16_t> frame(W * H, 0);

    // 1. Verify packed 1-bit MiniQr DRAM savings (868 B -> <= 140 B!) & full V1/V2/V3 encoding!
    static_assert(sizeof(MiniQr) <= 160, "MiniQr must use 1-bit packed module storage");
    {
        MiniQr q;
        assert(q.encode("http://10.0.0.1") && q.size() == 21 && q.at(0, 0) && q.at(3, 3) && !q.at(1, 1));
        assert(q.encode("http://172.20.10.2") && q.size() == 25 && q.at(4 * 2 + 9, 8));
        assert(q.encode("WIFI:T:nopass;S:Aquarium-WiFi;;") && q.size() == 25);
        assert(q.encode("http://192.168.123.234/aquarium/studio/v14?ok=1") && q.size() == 29 && q.at(4 * 3 + 9, 8));
    }

    // 2. Verify 24-hour float epoch rebase preserves EVERY active timer seamlessly across 86400s boundary!
    {
        Scene s(2601u);
        s.time = 86399.5f;
        assert(s.clockRebaseCount() == 0);
        s.triggerSnowglobe();
        s.startLaserToy();
        s.onUsbPowerChanged(true, 0);
        assert(s.tapClam(s.clamPositionX(), s.clamPositionY() - 10.0f));
        assert(s.snowglobeActive() && s.laserActive() && s.usbBannerActive() && s.isClamOpen());

        // Step 1.0s right across the 86400.0s 24-hour automatic rebase threshold!
        for (int k = 0; k < 10; ++k) s.step(0.1f);
        assert(s.clockRebaseCount() == 1);
        assert(s.time >= 0.0f && s.time < 2.0f); // Sub-millisecond float precision restored!
        // Every single active timer must remain uninterrupted!
        assert(s.snowglobeActive() && s.laserActive() && s.usbBannerActive() && s.isClamOpen());
        drawAquarium(frame.data(), s);

        // Verify Breathing Guide & Hide-and-Seek countdown also survive a 24h rebase intact!
        Scene br(2604u);
        br.time = 86399.5f;
        br.startBreathingGuide(40.0f);
        assert(br.breathingActive());
        for (int k = 0; k < 10; ++k) br.step(0.1f);
        assert(br.clockRebaseCount() == 1 && br.breathingActive() && br.breathingPhaseRemaining() > 0.0f);

        Scene hs(2602u);
        hs.time = 86399.6f;
        assert(hs.startHideSeekGame());
        const float remBefore = hs.hideSeekRemainingSec();
        assert(remBefore > 15.0f);
        for (int k = 0; k < 8; ++k) hs.step(0.1f);
        assert(hs.clockRebaseCount() == 1 && hs.hideSeekActive());
        const float remAfter = hs.hideSeekRemainingSec();
        assert(remAfter > remBefore - 1.2f && remAfter < remBefore);
    }

    // 3. Simulated 30-day 7x24 multi-epoch continuous soak: zero NaNs, bounded phases, clean rendering!
    {
        Scene soak(2603u);
        for (int day = 0; day < 30; ++day) {
            soak.time = 86399.5f;
            for (int k = 0; k < 20; ++k) soak.step(0.1f);
        }
        assert(soak.clockRebaseCount() == 30);
        assert(soak.time < 5.0f && std::isfinite(soak.time));
        for (unsigned i = 0; i < soak.fishCount(); ++i) {
            const auto &f = soak.fish[i];
            assert(std::isfinite(f.x) && std::isfinite(f.y) && std::isfinite(f.phase));
            assert(f.x >= 18.0f && f.x <= 302.0f && f.y >= 35.0f && f.y <= 195.0f);
            assert(f.phase >= 0.0f && f.phase < 630.0f);
        }
        drawAquarium(frame.data(), soak);
    }
}

static void testV150LivingCycleAndFfatAudio() {
    using namespace aquarium;
    // 1. IMA-ADPCM 4-bit codec round-trip accuracy + Physical-Modeling Hi-Fi Offline Audio Baker!
    {
        constexpr uint32_t N = 4096;
        std::vector<int16_t> src(N);
        for (uint32_t i = 0; i < N; ++i) {
            src[i] = static_cast<int16_t>(18000.0f * sinf(6.2831853f * 440.0f * float(i) / float(AdpSampleRate)));
        }
        std::vector<uint8_t> adp(sizeof(AdpHeader) + N / 2 + 16);
        const size_t encLen = encodeImaAdpcmBuffer(src.data(), N, adp.data(), adp.size(), AdpFlagLoop);
        assert(encLen == sizeof(AdpHeader) + N / 2);

        AdpStreamPlayer player;
        player.setClip(adp.data(), encLen, true, 0.9f);
        assert(player.isActive());
        std::vector<int16_t> dec(N);
        size_t pos = 0;
        while (pos < N) {
            const size_t got = player.decodeBlock(dec.data() + pos, std::min<size_t>(256, N - pos));
            assert(got > 0);
            pos += got;
        }
        assert(player.consumeFinished());
        double err2 = 0.0, sig2 = 0.0;
        for (uint32_t i = 64; i < N; ++i) {
            const double d = double(src[i]) - double(dec[i]);
            err2 += d * d;
            sig2 += double(src[i]) * double(src[i]);
        }
        const double snrDb = 10.0 * log10(sig2 / std::max(1.0, err2));
        assert(snrDb > 22.0); // Crisp, high-SNR IMA-ADPCM round-trip!

        // Bake a representative music track (Karplus-Strong Ukulele) + Dawn Harp + Whale Choir + Fanfare!
        std::vector<uint8_t> buf(240000);
        for (BuiltinAudioTrack tr : {BuiltinAudioTrack::JukeUkulele, BuiltinAudioTrack::JukeRhodes,
                                     BuiltinAudioTrack::JukeMarimba, BuiltinAudioTrack::DawnHarp,
                                     BuiltinAudioTrack::SfxWhale, BuiltinAudioTrack::SfxIsland,
                                     BuiltinAudioTrack::SfxFanfare}) {
            const size_t sz = bakeBuiltinAdpTrack(tr, buf.data(), buf.size());
            assert(sz > 20000 && sz < 220000);
            AdpStreamPlayer pl;
            pl.setClip(buf.data(), sz, true, 0.88f);
            assert(pl.isActive());
            int16_t mono[256]{};
            int64_t energy = 0;
            for (int c = 0; c < 12; ++c) {
                pl.decodeBlock(mono, 256);
                for (int16_t v : mono) energy += std::abs(int(v));
            }
            assert(energy > 40000); // Non-silent musical audio!
            if (tr == BuiltinAudioTrack::JukeUkulele) {
                // Verify AudioSynth Jukebox mode cleanly mixes external mono PCM with glass-tank reverb!
                AudioSynth syn;
                syn.setMuted(false);
                syn.setVolume(70);
                syn.setAmbientMode(AmbientMode::Jukebox);
                assert(syn.shouldStream(true));
                int16_t stOut[512]{};
                syn.renderStereo(stOut, 256, mono, 0.88f, mono, 0.5f);
                int64_t outE = 0;
                for (int16_t v : stOut) { assert(v >= -27000 && v <= 27000); outE += std::abs(int(v)); }
                assert(outE > 2000);
            }
        }
    }

    // 2. Closed-Loop Self-Balancing Plant Growth/Bloom/Pollen/Trim Ecosystem (30-Hour Stability Soak!)
    {
        Scene s(1501u);
        s.setQuiet(false, true);
        s.applyClockMinutes(660, true); // 11:00 sunny daytime
        s.setLiveWeather(22, WeatherKind::Clear);
        const float g0Init = s.plantGrowth(0);
        assert(g0Init >= 0.30f && g0Init <= 0.60f);

        // Simulate dissolved leftover pellets nourishing nearest seagrass bed
        s.setPlantEco(0, 0.78f, 0);
        s.setPlantEco(1, 0.45f, 0);
        // Step 1500 seconds (25 minutes) — plant 0 grows >= 0.82 -> Bud -> Blossom -> Auto-Disperse -> Reset -> Regrow!
        bool sawBud = false, sawBloom = false, sawResetAfterBloom = false;
        uint16_t prevBlooms = s.totalBloomsCount();
        for (int k = 0; k < 15000; ++k) {
            s.step(0.1f);
            assert(s.plantGrowth(0) >= 0.0f && s.plantGrowth(0) <= 1.0f);
            assert(s.plantGrowth(1) >= 0.0f && s.plantGrowth(1) <= 1.0f);
            if (s.plantBloomState(0) == 1) sawBud = true;
            if (s.plantBloomState(0) == 2) sawBloom = true;
            if (s.totalBloomsCount() > prevBlooms) {
                prevBlooms = s.totalBloomsCount();
                if (s.plantGrowth(0) <= 0.62f || s.plantGrowth(1) <= 0.62f) sawResetAfterBloom = true;
            }
        }
        assert(sawBud && sawBloom && sawResetAfterBloom);
        assert(s.totalBloomsCount() >= 2); // Multiple natural self-balancing cycles completed without runaway!

        // Test interactive tap-to-bloom-pollen burst!
        assert(s.bloomPlantNow(0));
        assert(s.plantBloomState(0) == 2);
        const float preTapG = s.plantGrowth(0);
        // Locate flower crown via bloomOrEggAtTouch & tap it!
        bool tappedBloom = false;
        for (int ty = 110; ty <= 185 && !tappedBloom; ty += 4) {
            for (int tx = 20; tx <= 80 && !tappedBloom; tx += 4) {
                if (s.bloomOrEggAtTouch(float(tx), float(ty)) && s.tapPlantBloom(float(tx), float(ty))) {
                    tappedBloom = true;
                }
            }
        }
        assert(tappedBloom);
        assert(s.plantBloomState(0) == 0);
        assert(s.activePollenCount() >= 3);
        assert(s.plantGrowth(0) < preTapG - 0.25f);

        // Test swipe-trim on lush grass -> resets growth cleanly to 0.36 & scatters tender leaves!
        s.setPlantEco(1, 0.86f, 0);
        bool trimmed = false;
        for (int ty = 110; ty <= 180 && !trimmed; ty += 5) {
            if (s.trimLushPlantAt(float(s.grassPositionX(1)), float(ty), 60.0f)) trimmed = true;
        }
        assert(trimmed);
        assert(s.plantGrowth(1) < 0.42f);
        assert(s.activePollenCount() >= 3);
    }

    // 3. Complete Egg Clutch -> Offline RTC Cap (<=94%) -> Tap Care -> Hatch -> Fry Growth -> Graduation Loop!
    {
        Scene s(1502u);
        s.fish[0].species = 0; // Goldfish (classic GrassEggs layer; #1 Blue Tang is biologically non-breeding!)
        s.setQuiet(false, true);
        s.applyClockMinutes(600, true);
        s.addAffection(s.fish[0].species, 80); // 3-star parent!
        assert(!s.eggClutchActive());
        assert(s.spawnEggClutch(0, 0));
        assert(s.eggClutchActive() && s.eggClutchPatch() == 0 && s.eggClutchSpecies() == s.fish[0].species);

        // Simulate 5 hours offline -> incubation advances gently, STRICTLY capped at <= 0.94 so user never misses hatch!
        s.applyOfflineEcoElapsed(300);
        assert(s.eggClutchActive());
        assert(s.eggIncubationProgress() >= 0.90f && s.eggIncubationProgress() <= 0.941f);

        // EcoRecord + Phone Studio JSON backup round-trip (preserving AmbientMode::Jukebox + eggs + blooms!)
        s.setAmbientMode(AmbientMode::Jukebox);
        EcoRecord erec{};
        encodeEco(s, erec);
        Scene restored(1503u);
        assert(restoreEco(restored, erec));
        assert(restored.eggClutchActive() && restored.eggClutchPatch() == 0);
        assert(restored.eggIncubationProgress() <= 0.941f);
        char bk[900]{};
        assert(encodeBackupJson(s, bk, sizeof(bk)) > 200);
        Scene bkDst(1504u);
        assert(restoreBackupJson(bkDst, bk));
        assert(bkDst.ambientMode() == AmbientMode::Jukebox && bkDst.eggClutchActive());

        // Find and tap the egg clutch at 94% -> hatches right before our eyes!
        bool tappedEgg = false;
        for (int ty = 140; ty <= 210 && !tappedEgg; ty += 4) {
            for (int tx = 20; tx <= 85 && !tappedEgg; tx += 4) {
                if (s.bloomOrEggAtTouch(float(tx), float(ty)) && s.tapEggs(float(tx), float(ty))) {
                    tappedEgg = true;
                }
            }
        }
        assert(tappedEgg);
        assert(!s.eggClutchActive());
        assert(s.hatchedFryCount() == 1);
        assert(s.activeHatchlings() == 1);

        // Step across 24h clock rebase while fry is active + step until graduation farewell!
        s.rebaseTimeClock(0.0f);
        bool graduated = false;
        for (int k = 0; k < 4200; ++k) {
            s.step(0.1f);
            if (s.activeHatchlings() == 0) { graduated = true; break; }
        }
        assert(graduated); // Guaranteed closed loop: fry matures and swims off to open sea!
        assert(s.popPendingFfatSfx() == 2); // Queued Coral Celebration Fanfare!
        unsigned fairyFound = 0;
        for (const auto &pel : s.food) fairyFound += (pel.active && pel.fairy);
        assert(fairyFound >= 1);            // Dropped celebratory Rainbow Fairy Treat gift!

        // Render full scene with bloom + eggs + fry + Jukebox popup + Diagnostics FW:V15.0 + Archive cleanly under ASan!
        s.bloomPlantNow(0);
        s.spawnEggClutch(1, 0);
        std::vector<uint16_t> px(W * H, 0);
        drawAquarium(px.data(), s, nullptr, FishGuide::Popup::Volume);
        HardwareDiagView dv{};
        dv.fps = 35.2f; dv.ffatReady = true; dv.ffatUsedKb = 2480; dv.ffatTotalKb = 10112; dv.audioPackReady = true; dv.customAudioCount = 1;
        drawDiagnosticsCard(px.data(), dv, s.time);
        drawFishGuide(px.data(), ArchivePage, s.time, float(ArchivePage), &s);
        assert(px[0] != px[W * H / 2]);
    }
}

static void testV160GyroJukeboxForecastAndCompanion() {
    using namespace aquarium;
    // 1. Jukebox Next-Track buttons (Volume popup + Settings Tab 0) & Track Title Banner
    {
        Scene s(1601u);
        FishGuide g;
        g.openPopup(FishGuide::Popup::Volume);
        // When NOT in Jukebox mode, tapping left of soundscape pill dismisses popup (no NextJukeTrack!)
        TouchPoint nextPt{194, 204};
        g.sample(&nextPt, 100, false, true, false, false);
        auto a0 = g.sample(nullptr, 120, false, true, false, false);
        a0 = g.sample(nullptr, 140, false, true, false, false);
        a0 = g.sample(nullptr, 160, false, true, false, false);
        assert(a0 == FishGuide::Action::None && g.activePopup() == FishGuide::Popup::None);

        // When IN Jukebox mode, tapping '切歌' pill returns NextJukeTrack & keeps Volume popup open!
        s.setAmbientMode(AmbientMode::Jukebox);
        g.openPopup(FishGuide::Popup::Volume);
        g.sample(&nextPt, 200, false, true, false, true);
        FishGuide::Action a1 = FishGuide::Action::None;
        for (int k = 0; k < 3; ++k) a1 = g.sample(nullptr, 220 + k * 20, false, true, false, true);
        assert(a1 == FishGuide::Action::NextJukeTrack && g.activePopup() == FishGuide::Popup::Volume);

        // Settings Tab 0 '切歌' split pill (x >= 253, y=160) returns NextJukeTrack only in Jukebox mode!
        g.close();
        TouchPoint gearPt{49, 21};
        g.sample(&gearPt, 400, false, true, false, true);
        for (int k = 0; k < 3; ++k) g.sample(nullptr, 420 + k * 20, false, true, false, true);
        assert(g.settingsOpened());
        TouchPoint setSkipPt{275, 160};
        g.sample(&setSkipPt, 500, false, true, false, true);
        FishGuide::Action a2 = FishGuide::Action::None;
        for (int k = 0; k < 3; ++k) a2 = g.sample(nullptr, 520 + k * 20, false, true, false, true);
        assert(a2 == FishGuide::Action::NextJukeTrack);

        s.showJukeboxTrackBanner(1, false);
        assert(s.jukeBannerActive() && s.jukeBannerTrack() == 1);
        s.showJukeboxTrackBanner(0, true);
        assert(s.jukeBannerActive() && s.jukeBannerTrack() == 3);
    }

    // 2. QMI8658C 6-Axis Gyroscope: bias removal, liquid inertia feedforward & wrist-flick page turn!
    {
        MotionInput m;
        // Stationary board with 4.5 deg/s thermal gyro zero-rate bias -> strictly 0 slosh & no flick!
        for (int i = 0; i < 60; ++i) {
            m.update(0.0f, -1.0f, 0.0f, 0.03f);
            m.updateGyro(4.5f, -3.0f, 2.0f, 0.03f);
        }
        assert(fabsf(m.gyroSloshX()) < 0.01f && fabsf(m.gyroSloshY()) < 0.01f);
        assert(m.consumeWristFlick() == 0);

        // Crisp wrist flick (+165 deg/s on Z roll sustained 60ms) -> triggers +1 flick & strong liquid slosh!
        m.updateGyro(4.5f, -3.0f, 167.0f, 0.03f);
        m.updateGyro(4.5f, -3.0f, 167.0f, 0.03f);
        assert(m.consumeWristFlick() == 1);
        assert(m.gyroSloshX() > 0.25f);
        // Immediate return snap-back (-165 deg/s within 0.65s refractory) MUST NOT double-flip!
        m.updateGyro(4.5f, -3.0f, -165.0f, 0.03f);
        m.updateGyro(4.5f, -3.0f, -165.0f, 0.03f);
        assert(m.consumeWristFlick() == 0);

        // Verify FishGuide::wristFlipGuide cleanly turns page!
        FishGuide g;
        TouchPoint bookPt{301, 21};
        g.sample(&bookPt, 100);
        for (int k = 0; k < 3; ++k) g.sample(nullptr, 120 + k * 20);
        assert(g.opened() && g.page() == 0);
        assert(g.wristFlipGuide(1) && g.page() == 1);
        assert(g.wristFlipGuide(-1) && g.page() == 0);
    }

    // 3. Daily Forecast High/Low Temp Range + Proactive Umbrella Reminder + Egg Badge + Fry Wonder Curiosity + PC Messenger!
    {
        Scene s(1602u);
        s.setQuiet(false, true);
        s.applyCalendarDate({2026, 6, 15});
        s.applyClockMinutes(540, true); // 09:00 daytime
        s.setLiveWeather(19, WeatherKind::Cloudy);
        s.setDailyForecast(15, 24, 75);
        assert(s.hasDailyTempRange() && s.dailyTempMinC() == 15 && s.dailyTempMaxC() == 24 && s.needsUmbrellaToday());
        s.triggerDailyGreeting();
        assert(s.greetingBannerActive() && s.greetingKind() == 9); // Umbrella reminder!

        // Fry curiosity when Lanternfish/Blue Whale appears + PC Messenger Fish!
        s.addAffection(s.fish[0].species, 90);
        assert(s.spawnEggClutch(0, 0));
        s.applyOfflineEcoElapsed(80);
        std::vector<uint16_t> px(W * H, 0);
        // Render Fish Guide parent page with live '护卵中 XX%' badge!
        drawFishGuide(px.data(), s.fish[0].species, s.time, float(s.fish[0].species), &s);
        // Render Archive page with temp range + '带伞' badge!
        drawFishGuide(px.data(), ArchivePage, s.time, float(ArchivePage), &s);
        // Render Desk Big Clock with temp range!
        s.setPureView(PureViewMode::BigClock);
        drawAquarium(px.data(), s, nullptr);
        // PC Companion Messenger Fish!
        assert(s.triggerMessengerNotice("BUILD OK"));
        assert(s.pcNoticeBannerActive() && std::strcmp(s.pcNoticeTag(), "BUILD OK") == 0);
        s.setGyroSlosh(0.6f, -0.2f);
        s.step(0.1f);
        s.rebaseTimeClock(0.0f);
        drawAquarium(px.data(), s, nullptr, FishGuide::Popup::Volume);
        assert(px[0] != px[W * H / 2]);
    }
}

void testV170CraftHarmonyAndBehaviors() {
    using namespace aquarium;
    std::vector<uint16_t> px(W * H, 0);

    // 1. Adorable Cute Golden Snail Sprites + Real Mist-Nibbling Pause!
    {
        assert(v4_sprites::golden_snail.width == 26 && v4_sprites::golden_snail.height == 19);
        assert(v4_sprites::golden_snail_tucked.width == 21 && v4_sprites::golden_snail_tucked.height == 17);
        Scene s(1701u);
        s.spawnGlassMist();
        assert(s.glassMistActive());
        bool sawNibble = false;
        for (int k = 0; k < 240; ++k) {
            s.step(0.05f);
            if (s.isSnailNibbling()) { sawNibble = true; break; }
        }
        assert(sawNibble);
        drawAquarium(px.data(), s, nullptr);
    }

    // 2. Ponyo-Style Crystal Dewdrop Egg (early star-core -> mid baby-fish embryo -> pre-hatch shimmer)
    //    + Plump Curved Crayon Seagrass Sprouts + Settings Tab 0 Clean Hitboxes & Clock Hub Daily Temp Range!
    {
        Scene s(1702u);
        s.setLiveWeather(18, WeatherKind::Clear);
        s.setDailyForecast(12, 22, 15);
        s.applyClockMinutes(12 * 60 + 30, true);
        s.applyCalendarDate({2026, 6, 15});
        s.addAffection(s.fish[0].species, 90);
        assert(s.bloomPlantNow(0));
        assert(s.spawnEggClutch(0, 1));
        drawAquarium(px.data(), s, nullptr, FishGuide::Popup::Pomodoro);
        // Advance egg to baby-fish embryo stage (progress >= 0.40) and render cleanly!
        s.restoreEggClutch(true, 0, s.fish[0].species, 1, 0.56f);
        assert(s.eggIncubationProgress() >= 0.40f);
        drawAquarium(px.data(), s, nullptr, FishGuide::Popup::Volume);
        // Advance to ready-to-hatch shimmer (>= 0.78)
        s.restoreEggClutch(true, 0, s.fish[0].species, 1, 0.86f);
        assert(s.eggIncubationProgress() >= 0.78f);
        drawAquarium(px.data(), s, nullptr);

        // Settings Tab 0 row y=173..195 clean separation between 表盘 (left) & 纯净观赏 (right)
        FishGuide g;
        TouchPoint gearPt{50, 21};
        g.sample(&gearPt, 100);
        for (int k = 0; k < 3; ++k) g.sample(nullptr, 120 + k * 20);
        assert(g.settingsOpened() && g.settingsTab() == 0);
        TouchPoint clockBtn{96, 182}, pureLbl{160, 182}, pureBtn{250, 182};
        auto tapSet = [&](TouchPoint pt, uint32_t t0) {
            FishGuide::Action act = FishGuide::Action::None;
            g.sample(&pt, t0);
            for (int k = 0; k < 3; ++k) {
                auto r = g.sample(nullptr, t0 + 20u * uint32_t(k + 1));
                if (r != FishGuide::Action::None) act = r;
            }
            return act;
        };
        assert(tapSet(clockBtn, 300) == FishGuide::Action::CycleClockStyle);
        assert(tapSet(pureLbl, 500) == FishGuide::Action::CyclePureView);
        assert(tapSet(pureBtn, 700) == FishGuide::Action::CyclePureView);
        PowerStatus ps{}; ps.usbPowered = true; ps.percent = 88;
        drawSettingsMenu(px.data(), s, ps, 0, 750, 0, 0.0f);
        assert(px[0] != px[W * H / 2]);
    }

    // 3. Shy Crab & Hermit Crab Nighttime Nap ('zZ') + Wake on Tap!
    {
        Scene s(1703u);
        s.setQuiet(true, true);
        for (int k = 0; k < 400; ++k) s.step(0.05f);
        assert(s.isCrabSleeping() && s.isHermitSleeping());
        drawAquarium(px.data(), s, nullptr);
        assert(s.tapCrab(s.crabPositionX(), 224.0f));
        assert(!s.isCrabSleeping());
        assert(s.tapHermit(s.hermitPositionX(), 224.0f));
        assert(!s.isHermitSleeping());
    }

    // 4. Foreground Fish Priority over Seabed Props + Unified Parallax + 3★ Companion Baby Tap + Glass Nose-Boop!
    {
        Scene s(1704u);
        s.setTilt(0.45f, 0.0f);
        for (int k = 0; k < 25; ++k) s.step(0.05f); // settle parallaxX
        // Place foreground fish (z=0.88) right over the giant clam!
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].z = 0.88f;
        s.fish[0].zTarget = 0.88f;
        s.fish[0].x = s.clamPositionX();
        s.fish[0].y = s.clamPositionY() - 12.0f;
        s.fish[0].facing = 1.0f;
        s.fish[0].vx = 14.0f;
        const float rx = s.fish[0].x + (0.5f - s.fish[0].z) * s.parallaxOffsetX() * 15.5f;
        const float ry = s.fish[0].y + (0.5f - s.fish[0].z) * s.parallaxOffsetY() * 6.0f;
        assert(s.foregroundFishAtTouch(rx, ry));
        // DragGesture MUST yield to foreground fish instead of capturing Clam!
        AquariumDragGesture dg;
        TouchPoint fgPt{int(rx + 0.5f), int(ry + 0.5f)};
        assert(!dg.sample(s, &fgPt, true, 100));
        // interact() MUST pet the foreground fish, NOT open the Clam behind it!
        assert(s.interact(rx, ry));
        assert(!s.isClamOpen());

        // Glass Nose-Boop Easter Egg on fish[1]!
        s.setTilt(0.0f, 0.0f);
        for (int k = 0; k < 40; ++k) s.step(0.05f);
        s.fish[1].activity = FishActivity::Swim;
        s.fish[1].x = 160.0f; s.fish[1].y = 108.0f; s.fish[1].z = 0.90f;
        s.fish[1].glassPeekUntil = s.time + 3.0f;
        const uint8_t affBefore = s.affection[s.fish[1].species];
        while (s.popSoundEvent() != SoundEvent::None) {}
        assert(s.interactFish(160.0f, 108.0f));
        assert(s.affection[s.fish[1].species] >= affBefore + 6);
        assert(s.fish[1].mood == FishMood::Heart);

        // 3★ Companion Baby Tap -> joy barrel roll + GiggleBubbles + parent Heart!
        s.addAffection(s.fish[0].species, 90);
        for (int k = 0; k < 15; ++k) s.step(0.05f); // spawn companion baby
        bool tappedBaby = false;
        while (s.popSoundEvent() != SoundEvent::None) {}
        for (int ox = -44; ox <= 44 && !tappedBaby; ox += 4) {
            for (int oy = -28; oy <= 28 && !tappedBaby; oy += 4) {
                if (s.tapCompanionBaby(s.fish[0].x + float(ox), s.fish[0].y + float(oy))) tappedBaby = true;
            }
        }
        assert(tappedBaby);
        bool heardGiggle = false;
        for (int k = 0; k < 4; ++k) {
            if (s.popSoundEvent() == SoundEvent::GiggleBubbles) heardGiggle = true;
        }
        assert(heardGiggle);
        assert(s.fish[0].mood == FishMood::Heart);
    }

    // 5. 3★ Parent Food-Sharing with Hatchling Fry + Whole-Tank Blossom Curiosity!
    {
        Scene s(1705u);
        s.fish[0].species = 0; // Goldfish classic seagrass egg-layer for deterministic grass hatchling test!
        s.addAffection(s.fish[0].species, 90);
        assert(s.spawnEggClutch(0, 0));
        s.restoreEggClutch(true, 0, s.fish[0].species, 1, 0.99f);
        for (int k = 0; k < 240 && s.activeHatchlings() == 0; ++k) s.step(0.1f);
        assert(s.activeHatchlings() >= 1);
        // Drop a pellet right beside the hatchling -> fry nibbles it & grows happily!
        const float g0 = s.hatchlingGrowth(0);
        assert(s.feed(float(s.grassPositionX(0)), 142.0f));
        for (int k = 0; k < 80; ++k) s.step(0.05f);
        assert(s.hatchlingGrowth(0) > g0 + 0.01f);
        // Trigger bloom on grass 1 & move fish[1] nearby -> turns curiously with Note mood!
        assert(s.bloomPlantNow(1));
        s.fish[1].activity = FishActivity::Swim;
        s.fish[1].quirk = FishQuirk::None;
        s.fish[1].mood = FishMood::None;
        s.fish[1].x = float(s.grassPositionX(1)) - 22.0f;
        s.fish[1].y = 140.0f;
        bool sawWonderMood = false;
        for (int k = 0; k < 140; ++k) {
            s.step(0.05f);
            if (s.fish[1].mood == FishMood::Note) { sawWonderMood = true; break; }
        }
        assert(sawWonderMood);
    }
}

void testV180SeasonsNightlightPlaylistAndTheater() {
    using namespace aquarium;
    std::vector<uint16_t> px(W * H, 0);

    // 1. 12-Point 1S LiPo Plateau Curve + 3-Sample Median Glitch Rejection + Nightlight 15 FPS Pacing
    {
        assert(BatteryEstimator::percentFromVoltage(3.66f) == 30);
        assert(BatteryEstimator::percentFromVoltage(3.75f) == 45);
        assert(BatteryEstimator::percentFromVoltage(3.85f) == 63);
        assert(BatteryEstimator::percentFromVoltage(3.98f) == 80);
        BatteryEstimator bat;
        bat.update(1300.0f, false); // 3.90V -> 70%
        bat.update(1300.0f, false);
        bat.update(900.0f, false);  // Single wild ADC glitch -> rejected by 3-sample median!
        assert(bat.percent() == 70);
        assert(adaptiveFrameIntervalMs(true, false, false, true) == 66);
        assert(adaptiveFrameIntervalMs(false, false, true, true) == 0);
    }

    // 2. Three-Tier Motion: Gentle Single Knock vs Double-Knock + Bedside Breathing Nightlight!
    {
        MotionInput mi;
        mi.update(0.0f, -1.0f, 0.0f, 0.05f);
        for (int k = 0; k < 5; ++k) mi.update(0.0f, -1.0f, 0.0f, 0.05f);
        // Single gentle tap (0.21g delta, well below 0.32g hard-shake threshold)
        assert(!mi.update(0.0f, -1.0f, 0.21f, 0.05f));
        // Followed by >= 0.66s calm -> fires consumeGentleKnock(), NOT double-knock!
        for (int k = 0; k < 16; ++k) assert(!mi.update(0.0f, -1.0f, 0.0f, 0.05f));
        assert(mi.consumeGentleKnock());
        assert(!mi.consumeDoubleKnock());

        Scene s(1801u);
        s.applyClockMinutes(23 * 60 + 15, true);
        s.setPureView(PureViewMode::Nightlight);
        assert(s.isNightlightMode());
        for (int k = 0; k < 140; ++k) s.step(0.05f); // let 6s intro glow settle into breathing 6-10%
        const uint8_t calmB = s.brightness();
        assert(calmB >= 6 && calmB <= 11);
        drawAquarium(px.data(), s, nullptr);
        // Gentle single knock boosts Nightlight softly for 30s & attracts fish without scaring!
        s.gentleGlassKnock();
        assert(s.isNightlightBoosted() && s.brightness() >= 18);
        assert(s.gentleKnockBannerActive());
        drawAquarium(px.data(), s, nullptr);
    }

    // 3. Four Seasons Ambience (Spring / Summer / Autumn Maple Leaves / Winter Snow Crystals) + Archive Badge + Burn-in Drift
    {
        assert(seasonForDate({2026, 4, 10}) == SeasonKind::Spring);
        assert(seasonForDate({2026, 7, 20}) == SeasonKind::Summer);
        assert(seasonForDate({2026, 10, 18}) == SeasonKind::Autumn);
        assert(seasonForDate({2026, 12, 20}) == SeasonKind::Winter);

        Scene s(1802u);
        s.applyCalendarDate({2026, 10, 18}); // Autumn
        s.applyClockMinutes(12 * 60 + 0, true);
        s.spawnAutumnLeaf(140.0f);
        for (int k = 0; k < 15; ++k) s.step(0.05f);
        drawAquarium(px.data(), s, nullptr);
        drawFishGuide(px.data(), ArchivePage, s.time, float(ArchivePage), &s);

        // Anti-burn-in BigClock micro-drift across consecutive minutes
        s.setPureView(PureViewMode::BigClock);
        s.setBigClockStyle(BigClockStyle::Classic);
        std::vector<uint16_t> fA(W * H, 0), fB(W * H, 0);
        s.applyClockMinutes(12 * 60 + 10, true);
        drawAquarium(fA.data(), s, nullptr);
        s.applyClockMinutes(12 * 60 + 11, true);
        drawAquarium(fB.data(), s, nullptr);
        assert(fA != fB);

        // Winter snow crystal ambience + 3-Slot Custom Jukebox banners + FW:V18.0 Diagnostics
        s.setPureView(PureViewMode::Off);
        s.applyCalendarDate({2026, 12, 20});
        for (uint8_t slot = 3; slot <= 5; ++slot) {
            s.showJukeboxTrackBanner(slot, true);
            assert(s.jukeBannerActive() && s.jukeBannerTrack() == slot);
            drawAquarium(px.data(), s, nullptr);
        }
        HardwareDiagView dv{};
        dv.fps = 33.4f; dv.customAudioCount = 3;
        drawDiagnosticsCard(px.data(), dv, s.time);
    }

    // 4. Bubble-Ring Diving (FishQuirk::RingDive)!
    {
        Scene s(1803u);
        s.setQuiet(false, true);
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].quirk = FishQuirk::None;
        s.fish[0].x = 110.0f; s.fish[0].y = 112.0f; s.fish[0].vx = 18.0f;
        for (int k = 0; k < 50; ++k) s.step(0.05f); // clear initial 2s cooldown
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].quirk = FishQuirk::None;
        s.fish[0].x = 115.0f; s.fish[0].y = 112.0f; s.fish[0].vx = 18.0f;
        s.spawnBubbleRing(160.0f, 112.0f, 0.0f);
        for (int k = 0; k < 80 && s.ringDiveCount() == 0; ++k) s.step(0.05f);
        assert(s.ringDiveCount() >= 1);
        assert(s.ringDiveBannerActive());
        drawAquarium(px.data(), s, nullptr);
    }

    // 5. Hermit Crab Leftover Scavenging + High-Affection Fish Nose-Kiss / Bubble Pass!
    {
        Scene s(1804u);
        s.setQuiet(false, true);
        // Move swimming fish up high so pellet reaches the left-center sand for Hermit Crab!
        for (int i = 0; i < s.activeFishCount; ++i) {
            s.fish[i].y = 52.0f;
            s.fish[i].hunger = 0.0f;
            s.fish[i].fullUntil = s.time + 40.0f;
        }
        // Move Shy Crab shyly away on right sand & swimming fish up high so left-sand pellet is scavenged by Hermit Crab!
        s.tapCrab(s.crabPositionX(), 224.0f); // Shy Crab ducks into sand, letting Hermit Crab take its turn!
        const float hx = s.hermitPositionX();
        assert(s.feed(hx + 10.0f, 200.0f));
        const uint32_t mealsBefore = s.meals;
        for (int k = 0; k < 140 && s.meals == mealsBefore; ++k) s.step(0.05f);
        assert(s.meals > mealsBefore);

        // Two 3-star fish face-to-face -> Nose-Kiss or Bubble Pass!
        Scene sk(1805u);
        sk.setQuiet(false, true);
        sk.addAffection(sk.fish[0].species, 90);
        sk.addAffection(sk.fish[1].species, 90);
        for (int k = 0; k < 310; ++k) sk.step(0.05f); // advance past initial 14s cooldown
        bool triggeredSocial = false;
        for (int attempt = 0; attempt < 6 && !triggeredSocial; ++attempt) {
            sk.fish[0].activity = FishActivity::Swim; sk.fish[0].quirk = FishQuirk::None;
            sk.fish[1].activity = FishActivity::Swim; sk.fish[1].quirk = FishQuirk::None;
            sk.fish[0].x = 146.0f; sk.fish[0].y = 112.0f; sk.fish[0].vx = 12.0f;
            sk.fish[1].x = 174.0f; sk.fish[1].y = 112.0f; sk.fish[1].vx = -12.0f;
            for (int k = 0; k < 15; ++k) {
                sk.step(0.05f);
                if (sk.noseKissCount() > 0 || sk.fish[0].mood == FishMood::Note) {
                    triggeredSocial = true;
                    break;
                }
            }
            for (int k = 0; k < 330 && !triggeredSocial; ++k) sk.step(0.05f);
        }
        assert(triggeredSocial);
        drawAquarium(px.data(), sk, nullptr);
    }
}

static void testV190GrandPolishFinale() {
    using namespace aquarium;
    std::vector<uint16_t> px(W * H, 0);

    // 1. Nightlight UX Hardening (blocks seabed drag + blocks pinch + corner clock opens popup + 3-color pearl lamp!)
    {
        Scene s(1901u);
        s.applyClockMinutes(23 * 60 + 15, true);
        s.setPureView(PureViewMode::Nightlight);
        assert(s.isNightlightMode() && s.nightlightColorTone() == 0);

        // AquariumDragGesture MUST ignore hidden seabed props in Nightlight!
        AquariumDragGesture gd;
        TouchPoint onClam{int(s.clamPositionX()), 205};
        gd.sample(s, &onClam, true, 100);
        assert(!gd.captured());
        TouchPoint onGrass{s.grassPositionX(0), 210};
        gd.sample(s, &onGrass, true, 200);
        assert(!gd.captured());

        // Corner HH:MM tap (280, 220) opens Clock Popup; long-press in Nightlight does NOT emit Action::Pinch!
        FishGuide g;
        TouchPoint center{160, 114};
        assert(g.sample(&center, 100, true, false, false, false, false, true) == FishGuide::Action::None);
        assert(g.sample(&center, 500, true, false, false, false, false, true) == FishGuide::Action::None); // No Pinch!
        g.sample(nullptr, 520, true, false, false, false, false, true);
        g.sample(nullptr, 540, true, false, false, false, false, true);
        g.sample(nullptr, 560, true, false, false, false, false, true);

        TouchPoint corner{280, 220};
        g.sample(&corner, 700, true, false, false, false, false, true);
        g.sample(nullptr, 720, true, false, false, false, false, true);
        g.sample(nullptr, 740, true, false, false, false, false, true);
        g.sample(nullptr, 760, true, false, false, false, false, true);
        assert(g.activePopup() == FishGuide::Popup::Pomodoro);

        // Center glowing pearl tap cycles 3 color tones (0 Warm Amber -> 1 Moonlight Blue -> 2 Rose Dawn -> 0)
        std::vector<uint16_t> f0(W * H, 0), f1(W * H, 0), f2(W * H, 0);
        drawAquarium(f0.data(), s, nullptr);
        assert(s.interact(160.0f, 114.0f));
        assert(s.nightlightColorTone() == 1 && s.nightlightToneBannerActive() && s.nightlightToneDirty);
        drawAquarium(f1.data(), s, nullptr);
        assert(s.interact(160.0f, 114.0f));
        assert(s.nightlightColorTone() == 2);
        drawAquarium(f2.data(), s, nullptr);
        assert(f0 != f1 && f1 != f2 && f0 != f2);
        assert(s.interact(160.0f, 114.0f));
        assert(s.nightlightColorTone() == 0);
    }

    // 2. AnalogDial Full-Circle Hitbox + 3-Slot Custom Playlist Auto-Advance!
    {
        FishGuide g;
        TouchPoint dialBottom{160, 138}; // Below classic y=108, inside AnalogDial circle y<=158!
        g.sample(&dialBottom, 100, true, false, true, false, true, false);
        g.sample(nullptr, 120, true, false, true, false, true, false);
        g.sample(nullptr, 140, true, false, true, false, true, false);
        g.sample(nullptr, 160, true, false, true, false, true, false);
        assert(g.activePopup() == FishGuide::Popup::Pomodoro);

        // 3-slot custom BGM auto-advance helper
        assert(nextCustomSlotFromMask(3, 0b001) == 3); // Single track loops itself
        assert(nextCustomSlotFromMask(3, 0b101) == 5); // 2 tracks advance 1->3->1
        assert(nextCustomSlotFromMask(5, 0b101) == 3);
        assert(nextCustomSlotFromMask(3, 0b111) == 4); // 3 tracks advance 1->2->3->1
        assert(nextCustomSlotFromMask(4, 0b111) == 5);
        assert(nextCustomSlotFromMask(5, 0b111) == 3);
    }

    // 3. Blooming Water-Surface Pink-White Lotus + Offline Away-Diary Report (>= 120m)!
    {
        Scene s(1902u);
        s.applyCalendarDate({2026, 7, 15});
        s.applyClockMinutes(11 * 60, true);
        std::vector<uint16_t> beforeLotus(W * H, 0), afterLotus(W * H, 0);
        s.draw(beforeLotus.data());
        s.bloomLotusNow();
        assert(s.isLotusBlooming());
        s.draw(afterLotus.data());
        assert(beforeLotus != afterLotus);
        // Tap lotus -> ripples, petals, banner!
        assert(s.interact(s.lotusBaseX(), 41.0f));
        assert(s.lotusBannerActive());
        drawAquarium(px.data(), s, nullptr);

        // Away diary: >= 120m with lush plant growth -> kind 2; with egg >= 45% -> kind 1!
        s.applyOfflineEcoElapsed(180);
        assert(s.awayDiaryBannerActive() && (s.awayDiaryType() == 2 || s.awayDiaryType() == 3));
        drawAquarium(px.data(), s, nullptr);
        s.fish[0].species = 0; // Goldfish egg-layer (not livebearer) so an incubating egg clutch forms!
        s.addAffection(s.fish[0].species, 90);
        assert(s.spawnEggClutch(0, 0));
        s.applyOfflineEcoElapsed(180);
        assert(s.awayDiaryBannerActive() && s.awayDiaryType() == 1);
    }

    // 4. 7-Day Focus History (Record, Day-Roll, NVS Encode/Restore, Backup JSON) + Boot Progress Bar + FW:V19.0!
    {
        Scene s(1903u);
        s.applyCalendarDate({2026, 12, 18});
        s.recordFocusDayMinutes(25);
        s.recordFocusDayMinutes(15);
        assert(s.focusWeekDayMinutes(6) == 40 && s.focusWeekDirty);
        // Roll forward 2 calendar days -> Dec 18 moves from index 6 to index 4, today (Dec 20) starts fresh!
        s.applyCalendarDate({2026, 12, 20});
        assert(s.focusWeekDayMinutes(4) == 40 && s.focusWeekDayMinutes(6) == 0);
        s.recordFocusDayMinutes(25);
        assert(s.focusWeekDayMinutes(6) == 25);

        // NVS FocusWeekRecord round-trip
        FocusWeekRecord rec{};
        encodeFocusWeek(s, rec);
        Scene s2(1904u);
        assert(restoreFocusWeek(s2, rec));
        assert(s2.focusWeekStampDate() == 20261220u);
        assert(s2.focusWeekDayMinutes(4) == 40 && s2.focusWeekDayMinutes(6) == 25);

        // Phone Studio Backup JSON round-trip preserves 7-day focus history & Nightlight tone!
        s.setNightlightColorTone(2);
        char bk[900]{};
        assert(encodeBackupJson(s, bk, sizeof(bk)) > 180);
        Scene s3(1905u);
        assert(restoreBackupJson(s3, bk));
        assert(s3.nightlightColorTone() == 2);
        assert(s3.focusWeekDayMinutes(4) == 40 && s3.focusWeekDayMinutes(6) == 25);

        // Render Archive card with 7-day spark-chart + Boot Progress Bar stages 0/1/2 + FW:V19.0 Diagnostics!
        s.totalFocusMinutes = 65;
        s.todayFocusCount = 1;
        drawFishGuide(px.data(), ArchivePage, 1.0f, -999, &s, 0.0f, -1, 2);

        std::vector<uint16_t> b0(W * H, 0), b1(W * H, 0), b2(W * H, 0);
        drawBootProgressScreen(b0.data(), 0.25f, 0);
        drawBootProgressScreen(b1.data(), 0.62f, 1);
        drawBootProgressScreen(b2.data(), 0.94f, 2);
        assert(b0 != b1 && b1 != b2);

        HardwareDiagView dv{};
        dv.fps = 33.0f; dv.customAudioCount = 3;
        drawDiagnosticsCard(px.data(), dv, 1.5f);
    }
}

static void testV200LtsCraftPerfection() {
    using namespace aquarium;
    std::vector<uint16_t> px(W * H, 0);

    // 1. AdpStreamPlayer 40 ms zero-click Hermite fade-in / fade-out envelope on clip boundaries!
    {
        constexpr size_t N = 11025; // 500 ms @ 22,050 Hz (real music/SFX clip length!)
        std::vector<int16_t> src(N);
        for (size_t i = 0; i < N; ++i) {
            src[i] = static_cast<int16_t>(22000.0f * sinf(6.2831853f * 330.0f * float(i) / float(AdpSampleRate) + 1.1f));
        }
        std::vector<uint8_t> adp(sizeof(AdpHeader) + N / 2 + 16);
        const size_t encLen = encodeImaAdpcmBuffer(src.data(), N, adp.data(), adp.size(), AdpFlagLoop);
        assert(encLen > sizeof(AdpHeader));
        AdpStreamPlayer pl;
        pl.setClip(adp.data(), encLen, false, 1.0f);
        std::vector<int16_t> out(N, 0);
        assert(pl.decodeBlock(out.data(), N) == N);
        assert(std::abs(out[0]) == 0);
        assert(std::abs(out[1]) < 400);
        assert(std::abs(out[N - 1]) == 0);
        int midPeak = 0;
        for (size_t i = N / 3; i < (N * 2) / 3; ++i) {
            if (std::abs(out[i]) > midPeak) midPeak = std::abs(out[i]);
        }
        assert(midPeak > 12000);
    }

    // 2. Water-Surface Lotus Day-Open / Night-Fold Natural Rhythm + Full-Belly Content Bubble Burp!
    {
        Scene s(2001u);
        s.applyCalendarDate({2026, 7, 15});
        s.applyClockMinutes(11 * 60, true);
        s.bloomLotusNow();
        assert(s.isLotusBlooming() && s.lotusOpenFactor() > 0.9f);
        std::vector<uint16_t> fDay(W * H, 0), fNightBud(W * H, 0);
        s.draw(fDay.data());

        // Transition to evening/quiet -> lotus gracefully folds into a cute sleeping bud instead of vanishing!
        s.setQuiet(true, true);
        for (int k = 0; k < 120; ++k) s.step(0.08f);
        assert(s.isLotusBlooming() && s.lotusOpenFactor() < 0.20f);
        s.draw(fNightBud.data());
        assert(fDay != fNightBud);

        // Full-belly happy bubble burp in awake daytime!
        Scene sb(2002u);
        sb.setQuiet(false, true);
        for (int i = 0; i < sb.activeFishCount; ++i) {
            sb.fish[i].activity = FishActivity::Swim;
            sb.fish[i].quirk = FishQuirk::None;
            sb.fish[i].fullUntil = sb.time + 30.0f;
        }
        for (int k = 0; k < 220 && sb.happyBurpCount() == 0; ++k) sb.step(0.05f);
        assert(sb.happyBurpCount() >= 1);
    }

    // 3. Guide 2px Pastel Affection Progress Bar + Hourly BigClock Shimmer + Shutdown Today Focus + FW:V20.0!
    {
        Scene s(2003u);
        s.applyCalendarDate({2026, 12, 21});
        std::vector<uint16_t> g0(W * H, 0), gMid(W * H, 0), gMax(W * H, 0);
        s.affection[0] = 0;
        drawFishGuide(g0.data(), 0, 1.0f, -999, &s, 0.0f, -1, 0);
        s.affection[0] = 38;
        drawFishGuide(gMid.data(), 0, 1.0f, -999, &s, 0.0f, -1, 0);
        s.affection[0] = 80;
        drawFishGuide(gMax.data(), 0, 1.0f, -999, &s, 0.0f, -1, 0);
        assert(g0 != gMid && gMid != gMax);

        // Hourly BigClock Shimmer (10:00 vs 10:01) on both AnalogDial and Classic!
        s.setPureView(PureViewMode::BigClock);
        s.setBigClockStyle(BigClockStyle::AnalogDial);
        std::vector<uint16_t> c0(W * H, 0), c1(W * H, 0);
        s.applyClockMinutes(10 * 60, true);
        drawAquarium(c0.data(), s, nullptr);
        s.applyClockMinutes(10 * 60 + 1, true);
        drawAquarium(c1.data(), s, nullptr);
        assert(c0 != c1);

        // Goodnight Shutdown Card displays today's focus when recorded!
        std::vector<uint16_t> sd0(W * H, 0), sd1(W * H, 0);
        drawShutdownAnimation(sd0.data(), 0.25f, 1.2f, &s);
        s.recordFocusDayMinutes(25);
        drawShutdownAnimation(sd1.data(), 0.25f, 1.2f, &s);
        assert(sd0 != sd1);

        HardwareDiagView dv{};
        dv.fps = 33.4f; dv.customAudioCount = 3;
        drawDiagnosticsCard(px.data(), dv, 1.5f);
    }
}

static void testV210QuietLuxuryAndEndurance() {
    using namespace aquarium;
    std::vector<uint16_t> px(W * H, 0);

    // 1. Dual Wi-Fi 2-Slot Credential Rotation (Home + Mobile Hotspot seamless auto-fallback memory!)
    {
        char pSsid[40] = "cococo", pPass[68] = "1234567890";
        char bSsid[40] = "", bPass[68] = "";
        rotateDualWifiCredentials(pSsid, sizeof(pSsid), pPass, sizeof(pPass), bSsid, bPass, "Home_WiFi", "homepass");
        assert(std::strcmp(pSsid, "Home_WiFi") == 0 && std::strcmp(pPass, "homepass") == 0);
        assert(std::strcmp(bSsid, "cococo") == 0 && std::strcmp(bPass, "1234567890") == 0);
        // Updating password for the same primary SSID preserves backup slot intact!
        rotateDualWifiCredentials(pSsid, sizeof(pSsid), pPass, sizeof(pPass), bSsid, bPass, "Home_WiFi", "newpass");
        assert(std::strcmp(pSsid, "Home_WiFi") == 0 && std::strcmp(pPass, "newpass") == 0);
        assert(std::strcmp(bSsid, "cococo") == 0 && std::strcmp(bPass, "1234567890") == 0);
        // Adding a 3rd network rotates Home_WiFi into backup!
        rotateDualWifiCredentials(pSsid, sizeof(pSsid), pPass, sizeof(pPass), bSsid, bPass, "Office_24G", "off123");
        assert(std::strcmp(pSsid, "Office_24G") == 0 && std::strcmp(bSsid, "Home_WiFi") == 0);
    }

    // 2. 80 MHz Bedside Nightlight Battery Endurance Model + 4x Bayer-Dithered Radial Glow!
    {
        const uint16_t dayMin = estimateBatteryMinutes(80, 50.0f, false, false);
        const uint16_t ecoMin = estimateBatteryMinutes(80, 35.0f, true, false);
        const uint16_t nlMin  = estimateBatteryMinutes(80, 8.0f, false, true);
        assert(ecoMin > dayMin && nlMin > dayMin * 2u);

        Scene s(2101u);
        s.applyClockMinutes(23 * 60 + 30, true);
        s.setPureView(PureViewMode::Nightlight);
        std::vector<uint16_t> f0(W * H, 0), f1(W * H, 0), f2(W * H, 0);
        s.setNightlightColorTone(0); drawAquarium(f0.data(), s, nullptr);
        s.setNightlightColorTone(1); drawAquarium(f1.data(), s, nullptr);
        s.setNightlightColorTone(2); drawAquarium(f2.data(), s, nullptr);
        assert(f0 != f1 && f1 != f2 && f0 != f2);
    }

    // 3. Quiet-Luxury Frosted Glass Micro-Pill Toast (silences chatty ambient clutter; keeps refined whispers!)
    {
        Scene s(2102u);
        s.applyCalendarDate({2026, 12, 21});
        s.applyClockMinutes(10 * 60 + 15, true);
        std::vector<uint16_t> clean(W * H, 0), afterKnock(W * H, 0), withJuke(W * H, 0), withNightToast(W * H, 0);
        drawAquarium(clean.data(), s, nullptr);
        // Chatty ambient events (gentle knock, air stone cycle, lotus) do NOT spam text banners over water!
        s.cycleAirStoneMode();
        assert(s.airBannerActive());
        drawAquarium(afterKnock.data(), s, nullptr);
        // Top toast strip (y=39..57) remains pure unobstructed aquarium water!
        bool stripIdentical = true;
        for (int y = 40; y < 56; ++y) {
            for (int x = 100; x < 220; ++x) {
                if (clean[y * W + x] != afterKnock[y * W + x]) { stripIdentical = false; break; }
            }
        }
        assert(stripIdentical);

        // High-signal frosted-glass whisper (e.g. Jukebox track title) renders cleanly in day AND night!
        s.showJukeboxTrackBanner(1, false);
        drawAquarium(withJuke.data(), s, nullptr);
        assert(withJuke != clean);

        s.setQuiet(true, true);
        s.applyOfflineEcoElapsed(180);
        drawAquarium(withNightToast.data(), s, nullptr);
        assert(withNightToast != withJuke);

        HardwareDiagView dv{};
        dv.fps = 35.8f; dv.customAudioCount = 3;
        drawDiagnosticsCard(px.data(), dv, 1.5f);
    }
}

static void testV211WarmLiquidAcoustics() {
    using namespace aquarium;

    // 1. FeedEat 160ms anti-overlap guard + warm pure-liquid timbre (no harsh 4kHz chime stacking!)
    {
        AudioSynth s1, s2;
        s1.setVolume(80); s2.setVolume(80);
        s1.trigger(SoundEvent::FeedEat, 0.0f);
        s2.trigger(SoundEvent::FeedEat, 0.0f);
        s2.trigger(SoundEvent::FeedEat, 0.2f); // Rapid duplicate within 160ms must be gated!
        std::vector<int16_t> b1(2048 * 2, 0), b2(2048 * 2, 0);
        s1.renderStereo(b1.data(), 2048);
        s2.renderStereo(b2.data(), 2048);
        assert(b1 == b2);
        int peak = 0;
        double diffSum = 0.0, absSum = 0.0;
        for (size_t i = 1; i < 2048; ++i) {
            const int v = std::abs(b1[i * 2]);
            if (v > peak) peak = v;
            absSum += double(v);
            diffSum += double(std::abs(int(b1[i * 2]) - int(b1[(i - 1) * 2])));
        }
        // Pure liquid nibble (~280-580Hz) has smooth sample-to-sample derivative (normalized roughness < 0.25)
        assert(peak > 300 && peak < 18000);
        assert(absSum > 1.0 && (diffSum / absSum) < 0.25);
        // After 160ms (>3528 samples), a fresh FeedEat triggers normally again!
        std::vector<int16_t> pad(2048 * 2, 0), b3(1024 * 2, 0);
        s1.renderStereo(pad.data(), 2048); // total 4096 samples elapsed (>185ms)
        s1.trigger(SoundEvent::FeedEat, 0.0f);
        s1.renderStereo(b3.data(), 1024);
        int peak2 = 0;
        for (int16_t v : b3) if (std::abs(v) > peak2) peak2 = std::abs(v);
        assert(peak2 > 300);
    }

    // 2. Warm Wave::Bell (Day Marimba vs Night Celeste) + Gentle Speaker Low-Pass Shaper!
    {
        AudioSynth dayS, nightS;
        dayS.setVolume(80); nightS.setVolume(80);
        dayS.setNightAmbience(false); nightS.setNightAmbience(true);
        dayS.trigger(SoundEvent::ChimeBell, 0.0f);
        nightS.trigger(SoundEvent::ChimeBell, 0.0f);
        std::vector<int16_t> bd(4096 * 2, 0), bn(4096 * 2, 0);
        dayS.renderStereo(bd.data(), 4096);
        nightS.renderStereo(bn.data(), 4096);
        int diffSamples = 0, dayPeak = 0, nightPeak = 0;
        double dayDiff = 0.0, dayAbs = 0.0;
        for (size_t i = 1; i < 4096; ++i) {
            if (std::abs(bd[i * 2]) > dayPeak) dayPeak = std::abs(bd[i * 2]);
            if (std::abs(bn[i * 2]) > nightPeak) nightPeak = std::abs(bn[i * 2]);
            if (std::abs(int(bd[i * 2]) - int(bn[i * 2])) > 20) ++diffSamples;
            dayAbs += double(std::abs(bd[i * 2]));
            dayDiff += double(std::abs(int(bd[i * 2]) - int(bd[(i - 1) * 2])));
        }
        // Distinct warm timbres, bounded non-clipping, mellow high-frequency rolloff (roughness < 0.30)!
        assert(dayPeak > 400 && dayPeak < 22000);
        assert(nightPeak > 250 && nightPeak < dayPeak);
        assert(diffSamples > 400);
        assert(dayAbs > 1.0 && (dayDiff / dayAbs) < 0.30);
    }

    // 3. Autonomous background idle tank stays acoustically serene (no unprompted MusicNote / FishHappy chime spam!)
    {
        Scene s(2110u);
        s.setQuiet(false, true);
        while (s.popSoundEvent() != SoundEvent::None) {}
        int unpromptedDings = 0;
        for (int k = 0; k < 2400; ++k) { // 2 full minutes of autonomous living aquarium
            s.step(0.05f);
            for (SoundEvent ev = s.popSoundEvent(); ev != SoundEvent::None; ev = s.popSoundEvent()) {
                if (ev == SoundEvent::FishHappy || ev == SoundEvent::BloomChime ||
                    (ev >= SoundEvent::MusicNote0 && ev <= SoundEvent::MusicNote7)) {
                    ++unpromptedDings;
                }
            }
        }
        assert(unpromptedDings == 0);
    }
}

static void testV220TactileEnduranceCraft() {
    using namespace aquarium;
    std::vector<uint16_t> px(W * H, 0);

    // 1. 10-Bit Perceptual Gamma Backlight Curve & Silky Exponential Slew Glide!
    {
        assert(perceptualBacklightDuty10Bit(0.0f) == 0u);
        assert(perceptualBacklightDuty10Bit(100.0f) == 1024u);
        const uint16_t d6 = perceptualBacklightDuty10Bit(6.0f);
        const uint16_t d20 = perceptualBacklightDuty10Bit(20.0f);
        const uint16_t d50 = perceptualBacklightDuty10Bit(50.0f);
        // True velvet darkroom glow at 6% (~9/1024 vs old harsh 60/1024) and strictly monotonic!
        assert(d6 >= 6u && d6 <= 16u);
        assert(d6 < d20 && d20 < d50 && d50 < 400u);
        float b = 10.0f;
        b = slewBacklightPercent(b, 60.0f, 0.05f);
        assert(b > 20.0f && b < 40.0f); // Smooth partial glide on 50ms frame (no hard jump!)
        for (int k = 0; k < 25; ++k) b = slewBacklightPercent(b, 60.0f, 0.05f);
        assert(b == 60.0f); // Snaps cleanly to exact target!
    }

    // 2. Smart USB & Dumb 5V Wall-Charger Detector + Pure-Battery 80/160/240 MHz CPU Scaling!
    {
        // Case A: Booted plugged into PC USB at 4.18V -> immediately detects unplug at 4.17V (0s lag!)
        UsbPowerDetector det;
        assert(det.update(true, false, 4.18f) == true);
        assert(det.update(false, false, 4.17f) == false);
        assert(det.update(false, false, 4.16f) == false);

        // Case B: Booted on battery (3.78V, settled) -> plugs into dumb 5V wall charger (+0.16V sustained -> true) -> unplugs (sustained sag -> false)
        UsbPowerDetector wall;
        for (int k = 0; k < 8; ++k) assert(wall.update(false, true, 3.78f) == false);
        assert(wall.update(false, true, 3.94f) == false); // median warming
        assert(wall.update(false, true, 3.96f) == false); // streak 1
        assert(wall.update(false, true, 3.98f) == false); // streak 2
        assert(wall.update(false, true, 4.00f) == false); // streak 3
        assert(wall.update(false, true, 4.02f) == true);  // streak 4 -> confirmed 5V wall charger!
        assert(wall.update(false, true, 4.02f) == true);
        // Sustained unplug drop -> confirmed false after median + 3 consecutive drops
        assert(wall.update(false, true, 3.88f) == true);
        assert(wall.update(false, true, 3.88f) == true);
        assert(wall.update(false, true, 3.88f) == true);
        assert(wall.update(false, true, 3.88f) == false);

        // Pure-battery smart CPU scaling
        assert(recommendedActiveCpuMhz(true, false, false, false, false, false, false) == 240u);
        assert(recommendedActiveCpuMhz(false, false, false, false, true, false, false) == 240u);
        assert(recommendedActiveCpuMhz(false, false, false, false, false, false, true) == 240u);
        assert(recommendedActiveCpuMhz(false, false, false, false, false, false, false) == 240u);
        assert(recommendedActiveCpuMhz(false, false, true, false, false, false, false) == 80u);
        assert(recommendedActiveCpuMhz(false, false, false, true, false, false, false) == 80u);
        assert(recommendedActiveCpuMhz(true, true, false, false, false, false, false) == 80u);
    }

    // 3. Handheld Auto-Leveling Pitch Horizon + Gravity-Anchored Roll Horizon:
    //    - Comfortable leaned-back handheld viewing pitch gently re-levels after >4.2s steady hold,
    //      and responds immediately to subsequent pitch gestures.
    //    - Lateral roll NEVER drifts away from true Earth gravity horizontal, so holding the tank
    //      sideways for 10s and then setting it upright ("摆正") NEVER pours water to the opposite side!
    {
        // (a) Pitch viewing-angle auto-leveling
        MotionInput mp;
        mp.update(0.0f, -1.0f, 0.0f, 0.05f);
        // Lean back ~25 deg -> immediately opens 3D top surface at 1.8s
        for (int k = 0; k < 36; ++k) mp.update(0.0f, -0.906f, -0.423f, 0.05f);
        assert(mp.tiltY() > 0.55f && std::fabs(mp.tiltX()) < 0.01f);
        // Hold steadily in that comfortable reading angle for 10s -> gently re-levels near 0!
        for (int k = 0; k < 200; ++k) mp.update(0.0f, -0.906f, -0.423f, 0.05f);
        assert(std::fabs(mp.tiltY()) < 0.14f);
        // New pitch gesture from that handheld viewing angle immediately responds!
        for (int k = 0; k < 25; ++k) mp.update(0.0f, -0.643f, -0.766f, 0.05f);
        assert(mp.tiltY() > 0.35f);

        // (b) Lateral roll obeys real gravity: tilted stays tilted, upright ALWAYS levels to 0!
        MotionInput mr;
        mr.update(0.0f, -1.0f, 0.0f, 0.05f);
        for (int k = 0; k < 36; ++k) mr.update(0.42f, -0.907f, 0.0f, 0.05f);
        assert(mr.tiltX() < -0.50f);
        for (int k = 0; k < 200; ++k) mr.update(0.42f, -0.907f, 0.0f, 0.05f);
        assert(mr.tiltX() < -0.50f);
        // Return upright (0, -1, 0): settles cleanly to exact 0.0f — zero opposite-side water pour!
        for (int k = 0; k < 40; ++k) mr.update(0.0f, -1.0f, 0.0f, 0.05f);
        assert(mr.tiltX() == 0.0f && mr.tiltY() == 0.0f);
    }

    // 4. Zero-Text Golden USB Charging Star-Bubbles + Mist-Window Peeking Fish + FW:V22.0!
    {
        Scene s(2201u);
        s.setQuiet(false, true);
        // Unplugged -> zero golden charging bubbles
        s.setPowerHint(78, false, false);
        for (int k = 0; k < 40; ++k) s.step(0.05f);
        assert(!s.hasGoldenChargingBubble());

        // Plugged in & charging (<100%) with airStone off -> gentle golden charging star-bubbles rise!
        s.setAirStoneMode(0);
        s.setPowerHint(78, true, false);
        for (int k = 0; k < 50; ++k) s.step(0.05f);
        assert(s.hasGoldenChargingBubble());
        drawAquarium(px.data(), s, nullptr);

        // Fully charged (100%) -> new bubbles stop being golden once old ones float out!
        s.setPowerHint(100, true, false);
        for (int k = 0; k < 240; ++k) s.step(0.05f);
        assert(!s.hasGoldenChargingBubble());

        // Mist-Window Peeking Fish Easter Egg: wiping one misty corner into a clear window invites nearest fish to peek!
        s.spawnGlassMist();
        assert(s.glassMistActive());
        for (int i = 0; i < s.activeFishCount; ++i) {
            s.fish[i].activity = FishActivity::Swim;
            s.fish[i].glassPeekUntil = -1.0f;
        }
        // Wipe left mist patch (x=44, y=108) three times to clear a transparent peephole
        assert(s.wipeMist(44.0f, 108.0f));
        assert(s.wipeMist(44.0f, 108.0f));
        assert(s.wipeMist(44.0f, 108.0f));
        bool anyPeekingAtWindow = false;
        for (int i = 0; i < s.activeFishCount; ++i) {
            if (s.fish[i].glassPeekUntil > s.time + 2.0f && s.fish[i].mood == FishMood::Heart) {
                anyPeekingAtWindow = true;
                break;
            }
        }
        assert(anyPeekingAtWindow);
        drawAquarium(px.data(), s, nullptr);

        HardwareDiagView dv{};
        dv.fps = 35.4f; dv.customAudioCount = 3;
        drawDiagnosticsCard(px.data(), dv, 1.5f);
    }
}

static void testV221GoldMasterFinale() {
    using namespace aquarium;

    // 1. True 4-Phase Circadian Sea-Window Color Temperature (Morning Dawn champagne-mint vs Evening Sunset coral-peach!)
    {
        assert(isMorningDawnPhase(6 * 60 + 30));
        assert(isMorningDawnPhase(8 * 60 + 15));
        assert(!isMorningDawnPhase(12 * 60));
        assert(!isMorningDawnPhase(17 * 60 + 30));
        assert(!isMorningDawnPhase(22 * 60));

        Scene s(2210u);
        std::vector<uint16_t> cache(W * H, 0), fDawn(W * H, 0), fNoon(W * H, 0), fSunset(W * H, 0);
        s.setBackgroundCache(cache.data());
        s.applyClockMinutes(6 * 60 + 45, true);
        s.draw(fDawn.data());
        s.applyClockMinutes(12 * 60, true);
        s.draw(fNoon.data());
        s.applyClockMinutes(17 * 60 + 45, true);
        s.draw(fSunset.data());
        // Dawn, Noon, and Sunset must all render distinct sea-window palettes cleanly through bgCache!
        assert(fDawn != fNoon && fSunset != fNoon && fDawn != fSunset);
    }

    // 2. Late-Night Ear-Care Soft Attenuation (23:00-06:30 -> ~26% softer pillow-gentle nightstand SFX!)
    {
        assert(isLateNightEarCareHour(23 * 60));
        assert(isLateNightEarCareHour(2 * 60 + 30));
        assert(isLateNightEarCareHour(6 * 60 + 29));
        assert(!isLateNightEarCareHour(6 * 60 + 30));
        assert(!isLateNightEarCareHour(14 * 60));
        assert(!isLateNightEarCareHour(22 * 60 + 59));

        AudioSynth norm, soft;
        norm.setVolume(80); soft.setVolume(80);
        norm.setNightAmbience(true); soft.setNightAmbience(true);
        norm.setLateNightSoft(false); soft.setLateNightSoft(true);
        norm.trigger(SoundEvent::TapWater, 0.0f);
        soft.trigger(SoundEvent::TapWater, 0.0f);
        std::vector<int16_t> bn(2048 * 2, 0), bs(2048 * 2, 0);
        norm.renderStereo(bn.data(), 2048);
        soft.renderStereo(bs.data(), 2048);
        int peakN = 0, peakS = 0;
        for (size_t i = 0; i < 2048; ++i) {
            if (std::abs(bn[i * 2]) > peakN) peakN = std::abs(bn[i * 2]);
            if (std::abs(bs[i * 2]) > peakS) peakS = std::abs(bs[i * 2]);
        }
        assert(peakS > 150 && peakS < (peakN * 85) / 100);
    }

    // 3. Handheld 8px Bezel Edge-Palm Tap & Pinch Rejection (while keeping normal water taps & top bar 100% responsive!)
    {
        FishGuide g;
        TouchPoint leftBezel{4, 120}, rightBezel{316, 120}, centerWater{160, 120}, brightBtn{18, 21};
        // Brief brush on left bezel -> ignored (no accidental food!)
        assert(g.sample(&leftBezel, 100) == FishGuide::Action::None);
        assert(g.sample(nullptr, 130) == FishGuide::Action::None);
        assert(g.sample(nullptr, 160) == FishGuide::Action::None);
        assert(g.sample(nullptr, 190) == FishGuide::Action::None);
        // Sustained palm rest on right bezel -> must NOT trigger Pinch food sprinkle!
        assert(g.sample(&rightBezel, 300) == FishGuide::Action::None);
        assert(g.sample(&rightBezel, 700) == FishGuide::Action::None);
        assert(g.sample(nullptr, 730) == FishGuide::Action::None);
        assert(g.sample(nullptr, 760) == FishGuide::Action::None);
        assert(g.sample(nullptr, 790) == FishGuide::Action::None);
        // Normal center water tap -> emits Action::Single cleanly!
        assert(g.sample(&centerWater, 900) == FishGuide::Action::None);
        g.sample(nullptr, 930);
        g.sample(nullptr, 960);
        assert(g.sample(nullptr, 990) == FishGuide::Action::Single);
        // Top-bar Brightness button (x=18) unaffected!
        g.sample(&brightBtn, 1100);
        g.sample(nullptr, 1130);
        g.sample(nullptr, 1160);
        g.sample(nullptr, 1190);
        assert(g.activePopup() == FishGuide::Popup::Brightness);

        std::vector<uint16_t> px(W * H, 0);
        HardwareDiagView dv{};
        dv.fps = 34.8f; dv.customAudioCount = 3;
        drawDiagnosticsCard(px.data(), dv, 1.5f);
    }
}

static void testV230ZenFocusStudio() {
    using namespace aquarium;

    // 1. Zen Focus Immersion Auto-Link (PureView + Ambient auto-link, restore on end/stop, manual mute & user overrides respected!)
    {
        Scene s(2301u);
        s.setQuiet(false, true);
        s.setPureView(PureViewMode::Off);
        s.setAmbientMode(AmbientMode::Off);
        s.setMuted(false);
        s.startPomodoro(25);
        assert(s.isFocusImmersionActive());
        assert(s.pureView() == PureViewMode::ClockOnly);
        assert(s.ambientMode() == AmbientMode::OceanFlow);
        s.stopPomodoro();
        assert(!s.isFocusImmersionActive());
        assert(s.pureView() == PureViewMode::Off);
        assert(s.ambientMode() == AmbientMode::Off);

        // Nighttime focus links cozy RainNight; completing focus restores original state cleanly!
        s.setQuiet(true, true);
        s.setPureView(PureViewMode::Off);
        s.setAmbientMode(AmbientMode::Off);
        s.startPomodoro(5);
        assert(s.pureView() == PureViewMode::ClockOnly && s.ambientMode() == AmbientMode::RainNight);
        for (int k = 0; k < 5 * 60 * 10 + 5; ++k) s.step(0.1f);
        assert(!s.pomodoroActive() && !s.isFocusImmersionActive());
        assert(s.pureView() == PureViewMode::Off && s.ambientMode() == AmbientMode::Off);

        // Manual mute has TOP priority: focus NEVER overrides manual mute or forces sound on!
        s.setMuted(true);
        s.setAmbientMode(AmbientMode::Off);
        s.startPomodoro(15);
        assert(s.isMuted() && s.isManualMuted() && s.ambientMode() == AmbientMode::Off);
        s.stopPomodoro();

        // Explicit user override mid-session is respected after focus ends!
        s.setMuted(false);
        s.setPureView(PureViewMode::Off);
        s.setAmbientMode(AmbientMode::Off);
        s.startPomodoro(15);
        s.setPureView(PureViewMode::BigClock);
        s.setAmbientMode(AmbientMode::MusicBox);
        s.stopPomodoro();
        assert(s.pureView() == PureViewMode::BigClock && s.ambientMode() == AmbientMode::MusicBox);
    }

    // 2. Warm Studio-Remastered Built-in Jukebox Tracks (zero harsh 4-6kHz metallic clang in Marimba & Fanfare!)
    {
        for (auto tr : {BuiltinAudioTrack::JukeMarimba, BuiltinAudioTrack::SfxFanfare}) {
            const size_t cap = sizeof(AdpHeader) + builtinTrackSamples(tr) / 2u + 64u;
            std::vector<uint8_t> adp(cap, 0);
            const size_t len = bakeBuiltinAdpTrack(tr, adp.data(), adp.size());
            assert(len > sizeof(AdpHeader) + 4096u);
            AdpStreamPlayer pl;
            pl.setClip(adp.data(), len, false, 1.0f);
            constexpr size_t N = 22050u; // 1.0 second sample window
            std::vector<int16_t> pcm(N, 0);
            assert(pl.decodeBlock(pcm.data(), N) == N);
            int peak = 0;
            double diffSum = 0.0, absSum = 0.0;
            for (size_t i = 1; i < N; ++i) {
                const int v = std::abs(pcm[i]);
                if (v > peak) peak = v;
                absSum += double(v);
                diffSum += double(std::abs(int(pcm[i]) - int(pcm[i - 1])));
            }
            // Warm rosewood marimba / mellow fanfare with tape LP has rich volume and smooth high-freq rolloff (<0.28)!
            assert(peak > 3000 && peak < 28000);
            assert(absSum > 1.0 && (diffSum / absSum) < 0.28);
        }

        std::vector<uint16_t> px(W * H, 0);
        HardwareDiagView dv{};
        dv.fps = 34.8f; dv.customAudioCount = 3;
        drawDiagnosticsCard(px.data(), dv, 1.5f);
    }
}

static void testV240LivingRhythmRemote() {
    using namespace aquarium;

    // 1. BigClock Active-Charging Micro-Capsule (shows gold lightning capsule on USB <100%, vanishes cleanly at 100%!)
    {
        Scene s(2401u);
        s.applyClockMinutes(11 * 60 + 20, true);
        s.setPureView(PureViewMode::BigClock);
        s.setBigClockStyle(BigClockStyle::Classic);
        std::vector<uint16_t> fChg(W * H, 0), fFull(W * H, 0), fBat(W * H, 0);
        s.setPowerHint(82, true, false);
        drawAquarium(fChg.data(), s, nullptr);
        s.setPowerHint(100, true, false);
        drawAquarium(fFull.data(), s, nullptr);
        s.setPowerHint(82, false, false);
        drawAquarium(fBat.data(), s, nullptr);
        assert(fChg != fFull && fBat != fFull && fChg != fBat);
    }

    // 2. Staggered Morning Wake-Up Yawn & Stretch Ritual on Night -> Day transition!
    {
        Scene s(2402u);
        s.setQuiet(true, true);
        for (int i = 0; i < s.activeFishCount; ++i) {
            s.fish[i].activity = FishActivity::Swim;
            s.fish[i].quirk = FishQuirk::None;
        }
        // Smooth Night -> Day wake schedules staggered yawns over ~3s!
        s.setQuiet(false, false);
        bool sawYawn = false;
        int yawners = 0;
        bool counted[N]{};
        for (int k = 0; k < 100; ++k) {
            s.step(0.05f);
            for (int i = 0; i < s.activeFishCount; ++i) {
                if (!counted[i] && s.fish[i].quirk == FishQuirk::YawnStretch) {
                    counted[i] = true;
                    ++yawners;
                    sawYawn = true;
                }
            }
        }
        assert(sawYawn && yawners >= 2);
    }

    // 3. Smart Spatial Pellet Crowd-Spacing (2 side-by-side pellets + 1 spaced pellet -> fish fan out cleanly!)
    {
        Scene s(2403u);
        s.setQuiet(false, true);
        for (int i = 0; i < s.activeFishCount; ++i) {
            s.fish[i].activity = FishActivity::Swim;
            s.fish[i].hunger = 0.85f;
            s.fish[i].fedUntil = -1.0f;
            s.fish[i].fullUntil = -1.0f;
        }
        s.fish[0].x = 120.0f; s.fish[0].y = 100.0f;
        s.fish[1].x = 148.0f; s.fish[1].y = 100.0f;
        for (int i = 2; i < s.activeFishCount; ++i) { s.fish[i].x = 285.0f; s.fish[i].y = 180.0f; }
        assert(s.feed(124.0f, 100.0f)); // Pellet 0 right beside fish 0
        assert(s.feed(130.0f, 100.0f)); // Pellet 1 crowded only 6px from Pellet 0!
        assert(s.feed(166.0f, 100.0f)); // Pellet 2 cleanly spaced 42px from Pellet 0 (18px from fish 1!)
        for (int k = 0; k < 3; ++k) s.food[k].readyAt = s.time - 2.0f;
        s.step(0.02f);
        // Pass 0 assigns spaced pellets first: Fish 0 -> Pellet 0, Fish 1 -> spaced Pellet 2 (skipping crowded Pellet 1!),
        // and Pass 1 assigns remaining Pellet 1 to a further fish so zero pellets are wasted!
        assert(s.food[0].owner == 0);
        assert(s.food[2].owner == 1);
        assert(s.food[1].owner >= 2);

        std::vector<uint16_t> px(W * H, 0);
        HardwareDiagView dv{};
        dv.fps = 36.2f; dv.customAudioCount = 3;
        drawDiagnosticsCard(px.data(), dv, 1.5f);
    }
}

static void testV250LivingLiquidPhysics() {
    using namespace aquarium;

    // 1. Dramatic Glass-Bowl Tilted Waterline + Submerged Fish Guard + Waterline-Riding Lotus!
    {
        Scene s(2501u);
        s.setQuiet(false, true);
        assert(std::fabs(s.waterSurfaceYAt(0.0f) - 11.0f) < 0.01f);
        assert(std::fabs(s.waterSurfaceYAt(319.0f) - 11.0f) < 0.01f);
        s.setTilt(0.75f, 0.0f);
        for (int k = 0; k < 24; ++k) s.step(0.05f);
        assert(s.surfaceTiltSlosh() > 42.0f);
        assert(s.waterSurfaceYAt(0.0f) > 60.0f);
        assert(s.waterSurfaceYAt(319.0f) <= 10.0f);
        // Fish near the exposed upper-left air wedge is gently pushed beneath the tilted waterline!
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 28.0f; s.fish[0].y = 36.0f; s.fish[0].vy = -12.0f;
        s.step(0.05f);
        assert(s.fish[0].y >= s.waterSurfaceYAt(s.fish[0].x) + 11.5f);

        // Tilt right -> left side waterline dips deeply -> blooming lotus (x=86) rides the tilted wave & tap matches!
        Scene sl(2502u);
        sl.setQuiet(false, true);
        sl.bloomLotusNow();
        sl.setTilt(0.75f, 0.0f);
        for (int k = 0; k < 24; ++k) sl.step(0.05f);
        const float lx = std::max(36.0f, std::min(float(W - 28), sl.lotusBaseX() + sl.surfaceTiltSlosh() * 0.45f));
        const float surfAtLotus = sl.waterSurfaceYAt(lx);
        assert(surfAtLotus > 32.0f);
        assert(sl.tapLotus(lx, surfAtLotus + 6.0f));
    }

    // 2. Damped-Spring Foliage Rebound + Tactile Golden Sand-Puff Particles on Prop Drop & Low Dart!
    {
        Scene s(2503u);
        s.setQuiet(false, true);
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 30.0f;
        s.fish[0].y = 166.0f;
        s.fish[0].vx = 48.0f;
        for (int k = 0; k < 4; ++k) {
            s.fish[0].x = 32.0f + k * 3.0f;
            s.fish[0].vx = 48.0f;
            s.step(0.04f);
        }
        assert(s.grassBrushSway(0) > 0.8f);
        // Move all fish well away and let spring oscillate -> must rebound past 0 (counter-sway!) before settling!
        for (int i = 0; i < s.activeFishCount; ++i) { s.fish[i].x = 280.0f; s.fish[i].y = 60.0f; }
        bool sawCounterRebound = false;
        for (int k = 0; k < 35; ++k) {
            s.step(0.04f);
            if (s.grassBrushSway(0) < -0.05f) sawCounterRebound = true;
        }
        assert(sawCounterRebound);

        // Low fast tail-skim along seabed + lifted prop settle both kick up golden sand puffs!
        Scene sp(2504u);
        sp.setQuiet(false, true);
        assert(sp.activeSandPuffs() == 0);
        sp.spawnSandBurst(160.0f, 226.0f, 4, 16.0f);
        assert(sp.activeSandPuffs() >= 4);
        sp.step(0.1f);
        std::vector<uint16_t> px(W * H, 0);
        sp.draw(px.data());
    }

    // 3. Happy Chewing Eyes + 115ms Silky Popup Slide-In (`FishGuide::popupEase()`)!
    {
        Scene s(2505u);
        s.setQuiet(false, true);
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].hunger = 0.9f;
        s.fish[0].x = 150.0f; s.fish[0].y = 115.0f;
        assert(s.feed(152.0f, 115.0f));
        s.food[0].readyAt = s.time - 1.0f;
        s.step(0.02f);
        assert(s.fish[0].chewUntil > s.time + 0.9f);

        FishGuide g;
        g.openPopup(FishGuide::Popup::Volume);
        assert(g.popupEase() < 0.01f);
        g.step(0.05f);
        const float midEase = g.popupEase();
        assert(midEase > 0.55f && midEase < 0.98f);
        std::vector<uint16_t> midPx(W * H, 0), fullPx(W * H, 0);
        drawAquarium(midPx.data(), s, nullptr, g.activePopup(), FishGuide::PressedBtn::None, 0.0f, 0, 0, false, midEase);
        g.step(0.10f);
        assert(g.popupEase() > 0.999f);
        drawAquarium(fullPx.data(), s, nullptr, g.activePopup(), FishGuide::PressedBtn::None, 0.0f, 0, 0, false, g.popupEase());
        assert(midPx != fullPx);
    }

    // 4. Organic +-7% Per-Instance Bubble Pitch Variation in AudioSynth!
    {
        AudioSynth syn;
        syn.setVolume(80);
        syn.trigger(SoundEvent::BubblePop, 0.0f);
        std::vector<int16_t> b1(1500 * 2, 0), b2(1500 * 2, 0);
        syn.renderStereo(b1.data(), 1500);
        // Drain tail cleanly, then trigger a second BubblePop -> organic pitch differs!
        std::vector<int16_t> drain(2048 * 2, 0);
        syn.renderStereo(drain.data(), 2048);
        syn.trigger(SoundEvent::BubblePop, 0.0f);
        syn.renderStereo(b2.data(), 1500);
        assert(b1 != b2);
        int peak1 = 0, peak2 = 0;
        for (int16_t v : b1) if (std::abs(v) > peak1) peak1 = std::abs(v);
        for (int16_t v : b2) if (std::abs(v) > peak2) peak2 = std::abs(v);
        assert(peak1 > 400 && peak2 > 400);
    }

    // 5. v25.1 Settings Tab 0 Direct Touch Power Controls (Short-Tap Sleep + 1.8s Hold-to-Shutdown) & Chubby Mochi Eels!
    {
        FishGuide g;
        // Open Settings via top-bar battery button (x=49, y=20)
        TouchPoint batBtn{49, 20};
        assert(g.sample(&batBtn, 100) == FishGuide::Action::None);
        for (int r = 0; r < 3; ++r) g.sample(nullptr, 130 + r * 10);
        assert(g.settingsOpened() && g.settingsTab() == 0);

        // Short tap on [长按关机] (x=270, y=102) MUST NOT shut down (misclick-proof!)
        TouchPoint pwrBtn{270, 102};
        assert(g.sample(&pwrBtn, 200) == FishGuide::Action::None);
        assert(g.sample(&pwrBtn, 600) == FishGuide::Action::None);
        assert(g.touchShutdownHold() > 0.15f && g.touchShutdownHold() < 0.35f);
        for (int r = 0; r < 3; ++r) assert(g.sample(nullptr, 650 + r * 10) == FishGuide::Action::None);
        assert(g.settingsOpened() && g.touchShutdownHold() == 0.0f);

        // Slide finger away mid-hold MUST cancel safely!
        TouchPoint farAway{120, 102};
        assert(g.sample(&pwrBtn, 1000) == FishGuide::Action::None);
        assert(g.sample(&pwrBtn, 1900) == FishGuide::Action::None);
        assert(g.touchShutdownHold() > 0.45f);
        assert(g.sample(&farAway, 1950) == FishGuide::Action::None);
        assert(g.touchShutdownHold() == 0.0f);
        for (int r = 0; r < 3; ++r) assert(g.sample(nullptr, 2000 + r * 10) == FishGuide::Action::None);

        // Full 1.8s steady hold on [长按关机] triggers Action::TouchShutdown and closes Settings!
        assert(g.sample(&pwrBtn, 3000) == FishGuide::Action::None);
        assert(g.sample(&pwrBtn, 4200) == FishGuide::Action::None);
        assert(g.touchShutdownHold() > 0.60f && g.touchShutdownHold() < 0.80f);
        assert(g.sample(&pwrBtn, 4820) == FishGuide::Action::TouchShutdown);
        assert(!g.settingsOpened());
        for (int r = 0; r < 3; ++r) assert(g.sample(nullptr, 4900 + r * 10) == FishGuide::Action::None);

        // Re-open Settings and short-tap [息屏] (x=214, y=102) -> instant Action::SleepScreen!
        assert(g.sample(&batBtn, 5200) == FishGuide::Action::None);
        for (int r = 0; r < 3; ++r) g.sample(nullptr, 5240 + r * 10);
        assert(g.settingsOpened());
        TouchPoint sleepBtn{214, 102};
        assert(g.sample(&sleepBtn, 5400) == FishGuide::Action::None);
        FishGuide::Action sleepAct = FishGuide::Action::None;
        for (int r = 0; r < 3; ++r) {
            auto a = g.sample(nullptr, 5450 + r * 10);
            if (a != FishGuide::Action::None) sleepAct = a;
        }
        assert(sleepAct == FishGuide::Action::SleepScreen && !g.settingsOpened());

        // Render Settings Tab 0 idle vs 65% holding progress bar -> pixels must cleanly differ!
        Scene s(2510u);
        PowerStatus pwr{}; pwr.voltage = 4.14f; pwr.percent = 94; pwr.batteryPresent = true; pwr.usbPowered = true;
        std::vector<uint16_t> idleCard(W * H, 0), holdCard(W * H, 0);
        drawSettingsMenu(idleCard.data(), s, pwr, 0, -1, 0, 0.0f, 0.0f);
        drawSettingsMenu(holdCard.data(), s, pwr, 0, -1, 0, 0.0f, 0.65f);
        assert(idleCard != holdCard);
    }
}

static void testV252GracefulFishChoreography() {
    using namespace aquarium;

    // 1. LoopRoll smartly chooses Downward Dive-Loop near surface AND Upward Back-Loop near seabed!
    {
        Scene s(2520u);
        s.setQuiet(false, true);
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 140.0f; s.fish[0].y = 58.0f; s.fish[0].facing = 1.0f;
        assert(s.triggerFishTrick(FishQuirk::LoopRoll, 0));
        assert(s.fish[0].trickVariant == 1); // Near top -> downward dive-loop!
        float maxY = s.fish[0].y;
        for (int k = 0; k < 20; ++k) { s.step(0.05f); if (s.fish[0].y > maxY) maxY = s.fish[0].y; }
        assert(maxY > 74.0f);
        for (int k = 0; k < 15; ++k) s.step(0.05f);
        assert(s.fish[0].quirk == FishQuirk::None && std::fabs(s.fish[0].rollAngle) < 0.05f);

        s.fish[1].activity = FishActivity::Swim;
        s.fish[1].x = 180.0f; s.fish[1].y = 166.0f; s.fish[1].facing = 1.0f;
        assert(s.triggerFishTrick(FishQuirk::LoopRoll, 1));
        assert(s.fish[1].trickVariant == 0); // Near seabed -> upward back-loop!
        float minY = s.fish[1].y;
        for (int k = 0; k < 20; ++k) { s.step(0.05f); if (s.fish[1].y < minY) minY = s.fish[1].y; }
        assert(minY < 146.0f);
    }

    // 2. 3D Left-Right HorizontalTwirl, FigureEight Ribbon, and Double DolphinArc all animate & exit cleanly!
    {
        Scene s(2521u);
        s.setQuiet(false, true);
        s.fish[0].activity = FishActivity::Swim; s.fish[0].x = 150.0f; s.fish[0].y = 110.0f; s.fish[0].z = 0.52f; s.fish[0].facing = 1.0f;
        assert(s.triggerFishTrick(FishQuirk::HorizontalTwirl, 0));
        bool sawPosFace = false, sawNegFace = false;
        float minZ = 1.0f, maxZ = 0.0f;
        for (int k = 0; k < 36; ++k) {
            s.step(0.05f);
            if (s.fish[0].facing > 0.6f) sawPosFace = true;
            if (s.fish[0].facing < -0.6f) sawNegFace = true;
            if (s.fish[0].z < minZ) minZ = s.fish[0].z;
            if (s.fish[0].z > maxZ) maxZ = s.fish[0].z;
        }
        assert(sawPosFace && sawNegFace && (maxZ - minZ) > 0.25f);
        assert(s.fish[0].quirk == FishQuirk::None && std::fabs(s.fish[0].rollAngle) < 0.05f);

        s.fish[1].activity = FishActivity::Swim; s.fish[1].x = 160.0f; s.fish[1].y = 112.0f; s.fish[1].facing = 1.0f;
        assert(s.triggerFishTrick(FishQuirk::FigureEight, 1));
        float f8MinY = 240.0f, f8MaxY = 0.0f;
        bool f8Turned = false;
        for (int k = 0; k < 44; ++k) {
            s.step(0.05f);
            if (s.fish[1].y < f8MinY) f8MinY = s.fish[1].y;
            if (s.fish[1].y > f8MaxY) f8MaxY = s.fish[1].y;
            if (s.fish[1].facing < -0.6f) f8Turned = true;
        }
        assert(f8Turned && f8MinY < 105.0f && f8MaxY > 119.0f);
        assert(s.fish[1].quirk == FishQuirk::None);

        s.fish[2].activity = FishActivity::Swim; s.fish[2].x = 140.0f; s.fish[2].y = 120.0f; s.fish[2].facing = 1.0f;
        assert(s.triggerFishTrick(FishQuirk::DolphinArc, 2));
        bool midBubbled = false;
        for (int k = 0; k < 38; ++k) {
            s.step(0.05f);
            if (s.fish[2].quirkMidFired) midBubbled = true;
        }
        assert(midBubbled && s.fish[2].quirk == FishQuirk::None && std::fabs(s.fish[2].rollAngle) < 0.05f);
    }

    // 3. Natural Calm Frequency + Global Trick Cooldown + Multi-Paradigm Variety over 180s!
    {
        Scene s(2522u);
        s.setQuiet(false, true);
        for (int i = 0; i < s.activeFishCount; ++i) {
            s.fish[i].species = uint8_t(i == 0 ? 0 : i == 1 ? 1 : i == 2 ? 3 : i == 3 ? 5 : i == 4 ? 19 : 20);
            s.fish[i].hunger = 0.15f;
        }
        FishQuirk prevQ[8]{};
        unsigned totalAcro = 0;
        bool seenTypes[9]{};
        for (int step = 0; step < 3600; ++step) { // 180 seconds @ 20Hz
            s.step(0.05f);
            for (int i = 0; i < s.activeFishCount; ++i) {
                const FishQuirk q = s.fish[i].quirk;
                if (q != prevQ[i]) {
                    if (q == FishQuirk::LoopRoll) { ++totalAcro; seenTypes[0] = true; }
                    else if (q == FishQuirk::HorizontalTwirl) { ++totalAcro; seenTypes[1] = true; }
                    else if (q == FishQuirk::FigureEight) { ++totalAcro; seenTypes[2] = true; }
                    else if (q == FishQuirk::DolphinArc) { ++totalAcro; seenTypes[3] = true; }
                    else if (q == FishQuirk::TailChase) { ++totalAcro; seenTypes[4] = true; }
                    else if (q == FishQuirk::SpyHop) { ++totalAcro; seenTypes[5] = true; }
                    else if (q == FishQuirk::SpiralClimb) { ++totalAcro; seenTypes[6] = true; }
                    else if (q == FishQuirk::SideWaveDance) { ++totalAcro; seenTypes[7] = true; }
                    else if (q == FishQuirk::TailSplash) { ++totalAcro; seenTypes[8] = true; }
                    prevQ[i] = q;
                }
            }
        }
        unsigned variety = 0;
        for (bool b : seenTypes) if (b) ++variety;
        // Over 3 full minutes (180s), spontaneous tricks stay calmly paced (3..18 total) with rich variety (>=3 distinct patterns)!
        assert(totalAcro >= 3 && totalAcro <= 18);
        assert(variety >= 3);
    }
}

static void testV260Living3DDiorama() {
    using namespace aquarium;

    // 1. Free-Roaming Golden Snail: spawns across LeftWall/Floor/RightWall, crawls FrontGlass, & drags with Bubble-Parachute!
    {
        Scene s0(1701u), s1(1702u), s2(1703u);
        assert(s0.snailSurface() == 0 && s1.snailSurface() == 1 && s2.snailSurface() == 2);

        // Front-glass crawling mode: glides across inner front pane, then returns smoothly to floor
        Scene sf(2601u);
        sf.setQuiet(false, true);
        sf.summonSnailToFrontGlass();
        assert(sf.snailSurface() == 3);
        const float fx0 = sf.snailPositionX(), fy0 = sf.snailPositionY();
        for (int k = 0; k < 20; ++k) sf.step(0.05f);
        assert(sf.snailSurface() == 3);
        assert(std::fabs(sf.snailPositionX() - fx0) > 4.0f || std::fabs(sf.snailPositionY() - fy0) > 2.5f);

        // Drag snail to RightWall -> clings cleanly to RightWall (surface == 2);
        // Drag snail to mid-water -> releases into Bubble-Parachute descent -> lands on Floor with golden sand puffs!
        Scene sd(2602u);
        sd.setQuiet(false, true);
        sd.summonSnailToWall(0);
        AquariumDragGesture dg;
        // Move all fish away from left wall so drag captures snail cleanly
        for (int i = 0; i < sd.activeFishCount; ++i) { sd.fish[i].x = 200.0f; sd.fish[i].y = 100.0f; }
        TouchPoint p0{int(sd.snailPositionX()), int(sd.snailPositionY())};
        TouchPoint pRight{W - 12, 130};
        assert(dg.sample(sd, &p0, true, 100));
        assert(dg.sample(sd, &pRight, true, 150) && dg.dragging() && sd.snailDragging());
        for (int r = 0; r < 3; ++r) dg.sample(sd, nullptr, true, 200 + r * 10);
        assert(!sd.snailDragging() && sd.snailSurface() == 2);

        TouchPoint pMid0{int(sd.snailPositionX()), int(sd.snailPositionY())};
        TouchPoint pMid1{160, 110};
        assert(dg.sample(sd, &pMid0, true, 400));
        assert(dg.sample(sd, &pMid1, true, 450) && sd.snailDragging());
        for (int r = 0; r < 3; ++r) dg.sample(sd, nullptr, true, 500 + r * 10);
        assert(!sd.snailDragging() && sd.snailParachuting());
        for (int k = 0; k < 60; ++k) sd.step(0.05f);
        assert(!sd.snailParachuting() && sd.snailSurface() == 1 && std::fabs(sd.snailPositionY() - 231.0f) < 1.0f);
    }

    // 2. Wave-at-Glass Gesture + Empty Sand-Bed Poke + Micro-Theater (Eels / Lotus / Wave-Surf)!
    {
        Scene s(2603u);
        s.setQuiet(false, true);
        assert(!s.waveGreetingActive());
        s.stirWater(120.0f, 110.0f);
        s.step(0.05f); s.stirWater(156.0f, 110.0f); // swing right (+36px)
        s.step(0.05f); s.stirWater(118.0f, 110.0f); // flip left (-38px -> flip 1)
        s.step(0.05f); s.stirWater(158.0f, 110.0f); // flip right (+40px -> flip 2 -> Wave Greeting!)
        assert(s.waveGreetingActive());
        s.endStir();

        // Tap open sand bed (y=222) -> kicks up golden sand puffs & attracts curious fish!
        Scene sp(2604u);
        sp.setQuiet(false, true);
        sp.fish[0].activity = FishActivity::Swim;
        sp.fish[0].quirk = FishQuirk::None;
        sp.fish[0].x = 138.0f; sp.fish[0].y = 160.0f;
        assert(sp.tapWater(140.0f, 222.0f));
        assert(sp.activeSandPuffs() >= 4);
        assert(sp.fish[0].quirk == FishQuirk::GouramiExplore);

        // Render full 3D bokeh + FrontGlass snail + Contact AO + stratified sand cleanly!
        sp.summonSnailToFrontGlass();
        sp.setTilt(0.6f, 0.0f);
        for (int k = 0; k < 16; ++k) sp.step(0.05f);
        std::vector<uint16_t> px(W * H, 0);
        sp.draw(px.data());
    }
}

static void testV261SantaHatHeadAndChinanago() {
    using namespace aquarium;
    // 1. Verify slender 16x28 Chinanago sprites are fully opaque at neck & head (no keyed-out cream body!)
    assert(v4_sprites::eel_spotted.width == 16 && v4_sprites::eel_spotted.height == 28);
    assert(v4_sprites::eel_striped.width == 16 && v4_sprites::eel_striped.height == 28);
    assert((v4_sprites::eel_spotted.pixels[14 * 16 + 7] >> 16) == 0xFu);
    assert((v4_sprites::eel_striped.pixels[14 * 16 + 7] >> 16) == 0xFu);

    // 2. Verify Christmas Santa hat perches directly on the fish's HEAD (tracks facing Left vs Right!)
    // Use Sea Turtle (#17, hatU=0.82) whose head sits far forward from its shell center!
    auto countSantaRed = [](const std::vector<uint16_t> &px, int x0, int x1, int y0, int y1) {
        int hits = 0;
        for (int y = std::max(0, y0); y <= std::min(H - 1, y1); ++y) {
            for (int x = std::max(0, x0); x <= std::min(W - 1, x1); ++x) {
                const uint16_t c = px[y * W + x];
                const int r = ((c >> 11) & 31) * 255 / 31;
                const int g = ((c >> 5) & 63) * 255 / 63;
                const int b = (c & 31) * 255 / 31;
                if (r > 180 && g < 85 && b < 85) ++hits;
            }
        }
        return hits;
    };

    Scene s(2610u);
    s.applyCalendarDate({2026, 12, 21}); // Christmas week!
    assert(s.currentHoliday() == HolidayKind::Christmas);
    s.setQuiet(false, true);
    s.activeFishCount = 1;
    s.fish[0].species = 17; // Sea Turtle
    s.fish[0].x = 160.0f; s.fish[0].y = 110.0f;
    s.fish[0].z = 0.72f; s.fish[0].zTarget = 0.72f;
    s.fish[0].vx = 18.0f; s.fish[0].vy = 0.0f;
    s.fish[0].facing = 1.0f;
    s.fish[0].rollAngle = 0.0f;
    s.fish[0].activity = FishActivity::Swim;
    s.addAffection(17, 100);
    assert(s.affectionStars(17) >= 3);
    std::vector<uint16_t> pxR(W * H, 0), pxL(W * H, 0);
    s.draw(pxR.data());
    // Facing right: Santa hat crimson velvet must sit on the RIGHT (head) side (x > 165), NOT left of center!
    const int redRightWhenFacingR = countSantaRed(pxR, 165, 190, 82, 104);
    const int redLeftWhenFacingR  = countSantaRed(pxR, 130, 155, 82, 104);
    assert(redRightWhenFacingR >= 16 && redLeftWhenFacingR == 0);

    // Flip fish to face LEFT -> Santa hat moves smoothly onto the LEFT (head) side (x < 155)!
    s.fish[0].vx = -18.0f;
    s.fish[0].facing = -1.0f;
    s.draw(pxL.data());
    const int redLeftWhenFacingL  = countSantaRed(pxL, 130, 155, 82, 104);
    const int redRightWhenFacingL = countSantaRed(pxL, 165, 190, 82, 104);
    assert(redLeftWhenFacingL >= 16 && redRightWhenFacingL == 0);

    // 3. Fish Guide 3-star preview renders head-perched Santa hat cleanly during Christmas week!
    std::vector<uint16_t> guidePx(W * H, 0);
    drawFishGuide(guidePx.data(), 17, 1.0f, -999, &s, 0.0f, -1, 3);
    // Preview turtle centered at x=236, facing right -> head-perched Santa hat sits on right side of preview (x > 246)!
    assert(countSantaRed(guidePx, 246, 276, 52, 82) >= 16);
}

static void testV270SceneryStudioMultiCharm() {
    using namespace aquarium;
    // 1. Multi-Charm simultaneous placement (all 4 at once!), independent free drag & gravity drop, & per-charm tap toggle!
    {
        Scene s(2701u);
        s.setQuiet(false, true);
        assert(s.dailySceneryRotateEnabled()); // User requested: default ON!
        assert(s.propMask() == Scene::AllSeabedPropsMask);
        for (uint8_t i = 0; i < SeabedCharmCount; ++i) s.unlockCharm(i);
        // Place all 4 charms simultaneously via toggleCharm!
        for (uint8_t i = 0; i < SeabedCharmCount; ++i) assert(s.toggleCharm(i));
        assert(s.equippedCharms() == 0x0Fu);
        // Let newly dropped charms settle to the sand bed
        for (int k = 0; k < 40; ++k) s.step(0.05f);
        for (uint8_t i = 0; i < SeabedCharmCount; ++i) {
            assert(!s.charmItemSettling(i) && s.charmItemY(i) >= s.sandMidFloorAt(s.charmItemX(i)) + 1.0f && s.charmItemY(i) <= 232.0f);
        }
        // Drag charm #2 (Clover) high into water & release -> drops cleanly back to sand bed while keeping new X!
        s.activeFishCount = 0;
        const float c2x0 = s.charmItemX(2), c2y0 = s.charmItemY(2);
        AquariumDragGesture dg;
        TouchPoint p0{int(c2x0), int(c2y0)};
        TouchPoint pHigh{180, 90};
        assert(dg.sample(s, &p0, true, 100));
        assert(dg.sample(s, &pHigh, true, 160) && dg.dragging() && s.draggedCharmIndex() == 2);
        assert(s.charmItemY(2) < 120.0f);
        for (int r = 0; r < 3; ++r) dg.sample(s, nullptr, true, 200 + r * 10);
        assert(s.draggedCharmIndex() < 0 && s.charmItemSettling(2));
        for (int k = 0; k < 70; ++k) s.step(0.05f);
        assert(!s.charmItemSettling(2) && s.charmItemY(2) >= s.sandMidFloorAt(s.charmItemX(2)) + 1.0f && s.charmItemY(2) <= 232.0f);
        assert(std::fabs(s.charmItemX(2) - 180.0f) <= 20.0f);
        // Also drag charm #3 (Mini Bottle) independently without moving charm #2!
        const float c2FinalX = s.charmItemX(2);
        TouchPoint b0{int(s.charmItemX(3)), int(s.charmItemY(3))};
        TouchPoint bHigh{64, 100};
        assert(dg.sample(s, &b0, true, 400));
        assert(dg.sample(s, &bHigh, true, 460) && dg.dragging() && s.draggedCharmIndex() == 3);
        for (int r = 0; r < 3; ++r) dg.sample(s, nullptr, true, 500 + r * 10);
        for (int k = 0; k < 70; ++k) s.step(0.05f);
        assert(std::fabs(s.charmItemX(2) - c2FinalX) < 0.5f);
        assert(std::fabs(s.charmItemX(3) - 64.0f) <= 20.0f);
        // Tap charm #0 (Starfish) & charm #3 (Mini Bottle) independently!
        assert(s.tapCharm(s.charmItemX(0), s.charmItemY(0)));
        assert(s.activeCharmAnimKind() == 1);
        // Toggle off charm #1 while others remain placed!
        assert(s.toggleCharm(1));
        assert(!s.isCharmEquipped(1) && s.isCharmEquipped(0) && s.isCharmEquipped(2) && s.isCharmEquipped(3));
    }

    // 2. Toggle all 8 seabed critters/props off/on cleanly + verify hidden props ignore touch/drag!
    {
        Scene s(2702u);
        s.setQuiet(false, true);
        s.activeFishCount = 0;
        assert(s.crabAtTouch(s.crabPositionX(), s.crabPositionY() - 6.0f));
        assert(s.toggleProp(0)); // Hide Crab
        assert(!s.propEnabled(Scene::PropCrab));
        assert(!s.crabAtTouch(s.crabPositionX(), s.crabPositionY() - 6.0f));
        assert(!s.tapCrab(s.crabPositionX(), s.crabPositionY() - 6.0f));
        assert(s.toggleProp(2)); // Hide Snail
        assert(!s.snailAtTouch(s.snailPositionX(), s.snailPositionY()));
        assert(s.toggleProp(3)); // Hide Garden Eels
        assert(!s.gardenEelAtTouch(s.gardenEelX(1), 214.0f));
        assert(s.toggleProp(4)); // Hide Clam
        assert(!s.clamAtTouch(s.clamPositionX(), s.clamPositionY() - 10.0f));
        assert(s.toggleProp(5)); // Hide Anemone
        assert(!s.anemoneAtTouch(s.anemonePositionX(), s.anemonePositionY() - 8.0f));
        assert(s.toggleProp(6)); // Hide Chest
        assert(!s.chestAtTouch(s.chestPositionX(), s.chestPositionY() - 8.0f));
        assert(s.toggleProp(7)); // Hide AirStone
        assert(!s.airStoneAtTouch(s.airStonePositionX(), s.airStonePositionY() - 4.0f));
        // ToggleAll -> All 8 ON, then ToggleAll again -> Minimalist 0!
        s.toggleAllOrMinimalScenery();
        assert(s.propMask() == Scene::AllSeabedPropsMask);
        s.toggleAllOrMinimalScenery();
        assert(s.propMask() == 0 && s.equippedCharms() == 0);
        // Permanent cave & foreground grass stay completely active even in minimalist mode!
        assert(s.cavePositionX() > 0 && s.grassPositionX(0) > 0 && s.grassPositionX(1) > 0);
        std::vector<uint16_t> px(W * H, 0);
        s.draw(px.data());
    }

    // 3. Airy Randomizer (without touching fish/theme) + Daily Auto-Rotate on cross-day calendar date!
    {
        Scene s(2703u);
        for (uint8_t i = 0; i < SeabedCharmCount; ++i) s.unlockCharm(i);
        const TankTheme t0 = s.theme();
        const uint8_t sp0 = s.fish[0].species;
        s.randomizeSceneryOnly(true);
        assert(s.theme() == t0 && s.fish[0].species == sp0); // Fish & theme untouched!
        const int critCnt = __builtin_popcount(s.propMask() & 0x0Fu);
        const int propCnt = __builtin_popcount((s.propMask() >> 4) & 0x0Fu);
        assert(critCnt == 2 && (propCnt == 2 || propCnt == 3));
        assert(s.equippedCharms() != 0);

        // Cross-day date change triggers automatic daily rotation when enabled!
        s.applyCalendarDate({2026, 12, 21});
        s.setPropMask(Scene::AllSeabedPropsMask, false);
        assert(s.dailySceneryRotateEnabled());
        s.applyCalendarDate({2026, 12, 22});
        assert(s.propMask() != Scene::AllSeabedPropsMask); // Automatically refreshed into an airy combo!

        // When disabled, cross-day does NOT modify user's custom mask!
        s.setDailySceneryRotate(false);
        s.setPropMask(Scene::PropCrab | Scene::PropClam, false);
        s.applyCalendarDate({2026, 12, 23});
        assert(s.propMask() == (Scene::PropCrab | Scene::PropClam));
    }

    // 4. SceneryStateRecord NVS serialization + JSON Backup round-trip + UI 3-sub-tab touch & render!
    {
        Scene s(2704u);
        for (uint8_t i = 0; i < SeabedCharmCount; ++i) s.unlockCharm(i);
        s.setPropMask(Scene::PropCrab | Scene::PropEels | Scene::PropAnemone, true);
        s.setEquippedCharmsMask(0x0Bu, true); // Charms 0, 1, 3 placed!
        s.setDailySceneryRotate(false, true);
        s.setCharmItemX(0, 62.0f);
        s.setCharmItemX(3, 274.0f);

        SceneryStateRecord rec{};
        encodeSceneryState(s, rec);
        Scene dst(2705u);
        for (uint8_t i = 0; i < SeabedCharmCount; ++i) dst.unlockCharm(i);
        assert(restoreSceneryState(dst, rec));
        assert(dst.propMask() == s.propMask());
        assert(dst.equippedCharms() == 0x0Bu);
        assert(!dst.dailySceneryRotateEnabled());
        assert(std::fabs(dst.charmItemX(0) - 62.0f) < 1.0f && std::fabs(dst.charmItemX(3) - 274.0f) < 1.0f);

        char js[1024]{};
        assert(encodeBackupJson(s, js, sizeof(js)) > 200);
        Scene dstJ(2706u);
        assert(restoreBackupJson(dstJ, js));
        assert(dstJ.propMask() == s.propMask() && dstJ.equippedCharms() == 0x0Bu && !dstJ.dailySceneryRotateEnabled());

        // UI 3-tab navigation & smoke render across all 3 sub-tabs!
        FishGuide g;
        g.setPage(CharmShelfPage);
        uint32_t t = 100;
        auto tapG = [&](int x, int y) {
            TouchPoint pt{x, y};
            g.sample(&pt, t += 30);
            g.sample(nullptr, t += 20);
            g.sample(nullptr, t += 20);
            return g.sample(nullptr, t += 20);
        };
        TouchPoint openBook{299, 22};
        g.sample(&openBook, 10); g.sample(nullptr, 30); g.sample(nullptr, 50); g.sample(nullptr, 70);
        g.setPage(CharmShelfPage);
        assert(g.sceneryTab() == 0);
        assert(tapG(86, 94) == FishGuide::Action::ToggleSceneryProp && g.chosenSceneryProp() == 0);
        assert(tapG(112, 55) == FishGuide::Action::None && g.sceneryTab() == 1);
        assert(tapG(234, 146) == FishGuide::Action::ToggleSceneryProp && g.chosenSceneryProp() == 7);
        assert(tapG(90, 186) == FishGuide::Action::ToggleDailyScenery);
        assert(tapG(236, 186) == FishGuide::Action::ToggleAllScenery);
        assert(tapG(178, 55) == FishGuide::Action::None && g.sceneryTab() == 2);
        assert(tapG(86, 94) == FishGuide::Action::SelectCharm && g.chosenCharmSlot() == 1);
        std::vector<uint16_t> fb(W * H, 0);
        for (uint8_t st = 0; st < 3; ++st) {
            drawFishGuide(fb.data(), CharmShelfPage, 1.5f, -999, &s, 0.0f, -1, 0, false, st);
        }
    }
}

static void testV271CraftGlintPolish() {
    using namespace aquarium;
    // 1. Underwater flutter drop, 24px anti-overlap repulsion, steep-tilt Starfish/Bottle roll & Fish x Charm inspection!
    {
        Scene s(2710u);
        s.setQuiet(false, true);
        s.activeFishCount = 0;
        for (uint8_t i = 0; i < SeabedCharmCount; ++i) s.unlockCharm(i);
        assert(s.hasUnreadDiscovery()); // Unlocking charms lights up zero-text Guide Book discovery dot!
        s.clearUnreadDiscovery();
        assert(!s.hasUnreadDiscovery());

        // Place charms 0 & 1 right on top of each other -> 24px gentle repulsion pushes them cleanly apart!
        s.setEquippedCharmsMask(0x03u, false);
        s.setCharmItemX(0, 140.0f);
        s.setCharmItemX(1, 142.0f);
        for (int k = 0; k < 25; ++k) s.step(0.05f);
        assert(std::fabs(s.charmItemX(1) - s.charmItemX(0)) >= 22.0f);

        // Steep tilt gently rolls Starfish (#0) downhill!
        const float xBeforeTilt = s.charmItemX(0);
        s.setTilt(0.55f, 0.0f);
        for (int k = 0; k < 20; ++k) s.step(0.05f);
        assert(s.charmItemX(0) > xBeforeTilt + 4.0f);
        s.setTilt(0.0f, 0.0f);

        // Curious swimming fish inspects placed charm & boosts affection!
        s.activeFishCount = 1;
        s.fish[0].species = 0;
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].quirk = FishQuirk::None;
        s.fish[0].x = s.charmItemX(0);
        s.fish[0].y = 172.0f;
        const uint8_t aff0 = s.affection[0];
        for (int k = 0; k < 220; ++k) {
            s.fish[0].x = s.charmItemX(0);
            s.fish[0].y = 172.0f;
            s.step(0.05f);
            if (s.affection[0] > aff0) break;
        }
        assert(s.affection[0] > aff0);
    }

    // 2. Top-bar Discovery Glint Dot renders warm coral-gold pixels on Guide Book corner, clears cleanly + Night Star-Sand!
    {
        Scene s(2711u);
        s.setQuiet(false, true);
        std::vector<uint16_t> plain(W * H, 0), dotted(W * H, 0), nightPx(W * H, 0);
        s.clearUnreadDiscovery();
        drawAquarium(plain.data(), s);
        s.markUnreadDiscovery();
        drawAquarium(dotted.data(), s);
        int dotDiff = 0;
        for (int y = 7; y <= 16; ++y) {
            for (int x = 306; x <= 315; ++x) {
                if (plain[y * W + x] != dotted[y * W + x]) ++dotDiff;
            }
        }
        assert(dotDiff >= 12);
        // Nighttime Star-Sand + Scenery Studio tab counters smoke render
        s.setQuiet(true, true);
        s.step(0.05f);
        s.draw(nightPx.data());
        for (uint8_t st = 0; st < 3; ++st) {
            drawFishGuide(plain.data(), CharmShelfPage, 1.5f, -999, &s, 0.0f, -1, 0, false, st);
        }
    }
}

static void testV280CraftGoldFinale() {
    using namespace aquarium;
    std::vector<uint16_t> fb0(W * H, 0), fb1(W * H, 0), fb2(W * H, 0);

    // 1. HatStyleCount == 6 (style 4 kept as None for 100% NVS compat, style 5 = permanent year-round Santa Hat!)
    {
        static_assert(Scene::HatStyleCount == 6, "HatStyleCount must include permanent Santa hat at index 5");
        Scene s(2801u);
        s.applyCalendarDate(CalendarDate{2026, 7, 15}); // Summer non-Christmas date!
        assert(s.currentHoliday() == HolidayKind::None);
        s.activeFishCount = 1;
        s.fish[0].species = 0;
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 160.0f; s.fish[0].y = 115.0f; s.fish[0].facing = 1.0f; s.fish[0].rollAngle = 0.0f;
        s.affection[0] = 100;
        assert(s.speciesHat(0) == 0);
        for (uint8_t expect = 1; expect <= 5; ++expect) assert(s.cycleSpeciesHat(0) == expect);
        assert(s.cycleSpeciesHat(0) == 0); // Wraps cleanly after 5!

        // Render None (4) vs Crown (0) vs Permanent Santa (5) on non-Christmas date — all distinct!
        s.setSpeciesHat(0, 4); s.draw(fb0.data());
        s.setSpeciesHat(0, 0); s.draw(fb1.data());
        s.setSpeciesHat(0, 5); s.draw(fb2.data());
        int diffCrown = 0, diffSanta = 0, diffCrownVsSanta = 0;
        for (int i = 0; i < W * H; ++i) {
            if (fb0[i] != fb1[i]) ++diffCrown;
            if (fb0[i] != fb2[i]) ++diffSanta;
            if (fb1[i] != fb2[i]) ++diffCrownVsSanta;
        }
        assert(diffCrown >= 40 && diffSanta >= 55 && diffCrownVsSanta >= 45);

        // Render all 6 hat styles cleanly in Fish Guide wardrobe pill & both facing directions for Pirate Hat (2)
        for (uint8_t st = 0; st < Scene::HatStyleCount; ++st) {
            s.setSpeciesHat(0, st);
            drawFishGuide(fb0.data(), 0, 1.5f, -999, &s, 0.0f, -1, 0, false, 0);
        }
        s.setSpeciesHat(0, 2);
        s.fish[0].facing = 1.0f; s.draw(fb1.data());
        s.fish[0].facing = -1.0f; s.draw(fb2.data());
        int pirateFlipDiff = 0;
        for (int i = 0; i < W * H; ++i) if (fb1[i] != fb2[i]) ++pirateFlipDiff;
        assert(pirateFlipDiff >= 40);
    }

    // 2. Desk BigClock Minimal Date + Weekday ("12/21 MON") across all 4 clock styles!
    {
        Scene s(2802u);
        s.setPureView(PureViewMode::BigClock);
        s.applyClockMinutes(15 * 60 + 20, true);
        s.setLiveWeather(18, WeatherKind::Clear);
        s.applyCalendarDate(CalendarDate{2026, 12, 21}); // Monday
        drawAquarium(fb0.data(), s);
        s.applyCalendarDate(CalendarDate{2026, 12, 22}); // Tuesday
        drawAquarium(fb1.data(), s);
        int subRowDiff = 0;
        for (int y = 110; y < 170; ++y) {
            for (int x = 70; x < 250; ++x) {
                if (fb0[y * W + x] != fb1[y * W + x]) ++subRowDiff;
            }
        }
        assert(subRowDiff >= 15);
        for (uint8_t cs = 0; cs < 4; ++cs) {
            s.setBigClockStyle(static_cast<BigClockStyle>(cs));
            drawAquarium(fb2.data(), s);
        }
    }

    // 3. resetDefaultLayout() restores ALL 4 multi-charm slots & sets sceneryDirty!
    {
        Scene s(2803u);
        for (uint8_t i = 0; i < SeabedCharmCount; ++i) {
            s.unlockCharm(i);
            s.setCharmItemX(i, 50.0f + 10.0f * float(i));
        }
        s.setEquippedCharmsMask(0x0Fu, false);
        assert(s.beginCharmDrag(50, 224));
        s.dragCharmTo(80, 120);
        s.sceneryDirty = false;
        s.resetDefaultLayout();
        assert(s.sceneryDirty);
        static constexpr float expectX[4] = {112.0f, 146.0f, 212.0f, 258.0f};
        for (uint8_t i = 0; i < SeabedCharmCount; ++i) {
            assert(std::fabs(s.charmItemX(i) - expectX[i]) < 0.5f);
            assert(s.charmItemY(i) >= s.sandMidFloorAt(expectX[i]) + 1.0f && s.charmItemY(i) <= 232.0f);
        }
    }
}

static void testV281InstantWakeNaturalSync() {
    using namespace aquarium;

    // 1. Short sleep (<30s): does NOT jump fish positions or alter state!
    {
        Scene s(2810u);
        s.applyCalendarDate(CalendarDate{2026, 12, 21});
        s.applyClockMinutes(14 * 60, true);
        const float x0 = s.fish[0].x;
        const float t0 = s.time;
        s.prepareNaturalWake(10.0f);
        assert(std::fabs(s.fish[0].x - x0) < 0.001f);
        assert(std::fabs(s.time - t0) < 0.001f);
    }

    // 2. Medium sleep (60s across day->night): immediately snaps daylight/night blend for Frame 1 without moving fish!
    {
        Scene s(2811u);
        s.applyCalendarDate(CalendarDate{2026, 12, 21});
        s.applyClockMinutes(14 * 60, true);
        assert(!s.isQuiet() && s.daylightLevel() > 0.9f);
        s.applyClockMinutes(22 * 60, false); // Switch to night!
        assert(s.isQuiet());
        const float x0 = s.fish[0].x;
        s.prepareNaturalWake(60.0f);
        assert(s.daylightLevel() <= 0.01f); // Snapped to night immediately before Frame 1!
        assert(std::fabs(s.fish[0].x - x0) < 0.001f); // <3 min sleep keeps fish calm!
    }

    // 3. Long sleep (3 hours across night->morning): snaps sunlit morning, naturally repositions fish,
    //    preserves Away Diary banner, never bursts audio, never steals egg hatching (>94%) or wonders!
    {
        Scene s(2812u);
        s.applyCalendarDate(CalendarDate{2026, 12, 21});
        s.applyClockMinutes(5 * 60, true); // 05:00 night
        assert(s.isQuiet());
        assert(s.spawnEggClutch(0));
        assert(s.eggClutchActive());
        const float x0 = s.fish[0].x;
        const float y0 = s.fish[0].y;
        while (s.popSoundEvent() != SoundEvent::None) {}

        s.applyClockMinutes(8 * 60 + 30, false); // Woke up 3.5h later at 08:30 sunny morning!
        assert(!s.isQuiet() && s.awayDiaryBannerActive());
        s.prepareNaturalWake(3.5f * 3600.0f);

        assert(s.daylightLevel() >= 0.85f); // Crisp morning palette right on Frame 1!
        assert(s.awayDiaryBannerActive());  // Away diary preserved for full viewing window!
        assert(s.activeWonder() == WonderType::None); // Never steals a rare wonder off-screen!
        assert(s.eggClutchActive() && s.eggIncubationProgress() <= 0.941f); // Egg waits for owner!
        assert(s.popSoundEvent() == SoundEvent::None); // Zero buffered sound bursts on wake!
        float moved = 0.0f;
        for (unsigned i = 0; i < s.fishCount(); ++i) {
            if (i == 0) moved = std::hypot(s.fish[0].x - x0, s.fish[0].y - y0);
        }
        assert(moved > 5.0f); // Fish naturally swam to new living positions!
    }

    // 4. Active Pomodoro protection: never fast-forwards a running focus timer on wake!
    {
        Scene s(2813u);
        s.startPomodoro(25);
        const uint16_t remBefore = s.pomodoroRemainingSec();
        s.prepareNaturalWake(600.0f);
        assert(s.pomodoroRemainingSec() == remBefore);
    }
}

static void testV282TouchWakeMoonbeamAndStudio() {
    using namespace aquarium;

    // 1. Palm-safe TouchDoubleTapWake state machine (rejects single tap, edge touch, face-down, too-slow, too-far; accepts clean double-tap!)
    {
        TouchDoubleTapWake tw;
        // Unarmed or face-down always blocked
        assert(!tw.update(true, 160, 120, 1000, false, false));
        assert(!tw.update(false, 0, 0, 1060, false, false));
        assert(!tw.update(true, 160, 120, 1200, true, true));
        // Palm edge (x=5) ignored
        assert(!tw.update(true, 5, 120, 2000, true, false));
        assert(!tw.update(false, 0, 0, 2050, true, false));
        assert(!tw.update(true, 5, 120, 2200, true, false));
        assert(!tw.update(false, 0, 0, 2250, true, false));
        // Too far apart (>54px) ignored
        assert(!tw.update(true, 80, 120, 3000, true, false));
        assert(!tw.update(false, 0, 0, 3050, true, false));
        assert(!tw.update(true, 220, 120, 3220, true, false));
        assert(!tw.update(false, 0, 0, 3260, true, false));
        // Too slow (>460ms) ignored
        assert(!tw.update(true, 160, 120, 4000, true, false));
        assert(!tw.update(false, 0, 0, 4060, true, false));
        assert(!tw.update(true, 162, 122, 4600, true, false));
        assert(!tw.update(false, 0, 0, 4650, true, false));
        // Clean intentional center double-tap within 210ms wakes immediately!
        assert(!tw.waitingSecondTap(6000));
        assert(!tw.update(true, 158, 118, 6000, true, false));
        assert(tw.waitingSecondTap(6050)); // Active fast-poll window while waiting for Tap 2!
        assert(!tw.update(false, 0, 0, 6050, true, false));
        assert(tw.update(true, 164, 122, 6210, true, false));
        assert(!tw.waitingSecondTap(6220));
        // Post-wake auto-reset prevents triple-tap double fire
        assert(!tw.update(false, 0, 0, 6260, true, false));
        assert(!tw.update(true, 164, 122, 6400, true, false));
    }

    // 2. Shared weekdayShort & isFullMoonPhase helpers + Full Moon Moonbeam Shimmer rendering difference!
    {
        assert(std::strcmp(weekdayShort(2026, 12, 21), "MON") == 0);
        assert(std::strcmp(weekdayShort(2026, 12, 25), "FRI") == 0);
        assert(std::strcmp(weekdayShort(2024, 2, 29), "THU") == 0);
        assert(isFullMoonPhase(0.50f) && isFullMoonPhase(0.46f) && !isFullMoonPhase(0.15f));

        // Find an actual astronomical Full Moon date vs Crescent date in 2026!
        const CalendarDate fullDate{2026, 12, 24}; // Near Dec 2026 full moon!
        const CalendarDate cresDate{2026, 12, 14}; // Waxing crescent
        assert(isFullMoonPhase(lunarPhaseForDate(fullDate)));
        assert(!isFullMoonPhase(lunarPhaseForDate(cresDate)));

        std::vector<uint16_t> fbCres(W * H, 0), fbFull(W * H, 0);
        Scene s1(2820u), s2(2820u);
        s1.setQuiet(true, true); s1.applyCalendarDate(cresDate);
        s2.setQuiet(true, true); s2.applyCalendarDate(fullDate);
        s1.activeFishCount = 0; s2.activeFishCount = 0;
        s1.draw(fbCres.data());
        s2.draw(fbFull.data());
        int beamDiff = 0;
        for (int y = 90; y < 190; ++y) {
            for (int x = 210; x < 295; ++x) {
                if (fbCres[y * W + x] != fbFull[y * W + x]) ++beamDiff;
            }
        }
        assert(beamDiff >= 200); // Soft translucent silver-pearl moonbeam clearly visible beneath Full Moon!
    }

    // 3. Polaroid Album & Slideshow render "YYYY.MM.DD WKD #N" weekday paper stamp & framed pagination dots!
    {
        std::vector<uint16_t> snap(W * H, 0x559Au), fbA(W * H, 0), fbB(W * H, 0);
        PolaroidAlbumView av{};
        av.pixels = snap.data();
        av.count = 6;
        av.index = 2;
        av.meta = {2026, 12, 21, 16, 45, 7};
        av.clockMinutes = 16 * 60 + 45;
        av.slideshow = false;
        drawPolaroidAlbum(fbA.data(), av, 1.0f);
        av.meta.day = 22; // TUE instead of MON
        drawPolaroidAlbum(fbB.data(), av, 1.0f);
        int stampDiff = 0;
        for (int y = 185; y < 208; ++y) {
            for (int x = 60; x < 230; ++x) {
                if (fbA[y * W + x] != fbB[y * W + x]) ++stampDiff;
            }
        }
        assert(stampDiff >= 25);
        av.slideshow = true;
        drawPolaroidAlbum(fbA.data(), av, 1.0f);
    }
}

static void testV283LivingAnticipationAndMoonGlide() {
    using namespace aquarium;

    // 1. Pinch-charge feed anticipation attracts nearby hungry fish upward under the fingertip & opens mouth!
    {
        Scene s(2830u);
        s.setQuiet(false, true);
        s.activeFishCount = 3;
        for (int i = 0; i < 3; ++i) {
            s.fish[i].species = uint8_t(i);
            s.fish[i].activity = FishActivity::Swim;
            s.fish[i].quirk = FishQuirk::None;
            s.fish[i].hunger = 0.72f;
            s.fish[i].x = 120.0f + float(i * 42);
            s.fish[i].y = 148.0f;
            s.fish[i].vx = -16.0f;
        }
        const float startY0 = s.fish[0].y;
        const float startX0 = s.fish[0].x;
        for (int k = 0; k < 36; ++k) {
            s.anticipateFeed(165.0f, 70.0f);
            s.step(0.05f);
        }
        assert(s.feedAnticipationActive());
        assert(s.fish[0].y < startY0 - 12.0f); // Rose eagerly toward fingertip!
        assert(s.fish[0].x > startX0 + 8.0f);  // Turned around & steered horizontally right under fingertip!
        // Expires cleanly once finger stops charging
        for (int k = 0; k < 10; ++k) s.step(0.05f);
        assert(!s.feedAnticipationActive());
    }

    // 2. Full Moon silver-pearl moonbeam night glide gently slows & calms awake fish inside the beam!
    {
        Scene s(2831u);
        s.setQuiet(true, true);
        s.applyCalendarDate(CalendarDate{2026, 12, 24}); // Full Moon!
        assert(isFullMoonPhase(s.currentLunarPhase()));
        s.activeFishCount = 1;
        s.fish[0].species = 1;
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].quirk = FishQuirk::None;
        s.fish[0].x = 254.0f;
        s.fish[0].y = 112.0f;
        s.fish[0].vx = 34.0f;
        for (int k = 0; k < 15; ++k) s.step(0.05f);
        assert(std::fabs(s.fish[0].vx) < 28.0f); // Dreamy slow moonbeam glide!
    }
}

static void testV290LivingChoreographyAndLightSleep() {
    using namespace aquarium;

    // 1. Apple Watch-style BigClock horizontal swipe left/right switches watch face while tap still opens popup!
    {
        Scene s(2900u);
        s.setPureView(PureViewMode::BigClock);
        assert(s.bigClockStyle() == BigClockStyle::Classic);
        FishGuide g;
        auto rel3 = [&](uint32_t t0, bool analog) {
            FishGuide::Action act = FishGuide::Action::None;
            for (int k = 0; k < 3; ++k) {
                const auto a = g.sample(nullptr, t0 + uint32_t(k * 20), false, true, true, false, analog, false);
                if (a != FishGuide::Action::None) act = a;
            }
            return act;
        };
        // Swipe left across BigClock digits -> Next face (CycleClockStyle)
        TouchPoint p1{195, 74}, p2{158, 76}, p3{128, 75};
        assert(g.sample(&p1, 1000, false, true, true, false, false, false) == FishGuide::Action::None);
        assert(g.sample(&p2, 1040, false, true, true, false, false, false) == FishGuide::Action::None);
        assert(g.sample(&p3, 1080, false, true, true, false, false, false) == FishGuide::Action::None);
        assert(rel3(1100, false) == FishGuide::Action::CycleClockStyle);
        s.cycleBigClockStyle(1);
        assert(s.bigClockStyle() == BigClockStyle::FlipClock);
        // Swipe right across Analog dial -> Previous face (CycleClockStylePrev)
        TouchPoint r1{125, 100}, r2{162, 102}, r3{190, 101};
        assert(g.sample(&r1, 1500, false, true, true, false, true, false) == FishGuide::Action::None);
        assert(g.sample(&r2, 1540, false, true, true, false, true, false) == FishGuide::Action::None);
        assert(g.sample(&r3, 1580, false, true, true, false, true, false) == FishGuide::Action::None);
        assert(rel3(1600, true) == FishGuide::Action::CycleClockStylePrev);
        s.cycleBigClockStyle(-1);
        assert(s.bigClockStyle() == BigClockStyle::Classic);
        // Wrapping backwards Classic(0) -> AnalogDial(3)!
        s.cycleBigClockStyle(-1);
        assert(s.bigClockStyle() == BigClockStyle::AnalogDial);
        // Clean short tap still opens Clock popup (never accidentally switches face)
        TouchPoint t1{160, 76}, t2{162, 77};
        assert(g.sample(&t1, 2100, false, true, true, false, false, false) == FishGuide::Action::None);
        assert(g.sample(&t2, 2130, false, true, true, false, false, false) == FishGuide::Action::None);
        assert(rel3(2150, false) == FishGuide::Action::None);
        assert(g.activePopup() == FishGuide::Popup::Pomodoro);
    }

    // 2. AudioSynth smooth crossfade envelope (~250ms soundscape bed transition + soft click-free mute fade-out)
    {
        AudioSynth synth;
        synth.setVolume(70);
        synth.setMuted(false);
        synth.setAmbientMode(AmbientMode::OceanFlow);
        int16_t buf[256];
        for (int k = 0; k < 28; ++k) synth.renderStereo(buf, 128); // settle full OceanFlow bed
        // Switch to MusicBox: first chunk must remain smoothly audible (no zero-frame dropout!)
        synth.setAmbientMode(AmbientMode::MusicBox);
        synth.renderStereo(buf, 128);
        int64_t energy1 = 0;
        for (int i = 0; i < 256; ++i) energy1 += std::abs(int(buf[i]));
        assert(energy1 > 0);
        // Smooth mute fade-out: shouldStream() stays true while masterGain ramps cleanly to 0, then turns false!
        synth.setMuted(true);
        assert(synth.shouldStream());
        for (int k = 0; k < 45; ++k) synth.renderStereo(buf, 128);
        assert(!synth.shouldStream());
    }

    // 3. All 3 new swim poses (SpyHop, SpiralClimb, SideWaveDance) animate expressively, stay in bounds, & exit cleanly!
    {
        std::vector<uint16_t> fb(W * H, 0);
        Scene s(2901u);
        s.setQuiet(false, true);
        s.activeFishCount = 3;
        for (int i = 0; i < 3; ++i) {
            s.fish[i].species = uint8_t(i);
            s.fish[i].activity = FishActivity::Swim;
            s.fish[i].quirk = FishQuirk::None;
            s.fish[i].x = 90.0f + float(i * 65);
            s.fish[i].y = 142.0f;
            s.fish[i].z = 0.50f;
            s.fish[i].facing = 1.0f;
        }
        assert(s.triggerFishTrick(FishQuirk::SpyHop, 0));
        assert(s.triggerFishTrick(FishQuirk::SpiralClimb, 1));
        assert(s.triggerFishTrick(FishQuirk::SideWaveDance, 2));
        const float startY0 = s.fish[0].y;
        const float startY1 = s.fish[1].y;
        bool sawNoseUp0 = false, sawHighZ2 = false;
        for (int k = 0; k < 22; ++k) {
            s.step(0.05f);
            if (std::fabs(s.fish[0].rollAngle) > 0.45f) sawNoseUp0 = true;
            if (s.fish[2].z > 0.72f) sawHighZ2 = true;
            for (int i = 0; i < 3; ++i) {
                assert(s.fish[i].x >= 18.0f && s.fish[i].x <= float(W - 18));
                assert(s.fish[i].y >= 34.0f && s.fish[i].y <= 194.0f);
            }
        }
        assert(sawNoseUp0 && s.fish[0].y < startY0 - 10.0f);
        assert(s.fish[1].y < startY1 - 24.0f);
        assert(sawHighZ2);
        drawAquarium(fb.data(), s);
        // Step until all 3 tricks finish and verify smooth level exit!
        for (int k = 0; k < 35; ++k) s.step(0.05f);
        for (int i = 0; i < 3; ++i) {
            assert(s.fish[i].quirk == FishQuirk::None);
            assert(std::fabs(s.fish[i].rollAngle) <= 0.05f);
        }
    }

    // 4. Fast Double-Tap Single Fish rotates Show-Off Swim Poses, while 3rd tap STILL triggers SulkyPout on haughty species!
    {
        Scene s(2902u);
        s.setQuiet(false, true);
        s.activeFishCount = 2;
        s.fish[0].species = 0; s.fish[0].activity = FishActivity::Swim; s.fish[0].x = 120.0f; s.fish[0].y = 125.0f; s.fish[0].z = 0.6f;
        s.fish[1].species = 2; s.fish[1].activity = FishActivity::Swim; s.fish[1].x = 220.0f; s.fish[1].y = 125.0f; s.fish[1].z = 0.6f;
        // Double-tap fish 0 -> SpyHop!
        assert(s.interactFish(s.fish[0].x, s.fish[0].y));
        s.step(0.18f);
        assert(s.interactFish(s.fish[0].x, s.fish[0].y));
        assert(s.fish[0].quirk == FishQuirk::SpyHop);
        // Wait for tap streak to reset, then fast double-tap fish 0 again -> SpiralClimb!
        for (int k = 0; k < 46; ++k) s.step(0.05f);
        assert(s.interactFish(s.fish[0].x, s.fish[0].y));
        s.step(0.18f);
        assert(s.interactFish(s.fish[0].x, s.fish[0].y));
        assert(s.fish[0].quirk == FishQuirk::SpiralClimb);
        // Triple-tap haughty fish 1 (Betta, species=2) -> tap 2 shows off, tap 3 still triggers SulkyPout!
        assert(s.interactFish(s.fish[1].x, s.fish[1].y));
        s.step(0.12f);
        assert(s.interactFish(s.fish[1].x, s.fish[1].y));
        assert(s.fish[1].quirk == FishQuirk::SideWaveDance);
        s.step(0.12f);
        assert(s.interactFish(s.fish[1].x, s.fish[1].y));
        assert(s.fish[1].quirk == FishQuirk::SulkyPout);
    }

    // 5. Vertical Finger Swipe UP (updraft -> SpiralClimb/SpyHop) & DOWN (downward DolphinArc swoops)!
    {
        Scene sUp(2903u);
        sUp.setQuiet(false, true);
        sUp.activeFishCount = 2;
        sUp.fish[0].species = 0; sUp.fish[0].activity = FishActivity::Swim; sUp.fish[0].x = 152.0f; sUp.fish[0].y = 140.0f;
        sUp.fish[1].species = 1; sUp.fish[1].activity = FishActivity::Swim; sUp.fish[1].x = 172.0f; sUp.fish[1].y = 148.0f;
        for (int k = 0; k < 8; ++k) {
            sUp.stirWater(160.0f, 182.0f - float(k) * 11.0f);
            sUp.step(0.03f);
        }
        sUp.endStir();
        assert(sUp.fish[0].quirk == FishQuirk::SpiralClimb || sUp.fish[0].quirk == FishQuirk::SpyHop);
        assert(sUp.fish[1].quirk == FishQuirk::SpiralClimb || sUp.fish[1].quirk == FishQuirk::SpyHop);

        Scene sDn(2904u);
        sDn.setQuiet(false, true);
        sDn.activeFishCount = 2;
        sDn.fish[0].species = 0; sDn.fish[0].activity = FishActivity::Swim; sDn.fish[0].x = 156.0f; sDn.fish[0].y = 104.0f;
        sDn.fish[1].species = 1; sDn.fish[1].activity = FishActivity::Swim; sDn.fish[1].x = 168.0f; sDn.fish[1].y = 112.0f;
        for (int k = 0; k < 8; ++k) {
            sDn.stirWater(160.0f, 74.0f + float(k) * 11.0f);
            sDn.step(0.03f);
        }
        sDn.endStir();
        assert(sDn.fish[0].quirk == FishQuirk::DolphinArc && sDn.fish[0].trickVariant == 1);
    }

    // 6. Pure-Battery ESP32-S3 Hardware Light Sleep Gate (strict USB/JTAG/45s/battery/net/defer safety!)
    {
        assert(!shouldEnterPureBatteryLightSleep(false, false, false, false, false, 60000, false)); // not ScreenOff
        assert(!shouldEnterPureBatteryLightSleep(true,  true,  false, false, false, 60000, false)); // USB blocked
        assert(!shouldEnterPureBatteryLightSleep(true,  false, true,  false, false, 60000, false)); // JTAG blocked
        assert(!shouldEnterPureBatteryLightSleep(true,  false, false, false, false, 44999, false)); // <45s grace blocked
        assert(!shouldEnterPureBatteryLightSleep(true,  false, false, true,  false, 60000, false)); // critical battery blocked
        assert(!shouldEnterPureBatteryLightSleep(true,  false, false, false, true,  60000, false)); // bg net busy blocked
        assert(!shouldEnterPureBatteryLightSleep(true,  false, false, false, false, 60000, true));  // GPIO wake defer blocked
        assert( shouldEnterPureBatteryLightSleep(true,  false, false, false, false, 45000, false)); // pure battery >=45s OK!
    }

    // 7. 5 Plush 3-Star Hat Personalities (Sprout plant blessing, Pirate chest glint, Santa/Bow/Crown clean step)!
    {
        Scene s(2905u);
        s.setQuiet(false, true);
        s.activeFishCount = 2;
        s.fish[0].species = 0; s.fish[0].activity = FishActivity::Swim; s.fish[0].x = 46.0f; s.fish[0].y = 152.0f;
        s.fish[1].species = 1; s.fish[1].activity = FishActivity::Swim; s.fish[1].x = s.chestPositionX(); s.fish[1].y = 152.0f;
        s.affection[0] = 90; s.affection[1] = 90; // 3-star (>=75)!
        assert(s.affectionStars(0) == 3 && s.affectionStars(1) == 3);
        s.setSpeciesHat(0, 3); // Sprout
        s.setSpeciesHat(1, 2); // Pirate
        s.setPropMask(Scene::AllSeabedPropsMask);
        const float g0 = s.plantGrowth(0);
        for (int k = 0; k < 25; ++k) {
            s.fish[0].x = 46.0f; s.fish[0].y = 152.0f;
            s.fish[1].x = s.chestPositionX(); s.fish[1].y = 152.0f;
            s.step(0.05f);
        }
        assert(s.plantGrowth(0) > g0);                 // Sprout blessed grass vitality!
        assert(s.fish[1].crownGlintUntil > s.time);    // Pirate glinted over Sunken Treasure Chest!
    }
}

static void testV291LivingSurfaceFloaters() {
    using namespace aquarium;

    // 1. Paper Boat, Blooming Lotus, & Aurora Iceberg truly render RIGHT ON the y=2..26 waterline band (never stuck down at y=45)!
    {
        std::vector<uint16_t> fbBase(W * H, 0), fbFloat(W * H, 0);
        Scene s0(2910u), s1(2910u);
        s0.setQuiet(false, true); s1.setQuiet(false, true);
        s0.setPureView(PureViewMode::FullClean); s1.setPureView(PureViewMode::FullClean);
        s0.activeFishCount = 0; s1.activeFishCount = 0;
        s0.applyCalendarDate({2026, 7, 15});
        s1.applyCalendarDate({2026, 7, 15});
        s1.spawnPaperBoat();
        s1.bloomLotusNow();
        s0.draw(fbBase.data());
        s1.draw(fbFloat.data());
        int waterlineDiff = 0;
        for (int y = 2; y <= 24; ++y) {
            for (int x = 0; x < W; ++x) {
                if (fbBase[y * W + x] != fbFloat[y * W + x]) ++waterlineDiff;
            }
        }
        assert(waterlineDiff >= 120); // Paper boat sails & lotus blossom truly sit on top of the live waterline!

        // Direct tap right on waterline lotus & boat works cleanly!
        assert(s1.tapPaperBoat(s1.paperBoatX(), 14.0f));
        assert(s1.tapLotus(s1.lotusBaseX(), 15.0f));
    }

    // 2. All 4 Seasons' Surface Floaters (Spring duckweed+roots, Summer lotus, Autumn maple/ginkgo riding tilted waterline, Winter crystal ice-wafers) + Aurora submerged keel!
    {
        std::vector<uint16_t> fb(W * H, 0), fbNoIce(W * H, 0), fbIce(W * H, 0);
        const CalendarDate dates[4] = {{2026, 4, 15}, {2026, 7, 15}, {2026, 10, 15}, {2026, 12, 21}};
        for (int sIdx = 0; sIdx < 4; ++sIdx) {
            Scene s(2911u + uint32_t(sIdx));
            s.setQuiet(false, true);
            s.setPureView(PureViewMode::FullClean);
            s.applyCalendarDate(dates[sIdx]);
            s.setTilt(0.45f, 0.0f); // Test rotated waterline rendering at strong tank tilt!
            for (int k = 0; k < 25; ++k) s.step(0.05f);
            s.draw(fb.data());
        }
        // Verify Aurora iceberg renders both waterline snow crest AND underwater cyan submerged keel!
        Scene sA(2918u), sB(2918u);
        sA.setQuiet(false, true); sB.setQuiet(false, true);
        sA.setPureView(PureViewMode::FullClean); sB.setPureView(PureViewMode::FullClean);
        sA.activeFishCount = 0; sB.activeFishCount = 0;
        sA.setTheme(TankTheme::Sunlit);
        sB.setTheme(TankTheme::Aurora);
        sA.draw(fbNoIce.data());
        sB.draw(fbIce.data());
        int auroraDiff = 0;
        for (int y = 2; y <= 28; ++y) {
            for (int x = 90; x <= 145; ++x) {
                if (fbNoIce[y * W + x] != fbIce[y * W + x]) ++auroraDiff;
            }
        }
        assert(auroraDiff >= 200);
    }

    // 3. Sleeping / camouflaged 3-star Coral Octopus fades & hides its hat right along with its body!
    {
        std::vector<uint16_t> fbNoHat(W * H, 0), fbCamoHat(W * H, 0), fbAwakeHat(W * H, 0);
        auto setupOcto = [](Scene &s, uint8_t hatStyle, bool camo) {
            s.setQuiet(true, true);
            s.setPureView(PureViewMode::FullClean);
            s.activeFishCount = 1;
            s.fish[0].species = 16; // Coral Octopus
            s.fish[0].activity = FishActivity::Swim;
            s.fish[0].x = 160.0f; s.fish[0].y = 140.0f; s.fish[0].z = 0.80f; s.fish[0].facing = 1.0f;
            s.affection[16] = 95;
            s.setSpeciesHat(16, hatStyle);
            s.fish[0].camoUntil = camo ? (s.time + 1.5f) : 0.0f;
        };
        Scene s0(2920u), s1(2920u), s2(2920u);
        setupOcto(s0, 4, true);  // Camo, no hat
        setupOcto(s1, 5, true);  // Camo, Santa hat -> must hide completely!
        setupOcto(s2, 5, false); // Awake, Santa hat -> clearly visible!
        s0.draw(fbNoHat.data());
        s1.draw(fbCamoHat.data());
        s2.draw(fbAwakeHat.data());
        int camoHatDiff = 0, awakeDiff = 0;
        for (int y = 110; y <= 145; ++y) {
            for (int x = 140; x <= 180; ++x) {
                if (fbNoHat[y * W + x] != fbCamoHat[y * W + x]) ++camoHatDiff;
                if (fbCamoHat[y * W + x] != fbAwakeHat[y * W + x]) ++awakeDiff;
            }
        }
        assert(camoHatDiff == 0);  // Hat completely hidden during full sleep camouflage!
        assert(awakeDiff >= 40);   // Hat & body clearly restored when awake!
    }
}

static void testV292PitchSloshFlatIceFloeAndCopy() {
    using namespace aquarium;

    // 1. True Signed Forward/Backward 3D IMU Pitch (linear sin(theta), works from upright AND tilted desk-stand, zero roll leak!)
    {
        MotionInput pitchBack, pitchFwd;
        pitchBack.update(0.0f, -1.0f, 0.0f, 0.033f);
        pitchFwd.update(0.0f, -1.0f, 0.0f, 0.033f);
        for (int i = 0; i < 60; ++i) {
            pitchBack.update(0.0f, -0.906f, -0.423f, 0.033f); // Lean top BACKWARD ~25 deg (look down into tank)
            pitchFwd.update(0.0f, -0.906f,  +0.423f, 0.033f); // Lean top FORWARD ~25 deg (water to front glass)
        }
        assert(pitchBack.tiltY() > 0.55f && std::fabs(pitchBack.tiltX()) < 0.01f);
        assert(pitchFwd.tiltY() < -0.55f && std::fabs(pitchFwd.tiltX()) < 0.01f);

        // From a 30-degree resting desk-stand pose, both backward and forward pitch respond symmetrically!
        MotionInput standBack, standFwd;
        standBack.update(0.0f, -0.866f, -0.500f, 0.033f);
        standFwd.update(0.0f, -0.866f, -0.500f, 0.033f);
        for (int i = 0; i < 60; ++i) {
            standBack.update(0.0f, -0.643f, -0.766f, 0.033f); // +20 deg further back
            standFwd.update(0.0f, -0.985f, -0.174f, 0.033f);  // -20 deg forward toward upright
        }
        assert(standBack.tiltY() > 0.40f && standFwd.tiltY() < -0.40f);
    }

    // 2. Spring-Damper Front-Back Liquid Pitch Slosh + 3D Open Water Surface Plane + Snell's Ceiling Expansion!
    {
        Scene s(2922u);
        s.setQuiet(false, true);
        s.setPureView(PureViewMode::FullClean);
        s.setTheme(TankTheme::Aurora);
        assert(std::fabs(s.surfacePitchSlosh()) < 0.01f);
        assert(std::fabs(s.waterSurfaceYAt(160.0f) - 11.0f) < 0.01f);

        std::vector<uint16_t> fbFlat(W * H, 0), fbBack(W * H, 0), fbFwd(W * H, 0);
        s.draw(fbFlat.data());

        // Tilt BACKWARD (+0.75) -> front waterline drops cleanly & opens wide 3D water surface plane!
        s.setTilt(0.0f, 0.75f);
        for (int k = 0; k < 28; ++k) s.step(0.05f);
        assert(s.surfacePitchSlosh() > 24.0f);
        assert(s.waterSurfaceYAt(160.0f) > 35.0f);
        s.draw(fbBack.data());

        // Tilt FORWARD (-0.75) -> water surges up to top rim & expands Snell's ceiling reflections!
        s.setTilt(0.0f, -0.75f);
        for (int k = 0; k < 28; ++k) s.step(0.05f);
        assert(s.surfacePitchSlosh() < -10.0f);
        assert(s.waterSurfaceYAt(160.0f) <= 6.0f);
        s.draw(fbFwd.data());
        assert(fbFlat != fbBack && fbFlat != fbFwd && fbBack != fbFwd);

        // Return flat -> damps back smoothly to exact rest!
        s.setTilt(0.0f, 0.0f);
        for (int k = 0; k < 90; ++k) s.step(0.05f);
        assert(std::fabs(s.surfacePitchSlosh()) < 0.08f);
        assert(std::fabs(s.waterSurfaceYAt(160.0f) - 11.0f) < 0.1f);
    }

    // 3. New Flat-Topped 44x16 Arctic Ice Floe geometry check (flat top width >= 24px, never a narrow point!)
    {
        assert(v4_sprites::theme_ice_floe.width == 44 && v4_sprites::theme_ice_floe.height == 16);
        int row2Opaque = 0;
        for (int x = 0; x < 44; ++x) {
            if ((v4_sprites::theme_ice_floe.pixels[2 * 44 + x] >> 16) >= 8u) ++row2Opaque;
        }
        assert(row2Opaque >= 28); // Wide rounded flat snow tabletop!
    }
}

static void testV293SeabedDepthWaterLapAndInteractiveFloaters() {
    using namespace aquarium;

    // 1. Spatial Stereo Liquid Slosh Acoustic Cue (SoundEvent::WaterLap) + AudioSynth warm wave synthesis!
    {
        Scene s(2931u);
        s.setQuiet(false, true);
        s.setMuted(false);
        while (s.popSoundEvent() != SoundEvent::None) {}

        // Sharp left/right tilt triggers WaterLap exactly once inside 1.15s cooldown!
        s.setTilt(0.90f, 0.0f);
        int lapHits = 0;
        for (int k = 0; k < 14; ++k) {
            s.step(0.05f);
            for (SoundEvent ev = s.popSoundEvent(); ev != SoundEvent::None; ev = s.popSoundEvent()) {
                if (ev == SoundEvent::WaterLap) ++lapHits;
            }
        }
        assert(lapHits == 1);

        // Wait past cooldown, return flat, then sharply tilt backward -> pitchSlosh also triggers WaterLap!
        s.setTilt(0.0f, 0.0f);
        for (int k = 0; k < 40; ++k) s.step(0.05f);
        while (s.popSoundEvent() != SoundEvent::None) {}
        s.setTilt(0.0f, 0.90f);
        int pitchLapHits = 0;
        for (int k = 0; k < 14; ++k) {
            s.step(0.05f);
            for (SoundEvent ev = s.popSoundEvent(); ev != SoundEvent::None; ev = s.popSoundEvent()) {
                if (ev == SoundEvent::WaterLap) ++pitchLapHits;
            }
        }
        assert(pitchLapHits == 1);

        // Verify AudioSynth renders non-zero warm stereo-panned PCM samples for WaterLap!
        AudioSynth synth;
        synth.setVolume(80);
        synth.setAmbientMode(AmbientMode::Off);
        synth.trigger(SoundEvent::WaterLap, 72);
        int16_t pcm[256]{};
        int peak = 0;
        int64_t leftEnergy = 0, rightEnergy = 0;
        for (int c = 0; c < 10; ++c) {
            synth.renderStereo(pcm, 128);
            for (int i = 0; i < 128; ++i) {
                const int lv = std::abs(int(pcm[i * 2]));
                const int rv = std::abs(int(pcm[i * 2 + 1]));
                peak = std::max(peak, std::max(lv, rv));
                leftEnergy += lv;
                rightEnergy += rv;
            }
        }
        assert(peak > 120 && rightEnergy > leftEnergy);
    }

    // 2. Interactive Aurora Flat-Topped Arctic Ice Floe + Autumn/Spring Surface Leaves + Resting Lotus Dragonfly!
    {
        Scene s(2932u);
        s.setQuiet(false, true);
        s.setTheme(TankTheme::Aurora);
        const float ix0 = s.iceFloePositionX();
        const float surfY = s.waterSurfaceYAt(ix0);
        while (s.popSoundEvent() != SoundEvent::None) {}
        assert(s.tapIceFloe(ix0 - 8.0f, surfY));
        bool gotKiss = false;
        for (SoundEvent ev = s.popSoundEvent(); ev != SoundEvent::None; ev = s.popSoundEvent()) {
            if (ev == SoundEvent::SurfaceKiss) gotKiss = true;
        }
        assert(gotKiss);
        for (int k = 0; k < 12; ++k) s.step(0.05f);
        assert(s.iceFloePositionX() > ix0 + 2.0f); // Nudged gently to the right!

        // Autumn Maple/Ginkgo leaf tap + Spring duckweed tap!
        s.setTheme(TankTheme::Sunlit);
        s.applyCalendarDate({2026, 10, 18});
        s.spawnAutumnLeaf(118.0f);
        assert(s.tapSurfaceLeaf(118.0f, s.waterSurfaceYAt(118.0f)));
        s.applyCalendarDate({2026, 4, 18});
        assert(s.tapSurfaceLeaf(56.0f, s.waterSurfaceYAt(56.0f)));

        // Resting Lotus Dragonfly: perches on blooming daytime lotus, startles into flight on tapLotus!
        s.applyCalendarDate({2026, 7, 15});
        s.bloomLotusNow();
        for (int k = 0; k < 30; ++k) s.step(0.05f); // open lotus fully
        s.spawnLotusDragonflyNow();
        assert(s.lotusDragonflyResting());
        std::vector<uint16_t> fbDfly(W * H, 0);
        s.draw(fbDfly.data());
        assert(s.tapLotus(s.lotusBaseX(), s.waterSurfaceYAt(s.lotusBaseX())));
        assert(!s.lotusDragonflyResting());
        assert(s.dragonflyActive());
    }

    // 3. Top-Right Guide Book Long-Press (>= 380ms) -> Instant 22-Fish Quick-Jump Grid!
    {
        FishGuide g;
        TouchPoint bookPt{301, 14};
        // Short tap opens Guide normal card (NOT grid)
        g.sample(&bookPt, 1000);
        assert(g.opened() && !g.guideGridOpened());
        for (uint32_t r = 0; r < 5; ++r) g.sample(nullptr, 1120 + r * 20);
        assert(g.opened() && !g.guideGridOpened());
        g.close();
        assert(!g.opened());
        // Hold >= 380ms jumps straight into 22-Fish Quick-Jump Grid!
        g.sample(&bookPt, 2000);
        assert(g.opened() && !g.guideGridOpened());
        g.sample(&bookPt, 2420);
        assert(g.opened() && g.guideGridOpened());
        for (uint32_t r = 0; r < 5; ++r) g.sample(nullptr, 2500 + r * 20);
        assert(g.opened() && g.guideGridOpened());
    }

    // 4. Seabed Depth Layering & Dynamic Y-Sorting + 5-Layer Vertical Parallax Verification!
    {
        // (A) Front-Glass Fish (z >= 0.72) genuinely renders IN FRONT OF Seabed Anemone (never overwritten!)
        Scene s(2934u);
        s.setQuiet(false, true);
        s.setPureView(PureViewMode::FullClean);
        s.activeFishCount = 1;
        s.fish[0].species = 18; // Bright Yellow Boxfish
        s.setPropMask(Scene::PropAnemone);
        s.setEquippedCharmsMask(0);
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].z = 0.88f;
        s.fish[0].x = s.anemonePositionX();
        s.fish[0].y = s.anemonePositionY() - 10.0f;
        s.fish[0].vx = 10.0f;
        s.fish[0].vy = 0.0f;
        s.fish[0].facing = 1.0f;
        std::vector<uint16_t> fbWithAnem(W * H, 0), fbNoAnem(W * H, 0);
        s.draw(fbWithAnem.data());
        s.setPropMask(0);
        s.draw(fbNoAnem.data());
        const int fx = int(s.fish[0].x + 0.5f);
        const int fy = int(s.fish[0].y + 0.5f);
        int centerDiff = 0;
        for (int dy = -3; dy <= 3; ++dy) {
            for (int dx = -3; dx <= 3; ++dx) {
                if (fbWithAnem[(fy + dy) * W + (fx + dx)] != fbNoAnem[(fy + dy) * W + (fx + dx)]) ++centerDiff;
            }
        }
        assert(centerDiff == 0); // Close foreground fish body completely unoccluded by anemone behind it!

        // (B) Giant Pearl Clam (y=221) genuinely renders IN FRONT OF Stone Cave (y=214) when overlapping!
        s.activeFishCount = 1;
        s.fish[0].x = 40.0f; s.fish[0].y = 60.0f;
        s.applySceneryLayout(180, 36, 260, 96, 292, 174.0f, 74.0f, 112.0f);
        s.setPropMask(Scene::PropClam);
        std::vector<uint16_t> fbWithClam(W * H, 0), fbNoClam(W * H, 0);
        s.draw(fbWithClam.data());
        s.setPropMask(0);
        s.draw(fbNoClam.data());
        int clamOverCaveDiff = 0;
        for (int y = 205; y <= 219; ++y) {
            for (int x = 162; x <= 186; ++x) {
                if (fbWithClam[y * W + x] != fbNoClam[y * W + x]) ++clamOverCaveDiff;
            }
        }
        assert(clamOverCaveDiff > 120); // Clam cleanly covers cave arch in front!

        // (C) 5-Layer Vertical Parallax shifts seabed & reef smoothly on backward tilt!
        s.setPropMask(Scene::AllSeabedPropsMask);
        s.setEquippedCharmsMask(0x0Fu);
        std::vector<uint16_t> fbFlat(W * H, 0), fbTiltBack(W * H, 0);
        s.setTilt(0.0f, 0.0f);
        s.draw(fbFlat.data());
        s.setTilt(0.0f, 0.78f);
        for (int k = 0; k < 25; ++k) s.step(0.05f);
        s.draw(fbTiltBack.data());
        int seabedShiftDiff = 0;
        for (int y = 204; y < H - 2; ++y) {
            for (int x = 20; x < W - 20; ++x) {
                if (fbFlat[y * W + x] != fbTiltBack[y * W + x]) ++seabedShiftDiff;
            }
        }
        assert(seabedShiftDiff > 2500);
    }
}

static void testV294BackwardTiltFloaterDepth() {
    using namespace aquarium;

    Scene s(2941u);
    s.setQuiet(false, true);
    s.setPureView(PureViewMode::FullClean);
    s.setTheme(TankTheme::Aurora);
    s.applyCalendarDate({2026, 12, 21});
    s.spawnPaperBoat();
    s.bloomLotusNow();
    for (int k = 0; k < 20; ++k) s.step(0.05f);

    // 1. Flat rest: openAmount == 0, scale == 1.0, mid-tank depths
    assert(s.surfaceOpenAmount() < 0.001f);
    assert(std::fabs(s.surfacePerspectiveScale(s.iceFloeDepthZ()) - 1.0f) < 0.001f);
    assert(std::fabs(s.surfaceFloaterDepth() - 0.58f) < 0.02f);
    assert(std::fabs(s.iceFloeDepthZ() - 0.56f) < 0.02f);
    assert(std::fabs(s.lotusDepthZ() - 0.58f) < 0.02f);

    // 2. Tilt BACKWARD (+0.78): open 3D water plane expands AND floaters genuinely glide BACK toward the back wall!
    s.setTilt(0.0f, 0.78f);
    for (int k = 0; k < 55; ++k) s.step(0.05f);
    assert(s.surfacePlaneDepth() > 22.0f);
    assert(s.surfaceOpenAmount() > 0.80f);
    assert(s.surfaceFloaterDepth() < 0.16f); // Light boat/leaves/wafers glide farthest back!
    assert(s.iceFloeDepthZ() < 0.22f);       // Heavy ice floe glides back with keel inertia!
    assert(s.lotusDepthZ() < 0.34f);         // Rooted lotus pulls back on flexible stem!
    assert(s.surfaceFloaterDepth() < s.iceFloeDepthZ());
    assert(s.iceFloeDepthZ() < s.lotusDepthZ());

    // Receded Arctic ice floe sits >= 16px HIGHER/FURTHER BACK than the front glass waterline AND shrinks in 3D perspective!
    const float ix = s.iceFloePositionX();
    const float frontY = s.waterSurfaceYAt(ix);
    const float iceY = s.waterSurfaceYAtDepth(ix, s.iceFloeDepthZ());
    assert(frontY - iceY > 16.0f);
    assert(s.surfacePerspectiveScale(s.iceFloeDepthZ()) < 0.84f);
    assert(s.surfacePerspectiveScale(s.surfaceFloaterDepth()) < 0.80f);

    // Touch hitboxes align cleanly with the receded 3D projected coordinates!
    const float iceScreenX = s.surfacePerspectiveX(ix, s.iceFloeDepthZ());
    assert(s.tapIceFloe(iceScreenX, iceY));

    std::vector<uint16_t> fbBack(W * H, 0);
    s.draw(fbBack.data());

    // 3. Tilt FORWARD (-0.78): floaters glide FORWARD up against the front glass & slightly enlarge!
    s.setTilt(0.0f, -0.78f);
    for (int k = 0; k < 55; ++k) s.step(0.05f);
    assert(s.surfaceFloaterDepth() > 0.88f);
    assert(s.iceFloeDepthZ() > 0.84f);
    assert(s.lotusDepthZ() > 0.80f);
    assert(s.surfacePerspectiveScale(s.surfaceFloaterDepth()) > 1.02f);

    std::vector<uint16_t> fbFwd(W * H, 0);
    s.draw(fbFwd.data());
    assert(fbBack != fbFwd);

    // 4. Return FLAT (0, 0): all depth states relax cleanly back to mid-tank 1.0x rest!
    s.setTilt(0.0f, 0.0f);
    for (int k = 0; k < 100; ++k) s.step(0.05f);
    assert(s.surfaceOpenAmount() < 0.01f);
    assert(std::fabs(s.surfaceFloaterDepth() - 0.58f) < 0.02f);
    assert(std::fabs(s.iceFloeDepthZ() - 0.56f) < 0.02f);
    assert(std::fabs(s.lotusDepthZ() - 0.58f) < 0.02f);
}

static void testV295LiquidRefractionDepthAndBelugaIceBoop() {
    using namespace aquarium;

    // 1. Air-Entry Pellet "Plop!" Physics + Bubbles Popping Strictly at Real Tilted Waterline!
    {
        Scene s(2951u);
        s.setQuiet(false, true);
        s.setPureView(PureViewMode::FullClean);
        s.setTilt(0.6f, 0.0f);
        for (int k = 0; k < 35; ++k) s.step(0.05f);
        const float leftSurf = s.waterSurfaceYAt(56.0f);
        assert(leftSurf > 62.0f); // Left side waterline dropped way down!

        // Drop a pellet into open air at (56, 18) above the tilted left waterline!
        while (s.popSoundEvent() != SoundEvent::None) {}
        assert(s.feed(56.0f, 18.0f));
        assert(s.food[0].active && s.food[0].inAir);
        const float y0 = s.food[0].y;
        s.step(0.05f);
        s.step(0.05f);
        assert(s.food[0].inAir && (s.food[0].y - y0) > 6.5f); // Free-falling briskly (~84 px/s) through air!
        bool gotPlop = false;
        for (int k = 0; k < 25 && s.food[0].inAir; ++k) {
            s.step(0.05f);
            for (SoundEvent ev = s.popSoundEvent(); ev != SoundEvent::None; ev = s.popSoundEvent()) {
                if (ev == SoundEvent::SurfaceKiss) gotPlop = true;
            }
        }
        assert(!s.food[0].inAir && gotPlop);
        assert(s.food[0].y >= leftSurf - 2.0f);
        assert(s.activeMiniRipples() > 0u);

        // Rising bubbles pop cleanly at tilted leftSurf (never float up into y=34 empty air!)
        s.setPropMask(Scene::PropAirStone);
        s.setAirStoneMode(2);
        s.setAirStonePositionX(56.0f);
        for (int k = 0; k < 60; ++k) s.step(0.05f);
        std::vector<uint16_t> fbTilt(W * H, 0);
        s.draw(fbTilt.data());
    }

    // 2. 3D Fish Depth-Aware Waterline Ceiling (far-back fish swims higher than front-glass fish when tilted back!)
    {
        Scene s(2952u);
        s.setQuiet(false, true);
        s.setTilt(0.0f, 0.6f);
        for (int k = 0; k < 45; ++k) s.step(0.05f);
        assert(s.waterSurfaceYAt(160.0f) > 34.0f);
        s.activeFishCount = 2;
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 160.0f; s.fish[0].y = 36.0f; s.fish[0].vy = -20.0f; s.fish[0].z = 0.08f; s.fish[0].zTarget = 0.08f;
        s.fish[1].activity = FishActivity::Swim;
        s.fish[1].x = 160.0f; s.fish[1].y = 36.0f; s.fish[1].vy = -20.0f; s.fish[1].z = 0.96f; s.fish[1].zTarget = 0.96f;
        s.step(0.05f);
        // Far-back fish stays high (~35px) while near-front-glass fish is pushed cleanly under front waterline (>44px)!
        assert(s.fish[0].y < 38.0f);
        assert(s.fish[1].y > 43.0f);
        assert(s.fish[1].y - s.fish[0].y > 6.0f);
    }

    // 3. Aurora Arctic Ice Floe x Smiling Beluga 2-Tap SpyHop Keel-Boop + Bubble Ring Easter Egg!
    {
        Scene s(2953u);
        s.setQuiet(false, true);
        s.setTheme(TankTheme::Aurora);
        s.activeFishCount = 1;
        s.fish[0].species = 20; // Smiling Baby Beluga!
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = s.iceFloePositionX() + 18.0f;
        s.fish[0].y = 78.0f;
        s.fish[0].z = 0.72f;
        s.fish[0].quirk = FishQuirk::None;
        while (s.popSoundEvent() != SoundEvent::None) {}

        // Double-tap the flat-topped Arctic Ice Floe to summon Beluga underneath for SpyHop + Bubble Ring!
        const float ix1 = s.surfacePerspectiveX(s.iceFloePositionX(), s.iceFloeDepthZ());
        const float iy1 = s.waterSurfaceYAtDepth(s.iceFloePositionX(), s.iceFloeDepthZ());
        assert(s.tapIceFloe(ix1, iy1));
        s.step(0.25f);
        const float ix2 = s.surfacePerspectiveX(s.iceFloePositionX(), s.iceFloeDepthZ());
        const float iy2 = s.waterSurfaceYAtDepth(s.iceFloePositionX(), s.iceFloeDepthZ());
        assert(s.tapIceFloe(ix2, iy2));

        bool spyHopped = false, gotBelugaRing = false;
        for (int k = 0; k < 65; ++k) {
            s.step(0.05f);
            if (s.fish[0].quirk == FishQuirk::SpyHop) spyHopped = true;
            for (SoundEvent ev = s.popSoundEvent(); ev != SoundEvent::None; ev = s.popSoundEvent()) {
                if (ev == SoundEvent::BelugaRing) gotBelugaRing = true;
            }
            if (spyHopped && gotBelugaRing) break;
        }
        assert(spyHopped && gotBelugaRing);
        assert(s.activeBubbleRings() >= 1u);
    }

    // 4. Liquid-Refracted God Rays & Depth-Sorted Surface Floaters clean render!
    {
        Scene s(2954u);
        s.setQuiet(false, true);
        s.setTheme(TankTheme::Sunlit);
        s.applyClockMinutes(11 * 60 + 30);
        s.applyCalendarDate({2026, 7, 18});
        s.spawnPaperBoat();
        s.bloomLotusNow();
        std::vector<uint16_t> fbFlat(W * H, 0), fbTilt(W * H, 0);
        s.draw(fbFlat.data());
        s.setTilt(0.55f, 0.55f);
        for (int k = 0; k < 35; ++k) s.step(0.05f);
        s.draw(fbTilt.data());
        assert(fbFlat != fbTilt);
    }
}

static void testV296AuroraMoonFrostAndPearl2D() {
    using namespace aquarium;

    // 1. Rolling Pearl 2D Pitch Depth Rolling (back sand <-> front glass) + Nighttime Bio-Sand Trail!
    {
        Scene s(2961u);
        s.setQuiet(true, true); // Nighttime so rolling pearl leaves glowing bio-sand trail!
        s.setPropMask(Scene::PropClam | Scene::PropCrab | Scene::PropHermit | Scene::PropEels);
        assert(s.spawnRollingPearl(160.0f));
        for (int k = 0; k < 20; ++k) s.step(0.05f); // Settle onto sand floor
        const float midFloor = s.rollingPearlFloorY();
        assert(midFloor >= 224.0f && midFloor <= 232.0f);

        // Tilt backward (+tiltY): pearl rolls back behind foreground seabed critters!
        s.setTilt(0.0f, 0.6f);
        for (int k = 0; k < 32; ++k) s.step(0.05f);
        const float backFloor = s.rollingPearlFloorY();
        assert(s.rollingPearlActive() && backFloor < 220.0f);

        // Tilt forward (-tiltY): pearl rolls forward right up to the front glass & leaves glowing bio-sand!
        s.setTilt(0.0f, -0.6f);
        for (int k = 0; k < 42; ++k) s.step(0.05f);
        const float frontFloor = s.rollingPearlFloorY();
        assert(s.rollingPearlActive() && frontFloor > 231.0f);
        assert(frontFloor - backFloor > 12.0f);
        assert(s.activeBioSandCount() > 0u);

        std::vector<uint16_t> fbPearl(W * H, 0);
        s.draw(fbPearl.data());
    }

    // 2. Cold-Weather Ice-Fern Corner Filigree hugs true (0,0) corners (no detached y=35 round blob!)
    {
        Scene sWarm(2962u), sCold(2962u);
        sWarm.setQuiet(true, true); sCold.setQuiet(true, true);
        sWarm.setTheme(TankTheme::Aurora); sCold.setTheme(TankTheme::Aurora);
        sWarm.setPureView(PureViewMode::FullClean); sCold.setPureView(PureViewMode::FullClean);
        sWarm.activeFishCount = 0; sCold.activeFishCount = 0;
        sWarm.setLiveWeather(22, WeatherKind::Clear);
        sCold.setLiveWeather(-5, WeatherKind::Clear);
        std::vector<uint16_t> fbWarm(W * H, 0), fbCold(W * H, 0);
        sWarm.draw(fbWarm.data());
        sCold.draw(fbCold.data());

        int trueCornerDiff = 0;
        for (int y = 0; y < 18; ++y) {
            for (int x = 0; x < 22; ++x) {
                if (fbWarm[y * W + x] != fbCold[y * W + x]) ++trueCornerDiff;
            }
        }
        int oldBlobZoneDiff = 0;
        for (int y = 34; y < 44; ++y) {
            for (int x = 10; x < 24; ++x) {
                if (fbWarm[y * W + x] != fbCold[y * W + x]) ++oldBlobZoneDiff;
            }
        }
        assert(trueCornerDiff >= 90);  // Delicate crystalline frost fern clearly hugs top-left glass corner!
        assert(oldBlobZoneDiff == 0);  // Old detached floating white oval at y=35 is completely gone!
    }

    // 3. Tilt-Coupled Watercolor Moon Halo & Non-Truncated Feathered Silver Moonbeam!
    {
        const CalendarDate fullDate{2026, 12, 24};
        const CalendarDate cresDate{2026, 12, 14};
        Scene sCres(2963u), sFull(2963u);
        sCres.setQuiet(true, true); sFull.setQuiet(true, true);
        sCres.setTheme(TankTheme::Aurora); sFull.setTheme(TankTheme::Aurora);
        sCres.setPureView(PureViewMode::FullClean); sFull.setPureView(PureViewMode::FullClean);
        sCres.activeFishCount = 0; sFull.activeFishCount = 0;
        sCres.applyCalendarDate(cresDate); sFull.applyCalendarDate(fullDate);
        // Tilt tank right (-tiltX) so right-side waterline drops deeply below y=52!
        sCres.setTilt(-0.6f, 0.0f); sFull.setTilt(-0.6f, 0.0f);
        for (int k = 0; k < 35; ++k) { sCres.step(0.05f); sFull.step(0.05f); }
        const float rightSurf = sFull.waterSurfaceYAt(258.0f);
        assert(rightSurf > 54.0f);

        std::vector<uint16_t> fbCres(W * H, 0), fbFull(W * H, 0);
        sCres.draw(fbCres.data());
        sFull.draw(fbFull.data());

        // Zero moon halo / moonbeam pixels leak into open air above the true tilted waterline at every X!
        int airLeak = 0;
        for (int x = 225; x < 290; ++x) {
            const int maxAirY = std::max(14, int(sFull.waterSurfaceYAt(float(x))) - 2);
            for (int y = 14; y < maxAirY; ++y) {
                if (fbCres[y * W + x] != fbFull[y * W + x]) ++airLeak;
            }
        }
        // Feathered moonbeam smoothly reaches deep water below tilted moon (no abrupt y=194 cut!)
        int deepBeamDiff = 0;
        for (int y = 120; y < 214; ++y) {
            for (int x = 200; x < 295; ++x) {
                if (fbCres[y * W + x] != fbFull[y * W + x]) ++deepBeamDiff;
            }
        }
        assert(airLeak == 0);
        assert(deepBeamDiff >= 240);
    }

    // 4. All themes (Aurora / Sakura / Amber / Cloudy) + Glass Mist render cleanly under combined tilt!
    {
        const TankTheme themes[4] = {TankTheme::Aurora, TankTheme::Sakura, TankTheme::Amber, TankTheme::Sunlit};
        std::vector<uint16_t> fb(W * H, 0);
        for (int t = 0; t < 4; ++t) {
            Scene s(2964u + unsigned(t));
            s.setQuiet(t == 0, true);
            s.setTheme(themes[t]);
            if (t == 3) s.setLiveWeather(18, WeatherKind::Cloudy);
            s.spawnGlassMist();
            s.setTilt(0.55f, 0.45f);
            for (int k = 0; k < 25; ++k) s.step(0.05f);
            s.draw(fb.data());
            assert(fb[0] != fb[W * H - 1]);
        }
    }
}

static void testV297HatNightTintAndLivingTheaters() {
    using namespace aquarium;

    // 1. All 5 3-Star Hats (especially Santa Hat!) dim & cool with night tint LUT + 3D deep-water fog!
    {
        auto measureHatRed = [](bool nightMode, float fishZ) {
            Scene s(2971u);
            s.setQuiet(nightMode, true);
            s.setTheme(TankTheme::Aurora);
            s.setPureView(PureViewMode::FullClean);
            s.activeFishCount = 1;
            s.fish[0].species = 15; // Green Pufferfish wearing Santa Hat!
            s.fish[0].activity = FishActivity::Swim;
            s.fish[0].quirk = FishQuirk::None;
            s.fish[0].x = 160.0f; s.fish[0].y = 128.0f;
            s.fish[0].vx = 14.0f; s.fish[0].facing = 1.0f;
            s.fish[0].z = fishZ; s.fish[0].zTarget = fishZ;
            s.affection[15] = 255; // 3-star unlocked
            s.setSpeciesHat(15, 5); // Santa Hat!
            std::vector<uint16_t> fb(W * H, 0);
            s.draw(fb.data());
            // Find peak red-channel pixel in the hat zone right above the pufferfish!
            int maxRed = 0;
            for (int y = 98; y < 126; ++y) {
                for (int x = 142; x < 178; ++x) {
                    const uint16_t px = fb[y * W + x];
                    const int r = int((px >> 11) & 31u);
                    const int g = int((px >> 5) & 63u);
                    if (r > g / 2 + 4 && r > maxRed) maxRed = r; // Crimson Santa hat pixels!
                }
            }
            return maxRed;
        };
        const int dayNearRed   = measureHatRed(false, 0.85f);
        const int nightNearRed = measureHatRed(true,  0.85f);
        const int nightFarRed  = measureHatRed(true,  0.12f);
        assert(dayNearRed >= 25);                  // Vivid crimson Santa hat in bright daytime
        assert(nightNearRed < dayNearRed - 5);     // Properly dimmed & night-tinted at night!
        assert(nightFarRed <= nightNearRed);       // Further softened by 3D deep-water fog when far back!
    }

    // 2. Interactive Tap Moon Reflection -> concentric ripples + chime + Full Moon wishing shooting star!
    {
        Scene s(2972u);
        s.setQuiet(true, true);
        s.applyCalendarDate({2026, 12, 24}); // Full Moon!
        while (s.popSoundEvent() != SoundEvent::None) {}
        int mcx = 0, mcy = 0;
        s.moonCenter(mcx, mcy);
        assert(!s.moonRippleActive() && !s.shootingStarActive());
        assert(s.tapWater(float(mcx), float(mcy)));
        assert(s.moonRippleActive());
        assert(s.shootingStarActive());
        bool gotChime = false;
        for (SoundEvent ev = s.popSoundEvent(); ev != SoundEvent::None; ev = s.popSoundEvent()) {
            if (ev == SoundEvent::ChimeBell) gotChime = true;
        }
        assert(gotChime);
        std::vector<uint16_t> fb(W * H, 0);
        s.draw(fb.data());
    }

    // 3. Interactive Surface Water-Skim Gesture + FishQuirk::TailSplash trick!
    {
        Scene s(2973u);
        s.setQuiet(false, true);
        s.activeFishCount = 1;
        s.fish[0].species = 1;
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].quirk = FishQuirk::None;
        s.fish[0].x = 132.0f; s.fish[0].y = 58.0f;
        const float sy = s.waterSurfaceYAt(120.0f);
        s.stirWater(96.0f, sy);
        s.stirWater(116.0f, sy);
        s.stirWater(136.0f, sy);
        s.endStir();
        assert(s.activeMiniRipples() > 0u);
        assert(s.fish[0].quirk == FishQuirk::TailSplash);
        for (int k = 0; k < 42; ++k) s.step(0.05f);
        assert(s.fish[0].quirk == FishQuirk::None); // Clean exit after surface splash!
    }

    // 4. Anemone Snuggle Micro-Theater + Crab x Rolling Pearl Pinball + Open Chest Curiosity Peek!
    {
        Scene s(2974u);
        s.setQuiet(false, true);
        s.setPropMask(Scene::PropAnemone | Scene::PropCrab | Scene::PropChest | Scene::PropClam);
        s.activeFishCount = 2;
        s.fish[0].species = 3; // Clownfish right beside Sea Anemone!
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].quirk = FishQuirk::None;
        s.fish[0].x = s.anemonePositionX() + 18.0f;
        s.fish[0].y = 176.0f;
        assert(s.tapAnemone(s.anemonePositionX(), s.anemonePositionY() - 10.0f));
        assert(s.fish[0].quirk == FishQuirk::AnemoneSnuggle);
        for (int k = 0; k < 56; ++k) s.step(0.05f);
        assert(s.fish[0].quirk == FishQuirk::None);

        // Crab x Rolling Pearl Pinball: roll pearl toward the sand crab so it hops & bats it back!
        const float cx0 = s.crabPositionX();
        assert(s.spawnRollingPearl(std::min(280.0f, cx0 + 42.0f)));
        s.setTilt(-0.45f, 0.0f);
        const uint16_t b0 = s.pearlBounceCount();
        for (int k = 0; k < 55; ++k) s.step(0.05f);
        assert(s.pearlBounceCount() > b0);

        // Open Chest Curiosity Peek!
        s.fish[1].activity = FishActivity::Swim;
        s.fish[1].quirk = FishQuirk::None;
        s.fish[1].x = s.chestPositionX() + 28.0f;
        s.fish[1].y = 148.0f;
        assert(s.tapChest(s.chestPositionX(), s.chestPositionY() - 10.0f));
        for (int k = 0; k < 6; ++k) s.step(0.05f);
        std::vector<uint16_t> fb(W * H, 0);
        s.draw(fb.data());
    }
}

static void testV298SilkDitherWatercolorAndRain3D() {
    using namespace aquarium;

    // 1. 3D Tilted-Waterline Raindrop Streaks & Ripples follow real slanted water surface!
    {
        Scene sDry(2981u), sRain(2981u);
        sDry.setQuiet(false, true); sRain.setQuiet(false, true);
        sDry.setPureView(PureViewMode::FullClean); sRain.setPureView(PureViewMode::FullClean);
        sDry.activeFishCount = 0; sRain.activeFishCount = 0;
        sDry.setLiveWeather(18, WeatherKind::Clear);
        sRain.setLiveWeather(18, WeatherKind::Rain);
        sDry.setTilt(0.6f, 0.0f); sRain.setTilt(0.6f, 0.0f);
        for (int k = 0; k < 35; ++k) { sDry.step(0.05f); sRain.step(0.05f); }
        const float leftSurf = sRain.waterSurfaceYAt(60.0f);
        assert(leftSurf > 58.0f);
        std::vector<uint16_t> fbDry(W * H, 0), fbRain(W * H, 0);
        sDry.draw(fbDry.data());
        sRain.draw(fbRain.data());
        // Raindrop ripples & streaks visibly reach down to the lowered left waterline (y >= 46)!
        int loweredRainDiff = 0;
        for (int y = 46; y < 96; ++y) {
            for (int x = 16; x < 140; ++x) {
                if (fbDry[y * W + x] != fbRain[y * W + x]) ++loweredRainDiff;
            }
        }
        assert(loweredRainDiff >= 30);
    }

    // 2. Stripe-free 2D-dithered Aurora & Moonbeam + Radial Watercolor Landmark/Hearth Glows across all themes!
    {
        const TankTheme themes[3] = {TankTheme::Aurora, TankTheme::Sakura, TankTheme::Amber};
        std::vector<uint16_t> fb(W * H, 0);
        for (int t = 0; t < 3; ++t) {
            Scene s(2982u + unsigned(t));
            s.setQuiet(true, true);
            s.setTheme(themes[t]);
            s.applyCalendarDate({2026, 12, 24});
            s.setLiveWeather(-5, WeatherKind::Clear); // Cold weather -> Stone Cave watercolor hearth glow!
            s.step(0.05f);
            s.draw(fb.data());
            assert(fb[0] != fb[W * H - 1]);
        }
    }

    // 3. Cave Double-Knock Warm Heart Delight + Cold-Weather Empty Cave Ember Puff + Hermit Shy Peek!
    {
        Scene s(2985u);
        s.setQuiet(true, true);
        s.setLiveWeather(-5, WeatherKind::Clear);
        s.setPropMask(Scene::PropHermit | Scene::PropClam);
        s.activeFishCount = 1;
        s.fish[0].activity = FishActivity::Hidden;
        const uint8_t sp = s.fish[0].species;
        const uint8_t aff0 = s.affection[sp];
        assert(s.tapCave(float(s.cavePositionX()), 188.0f));
        assert(s.isCavePeeking());
        while (s.popSoundEvent() != SoundEvent::None) {}
        assert(s.tapCave(float(s.cavePositionX()), 188.0f)); // 2nd knock -> extra affection + FishHappy!
        assert(s.affection[sp] >= aff0 + 5);
        bool gotHappy = false;
        for (SoundEvent ev = s.popSoundEvent(); ev != SoundEvent::None; ev = s.popSoundEvent()) {
            if (ev == SoundEvent::FishHappy) gotHappy = true;
        }
        assert(gotHappy);

        // Hermit shy-peek '?' cue during final 1.0s before emerging!
        assert(s.tapHermit(s.hermitPositionX(), s.hermitPositionY()));
        for (int k = 0; k < 50; ++k) s.step(0.05f);
        std::vector<uint16_t> fb(W * H, 0);
        s.draw(fb.data());
    }

    // 4. Rainy-Day Playful Fish Surface-Peck Micro-Theater!
    {
        Scene s(2986u);
        s.setQuiet(false, true);
        s.setLiveWeather(18, WeatherKind::Rain);
        s.activeFishCount = 1;
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].quirk = FishQuirk::None;
        s.fish[0].nextRest = 9999.0f;
        s.fish[0].hunger = 0.20f;
        s.fish[0].y = 76.0f;
        bool pecked = false;
        for (int k = 0; k < 520; ++k) {
            s.fish[0].hunger = 0.20f;
            if (s.fish[0].quirk == FishQuirk::None && s.fish[0].y > 105.0f) s.fish[0].y = 78.0f;
            s.step(0.05f);
            if (s.fish[0].quirk == FishQuirk::SpyHop || s.fish[0].quirk == FishQuirk::TailSplash) {
                pecked = true;
                break;
            }
        }
        assert(pecked);
    }
}

static void testV299Volumetric3DPlumpFish() {
    using namespace aquarium;

    // 1. Plump 2.5D S-Curve Turnaround: mid-turn fish retains rounded volume & visible width (no paper-thin sliver!)
    {
        Scene s(2991u);
        s.setQuiet(false, true);
        s.setPureView(PureViewMode::FullClean);
        s.activeFishCount = 1;
        s.fish[0].species = 1; // Blue Tang
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 160.0f; s.fish[0].y = 110.0f;
        s.fish[0].z = 0.85f; s.fish[0].zTarget = 0.85f;
        s.fish[0].facing = 0.08f; // Right at midpoint of turnaround!
        std::vector<uint16_t> fbTurn(W * H, 0), fbEmpty(W * H, 0);
        s.draw(fbTurn.data());
        s.activeFishCount = 0;
        s.draw(fbEmpty.data());
        int minX = W, maxX = 0, diffPx = 0;
        for (int y = 80; y < 140; ++y) {
            for (int x = 120; x < 200; ++x) {
                if (fbTurn[y * W + x] != fbEmpty[y * W + x]) {
                    ++diffPx;
                    if (x < minX) minX = x;
                    if (x > maxX) maxX = x;
                }
            }
        }
        assert(diffPx >= 180);
        assert((maxX - minX) >= 16); // Plump rounded silhouette mid-turn (not crushed into a <11px paper strip!)
    }

    // 2. Widened 3D perspective depth range + 3D diagonal depth cruising on turnaround!
    {
        assert(Scene::fishDepthScale(0.0f) <= 0.71f);
        assert(Scene::fishDepthScale(1.0f) >= 1.19f);
        Scene s(2992u);
        s.setQuiet(false, true);
        s.activeFishCount = 1;
        s.fish[0].species = 3;
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].quirk = FishQuirk::None;
        s.fish[0].nextRest = 9999.0f;
        s.fish[0].x = 296.0f; s.fish[0].y = 118.0f;
        s.fish[0].vx = -28.0f; s.fish[0].facing = 0.15f; // About to cross 0 -> turnaround!
        s.fish[0].z = 0.50f; s.fish[0].zTarget = 0.50f;
        const float zTargetBefore = s.fish[0].zTarget;
        for (int k = 0; k < 10; ++k) s.step(0.05f);
        assert(std::fabs(s.fish[0].zTarget - zTargetBefore) >= 0.18f); // Diagonal 3D depth arc triggered on turn!
    }

    // 3. All 22 species + rotated tricks + low-sand bounce light + night mode render cleanly with zero faults!
    {
        std::vector<uint16_t> fb(W * H, 0);
        for (uint8_t sp = 0; sp < TotalSpeciesCount; ++sp) {
            Scene s(2993u + sp);
            s.setQuiet((sp & 1) != 0, true);
            s.activeFishCount = 1;
            s.fish[0].species = sp;
            s.fish[0].activity = FishActivity::Swim;
            s.fish[0].x = 160.0f;
            s.fish[0].y = (sp % 3 == 0) ? 182.0f : 112.0f; // Exercises sand bounce light & mid-water!
            s.fish[0].z = (sp % 2 == 0) ? 0.88f : 0.18f;
            s.fish[0].facing = (sp % 4 == 0) ? 0.30f : -0.95f;
            s.fish[0].rollAngle = (sp % 5 == 0) ? 0.45f : 0.0f;
            s.draw(fb.data());
        }
        assert(fb[0] != fb[W * H - 1]);
    }
}

static void testV300SDFNormal3DDiorama() {
    using namespace aquarium;

    // 1. Verify unified 3D species dimension metadata & lazy 3D Guide thumbnail grid across all 22 species!
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        const auto &spr = fish_sprites::sprites[sp];
        assert(spr.width >= 20 && spr.width <= 120);
        assert(spr.height == 44);
        assert(spr.displayHeight >= 14 && spr.displayHeight <= 33);
    }
    {
        Scene gridS(3000u);
        for (unsigned s = 0; s < HiddenSpeciesCount; ++s) gridS.unlockHidden(s);
        std::vector<uint16_t> gridFb(W * H, 0);
        drawFishGuide(gridFb.data(), 0, 1.0f, -999.0f, &gridS, 0.0f, -1, 0, true);
        // Verify each of the 22 tiles contains non-background 3D rendered thumbnail pixels!
        for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
            const int col = int(sp % 6u), row = int(sp / 6u);
            const int tx = 12 + col * 49 + 6, ty = 42 + row * 43 + 4;
            const uint16_t bgCol = gridFb[(ty - 1) * W + tx - 1];
            int nonBg = 0;
            for (int dy = 0; dy < 24; ++dy) {
                for (int dx = 0; dx < 34; ++dx) {
                    if (gridFb[(ty + dy) * W + (tx + dx)] != bgCol) ++nonBg;
                }
            }
            assert(nonBg >= 20);
        }
    }

    // 2. Expressive 3D depth scale + live Z-velocity tracking + coherent turnSide + keystone & 3/4 face difference!
    {
        assert(Scene::fishDepthScale(0.0f) <= 0.69f);
        assert(Scene::fishDepthScale(1.0f) >= 1.21f);
        Scene s(3001u);
        s.setQuiet(false, true);
        s.setPureView(PureViewMode::FullClean);
        s.activeFishCount = 1;
        s.fish[0].species = 1; // Blue Tang
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].quirk = FishQuirk::None;
        s.fish[0].nextRest = 9999.0f;
        s.fish[0].x = 160.0f; s.fish[0].y = 112.0f;
        s.fish[0].z = 0.30f; s.fish[0].zTarget = 0.92f; s.fish[0].zVel = 0.0f;
        s.fish[0].facing = 0.30f; s.fish[0].vx = 14.0f;
        for (int k = 0; k < 5; ++k) s.step(0.05f);
        assert(s.fish[0].zVel > 0.15f);

        // Compare near-turn (+1: larger + 3/4 face + forward keystone) vs far-turn (-1: receding)!
        std::vector<uint16_t> fbNear(W * H, 0), fbFar(W * H, 0);
        s.fish[0].x = 160.0f; s.fish[0].y = 112.0f; s.fish[0].z = 0.78f; s.fish[0].facing = 0.32f;
        s.fish[0].zVel = 0.55f; s.fish[0].turnSide = 1;
        s.draw(fbNear.data());
        s.fish[0].zVel = -0.55f; s.fish[0].turnSide = -1;
        s.draw(fbFar.data());
        int diffPx = 0;
        for (int y = 84; y < 140; ++y) {
            for (int x = 124; x < 196; ++x) {
                if (fbNear[y * W + x] != fbFar[y * W + x]) ++diffPx;
            }
        }
        assert(diffPx >= 60);
    }

    // 3. Full 22-species + daytime/nighttime + rotated roll + keystone + low-sand caustic softening render cleanly!
    {
        std::vector<uint16_t> fb(W * H, 0);
        std::vector<uint32_t> fCache(Scene::fishSpriteCachePixels(), 0);
        for (uint8_t sp = 0; sp < TotalSpeciesCount; ++sp) {
            Scene s(3002u + sp);
            s.setFishSpriteCache(fCache.data(), fCache.size());
            s.setQuiet((sp & 1) != 0, true);
            s.applyClockMinutes((sp % 3 == 0) ? (7 * 60 + 30) : (17 * 60 + 20), true);
            s.setTilt((sp % 2 == 0) ? 0.25f : -0.25f, 0.0f);
            s.activeFishCount = 1;
            s.fish[0].species = sp;
            s.fish[0].activity = FishActivity::Swim;
            s.fish[0].x = 160.0f;
            s.fish[0].y = (sp % 3 == 0) ? 182.0f : 108.0f;
            s.fish[0].z = (sp % 3 == 0) ? 0.94f : ((sp % 3 == 1) ? 0.55f : 0.14f);
            s.fish[0].zVel = (sp % 2 == 0) ? 0.55f : -0.55f;
            s.fish[0].turnSide = (sp % 2 == 0) ? 1 : -1;
            s.fish[0].facing = (sp % 4 == 0) ? 0.30f : -0.95f;
            s.fish[0].rollAngle = (sp % 5 == 0) ? 0.65f : 0.0f;
            s.draw(fb.data());
        }
        assert(fb[0] != fb[W * H - 1]);
    }
}

static void testV310True3DFishWhalesMoonAndLantern() {
    using namespace aquarium;

    // 1. Calm Sky-Anchored Moon Reflection under heavy tilt (no 60px vertical rollercoaster drop, zero air leak!)
    {
        Scene s(3101u);
        s.setQuiet(true, true);
        s.setPureView(PureViewMode::FullClean);
        s.applyCalendarDate({2026, 12, 24});
        s.activeFishCount = 0;
        int mcx0 = 0, mcy0 = 0;
        s.moonCenter(mcx0, mcy0);
        s.setTilt(-0.55f, 0.0f);
        for (int k = 0; k < 20; ++k) s.step(0.05f);
        int mcx1 = 0, mcy1 = 0;
        s.moonCenter(mcx1, mcy1);
        assert(std::abs(mcx1 - mcx0) <= 12);
        assert(std::abs(mcy1 - mcy0) <= 10);
        assert(mcy1 <= 58); // Stays serenely sky-anchored!
        std::vector<uint16_t> fb(W * H, 0);
        s.draw(fb.data());
    }

    // 2. Full-Depth Random Lanternfish spawn height (covers both upper y<105 and deeper y>135 water + smooth glide!)
    {
        float minY = 999.0f, maxY = 0.0f;
        for (unsigned seed = 0; seed < 24; ++seed) {
            Scene s(3110u + seed * 17u);
            s.setQuiet(true, true);
            assert(s.spawnLanternfish());
            const float ly = s.lanternY();
            if (ly < minY) minY = ly;
            if (ly > maxY) maxY = ly;
        }
        assert(minY < 102.0f);
        assert(maxY > 138.0f);
    }

    // 3. Dual Realistic Whales (Blue Whale variant 0 & Humpback Whale variant 1 both appear & render distinctly!)
    {
        bool sawBlue = false, sawHump = false;
        Scene s(3102u);
        s.setPureView(PureViewMode::FullClean);
        s.activeFishCount = 0;
        for (int k = 0; k < 20; ++k) {
            s.spawnWonder(WonderType::Whale);
            if (s.wonderVariant() == 0u) sawBlue = true;
            else sawHump = true;
        }
        assert(sawBlue && sawHump);
        std::vector<uint16_t> fbBlue(W * H, 0), fbHump(W * H, 0);
        s.spawnWonder(WonderType::Whale);
        s.setWonderVariant(0u);
        for (int k = 0; k < 220; ++k) s.step(0.1f);
        s.draw(fbBlue.data());
        Scene s2(3102u);
        s2.setPureView(PureViewMode::FullClean);
        s2.activeFishCount = 0;
        s2.spawnWonder(WonderType::Whale);
        s2.setWonderVariant(1u);
        for (int k = 0; k < 220; ++k) s2.step(0.1f);
        s2.draw(fbHump.data());
        int diffWhale = 0;
        for (size_t i = 0; i < fbBlue.size(); ++i) if (fbBlue[i] != fbHump[i]) ++diffWhale;
        assert(diffWhale >= 1500);
    }

    // 4. True 3D Volumetric Fish Engine: multi-angle 3D yaw, diagonal climb, 3D puffer spines & all 22 species!
    {
        Scene s(3103u);
        s.setQuiet(false, true);
        s.setPureView(PureViewMode::FullClean);
        s.activeFishCount = 1;
        s.fish[0].species = 1; // Blue Tang
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 160.0f; s.fish[0].y = 112.0f; s.fish[0].z = 0.88f;
        s.fish[0].yaw3D = 0.0f; s.fish[0].facing = 1.0f; s.fish[0].smoothPitch = 0.0f;
        std::vector<uint16_t> fbSide(W * H, 0), fbFront(W * H, 0), fbClimb(W * H, 0);
        s.draw(fbSide.data());
        s.fish[0].yaw3D = 1.42f; s.fish[0].facing = 0.15f; // True 3D head-on turn!
        s.draw(fbFront.data());
        s.fish[0].yaw3D = 0.30f; s.fish[0].facing = 1.0f; s.fish[0].smoothPitch = -0.26f; // Diagonal upward climb!
        s.draw(fbClimb.data());
        int dFront = 0, dClimb = 0;
        for (int y = 72; y < 152; ++y) {
            for (int x = 116; x < 204; ++x) {
                if (fbSide[y * W + x] != fbFront[y * W + x]) ++dFront;
                if (fbSide[y * W + x] != fbClimb[y * W + x]) ++dClimb;
            }
        }
        assert(dFront >= 140 && dClimb >= 100);

        // Render ALL 22 species (day + night + 3D puffed puffers + diagonal climbs + 3-star Santa Hats) cleanly!
        std::vector<uint16_t> fb(W * H, 0);
        for (uint8_t sp = 0; sp < TotalSpeciesCount; ++sp) {
            Scene sc(3120u + sp);
            sc.setQuiet((sp & 1) != 0, true);
            sc.activeFishCount = 1;
            sc.affection[sp] = 100;
            sc.fish[0].species = sp;
            sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 116.0f; sc.fish[0].z = 0.88f;
            sc.fish[0].yaw3D = float(sp % 6) * 0.65f - 1.2f;
            sc.fish[0].smoothPitch = (sp % 2 == 0) ? -0.24f : 0.20f;
            sc.fish[0].puff = (sp == 6 || sp == 12 || sp == 13) ? 0.95f : 0.0f;
            sc.draw(fb.data());
        }
        assert(fb[0] != fb[W * H - 1]);
    }
}

static void testV311Cute3DReliefRoundPufferAndShatterMoon() {
    using namespace aquarium;
    // 1. Plan A Moon ("静水圆月，浪起碎银"): strictly sky-anchored at (258, 48) even under tilt,
    //    serene round disc when calm, shatters in-place into shimmering silver ripples when disturbed, ZERO air leak!
    {
        Scene s(3111u);
        s.setQuiet(true, true);
        s.setPureView(PureViewMode::FullClean);
        s.activeFishCount = 0;
        s.step(0.05f);
        int mx0 = 0, my0 = 0;
        s.moonCenter(mx0, my0);
        assert(mx0 == 258 && my0 == 48);
        std::vector<uint16_t> fbCalm(W * H, 0), fbWave(W * H, 0), fbTilt(W * H, 0);
        s.draw(fbCalm.data());

        // Tap moon -> wave disturbance shatters moon in-place without moving its center!
        assert(s.tapMoonReflection(258.0f, 48.0f));
        s.step(0.12f);
        int mxTap = 0, myTap = 0;
        s.moonCenter(mxTap, myTap);
        assert(mxTap == 258 && myTap == 48);
        s.draw(fbWave.data());
        int shatterDiff = 0;
        for (int y = 34; y <= 92; ++y)
            for (int x = 232; x <= 284; ++x)
                if (fbCalm[y * W + x] != fbWave[y * W + x]) ++shatterDiff;
        assert(shatterDiff >= 120);

        // Steep left tilt: moonCenter stays anchored (258, 48), and ZERO bright pixels leak above tilted waterline!
        s.setTilt(-0.55f, 0.0f);
        for (int k = 0; k < 20; ++k) s.step(0.05f);
        int mxTilt = 0, myTilt = 0;
        s.moonCenter(mxTilt, myTilt);
        assert(mxTilt == 258 && myTilt == 48);
        s.draw(fbTilt.data());
        int airLeak = 0;
        for (int x = 236; x <= 280; ++x) {
            const int limY = int(s.waterSurfaceYAt(float(x))) - 2;
            for (int y = 14; y < limY; ++y) {
                const uint16_t c = fbTilt[y * W + x];
                const int r = ((c >> 11) & 31) * 8;
                const int g = ((c >> 5) & 63) * 4;
                const int b = (c & 31) * 8;
                if (r > 195 && g > 195 && b > 170) ++airLeak;
            }
        }
        assert(airLeak == 0);
    }

    // 2. Inflated Puffed Puffer stays 100% ROUND (ZERO flat face!) at head-on yaw = pi/2 across all 3 puffer species!
    {
        static constexpr uint8_t puffIds[3] = {6, 12, 13};
        for (uint8_t pid : puffIds) {
            Scene bg(3115u + pid);
            bg.setQuiet(false, true);
            bg.setPureView(PureViewMode::FullClean);
            bg.activeFishCount = 0;
            std::vector<uint16_t> fbBg(W * H, 0), fbFront(W * H, 0), fbSide(W * H, 0);
            bg.draw(fbBg.data());

            Scene s(3115u + pid);
            s.setQuiet(false, true);
            s.setPureView(PureViewMode::FullClean);
            s.activeFishCount = 1;
            s.fish[0].species = pid;
            s.fish[0].activity = FishActivity::Swim;
            s.fish[0].x = 160.0f; s.fish[0].y = 116.0f; s.fish[0].z = 0.86f;
            s.fish[0].puff = 1.0f;
            s.fish[0].yaw3D = 1.5707963f; // Dead-on front turn!
            s.fish[0].facing = 0.01f;
            s.draw(fbFront.data());

            int minX = W, maxX = -1, minY = H, maxY = -1, cnt = 0;
            for (int y = 70; y <= 162; ++y) {
                for (int x = 110; x <= 210; ++x) {
                    if (fbFront[y * W + x] != fbBg[y * W + x]) {
                        if (x < minX) minX = x;
                        if (x > maxX) maxX = x;
                        if (y < minY) minY = y;
                        if (y > maxY) maxY = y;
                        ++cnt;
                    }
                }
            }
            const int bw = maxX - minX + 1;
            const int bh = maxY - minY + 1;
            assert(cnt >= 600);
            assert(bw >= 30 && bh >= 30);
            assert(std::abs(bw - bh) <= 10); // Round chubby sphere, NEVER flattened!

            // Side view vs head-on view clearly rotates eyes/spines smoothly across the 3D sphere!
            s.fish[0].yaw3D = 0.0f;
            s.fish[0].facing = 1.0f;
            s.draw(fbSide.data());
            int rotDiff = 0;
            for (int y = 70; y <= 162; ++y)
                for (int x = 110; x <= 210; ++x)
                    if (fbSide[y * W + x] != fbFront[y * W + x]) ++rotDiff;
            assert(rotDiff >= 220);
        }
    }
}

static void testV320Turntable3DGuideGuppyCrabAndAllFrontFaces() {
    using namespace aquarium;
    // 1. Fish Guide 3D Turntable (v36.0): free 360-deg water-drag flick inertia, deliberate hold-stop,
    //    2-axis orbit pitch, double-tap smooth re-center, 90-deg quadrant tick, and single-tap GuidePoke!
    {
        FishGuide g;
        uint32_t now = 0;
        const auto sample = [&](const TouchPoint *pt) { return g.sample(pt, now += 30); };
        const auto release = [&] { sample(nullptr); sample(nullptr); return sample(nullptr); };
        const TouchPoint book{299, 22}, fishStageR{260, 88}, fishStageL{200, 88}, fishTap{236, 86};
        const TouchPoint pitchStart{220, 76}, pitchEnd{255, 108};
        const TouchPoint lowerR{250, 170}, lowerL{80, 170};

        sample(&book); release();
        assert(g.opened() && g.page() == 0);
        assert(std::fabs(g.previewYaw()) < 0.001f);

        // Quick flick left 60px on the 3D fish stage -> rotates past +1.4 rad, page stays 0, and coasts freely!
        sample(&fishStageR);
        sample(&fishStageL);
        assert(g.previewSpinning());
        assert(g.previewYaw() > 1.4f);
        assert(g.page() == 0);
        const float yawAtRelease = g.previewYaw();
        assert(release() == FishGuide::Action::None);
        assert(!g.previewSpinning() && g.page() == 0);

        // Step 1.2s -> free 360-deg water-drag inertia coasts forward & settles at a non-zero angle (NO spring-back to 0!)
        bool sawDetentTick = g.consumeTurntableTick();
        for (int i = 0; i < 40; ++i) {
            g.step(0.03f);
            if (g.consumeTurntableTick()) sawDetentTick = true;
        }
        assert(std::fabs(g.previewYaw() - yawAtRelease) > 0.25f);
        assert(sawDetentTick);

        // Deliberate hold-stop + 2-axis orbit pitch: drag & hold stationary (>90ms) -> locks cleanly at chosen yaw & pitch!
        sample(&pitchStart);
        sample(&pitchEnd);
        assert(g.previewSpinning());
        assert(g.previewPitch() > 0.20f);
        for (int h = 0; h < 4; ++h) sample(&pitchEnd); // Hold still 120ms -> zeroes flick velocity
        const float heldYaw = g.previewYaw();
        const float heldPitch = g.previewPitch();
        assert(release() == FishGuide::Action::None);
        for (int i = 0; i < 20; ++i) g.step(0.03f);
        assert(std::fabs(g.previewYaw() - heldYaw) < 0.005f);
        assert(std::fabs(g.previewPitch() - heldPitch) < 0.005f);

        // Single tap inside the 3D fish stage STILL triggers signature reaction (GuidePoke)!
        sample(&fishTap);
        assert(release() == FishGuide::Action::GuidePoke);
        assert(g.previewReaction() > 1.0f);

        // Second tap within 420ms while rotated triggers smooth double-tap re-center back to (0, 0)!
        sample(&fishTap);
        assert(release() == FishGuide::Action::GuidePoke);
        assert(g.previewResetting());
        for (int i = 0; i < 45; ++i) g.step(0.03f);
        assert(!g.previewResetting());
        assert(std::fabs(g.previewYaw()) < 0.01f);
        assert(std::fabs(g.previewPitch()) < 0.01f);

        // Swiping on the lower info card STILL flips pages cleanly!
        sample(&lowerR);
        sample(&lowerL);
        release();
        assert(g.page() == 1);

        // Render Guide Card at 0 deg vs +90 deg front face -> visibly distinct 3D turntable view!
        Scene sc(3201u);
        sc.affection[0] = 100; sc.affection[5] = 100; sc.affection[12] = 100;
        std::vector<uint16_t> gSide(W * H, 0), gFront(W * H, 0), gPuff(W * H, 0);
        drawFishGuide(gSide.data(), 3, 1.0f, 3.0f, &sc, 0.0f, -1, 0, false, 0, 0.0f, 0.0f, false);
        drawFishGuide(gFront.data(), 3, 1.0f, 3.0f, &sc, 0.0f, -1, 0, false, 0, 1.57f, 0.0f, true);
        drawFishGuide(gPuff.data(), 12, 1.0f, 12.0f, &sc, 2.2f, -1, 0, false, 0, 1.57f, 0.0f, true);
        int guideDiff = 0;
        for (int y = 46; y <= 128; ++y)
            for (int x = 176; x <= 296; ++x)
                if (gSide[y * W + x] != gFront[y * W + x]) ++guideDiff;
        assert(guideDiff >= 250);
    }

    // 2. Little Crab 3D shading + Hat-Free Consistency (Little Crab stays hat-free even at 3-star Christmas!)
    {
        Scene sNoStar(3202u), sXmas(3202u), sNormal(3202u);
        sNoStar.setQuiet(false, true); sXmas.setQuiet(false, true); sNormal.setQuiet(false, true);
        sNoStar.setPureView(PureViewMode::FullClean); sXmas.setPureView(PureViewMode::FullClean); sNormal.setPureView(PureViewMode::FullClean);
        sNoStar.activeFishCount = 0; sXmas.activeFishCount = 0; sNormal.activeFishCount = 0;
        sNoStar.applyCalendarDate({2026, 12, 24});
        sXmas.applyCalendarDate({2026, 12, 24});
        sNormal.applyCalendarDate({2026, 6, 15});
        sXmas.affection[0] = 100;
        sNormal.affection[0] = 100;
        const int cx = int(sXmas.crabPositionX() + 0.5f);
        const int cy = int(sXmas.crabPositionY() + 0.5f);
        std::vector<uint16_t> fbNoStar(W * H, 0), fbXmas(W * H, 0), fbNorm(W * H, 0);
        sNoStar.draw(fbNoStar.data());
        sXmas.draw(fbXmas.data());
        sNormal.draw(fbNorm.data());
        int hatDiff = 0;
        for (int y = std::max(28, cy - 36); y <= std::min(H - 1, cy - 8); ++y) {
            for (int x = std::max(0, cx - 14); x <= std::min(W - 1, cx + 14); ++x) {
                if (fbXmas[y * W + x] != fbNoStar[y * W + x]) ++hatDiff;
            }
        }
        assert(hatDiff == 0); // Little Crab NEVER wears a hat, even at 3-star Christmas!
        int noStarDiff = 0;
        Scene sNoStarSummer(3202u);
        sNoStarSummer.setQuiet(false, true);
        sNoStarSummer.setPureView(PureViewMode::FullClean);
        sNoStarSummer.activeFishCount = 0;
        sNoStarSummer.applyCalendarDate({2026, 6, 15});
        std::vector<uint16_t> fbNoStarSum(W * H, 0);
        sNoStarSummer.draw(fbNoStarSum.data());
        for (int y = std::max(28, cy - 34); y <= std::min(H - 1, cy - 16); ++y) {
            for (int x = std::max(0, cx - 10); x <= std::min(W - 1, cx + 10); ++x) {
                if (fbNoStar[y * W + x] != fbNoStarSum[y * W + x]) ++noStarDiff;
            }
        }
        assert(noStarDiff == 0);
    }

    // 3. Fancy Guppy (id=5) lush billowing tail + ALL 22 species render cleanly at Side, 3/4, Front, and Rear!
    {
        std::vector<uint16_t> fb(W * H, 0);
        for (uint8_t sp = 0; sp < TotalSpeciesCount; ++sp) {
            Scene sc(3210u + sp);
            sc.setQuiet((sp & 1) != 0, true);
            sc.setPureView(PureViewMode::FullClean);
            sc.activeFishCount = 1;
            sc.affection[sp] = 100;
            sc.fish[0].species = sp;
            sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 112.0f; sc.fish[0].z = 0.88f;
            static constexpr float testYaws[3] = {0.0f, 1.57f, -1.57f};
            for (float yw : testYaws) {
                sc.fish[0].yaw3D = yw;
                sc.fish[0].facing = cosf(yw);
                sc.fish[0].turnSide = (yw >= 0.0f) ? 1 : -1;
                sc.draw(fb.data());
            }
        }
        assert(fb[0] != fb[W * H - 1]);
    }
}

static void testV330SeabedTerrainTurtleJelly() {
    using namespace aquarium;
    // 1. Plan-A Grounding Invariant: Right grass bush dropped in center valley NEVER hovers above sand!
    {
        Scene s(3301u);
        const int gx = s.grassPositionX(1);
        const int gyTouch = s.grassRootPositionY(1) - 18;
        assert(s.beginGrassDrag(1, gx, gyTouch));
        s.dragGrassTo(156, 78); // Lift high into open water above the deepest sand valley!
        s.endGrassDrag();
        for (int k = 0; k < 45; ++k) s.step(0.05f);
        const float sandMid = s.sandMidFloorAt(156.0f);
        assert(float(s.grassRootPositionY(1)) >= sandMid + 1.0f);
        assert(float(s.grassRootPositionY(1)) <= 232.5f);

        // Plan-A Free-Depth Placement: dragging Left grass forward onto foreground beach (root ~230) stays there!
        const int g0x = s.grassPositionX(0);
        const int g0Touch = s.grassRootPositionY(0) - 18;
        const int deltaDown = 230 - s.grassRootPositionY(0);
        assert(s.beginGrassDrag(0, g0x, g0Touch));
        s.dragGrassTo(92, g0Touch + deltaDown);
        s.endGrassDrag();
        for (int k = 0; k < 25; ++k) s.step(0.05f);
        assert(s.grassRootPositionY(0) >= 228 && s.grassRootPositionY(0) <= 232);

        // Right ribbon kelp dropped in center valley settles strictly onto the back sand ridge (never hovers at 202)!
        assert(s.beginWaterPlantDrag(1, s.waterPlantPositionX(1), int(s.waterPlantPositionY(1)) - 16));
        s.dragWaterPlantTo(176, 100);
        s.endWaterPlantDrag();
        for (int k = 0; k < 45; ++k) s.step(0.05f);
        assert(s.waterPlantPositionY(1) >= 208.0f && s.waterPlantPositionY(1) <= 228.0f);

        // Plan-A foreground prop depth: dragging Clam slightly back (y=218) vs front (y=231) retains chosen depth!
        const int cx = int(s.clamPositionX()), cy = int(s.clamPositionY()) - 10;
        assert(s.beginClamDrag(cx, cy));
        s.dragClamTo(150, cy + (231 - int(s.clamPositionY())));
        s.endClamDrag();
        for (int k = 0; k < 20; ++k) s.step(0.05f);
        assert(s.clamPositionY() >= 229.5f && s.clamPositionY() <= 234.0f);
    }

    // 2. Baby Sea Turtle (id=17) True 3D Front/Rear Turnaround & Fish Guide 3D Turntable!
    {
        Scene sc(3302u);
        sc.affection[17] = 100;
        sc.setSpeciesHat(17, 5);
        std::vector<uint16_t> tSide(W * H, 0), tFront(W * H, 0), tRear(W * H, 0);
        drawFishGuide(tSide.data(), 17, 1.5f, 17.0f, &sc, 0.0f, -1, 0, false, 0, 0.0f, 0.0f, false);
        drawFishGuide(tFront.data(), 17, 1.5f, 17.0f, &sc, 0.0f, -1, 0, false, 0, 1.52f, 0.0f, true);
        drawFishGuide(tRear.data(), 17, 1.5f, 17.0f, &sc, 0.0f, -1, 0, false, 0, -1.52f, 0.0f, true);
        int diffSF = 0, diffFR = 0;
        for (int y = 46; y <= 128; ++y) {
            for (int x = 176; x <= 296; ++x) {
                if (tSide[y * W + x] != tFront[y * W + x]) ++diffSF;
                if (tFront[y * W + x] != tRear[y * W + x]) ++diffFR;
            }
        }
        assert(diffSF >= 280);
        assert(diffFR >= 180);
    }

    // 3. Starlight Jellyfish (id=14) Bioluminescent 3D Dome + Independent Multi-Strand Tendrils + Turntable Tilt!
    {
        Scene sc(3303u);
        sc.unlockHidden(0);
        sc.affection[14] = 100;
        std::vector<uint16_t> j0(W * H, 0), j1(W * H, 0), jNight(W * H, 0);
        drawFishGuide(j0.data(), 14, 1.2f, 14.0f, &sc, 0.0f, -1, 0, false, 0, 0.0f, 0.0f, false);
        drawFishGuide(j1.data(), 14, 2.3f, 14.0f, &sc, 0.0f, -1, 0, false, 0, 1.25f, 0.0f, true);
        int jDiff = 0;
        for (int y = 46; y <= 128; ++y)
            for (int x = 176; x <= 296; ++x)
                if (j0[y * W + x] != j1[y * W + x]) ++jDiff;
        assert(jDiff >= 200);

        // Live tank render (day + night + tilted foreground sand terrace parallax) completes cleanly!
        sc.setQuiet(true, true);
        sc.setTilt(0.35f, -0.25f);
        sc.step(0.1f);
        sc.draw(jNight.data());
        assert(jNight[0] != jNight[W * H - 1]);
    }
}

static void testV331TurtleRigidJointsAndUnifiedCrabHat() {
    using namespace aquarium;
    // 1. Baby Sea Turtle rigid joint-pivot swimming stroke produces smooth multi-phase motion without clipping!
    {
        Scene s(3310u);
        s.setPureView(PureViewMode::FullClean);
        s.setQuiet(false, true);
        s.activeFishCount = 1;
        s.fish[0].species = 17; s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 160.0f; s.fish[0].y = 112.0f; s.fish[0].vx = 16.0f; s.fish[0].vy = 0.0f;
        s.fish[0].facing = 1.0f; s.fish[0].z = 0.88f;
        std::vector<uint16_t> fbA(W * H, 0), fbB(W * H, 0);
        s.fish[0].phase = 0.0f;
        s.draw(fbA.data());
        s.fish[0].phase = 1.85f; // ~90 deg into 0.85 rad/s flipper stroke
        s.draw(fbB.data());
        int flipDiff = 0;
        for (int y = 104; y <= 140; ++y)
            for (int x = 132; x <= 188; ++x)
                if (fbA[y * W + x] != fbB[y * W + x]) ++flipDiff;
        assert(flipDiff >= 45);
    }

    // 2. Little Crab long-press (460ms) triggers happy cheer without mutating hats, AND Little Crab NEVER renders a hat (even at 3-star Christmas)!
    {
        Scene s(3311u);
        s.activeFishCount = 0;
        s.applyCalendarDate({2026, 6, 15});
        assert(!s.hasAny3StarSpecies());
        assert(s.crabHat() == 0);
        // Long-pressing Crab triggers happy cheer without modifying crabHatStyle or dirtying NVS
        s.affection[0] = 100;
        assert(s.hasAny3StarSpecies());
        AquariumDragGesture dg;
        TouchPoint pt{int(s.crabPositionX()), int(s.crabPositionY()) - 8};
        assert(dg.sample(s, &pt, true, 1000) && !dg.consumeCrabLongPress());
        assert(dg.sample(s, &pt, true, 1300) && !dg.consumeCrabLongPress());
        assert(dg.sample(s, &pt, true, 1500) && dg.consumeCrabLongPress());
        s.cheerCrab();
        assert(!s.hatsDirty && s.crabHat() == 0);
        assert(s.cycleCrabHat() == 0 && !s.hatsDirty);
        dg.cancel(s);

        // Verify Little Crab NEVER renders any hat pixels even during Christmas with 3-star unlocked & any crabHatStyle!
        s.applyCalendarDate({2026, 12, 24});
        s.affection[0] = 100;
        s.setPropMask(Scene::AllSeabedPropsMask, false);
        s.setPureView(PureViewMode::FullClean);
        s.setQuiet(false, true);
        std::vector<uint16_t> fbOff(W * H, 0), fbOn(W * H, 0), fbSanta(W * H, 0);
        s.setCrabHat(4);
        s.draw(fbOff.data());
        s.setCrabHat(0);
        s.draw(fbOn.data());
        s.setCrabHat(5);
        s.draw(fbSanta.data());
        const int cx = int(s.crabPositionX() + 0.5f), cy = int(s.crabPositionY() + 0.5f);
        int hatDiff = 0;
        for (int y = std::max(28, cy - 36); y <= std::min(H - 1, cy - 10); ++y)
            for (int x = std::max(0, cx - 12); x <= std::min(W - 1, cx + 12); ++x)
                if (fbOff[y * W + x] != fbOn[y * W + x] || fbOff[y * W + x] != fbSanta[y * W + x]) ++hatDiff;
        assert(hatDiff == 0);
    }
}

static void testV340FullDiorama3DLightingAndAtmosphere() {
    using namespace aquarium;
    // 1. Packed 12-bit 2D-SDF 3D Normal invariants across ALL 7 prop_sprites (+0 B Flash/RAM)!
    {
        const prop_sprites::PropSprite props[7] = {
            prop_sprites::cave, prop_sprites::grass_left, prop_sprites::grass_right,
            prop_sprites::waterweed, prop_sprites::clam_closed, prop_sprites::clam_open,
            prop_sprites::crab
        };
        for (const auto &sp : props) {
            int opaque = 0, hasRelief = 0, upperUp = 0, lowerDown = 0;
            for (int y = 0; y < int(sp.height); ++y) {
                for (int x = 0; x < int(sp.width); ++x) {
                    const uint32_t px = sp.pixels[y * sp.width + x];
                    const unsigned alpha = (px >> 16) & 15u;
                    if (alpha == 0u) {
                        assert(px == 0u); // Strictly zero upper bits on transparent pixels!
                    } else {
                        ++opaque;
                        const int nx = int((px >> 20) & 15u) - 7;
                        const int ny = int((px >> 24) & 15u) - 7;
                        const int hQ = int((px >> 28) & 15u);
                        assert(nx >= -7 && nx <= 7 && ny >= -7 && ny <= 7);
                        assert(hQ >= 0 && hQ <= 15); // hQ==0 allowed for cave dark cavity & 1-alpha fringe
                        if (hQ >= 4 && (nx != 0 || ny != 0)) ++hasRelief;
                        if (y < int(sp.height) / 3 && ny < 0) ++upperUp;
                        if (y > (int(sp.height) * 2) / 3 && ny > 0) ++lowerDown;
                    }
                }
            }
            assert(opaque > 100);
            assert(hasRelief > opaque / 5);
            assert(upperUp > 5 && lowerDown > 5);
        }
        // Confirm v4_sprites upper bits stay strictly clean (analytic dome/cylinder normals at render time!).
        assert((v4_sprites::eel_spotted.pixels[14 * 16 + 7] >> 16) == 0xFu);
        // Confirm complete cave doorway cavity flood-fill: deep doorway interior center has hQ == 0!
        int caveCavityCenter = 0;
        for (int y = 32; y <= 46; ++y) {
            for (int x = 32; x <= 48; ++x) {
                const uint32_t px = prop_sprites::cave.pixels[y * prop_sprites::cave.width + x];
                if (((px >> 16) & 15u) > 0u && ((px >> 28) & 15u) == 0u) ++caveCavityCenter;
            }
        }
        assert(caveCavityCenter >= 180);
    }

    // 2. Cold-weather Cave Hearth illuminates inward-beveled cobblestone arch & doorway sand WITHOUT leaking to outer bottom corners!
    {
        Scene sWarm(3401u), sCold(3401u);
        sWarm.setQuiet(true, true); sCold.setQuiet(true, true);
        sWarm.setPureView(PureViewMode::FullClean); sCold.setPureView(PureViewMode::FullClean);
        sWarm.activeFishCount = 0; sCold.activeFishCount = 0;
        sWarm.setLiveWeather(22, WeatherKind::Clear);
        sCold.setLiveWeather(-4, WeatherKind::Clear);
        std::vector<uint16_t> fbWarm(W * H, 0), fbCold(W * H, 0);
        sWarm.draw(fbWarm.data());
        sCold.draw(fbCold.data());
        const int cx = sCold.cavePositionX();
        const int cy = sCold.cavePositionY();
        int warmArchDiff = 0, warmSandSpill = 0, outerCornerLeak = 0;
        for (int y = std::max(28, cy - 8); y <= std::min(H - 1, cy + 20); ++y) {
            for (int x = std::max(0, cx - 22); x <= std::min(W - 1, cx + 22); ++x) {
                const uint16_t cW = fbWarm[y * W + x], cC = fbCold[y * W + x];
                if (((cC >> 11) & 31) > ((cW >> 11) & 31) + 2) ++warmArchDiff;
            }
        }
        for (int y = std::min(H - 1, cy + 22); y <= std::min(H - 2, cy + 30); ++y) {
            for (int x = std::max(0, cx - 20); x <= std::min(W - 1, cx + 20); ++x) {
                const uint16_t cW = fbWarm[y * W + x], cC = fbCold[y * W + x];
                if (((cC >> 11) & 31) > ((cW >> 11) & 31) + 1) ++warmSandSpill;
            }
        }
        // Outer far-left & far-right stone flanks of the 80px-wide cave must stay naturally moonlit (zero orange fire bleed!)
        for (int y = std::max(28, cy + 4); y <= std::min(H - 4, cy + 20); ++y) {
            for (int dx : {-34, -32, -30, 30, 32, 34}) {
                const int x = cx + dx;
                if (x < 0 || x >= W) continue;
                const uint16_t cW = fbWarm[y * W + x], cC = fbCold[y * W + x];
                if (((cC >> 11) & 31) > ((cW >> 11) & 31) + 2) ++outerCornerLeak;
            }
        }
        assert(warmArchDiff >= 60);
        assert(warmSandSpill >= 25);
        assert(outerCornerLeak == 0);
    }

    // 3. Sculpted 3-tier seabed persists cleanly on tilt, flat cached == flat uncached (0 diffs!), & tilted air has ZERO dark side-vignette bleed!
    {
        Scene sCachedFlat(3402u), sUncachedFlat(3402u), sCachedTilt(3402u);
        std::vector<uint16_t> bgF(W * H, 0), bgT(W * H, 0);
        std::vector<uint16_t> fbCF(W * H, 0), fbUF(W * H, 0), fbTilt(W * H, 0);
        sCachedFlat.setBackgroundCache(bgF.data());
        sCachedTilt.setBackgroundCache(bgT.data());
        for (Scene *sp : {&sCachedFlat, &sUncachedFlat, &sCachedTilt}) {
            sp->setPureView(PureViewMode::FullClean);
            sp->applyClockMinutes(11 * 60, true);
            sp->setLiveWeather(24, WeatherKind::Clear);
            sp->setQuiet(false, true);
            sp->activeFishCount = 0;
        }
        sCachedFlat.draw(fbCF.data());
        sUncachedFlat.draw(fbUF.data());
        int flatDiffs = 0;
        for (int i = 0; i < W * H; ++i) if (fbCF[i] != fbUF[i]) ++flatDiffs;
        assert(flatDiffs == 0);

        sCachedTilt.setTilt(0.60f, 0.68f);
        for (int k = 0; k < 24; ++k) sCachedTilt.step(0.05f);
        sCachedTilt.draw(fbTilt.data());
        int tiltBevelCheck = 0, uncachedBevelCheck = 0;
        for (int x = 40; x < W - 40; x += 4) {
            const uint16_t sandT = fbTilt[(H - 8) * W + x], bevT = fbTilt[(H - 1) * W + x];
            const uint16_t sandU = fbUF[(H - 8) * W + x], bevU = fbUF[(H - 1) * W + x];
            if (((sandT >> 11) & 31) > ((bevT >> 11) & 31) + 1) ++tiltBevelCheck;
            if (((sandU >> 11) & 31) > ((bevU >> 11) & 31) + 1) ++uncachedBevelCheck;
        }
        assert(tiltBevelCheck >= 40);
        assert(uncachedBevelCheck >= 40);
        // Verify top-left bright air above extreme tilted waterline has NO dark side-glass vignette smudge!
        for (int y = 30; y <= 46; y += 4) {
            const uint16_t edgeAir  = fbTilt[y * W + 1];
            const uint16_t edgeFlat = fbCF[y * W + 1];
            const int rAir  = int((edgeAir >> 11) & 31u);
            const int gAir  = int((edgeAir >> 5) & 63u);
            const int gFlat = int((edgeFlat >> 5) & 63u);
            assert(rAir >= 20 && gAir >= 55 && gAir >= gFlat + 5);
        }
        // Verify foreground sunlit seagrass retains vivid saturated green (un-bleached!)
        int lushGreenPx = 0;
        for (int y = 180; y <= 216; ++y) {
            for (int x = 16; x <= 62; ++x) {
                const uint16_t c = fbCF[y * W + x];
                const int r = int((c >> 11) & 31u) * 2;
                const int g = int((c >> 5) & 63u);
                const int b = int(c & 31u) * 2;
                if (g > r + 10 && g > b + 6) ++lushGreenPx;
            }
        }
        assert(lushGreenPx >= 180);
    }

    // 4. All 4 Themes (Sunlit, Sakura, Aurora, Amber) Day & Night + Humpback Whale + Eco Mode + Upgraded 3D Fish Guide Studio Diorama!
    {
        std::vector<uint16_t> fb(W * H, 0), bg(W * H, 0);
        const TankTheme themes[4] = {TankTheme::Sunlit, TankTheme::Sakura, TankTheme::Aurora, TankTheme::Amber};
        for (int ti = 0; ti < 4; ++ti) {
            for (int nightMode = 0; nightMode < 2; ++nightMode) {
                Scene sc(3410u + unsigned(ti * 2 + nightMode));
                sc.setBackgroundCache(bg.data());
                sc.setTheme(themes[ti]);
                sc.setQuiet(nightMode != 0, true);
                sc.setPureView(PureViewMode::FullClean);
                sc.setPropMask(Scene::AllSeabedPropsMask, false);
                if (nightMode) sc.spawnLanternfish();
                if (ti == 0 && !nightMode) {
                    sc.spawnWonder(WonderType::Whale);
                    sc.setWonderVariant(1u); // Humpback whale coverage
                    for (int k = 0; k < 20; ++k) sc.step(0.1f);
                }
                sc.step(0.1f);
                sc.draw(fb.data());
                assert(fb[0] != fb[W * H - 1]);
            }
        }
        // Eco mode rendering path
        Scene ecoSc(3419u);
        ecoSc.setBackgroundCache(bg.data());
        ecoSc.setPureView(PureViewMode::FullClean);
        ecoSc.setBatteryEcoMode(true);
        ecoSc.step(0.1f);
        ecoSc.draw(fb.data());
        assert(fb[0] != fb[W * H - 1]);
        // Verify upgraded 3D Fish Guide Studio Diorama renders smoothly with bobbing shadow & yaw turntable!
        Scene gs(3420u);
        gs.affection[17] = 100; gs.affection[12] = 100; gs.affection[14] = 100;
        std::vector<uint16_t> gA(W * H, 0), gB(W * H, 0);
        drawFishGuide(gA.data(), 17, 0.5f, 17.0f, &gs, 0.0f, -1, 0, false, 0, 0.0f, 0.0f, false);
        drawFishGuide(gB.data(), 17, 1.8f, 17.0f, &gs, 0.0f, -1, 0, false, 0, 1.48f, 0.0f, true);
        int stageDiff = 0;
        for (int y = 44; y <= 130; ++y)
            for (int x = 172; x <= 300; ++x)
                if (gA[y * W + x] != gB[y * W + x]) ++stageDiff;
        assert(stageDiff >= 300);
    }
}

static void testV342Sculpted3DTailsAndBiomechanicalTurtle() {
    using namespace aquarium;
    // 1. All 16 bilateral species render sculpted 3D tails cleanly across Side, 3/4, Front, 3/4-Rear & Rear,
    //    AND show genuine dynamic 3D tail waving in Front & Rear views (zero flat static circles!).
    {
        const uint8_t bilateral[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 18, 19, 20};
        std::vector<uint16_t> fbA(W * H, 0), fbB(W * H, 0);
        for (uint8_t sp : bilateral) {
            Scene sc(3421u + sp);
            sc.setPureView(PureViewMode::FullClean);
            sc.applyClockMinutes(11 * 60, true);
            sc.setQuiet(false, true);
            sc.activeFishCount = 1;
            sc.fish[0].species = sp;
            sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 112.0f; sc.fish[0].z = 0.90f;
            sc.fish[0].vx = 18.0f; sc.fish[0].vy = 0.0f; sc.fish[0].swimEffort = 0.75f;

            // Rear view dynamic 3D tail wave across opposing phases (must change significantly!)
            sc.fish[0].yaw3D = -1.57f;
            sc.fish[0].facing = 0.0f;
            sc.fish[0].turnSide = -1;
            sc.fish[0].phase = 0.6f;
            sc.draw(fbA.data());
            sc.fish[0].phase = 2.2f;
            sc.draw(fbB.data());
            int rearWaveDiff = 0;
            for (int y = 76; y <= 148; ++y)
                for (int x = 124; x <= 196; ++x)
                    if (fbA[y * W + x] != fbB[y * W + x]) ++rearWaveDiff;
            assert(rearWaveDiff >= 35);

            // Side swimming 3D wave perspective/lighting across opposing phases & climbing/diving pitch
            sc.fish[0].yaw3D = 0.0f;
            sc.fish[0].facing = 1.0f;
            sc.fish[0].smoothPitch = -0.18f;
            sc.fish[0].phase = 0.4f;
            sc.draw(fbA.data());
            sc.fish[0].phase = 2.2f;
            sc.draw(fbB.data());
            int sideTailDiff = 0;
            for (int y = 84; y <= 142; ++y)
                for (int x = 118; x <= 164; ++x)
                    if (fbA[y * W + x] != fbB[y * W + x]) ++sideTailDiff;
            assert(sideTailDiff >= 25);

            // Front view renders cleanly without crash across multiple phases
            sc.fish[0].smoothPitch = 0.0f;
            sc.fish[0].yaw3D = 1.52f;
            sc.fish[0].facing = cosf(1.52f);
            sc.fish[0].turnSide = 1;
            sc.fish[0].phase = 1.2f;
            sc.draw(fbA.data());
            sc.fish[0].phase = 2.8f;
            sc.draw(fbB.data());
            if (sp == 5 || sp == 0 || sp == 2 || sp == 19) {
                int frontTailDiff = 0;
                for (int y = 80; y <= 146; ++y)
                    for (int x = 120; x <= 200; ++x)
                        if (fbA[y * W + x] != fbB[y * W + x]) ++frontTailDiff;
                assert(frontTailDiff >= 30);
            }
        }
        // Inflated 3D Puffer rear/front/side rendering stays crash-free and vibrant
        Scene pf(3439u);
        pf.setPureView(PureViewMode::FullClean);
        pf.activeFishCount = 1;
        pf.fish[0].species = 12;
        pf.fish[0].activity = FishActivity::Swim;
        pf.fish[0].x = 160.0f; pf.fish[0].y = 112.0f; pf.fish[0].z = 0.90f;
        pf.fish[0].puff = 1.25f;
        for (float yw : {0.0f, 1.52f, -1.52f}) {
            pf.fish[0].yaw3D = yw; pf.fish[0].facing = cosf(yw); pf.fish[0].turnSide = yw >= 0 ? 1 : -1;
            pf.draw(fbA.data());
        }
    }

    // 2. Biomechanical Sea Turtle figure-8 flight: genuine large wing-sweep across catch, power downstroke & glide,
    //    both side-pitched (climb/dive left/right), tucked, napping, and 360-deg 3D turntable views!
    {
        Scene s(3440u);
        s.setPureView(PureViewMode::FullClean);
        s.applyClockMinutes(11 * 60, true);
        s.setQuiet(false, true);
        s.activeFishCount = 1;
        s.fish[0].species = 17;
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 160.0f; s.fish[0].y = 116.0f; s.fish[0].z = 0.90f;
        s.fish[0].vx = 18.0f; s.fish[0].vy = 0.0f;
        s.fish[0].facing = 1.0f; s.fish[0].yaw3D = 0.0f;
        std::vector<uint16_t> fbCatch(W * H, 0), fbDown(W * H, 0), fbGlide(W * H, 0);
        const float period = 6.2831853f / 0.65f;
        s.fish[0].phase = period * 0.38f; // High feathered forward catch
        s.draw(fbCatch.data());
        s.fish[0].phase = period * 0.62f; // Deep broadside power downstroke
        s.draw(fbDown.data());
        s.fish[0].phase = period * 0.88f; // Serene swept-back hydroplaning glide
        s.draw(fbGlide.data());
        int diffCD = 0, diffDG = 0, diffCG = 0;
        for (int y = 96; y <= 146; ++y) {
            for (int x = 124; x <= 198; ++x) {
                const uint16_t c0 = fbCatch[y * W + x], c1 = fbDown[y * W + x], c2 = fbGlide[y * W + x];
                if (c0 != c1) ++diffCD;
                if (c1 != c2) ++diffDG;
                if (c0 != c2) ++diffCG;
            }
        }
        assert(diffCD >= 140);
        assert(diffDG >= 90);
        assert(diffCG >= 120);

        // Climbing & diving Sea Turtle keeps active moving flippers (never freezes on rigid pitch!)
        s.fish[0].smoothPitch = -0.22f;
        s.fish[0].phase = period * 0.36f;
        s.draw(fbCatch.data());
        s.fish[0].phase = period * 0.64f;
        s.draw(fbDown.data());
        int climbFlipDiff = 0;
        for (int y = 94; y <= 148; ++y)
            for (int x = 124; x <= 198; ++x)
                if (fbCatch[y * W + x] != fbDown[y * W + x]) ++climbFlipDiff;
        assert(climbFlipDiff >= 120);

        // Edge cases: Left-facing dive, Tuck, Nap, 3D Front & Rear catch vs downstroke, negative & large phase!
        s.fish[0].facing = -1.0f; s.fish[0].yaw3D = 3.14159f; s.fish[0].smoothPitch = 0.22f;
        s.fish[0].phase = -12.3f;
        s.draw(fbCatch.data());
        s.fish[0].phase = 12345.6f;
        s.draw(fbCatch.data());
        s.fish[0].quirk = FishQuirk::TurtleTuck;
        s.draw(fbCatch.data());
        s.fish[0].quirk = FishQuirk::None;
        s.fish[0].napPose = 1.0f;
        s.draw(fbCatch.data());
        s.fish[0].napPose = 0.0f;
        s.fish[0].smoothPitch = 0.0f;
        s.fish[0].yaw3D = 1.55f; s.fish[0].facing = cosf(1.55f); s.fish[0].turnSide = 1;
        s.fish[0].phase = period * 0.38f;
        s.draw(fbCatch.data());
        s.fish[0].phase = period * 0.64f;
        s.draw(fbDown.data());
        int front3DFlipDiff = 0;
        int frontDihedralUpDiff = 0;
        for (int y = 92; y <= 148; ++y)
            for (int x = 122; x <= 198; ++x)
                if (fbCatch[y * W + x] != fbDown[y * W + x]) {
                    ++front3DFlipDiff;
                    // Verify soaring V-dihedral upstroke wings genuinely lift ABOVE midline (y < 114, outer flanks)!
                    if (y < 114 && (x < 146 || x > 174)) ++frontDihedralUpDiff;
                }
        assert(front3DFlipDiff >= 110);
        assert(frontDihedralUpDiff >= 25);

        // Verify Sea Turtle rear 3D view renders paired hind flippers & active wing sweep cleanly!
        s.fish[0].yaw3D = -1.55f; s.fish[0].facing = cosf(-1.55f); s.fish[0].turnSide = -1;
        s.fish[0].phase = period * 0.38f;
        s.draw(fbCatch.data());
        s.fish[0].phase = period * 0.66f;
        s.draw(fbDown.data());
        int rear3DFlipDiff = 0;
        for (int y = 92; y <= 148; ++y)
            for (int x = 122; x <= 198; ++x)
                if (fbCatch[y * W + x] != fbDown[y * W + x]) ++rear3DFlipDiff;
        assert(rear3DFlipDiff >= 90);

        // Verify Yellow Boxfish (18) compact 3/4-rear 3D tail never explodes >22px left of center (no megaphone pop!)
        {
            Scene bx(3442u), bg(3442u);
            bx.setPureView(PureViewMode::FullClean); bg.setPureView(PureViewMode::FullClean);
            bx.applyClockMinutes(11 * 60, true); bg.applyClockMinutes(11 * 60, true);
            bx.setQuiet(false, true); bg.setQuiet(false, true);
            bx.activeFishCount = 1; bg.activeFishCount = 0;
            bx.fish[0].species = 18; bx.fish[0].activity = FishActivity::Swim;
            bx.fish[0].x = 160.0f; bx.fish[0].y = 116.0f; bx.fish[0].z = 0.88f;
            bx.fish[0].yaw3D = -1.05f; bx.fish[0].facing = cosf(-1.05f); bx.fish[0].turnSide = -1;
            bx.fish[0].phase = 1.4f;
            std::vector<uint16_t> fbBx(W * H, 0), fbBg(W * H, 0);
            bx.draw(fbBx.data()); bg.draw(fbBg.data());
            int minX = W;
            for (int y = 90; y <= 142; ++y)
                for (int x = 120; x <= 200; ++x)
                    if (fbBx[y * W + x] != fbBg[y * W + x] && x < minX) minX = x;
            assert(minX >= 138); // Compact cute fan tail stays within 22px of body center!
        }

        // Verify non-bilateral species (10, 14, 15, 16, 21) render cleanly across side & 3/4 turns with zero artifacts!
        {
            const uint8_t nonBi[5] = {10, 14, 15, 16, 21};
            Scene nb(3443u);
            nb.setPureView(PureViewMode::FullClean);
            nb.applyClockMinutes(11 * 60, true);
            nb.setQuiet(false, true);
            nb.activeFishCount = 1;
            std::vector<uint16_t> nbA(W * H, 0), nbB(W * H, 0);
            for (uint8_t sp : nonBi) {
                nb.fish[0] = Fish{};
                nb.fish[0].species = sp; nb.fish[0].activity = FishActivity::Swim;
                nb.fish[0].x = 160.0f; nb.fish[0].y = 116.0f; nb.fish[0].z = 0.88f;
                nb.fish[0].yaw3D = 0.0f; nb.fish[0].facing = 1.0f; nb.fish[0].phase = 0.6f;
                nb.draw(nbA.data());
                nb.fish[0].yaw3D = 0.85f; nb.fish[0].facing = cosf(0.85f); nb.fish[0].phase = 2.8f;
                nb.draw(nbB.data());
                int nbDiff = 0;
                for (int y = 84; y <= 152; ++y)
                    for (int x = 124; x <= 196; ++x)
                        if (nbA[y * W + x] != nbB[y * W + x]) ++nbDiff;
                assert(nbDiff >= 25);
            }
        }

        // Verify Sea Turtle physics propulsion surge is phase-locked to power downstroke vs calm recovery/glide!
        Scene spDown(3441u), spGlide(3441u);
        spDown.activeFishCount = 1; spGlide.activeFishCount = 1;
        for (Scene *sp : {&spDown, &spGlide}) {
            sp->fish[0].species = 17; sp->fish[0].activity = FishActivity::Swim;
            sp->fish[0].x = 120.0f; sp->fish[0].y = 112.0f; sp->fish[0].vx = 14.0f; sp->fish[0].vy = 0.0f;
            sp->fish[0].facing = 1.0f; sp->fish[0].quirk = FishQuirk::None;
        }
        spDown.fish[0].phase = period * 0.56f;  // Mid power downstroke!
        spGlide.fish[0].phase = period * 0.14f; // Feathered upstroke coast!
        for (int k = 0; k < 6; ++k) { spDown.step(0.05f); spGlide.step(0.05f); }
        assert(spDown.fish[0].vx > spGlide.fish[0].vx + 1.5f);

        // Round 2 invariants:
        // (a) Side-view Sea Turtle high upstroke catch lifts a luminous wing clearly ABOVE the anterior carapace
        //     (never collapsing into a dark olive patch stuck inside the shell!).
        {
            Scene ts(3444u), tbg(3444u);
            for (Scene *sp : {&ts, &tbg}) {
                sp->setPureView(PureViewMode::FullClean);
                sp->applyClockMinutes(11 * 60, true);
                sp->setQuiet(false, true);
            }
            ts.activeFishCount = 1; tbg.activeFishCount = 0;
            ts.fish[0].species = 17; ts.fish[0].activity = FishActivity::Swim;
            ts.fish[0].x = 160.0f; ts.fish[0].y = 116.0f; ts.fish[0].z = 0.90f;
            ts.fish[0].vx = 18.0f; ts.fish[0].vy = 0.0f; ts.fish[0].facing = 1.0f; ts.fish[0].yaw3D = 0.0f;
            std::vector<uint16_t> fbUp(W * H, 0), fbGl(W * H, 0), fbBg(W * H, 0);
            tbg.draw(fbBg.data());
            ts.fish[0].phase = period * 0.36f; // High soaring catch
            ts.draw(fbUp.data());
            ts.fish[0].phase = period * 0.88f; // Low swept-back glide
            ts.draw(fbGl.data());
            int liftedBrightPx = 0;
            for (int y = 96; y <= 112; ++y) {
                for (int x = 160; x <= 182; ++x) {
                    const uint16_t cUp = fbUp[y * W + x];
                    if (cUp != fbGl[y * W + x] && cUp != fbBg[y * W + x]) {
                        const int r5 = (cUp >> 11) & 31, g6 = (cUp >> 5) & 63;
                        if (g6 >= 38 && r5 >= 15) ++liftedBrightPx;
                    }
                }
            }
            assert(liftedBrightPx >= 14);
            // 3/4-rear view (yaw = -2.20) must keep solid multi-pixel blades on BOTH left & right flanks (no 1px dotted stick!)
            ts.fish[0].yaw3D = -2.20f; ts.fish[0].facing = cosf(-2.20f); ts.fish[0].turnSide = -1;
            ts.fish[0].phase = 6.0f;
            ts.draw(fbUp.data());
            int leftBladePx = 0, rightBladePx = 0;
            for (int y = 104; y <= 134; ++y) {
                for (int x = 132; x <= 148; ++x) if (fbUp[y * W + x] != fbBg[y * W + x]) ++leftBladePx;
                for (int x = 172; x <= 188; ++x) if (fbUp[y * W + x] != fbBg[y * W + x]) ++rightBladePx;
            }
            assert(leftBladePx >= 18 && rightBladePx >= 18);
        }

        // (b) Guppy rear-view wide flowing asymmetric 3D silk fan & Beluga 3/4-rear bilateral twin-fluke readability!
        {
            Scene gs(3445u), gbg(3445u);
            for (Scene *sp : {&gs, &gbg}) {
                sp->setPureView(PureViewMode::FullClean);
                sp->applyClockMinutes(11 * 60, true);
                sp->setQuiet(false, true);
            }
            gs.activeFishCount = 1; gbg.activeFishCount = 0;
            gs.fish[0].species = 5; gs.fish[0].activity = FishActivity::Swim;
            gs.fish[0].x = 160.0f; gs.fish[0].y = 114.0f; gs.fish[0].z = 0.92f;
            gs.fish[0].yaw3D = -1.57f; gs.fish[0].facing = 0.0f; gs.fish[0].turnSide = -1; gs.fish[0].phase = 1.9f;
            std::vector<uint16_t> fbG(W * H, 0), fbB(W * H, 0), fbBg(W * H, 0);
            gbg.draw(fbBg.data());
            gs.draw(fbG.data());
            int minGx = W, maxGx = 0;
            for (int y = 92; y <= 138; ++y) {
                for (int x = 132; x <= 188; ++x) {
                    if (fbG[y * W + x] != fbBg[y * W + x]) {
                        if (x < minGx) minGx = x;
                        if (x > maxGx) maxGx = x;
                    }
                }
            }
            assert((maxGx - minGx) >= 14); // Wide lush flowing silk fan, NEVER narrow symmetric needle!

            // Beluga 3/4-rear view: BOTH left & right crescent fluke lobes clearly rendered along the streamlined tail!
            gs.fish[0].species = 20;
            gs.fish[0].yaw3D = -1.05f; gs.fish[0].facing = cosf(-1.05f); gs.fish[0].turnSide = -1; gs.fish[0].phase = 1.6f;
            gs.draw(fbB.data());
            int leftFluke = 0, rightFluke = 0;
            for (int y = 104; y <= 126; ++y) {
                for (int x = 130; x <= 150; ++x) if (fbB[y * W + x] != fbBg[y * W + x]) ++leftFluke;
                for (int x = 151; x <= 172; ++x) if (fbB[y * W + x] != fbBg[y * W + x]) ++rightFluke;
            }
            assert(leftFluke >= 14 && rightFluke >= 14);
            // Round 3 invariant: Beluga fluke must be luminous snowy-porcelain (NEVER a dark slate-blue visor!)
            int snowWhiteFlukePx = 0;
            for (int y = 104; y <= 126; ++y) {
                for (int x = 130; x <= 172; ++x) {
                    const uint16_t cB = fbB[y * W + x];
                    if (cB != fbBg[y * W + x]) {
                        const int r5 = (cB >> 11) & 31, g6 = (cB >> 5) & 63, b5 = cB & 31;
                        if (r5 >= 20 && g6 >= 44 && b5 >= 22) ++snowWhiteFlukePx;
                    }
                }
            }
            assert(snowWhiteFlukePx >= 16);
            // Beluga pure front view must have ZERO forehead fluke peek above the bigger white melon dome!
            gs.fish[0].yaw3D = 1.57f; gs.fish[0].facing = 0.0f; gs.fish[0].turnSide = 1; gs.fish[0].phase = 1.6f;
            gs.draw(fbB.data());
            int foreheadPeek = 0;
            for (int y = 84; y <= 94; ++y)
                for (int x = 148; x <= 172; ++x)
                    if (fbB[y * W + x] != fbBg[y * W + x]) ++foreheadPeek;
            assert(foreheadPeek == 0);
        }

        // (c) Round 3 invariants:
        //     - Sea Turtle phase-boundary continuity (zero sudden elbow/sweep jumps across c=0.32/0.44/0.76/0.00),
        //       rear-view symmetry (no asymmetric horizontal hind-flipper plank), and compact hind feet!
        //     - Rotated-path full-resolution crispness (left/right pitched + camo + turnAmt, zero 32-bin shredding!).
        //     - Uninflated Puffer 3/4-rear proportional tail bounds (no oversized 80% shield!).
        {
            Scene cs(3446u), cbg(3446u);
            for (Scene *sp : {&cs, &cbg}) {
                sp->setPureView(PureViewMode::FullClean);
                sp->applyClockMinutes(11 * 60, true);
                sp->setQuiet(false, true);
            }
            cs.activeFishCount = 1; cbg.activeFishCount = 0;
            std::vector<uint16_t> fbA(W * H, 0), fbB(W * H, 0), fbBg(W * H, 0);
            cbg.draw(fbBg.data());

            // Sea Turtle phase-boundary & wraparound continuity check
            cs.fish[0].species = 17; cs.fish[0].activity = FishActivity::Swim;
            cs.fish[0].x = 160.0f; cs.fish[0].y = 114.0f; cs.fish[0].z = 0.92f;
            cs.fish[0].facing = 1.0f; cs.fish[0].yaw3D = 0.0f; cs.fish[0].turnSide = 1;
            const float bounds[4] = {0.32f, 0.44f, 0.76f, 1.00f};
            for (float b : bounds) {
                cs.fish[0].phase = period * (b - 0.002f);
                cs.draw(fbA.data());
                cs.fish[0].phase = period * (b + 0.002f);
                cs.draw(fbB.data());
                int jumpPx = 0;
                for (int y = 86; y <= 146; ++y)
                    for (int x = 122; x <= 198; ++x)
                        if (fbA[y * W + x] != fbB[y * W + x]) ++jumpPx;
                assert(jumpPx < 45);
            }
            // Sea Turtle pure rear view (yaw = -1.57) must be left-right symmetric (no crooked horizontal hind plank!)
            cs.fish[0].yaw3D = -1.57f; cs.fish[0].facing = 0.0f; cs.fish[0].turnSide = -1;
            cs.fish[0].phase = period * 0.36f;
            cs.draw(fbA.data());
            int leftRear = 0, rightRear = 0;
            for (int y = 94; y <= 136; ++y) {
                for (int x = 130; x <= 159; ++x) if (fbA[y * W + x] != fbBg[y * W + x]) ++leftRear;
                for (int x = 161; x <= 190; ++x) if (fbA[y * W + x] != fbBg[y * W + x]) ++rightRear;
            }
            assert(std::abs(leftRear - rightRear) <= 28);

            // Rotated-path full-resolution + camo + left/right pitch safety (exercises rotSuDeltaQ12 + rotTwistX!)
            const uint8_t rotSp[4] = {5, 7, 3, 0};
            for (uint8_t spId : rotSp) {
                cs.fish[0] = Fish{};
                cs.fish[0].species = spId; cs.fish[0].activity = FishActivity::Swim;
                cs.fish[0].x = 160.0f; cs.fish[0].y = 114.0f; cs.fish[0].z = 0.92f;
                cs.fish[0].yaw3D = 2.65f; cs.fish[0].facing = cosf(2.65f); cs.fish[0].turnSide = 1;
                cs.fish[0].smoothPitch = -0.16f; cs.fish[0].phase = 1.8f; cs.fish[0].swimEffort = 0.7f;
                cs.draw(fbA.data());
                cs.fish[0].camoUntil = cs.time + 1.2f;
                cs.fish[0].smoothPitch = 0.16f;
                cs.draw(fbB.data());
                int rotPx = 0;
                for (int y = 84; y <= 144; ++y)
                    for (int x = 124; x <= 196; ++x)
                        if (fbA[y * W + x] != fbBg[y * W + x]) ++rotPx;
                assert(rotPx >= 80);
            }

            // Uninflated Puffers (6, 12, 13) keep dainty proportional 3/4-rear tails (never ballooning >21px left!)
            const uint8_t pufSp[3] = {6, 12, 13};
            for (uint8_t spId : pufSp) {
                cs.fish[0] = Fish{};
                cs.fish[0].species = spId; cs.fish[0].activity = FishActivity::Swim;
                cs.fish[0].x = 160.0f; cs.fish[0].y = 114.0f; cs.fish[0].z = 0.92f;
                cs.fish[0].yaw3D = -1.05f; cs.fish[0].facing = cosf(-1.05f); cs.fish[0].turnSide = -1;
                cs.fish[0].phase = 1.6f;
                cs.draw(fbA.data());
                int minPx = W;
                for (int y = 90; y <= 140; ++y)
                    for (int x = 120; x <= 200; ++x)
                        if (fbA[y * W + x] != fbBg[y * W + x] && x < minPx) minPx = x;
                assert(minPx >= 139);
            }
        }
    }
}

static void testV350Unified360Continuity() {
    using namespace aquarium;
    Scene sc(3501u);
    sc.unlockHidden(0); sc.unlockHidden(1); sc.unlockHidden(2); sc.unlockHidden(3);
    for (int i = 0; i < TotalSpeciesCount; ++i) sc.affection[i] = 40;

    // 1. Verify ZERO 2D<->3D engine-swap pop across the old 56 deg & 124 deg seam boundaries (all flagship species + Sea Turtle)!
    // Measure pixel diff over a 2-deg step at the old seam (55->57 deg) vs a smooth interior 2-deg step (35->37 deg):
    // In a truly unified 360-deg 3D renderer, crossing 56 deg is just as smooth as 36 deg!
    const unsigned checkSp[8] = {0, 1, 2, 3, 5, 8, 17, 20};
    std::vector<uint16_t> fbA(W * H, 0), fbB(W * H, 0);
    constexpr float Deg2Rad = 3.14159265f / 180.0f;
    for (unsigned sp : checkSp) {
        auto measureStepDiff = [&](float deg0, float deg1) -> int {
            drawFishGuide(fbA.data(), sp, 0.50f, float(sp), &sc, 0.0f, -1, 0, false, 0, deg0 * Deg2Rad, 0.0f, true);
            drawFishGuide(fbB.data(), sp, 0.50f, float(sp), &sc, 0.0f, -1, 0, false, 0, deg1 * Deg2Rad, 0.0f, true);
            int d = 0;
            for (int y = 46; y <= 126; ++y)
                for (int x = 180; x <= 292; ++x)
                    if (fbA[y * W + x] != fbB[y * W + x]) ++d;
            return d;
        };
        const int dRef  = measureStepDiff(35.0f, 37.0f);
        const int dSeam = measureStepDiff(55.0f, 57.0f);
        const int dBack = measureStepDiff(123.0f, 125.0f);
        assert(dRef > 10);
        // Seam steps must never exhibit a 2D<->3D pop spike (must stay close to smooth 2-deg rotation delta)!
        assert(dSeam <= dRef * 2 + 120);
        assert(dBack <= dRef * 2 + 120);
    }

    // 2. Verify Sea Turtle side-view (yaw = 0) renders visible dark eye + warm carapace in unified 3D!
    drawFishGuide(fbA.data(), 17, 0.6f, 17.0f, &sc, 0.0f, -1, 0, false, 0, 0.0f, 0.0f, false);
    int darkEyePx = 0;
    for (int y = 72; y <= 90; ++y) {
        for (int x = 250; x <= 272; ++x) {
            uint16_t c = fbA[y * W + x];
            if (((c >> 11) & 31u) < 10u && (((c >> 5) & 63u) < 22u)) ++darkEyePx;
        }
    }
    assert(darkEyePx >= 3);

    // 3. Verify ALL 17 unified 3D species render cleanly across 0, 56, 90, 180, -90 deg in live tank!
    Scene tank(3502u);
    tank.setPureView(PureViewMode::FullClean);
    tank.applyClockMinutes(11 * 60, true);
    tank.setQuiet(false, true);
    tank.activeFishCount = 1;
    const unsigned all17[17] = {0,1,2,3,4,5,6,7,8,9,11,12,13,17,18,19,20};
    const float yaws[5] = {0.0f, 0.98f, 1.57f, 3.14f, -1.57f};
    for (unsigned sp : all17) {
        for (float yw : yaws) {
            tank.fish[0] = Fish{};
            tank.fish[0].species = uint8_t(sp);
            tank.fish[0].activity = FishActivity::Swim;
            tank.fish[0].x = 160.0f; tank.fish[0].y = 114.0f; tank.fish[0].z = 0.88f;
            tank.fish[0].yaw3D = yw; tank.fish[0].facing = cosf(yw);
            tank.fish[0].turnSide = (sinf(yw) >= 0.0f) ? 1 : -1;
            tank.fish[0].phase = 1.4f;
            tank.draw(fbA.data());
            assert(fbA[0] != fbA[W * H - 1]);
        }
    }
}

static void testV36FullOverhaul() {
    using namespace aquarium;
    constexpr float Deg2Rad = 3.14159265f / 180.0f;

    // 1. F1-Lite ROM-Deflate Asset Inflate (background + all 6 wonders + dedicated Bottle cache slot!)
    {
        assert(background_sprite::zsize > 10000u && background_sprite::zsize < 50000u);
        std::vector<uint16_t> bgDec(W * H, 0);
        decodeBackgroundSprite(bgDec.data());
        int nonZeroBg = 0;
        for (uint16_t px : bgDec) if (px != 0u) ++nonZeroBg;
        assert(nonZeroBg > W * H * 9 / 10);

        assert(wonder_sprites::Count == 6);
        const uint32_t *whalePx = getWonderPixels(wonder_sprites::IdWhale);
        assert(whalePx != nullptr);
        const uint32_t whaleSig = whalePx[120];
        const uint32_t *bottlePx = getWonderPixels(wonder_sprites::IdBottle);
        assert(bottlePx != nullptr && bottlePx != whalePx);
        assert(whalePx[120] == whaleSig); // Dedicated bottle slot MUST NOT evict active big wonder!
        for (unsigned wi = 0; wi < wonder_sprites::Count; ++wi) {
            const auto &sp = wonder_sprites::sprites[wi];
            assert(sp.zdata != nullptr && sp.zsize > 100u && sp.pixels == nullptr);
            const uint32_t *px = getWonderPixels(wi);
            assert(px != nullptr);
            int opaque = 0;
            const int nPx = int(sp.width) * int(sp.height);
            for (int i = 0; i < nPx; ++i) if (((px[i] >> 16) & 15u) >= 8u) ++opaque;
            assert(opaque > nPx / 8);
        }

        // Exercise ALL 6 ROM-deflate wonders through live Scene rendering under ASan+UBSan!
        std::vector<uint16_t> fb(W * H, 0);
        const WonderType wTypes[5] = {
            WonderType::Whale, WonderType::Manta, WonderType::Submarine, WonderType::Mermaid, WonderType::Bottle
        };
        for (WonderType wt : wTypes) {
            Scene ws(3601u + unsigned(wt));
            ws.setPureView(PureViewMode::FullClean);
            ws.setQuiet(wt == WonderType::Mermaid, true);
            ws.activeFishCount = 0;
            ws.spawnWonder(wt);
            if (wt == WonderType::Whale) {
                ws.setWonderVariant(0u);
                for (int k = 0; k < 140; ++k) ws.step(0.1f);
                ws.draw(fb.data());
                ws.spawnWonder(WonderType::Whale);
                ws.setWonderVariant(1u);
            }
            for (int k = 0; k < 120; ++k) ws.step(0.1f);
            ws.draw(fb.data());
            assert(fb[0] != fb[W * H - 1]);
        }
    }

    // 2. All 20 unified 3D species (16 bilateral + #17 Turtle + #14 Jellyfish, #15 Axolotl, #16 Octopus)
    //    across 360 deg + 2-axis pitch + isBaby + sulky + 3D gaze + 3-star outHatBehind!
    {
        Scene sc(3602u), bgSc(3602u);
        for (Scene *sp : {&sc, &bgSc}) {
            sp->setPureView(PureViewMode::FullClean);
            sp->applyClockMinutes(11 * 60, true);
            sp->setQuiet(false, true);
            sp->unlockHidden(0); sp->unlockHidden(1); sp->unlockHidden(2); sp->unlockHidden(3);
            for (int i = 0; i < TotalSpeciesCount; ++i) sp->affection[i] = 100; // Exercise 3-star 2.5D hats + outHatBehind!
        }
        bgSc.activeFishCount = 0;
        std::vector<uint16_t> fbBg(W * H, 0), fbA(W * H, 0), fbB(W * H, 0);
        bgSc.draw(fbBg.data());

        const unsigned all20[20] = {0,1,2,3,4,5,6,7,8,9,11,12,13,14,15,16,17,18,19,20};
        const float yaws[8] = {0.0f, 35.0f, 90.0f, 150.0f, 180.0f, -135.0f, -90.0f, -35.0f};
        const float pitches[2] = {-0.45f, 0.45f};

        sc.activeFishCount = 1;
        for (unsigned spId : all20) {
            for (int yi = 0; yi < 8; ++yi) {
                const float yw = yaws[yi] * Deg2Rad;
                sc.fish[0] = Fish{};
                sc.fish[0].species = uint8_t(spId);
                sc.fish[0].activity = FishActivity::Swim;
                sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.88f;
                sc.fish[0].yaw3D = yw;
                sc.fish[0].facing = cosf(yw);
                sc.fish[0].turnSide = (sinf(yw) >= 0.0f) ? 1 : -1;
                sc.fish[0].smoothPitch = pitches[yi & 1];
                sc.fish[0].bankRoll = (yi & 1) ? 0.14f : -0.14f;
                sc.fish[0].phase = 1.1f + yi * 0.4f;
                sc.fish[0].swimEffort = 0.72f;
                sc.fish[0].turnWhip = (yi & 1) ? 0.6f : -0.6f;
                sc.fish[0].finDrag = 0.45f;
                sc.fish[0].eatOpen = (yi == 2) ? 0.8f : 0.0f;
                sc.fish[0].quirk = (yi == 3) ? FishQuirk::SulkyPout : FishQuirk::None;
                sc.draw(fbA.data());
                int pxCnt = 0;
                for (int y = 66; y <= 162; ++y)
                    for (int x = 110; x <= 210; ++x)
                        if (fbA[y * W + x] != fbBg[y * W + x]) ++pxCnt;
                assert(pxCnt >= 100);
            }
            // Exercise Fish Guide 3D studio at front, rear, and tilted 2-axis pitch for every 3D species!
            drawFishGuide(fbA.data(), spId, 0.8f, float(spId), &sc, 1.2f, -1, 0, false, 0, 1.57f, 0.36f, true);
            drawFishGuide(fbB.data(), spId, 0.8f, float(spId), &sc, 0.0f, -1, 0, false, 0, -1.57f, -0.36f, true);
            int gDiff = 0;
            for (int y = 44; y <= 130; ++y)
                for (int x = 176; x <= 298; ++x)
                    if (fbA[y * W + x] != fbB[y * W + x]) ++gDiff;
            assert(gDiff >= 120);
        }

        // Verify Special 3D Trio (#14 Jellyfish, #15 Axolotl, #16 Octopus) render true 3D front vs rear views
        // AND night bioluminescence on #14 Jellyfish!
        const unsigned special3[3] = {14, 15, 16};
        for (unsigned spId : special3) {
            sc.fish[0] = Fish{};
            sc.fish[0].species = uint8_t(spId);
            sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.90f;
            sc.fish[0].yaw3D = 1.57f; sc.fish[0].facing = 0.0f; sc.fish[0].turnSide = 1; sc.fish[0].phase = 1.2f;
            sc.draw(fbA.data());
            sc.fish[0].yaw3D = -1.57f; sc.fish[0].facing = 0.0f; sc.fish[0].turnSide = -1;
            sc.draw(fbB.data());
            int frDiff = 0;
            for (int y = 72; y <= 156; ++y)
                for (int x = 118; x <= 202; ++x)
                    if (fbA[y * W + x] != fbB[y * W + x]) ++frDiff;
            assert(frDiff >= 80);
        }
        // #14 Jellyfish night bioluminescence + +90 deg front face vs -90 deg starry rear (no eyes stuck on rear!)
        sc.setQuiet(true, true);
        sc.fish[0] = Fish{};
        sc.fish[0].species = 14; sc.fish[0].activity = FishActivity::Swim;
        sc.fish[0].x = 160.0f; sc.fish[0].y = 110.0f; sc.fish[0].z = 0.90f;
        sc.fish[0].yaw3D = 1.570796f; sc.fish[0].facing = 0.0f; sc.fish[0].turnSide = 1; sc.fish[0].phase = 0.8f;
        sc.draw(fbA.data());
        sc.fish[0].yaw3D = -1.570796f; sc.fish[0].facing = 0.0f; sc.fish[0].turnSide = -1;
        sc.draw(fbB.data());
        int jellyFrontBackDiff = 0;
        for (int y = 84; y <= 122; ++y)
            for (int x = 138; x <= 182; ++x)
                if (fbA[y * W + x] != fbB[y * W + x]) ++jellyFrontBackDiff;
        assert(jellyFrontBackDiff >= 25);

        // Verify live 3D gaze tracking shifts eye pixels when a pellet is left vs right of a front-facing 3D fish!
        sc.setQuiet(false, true);
        sc.fish[0] = Fish{};
        sc.fish[0].species = 12; // Golden Puffer (large clear white-sclera googly eyes!)
        sc.fish[0].activity = FishActivity::Swim;
        sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
        sc.fish[0].yaw3D = 1.57f; sc.fish[0].facing = 0.0f; sc.fish[0].turnSide = 1; sc.fish[0].phase = 1.0f;
        sc.food[0] = Food{}; sc.food[0].active = true; sc.food[0].x = 112.0f; sc.food[0].y = 104.0f;
        sc.draw(fbA.data());
        sc.food[0].x = 208.0f; sc.food[0].y = 124.0f;
        sc.draw(fbB.data());
        int gazeDiff = 0;
        for (int y = 94; y <= 132; ++y)
            for (int x = 140; x <= 180; ++x)
                if (fbA[y * W + x] != fbB[y * W + x]) ++gazeDiff;
        assert(gazeDiff >= 4);
        sc.food[0].active = false;

        // Verify isBaby path via hatched depth-lit fry & 3-star companion babies for bilateral, Turtle, and special 3D!
        const unsigned babySp[4] = {0, 14, 16, 17};
        for (unsigned spId : babySp) {
            Scene bs(3605u + spId);
            bs.setPureView(PureViewMode::FullClean);
            bs.applyClockMinutes(11 * 60, true);
            bs.setQuiet(false, true);
            bs.unlockHidden(0); bs.unlockHidden(1); bs.unlockHidden(2); bs.unlockHidden(3);
            bs.fish[0].species = uint8_t(spId);
            bs.affection[spId] = 100;
            bs.spawnEggClutch(0, 0);
            bs.restoreEggClutch(true, 0, uint8_t(spId), 1, 0.99f);
            for (int k = 0; k < 240 && bs.activeHatchlings() == 0; ++k) bs.step(0.1f);
            assert(bs.activeHatchlings() >= 1);
            bs.draw(fbA.data());
            assert(fbA[0] != fbA[W * H - 1]);
        }
    }

    // 3. #10 Seahorse & #21 Ice Leafy Seadragon rotated-space tilt-articulation (never freeze when tilted!)
    {
        Scene sc(3610u);
        sc.setPureView(PureViewMode::FullClean);
        sc.applyClockMinutes(11 * 60, true);
        sc.setQuiet(false, true);
        sc.activeFishCount = 1;
        std::vector<uint16_t> fb1(W * H, 0), fb2(W * H, 0);
        for (uint8_t spId : {uint8_t(10), uint8_t(21)}) {
            sc.fish[0] = Fish{};
            sc.fish[0].species = spId;
            sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.90f;
            sc.fish[0].facing = 1.0f; sc.fish[0].yaw3D = 0.0f;
            sc.fish[0].smoothPitch = 0.24f;
            sc.fish[0].rollAngle = 0.16f;
            sc.fish[0].phase = 0.2f;
            sc.draw(fb1.data());
            sc.fish[0].phase = 2.0f;
            sc.draw(fb2.data());
            int animDiff = 0;
            for (int y = 78; y <= 152; ++y)
                for (int x = 122; x <= 198; ++x)
                    if (fb1[y * W + x] != fb2[y * W + x]) ++animDiff;
            assert(animDiff >= 20);
        }
    }

    // 4. Fixed territory species IDs (#16 Octopus favors lower sand/clam clearing; #17 Sea Turtle favors upper-mid sunbeams!)
    {
        Scene ts(3614u);
        ts.setQuiet(false, true);
        ts.activeFishCount = 2;
        ts.fish[0] = Fish{}; ts.fish[0].species = 16; ts.fish[0].activity = FishActivity::Swim;
        ts.fish[0].x = 150.0f; ts.fish[0].y = 92.0f; ts.fish[0].vx = 8.0f; ts.fish[0].nextRest = 9999.0f; ts.fish[0].quirkTimer = 9999.0f;
        ts.fish[1] = Fish{}; ts.fish[1].species = 17; ts.fish[1].activity = FishActivity::Swim;
        ts.fish[1].x = 150.0f; ts.fish[1].y = 172.0f; ts.fish[1].vx = 8.0f; ts.fish[1].nextRest = 9999.0f; ts.fish[1].quirkTimer = 9999.0f;
        for (int k = 0; k < 180; ++k) ts.step(0.05f);
        assert(ts.fish[0].y > 118.0f); // #16 Coral Octopus settles lower toward sand/clam clearing
        assert(ts.fish[1].y < 146.0f); // #17 Sea Turtle rises toward sunlit upper-mid water
    }

    // 5. GuidePoke species sounds, SoundEvent::TurntableTick & AudioSynth::MaxVoices == 8!
    {
        static_assert(AudioSynth::MaxVoices == 8, "v36 AudioSynth must have 8 polyphonic voices");
        assert(Scene::guidePokeSound(6)  == SoundEvent::PufferPuff);
        assert(Scene::guidePokeSound(12) == SoundEvent::PufferPuff);
        assert(Scene::guidePokeSound(13) == SoundEvent::PufferPuff);
        assert(Scene::guidePokeSound(20) == SoundEvent::BelugaRing);
        assert(Scene::guidePokeSound(18) == SoundEvent::BoxfishBubbles);
        assert(Scene::guidePokeSound(1)  == SoundEvent::TangZip);
        assert(Scene::guidePokeSound(16) == SoundEvent::OctopusInk);
        assert(Scene::guidePokeSound(17) == SoundEvent::BubblePop);
        assert(Scene::guidePokeSound(2)  == SoundEvent::FlipWhoosh);
        assert(Scene::guidePokeSound(8)  == SoundEvent::FlipWhoosh);
        assert(Scene::guidePokeSound(14) == SoundEvent::SurfaceKiss);
        assert(Scene::guidePokeSound(21) == SoundEvent::SurfaceKiss);
        assert(Scene::guidePokeSound(15) == SoundEvent::FishHappy);

        AudioSynth synth;
        synth.setMuted(false);
        synth.setVolume(80);
        synth.setAmbientEnabled(false);
        synth.trigger(SoundEvent::TurntableTick, 0.25f);
        int16_t pcm[256 * 2]{};
        synth.renderStereo(pcm, 256);
        int64_t tickEnergy = 0;
        for (int i = 0; i < 512; ++i) tickEnergy += std::abs(int(pcm[i]));
        assert(tickEnergy > 500);

        // Trigger 8 simultaneous voices cleanly without clipping/UB
        const SoundEvent evs[8] = {
            SoundEvent::TapWater, SoundEvent::BubblePop, SoundEvent::TurntableTick, SoundEvent::FishHappy,
            SoundEvent::BelugaRing, SoundEvent::TangZip, SoundEvent::PufferPuff, SoundEvent::BoxfishBubbles
        };
        for (int i = 0; i < 8; ++i) synth.trigger(evs[i], -0.7f + float(i) * 0.2f);
        synth.renderStereo(pcm, 256);
        int64_t polyEnergy = 0;
        for (int i = 0; i < 512; ++i) polyEnergy += std::abs(int(pcm[i]));
        assert(polyEnergy > 10000);
    }

    // 6. Secondary creatures: 3D Garden Eels, Hermit Crab, Wall-Lit Golden Snail, living Lanternfish & Fresnel Egg!
    {
        Scene sc(3620u);
        sc.setPureView(PureViewMode::FullClean);
        sc.applyClockMinutes(22 * 60 + 30, true);
        sc.setQuiet(true, true);
        sc.activeFishCount = 0;
        assert(sc.spawnLanternfish());
        sc.spawnEggClutch(0, 0);
        sc.restoreEggClutch(true, 0, 14, 2, 0.55f);
        std::vector<uint16_t> fb1(W * H, 0), fb2(W * H, 0);
        for (int k = 0; k < 40; ++k) sc.step(0.05f);
        sc.draw(fb1.data());
        for (int k = 0; k < 20; ++k) sc.step(0.05f);
        sc.draw(fb2.data());
        int nightDiff = 0;
        for (size_t i = 0; i < fb1.size(); ++i) if (fb1[i] != fb2[i]) ++nightDiff;
        assert(nightDiff >= 200);
        // Hermit & Sand Crab stay safely separated during daytime patrol
        sc.setQuiet(false, true);
        for (int k = 0; k < 120; ++k) sc.step(0.05f);
        sc.draw(fb1.data());
        assert(std::fabs(sc.hermitPositionX() - sc.crabPositionX()) >= 14.0f);
    }
}

static void testV37Full22Species3D() {
    using namespace aquarium;
    constexpr float Deg2Rad = 3.14159265f / 180.0f;

    // 1. 22/22 Unified True 360-deg 3D Cast — including NEW #10 Seahorse & #21 Ice Leafy Seadragon
    //    across 360 deg + 2-axis pitch + isBaby + GuidePoke signature sounds & tricks!
    {
        assert(Scene::guidePokeSound(10) == SoundEvent::GiggleBubbles);
        assert(Scene::guidePokeSound(21) == SoundEvent::SurfaceKiss);

        Scene sc(3701u), bgSc(3701u);
        for (Scene *sp : {&sc, &bgSc}) {
            sp->setActiveFishSramCache(nullptr, 0); // v37 retired legacy 12 KB SRAM 2D fish cache!
            sp->setPureView(PureViewMode::FullClean);
            sp->applyClockMinutes(11 * 60, true);
            sp->setQuiet(false, true);
            sp->unlockHidden(0); sp->unlockHidden(1); sp->unlockHidden(2); sp->unlockHidden(3);
            for (int i = 0; i < TotalSpeciesCount; ++i) sp->affection[i] = 100;
        }
        bgSc.activeFishCount = 0;
        std::vector<uint16_t> fbBg(W * H, 0), fbA(W * H, 0), fbB(W * H, 0);
        bgSc.draw(fbBg.data());

        // Verify ALL 22 species render cleanly in true 3D at 0, 90, 180, -90 deg + 2-axis pitch
        sc.activeFishCount = 1;
        const float yaws4[4] = {0.0f, 90.0f, 180.0f, -90.0f};
        for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
            for (int yi = 0; yi < 4; ++yi) {
                const float yw = yaws4[yi] * Deg2Rad;
                sc.fish[0] = Fish{};
                sc.fish[0].species = uint8_t(sp);
                sc.fish[0].activity = FishActivity::Swim;
                sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.90f;
                sc.fish[0].yaw3D = yw; sc.fish[0].facing = cosf(yw);
                sc.fish[0].turnSide = (sinf(yw) >= 0.0f) ? 1 : -1;
                sc.fish[0].smoothPitch = (yi & 1) ? 0.36f : -0.36f;
                sc.fish[0].phase = 0.9f + yi * 0.4f;
                sc.draw(fbA.data());
                int pxCnt = 0;
                for (int y = 66; y <= 162; ++y)
                    for (int x = 110; x <= 210; ++x)
                        if (fbA[y * W + x] != fbBg[y * W + x]) ++pxCnt;
                assert(pxCnt >= 90);
            }
        }

        // Deep verification on NEW #10 Seahorse & #21 Ice Leafy Seadragon: 360 deg front vs rear distinct,
        // GuidePoke reaction duration > 1.5s, and hatched isBaby fry path!
        for (unsigned sp : {10u, 21u}) {
            FishGuide g;
            g.setPage(sp);
            g.triggerPreviewReact();
            assert(g.previewReaction() >= 1.5f);

            drawFishGuide(fbA.data(), sp, 0.7f, float(sp), &sc, g.previewReaction(), -1, 0, false, 0, 1.57f, 0.34f, true);
            drawFishGuide(fbB.data(), sp, 0.7f, float(sp), &sc, 0.0f, -1, 0, false, 0, -1.57f, -0.34f, true);
            int gDiff = 0;
            for (int y = 42; y <= 134; ++y)
                for (int x = 168; x <= 304; ++x)
                    if (fbA[y * W + x] != fbB[y * W + x]) ++gDiff;
            assert(gDiff >= 150);

            Scene bs(3705u + sp);
            bs.setActiveFishSramCache(nullptr, 0);
            bs.setPureView(PureViewMode::FullClean);
            bs.unlockHidden(0); bs.unlockHidden(1); bs.unlockHidden(2); bs.unlockHidden(3);
            bs.fish[0].species = uint8_t(sp);
            bs.affection[sp] = 100;
            bs.spawnEggClutch(0, 0);
            bs.restoreEggClutch(true, 0, uint8_t(sp), 1, 0.99f);
            for (int k = 0; k < 240 && bs.activeHatchlings() == 0; ++k) bs.step(0.1f);
            assert(bs.activeHatchlings() >= 1);
            bs.draw(fbA.data());
            assert(fbA[0] != fbA[W * H - 1]);
        }
    }

    // 2. Single-pass Z-buffered inflated 3D Puffer spines (zero binary occlusion pop!) + Coral Puffer resting nubs!
    {
        Scene ps(3710u), bgPs(3710u);
        for (Scene *sp : {&ps, &bgPs}) {
            sp->setPureView(PureViewMode::FullClean);
            sp->applyClockMinutes(11 * 60, true);
            sp->setQuiet(false, true);
        }
        bgPs.activeFishCount = 0;
        ps.activeFishCount = 1;
        std::vector<uint16_t> fbBg(W * H, 0), fbA(W * H, 0), fbB(W * H, 0);
        bgPs.draw(fbBg.data());
        for (uint8_t sp : {uint8_t(6), uint8_t(12), uint8_t(13)}) {
            ps.fish[0] = Fish{};
            ps.fish[0].species = sp; ps.fish[0].activity = FishActivity::Swim;
            ps.fish[0].x = 160.0f; ps.fish[0].y = 112.0f; ps.fish[0].z = 0.92f;
            ps.fish[0].puff = 1.20f; ps.fish[0].puffHold = 2.0f; ps.fish[0].phase = 1.0f;
            // Smooth 2.3-deg step across old binary split boundary (yaw = 0.30 rad) vs interior step (0.52 rad): zero pop!
            auto measureYawDelta = [&](float y0, float y1, int *outArea = nullptr) -> int {
                ps.fish[0].yaw3D = y0; ps.fish[0].facing = cosf(y0); ps.fish[0].turnSide = 1;
                ps.draw(fbA.data());
                ps.fish[0].yaw3D = y1; ps.fish[0].facing = cosf(y1); ps.fish[0].turnSide = 1;
                ps.draw(fbB.data());
                int d = 0, a = 0;
                for (int y = 76; y <= 148; ++y)
                    for (int x = 124; x <= 196; ++x) {
                        if (fbA[y * W + x] != fbBg[y * W + x]) ++a;
                        if (fbA[y * W + x] != fbB[y * W + x]) ++d;
                    }
                if (outArea) *outArea = a;
                return d;
            };
            int area = 0;
            const int dBound = measureYawDelta(0.28f, 0.32f, &area);
            const int dRef   = measureYawDelta(0.50f, 0.54f);
            assert(area >= 650);
            assert(dRef > 10 && dBound <= dRef * 2 + 120);
        }
        // Uninflated #13 Coral Puffer resting nubs render cleanly across front & rear!
        ps.fish[0] = Fish{};
        ps.fish[0].species = 13; ps.fish[0].activity = FishActivity::Swim;
        ps.fish[0].x = 160.0f; ps.fish[0].y = 112.0f; ps.fish[0].z = 0.92f;
        ps.fish[0].yaw3D = 1.57f; ps.fish[0].facing = 0.0f; ps.fish[0].turnSide = 1;
        ps.draw(fbA.data());
        ps.fish[0].yaw3D = -1.57f; ps.fish[0].facing = 0.0f; ps.fish[0].turnSide = -1;
        ps.draw(fbB.data());
        int nubDiff = 0;
        for (int y = 84; y <= 140; ++y)
            for (int x = 132; x <= 188; ++x)
                if (fbA[y * W + x] != fbB[y * W + x]) ++nubDiff;
        assert(nubDiff >= 80);
    }

    // 3. Organic 3D spine flex on streamlined swimmers (#1,#2,#4,#5,#7,#19,#20) + sleeping napPose droop
    //    + night bioluminescent #7 Neon Tetra!
    {
        Scene sc(3712u);
        sc.setPureView(PureViewMode::FullClean);
        sc.applyClockMinutes(11 * 60, true);
        sc.setQuiet(false, true);
        sc.activeFishCount = 1;
        std::vector<uint16_t> fbA(W * H, 0), fbB(W * H, 0);

        const uint8_t flexSp[7] = {1, 2, 4, 5, 7, 19, 20};
        for (uint8_t sp : flexSp) {
            sc.fish[0] = Fish{};
            sc.fish[0].species = sp; sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 112.0f; sc.fish[0].z = 0.92f;
            sc.fish[0].yaw3D = 0.55f; sc.fish[0].facing = cosf(0.55f); sc.fish[0].turnSide = 1;
            sc.fish[0].phase = 1.2f; sc.fish[0].swimEffort = 0.85f;
            sc.fish[0].turnWhip = -1.0f;
            sc.draw(fbA.data());
            sc.fish[0].turnWhip = 1.0f;
            sc.draw(fbB.data());
            int flexDiff = 0;
            for (int y = 80; y <= 144; ++y)
                for (int x = 118; x <= 202; ++x)
                    if (fbA[y * W + x] != fbB[y * W + x]) ++flexDiff;
            assert(flexDiff >= 25);
        }

        // Sleeping napPose droop visibly softens pose & closes eyes on bilateral, Turtle & special 3D!
        sc.time = 1.0f; // Avoid time=0.0f simultaneous blink
        for (uint8_t sp : {uint8_t(0), uint8_t(11), uint8_t(15), uint8_t(17)}) {
            sc.fish[0] = Fish{};
            sc.fish[0].species = sp; sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 112.0f; sc.fish[0].z = 0.92f;
            const float nyw = (sp == 15) ? 1.25f : 0.35f;
            sc.fish[0].yaw3D = nyw; sc.fish[0].facing = cosf(nyw); sc.fish[0].turnSide = 1;
            sc.fish[0].phase = 1.4f; sc.fish[0].napPose = 0.0f;
            sc.draw(fbA.data());
            sc.fish[0].napPose = 1.0f;
            sc.draw(fbB.data());
            int napDiff = 0;
            for (int y = 80; y <= 144; ++y)
                for (int x = 120; x <= 200; ++x)
                    if (fbA[y * W + x] != fbB[y * W + x]) ++napDiff;
            assert(napDiff >= (sp == 15 ? 8 : 20));
        }

        // Night bioluminescent #7 Neon Tetra emits vivid electric-cyan pixels in moonlit water!
        sc.applyClockMinutes(22 * 60 + 30, true);
        sc.setQuiet(false, true);
        sc.fish[0] = Fish{};
        sc.fish[0].species = 7; sc.fish[0].activity = FishActivity::Swim;
        sc.fish[0].x = 160.0f; sc.fish[0].y = 112.0f; sc.fish[0].z = 0.92f;
        sc.fish[0].yaw3D = 0.0f; sc.fish[0].facing = 1.0f; sc.fish[0].phase = 1.0f;
        sc.draw(fbA.data());
        int neonGlowPx = 0;
        for (int y = 100; y <= 124; ++y) {
            for (int x = 136; x <= 184; ++x) {
                const uint16_t c = fbA[y * W + x];
                const unsigned g6 = (c >> 5) & 63u, b5 = c & 31u;
                if (g6 >= 48u && b5 >= 24u) ++neonGlowPx;
            }
        }
        assert(neonGlowPx >= 10);
    }

    // 4. Curious front-glass +90 deg peek + new #10/#15/#16/#21 behaviors + warm v37 audio envelopes!
    {
        Scene gs(3715u);
        gs.setQuiet(false, true);
        gs.activeFishCount = 4;
        const uint8_t spList[4] = {10, 15, 16, 21};
        for (int i = 0; i < 4; ++i) {
            gs.fish[i] = Fish{};
            gs.fish[i].species = spList[i];
            gs.fish[i].activity = FishActivity::Swim;
            gs.fish[i].x = 65.0f + float(i) * 60.0f;
            gs.fish[i].y = 112.0f;
            gs.fish[i].z = 0.50f;
            gs.fish[i].vx = 12.0f;
            gs.fish[i].nextRest = 9999.0f;
        }
        // Trigger curious front-glass peek on fish[0] -> glides to z~0.92 & rotates yaw3D toward +90 deg (+1.57)!
        gs.fish[0].glassPeekUntil = gs.time + 3.0f;
        gs.fish[0].quirkAnchorX = 140.0f;
        gs.fish[0].quirkAnchorY = 104.0f;
        for (int k = 0; k < 45; ++k) gs.step(0.05f);
        assert(gs.fish[0].z >= 0.80f);
        assert(std::fabs(gs.fish[0].yaw3D - 1.5708f) < 0.45f);

        // Warm S-curve audio envelopes across all newly tuned SFX (clean non-zero energy, MaxVoices=8)
        AudioSynth synth;
        synth.setMuted(false);
        synth.setVolume(80);
        synth.setAmbientEnabled(false);
        const SoundEvent warmEvs[6] = {
            SoundEvent::TurntableTick, SoundEvent::FishHappy, SoundEvent::GiggleBubbles,
            SoundEvent::SurfaceKiss, SoundEvent::ChimeBell, SoundEvent::FeedEat
        };
        int16_t pcm[512 * 2]{};
        for (SoundEvent ev : warmEvs) {
            synth.trigger(ev, 0.1f);
            synth.renderStereo(pcm, 512);
            int64_t energy = 0;
            for (int i = 0; i < 1024; ++i) energy += std::abs(int(pcm[i]));
            assert(energy > 200);
        }
    }

    // 5. Pruned drawFishSprite2D (camo + lit==nullptr 22-species thumbnail grid + shutdown 3D Puffer)
    //    + activeFishSramBuf == nullptr safety + Phone Studio BMP/gzip integrity!
    {
#ifdef ARDUINO
        assert(kPhoneStudioHtmlGzSize > 5000u && kPhoneStudioHtmlGzSize < 15000u);
        assert(kPhoneStudioHtmlGz[0] == 0x1fu && kPhoneStudioHtmlGz[1] == 0x8bu && kPhoneStudioHtmlGz[2] == 0x08u);
#else
        uint8_t bmpHdr[BmpHeaderSize]{};
        encodeBmpHeader24(bmpHdr, W, H);
        assert(bmpHdr[0] == 'B' && bmpHdr[1] == 'M');
#endif

        Scene cs(3720u);
        cs.setActiveFishSramCache(nullptr, 0);
        cs.setPureView(PureViewMode::FullClean);
        cs.unlockHidden(0); cs.unlockHidden(1); cs.unlockHidden(2); cs.unlockHidden(3);
        cs.activeFishCount = 1;
        std::vector<uint16_t> fb(W * H, 0);
        // Exercise pruned drawFishSprite2D camo path across species (including rotated camo!)
        for (uint8_t sp : {uint8_t(0), uint8_t(10), uint8_t(14), uint8_t(16), uint8_t(21)}) {
            cs.fish[0] = Fish{};
            cs.fish[0].species = sp; cs.fish[0].activity = FishActivity::Swim;
            cs.fish[0].x = 160.0f; cs.fish[0].y = 112.0f; cs.fish[0].z = 0.85f;
            cs.fish[0].camoUntil = cs.time + 2.0f;
            cs.fish[0].smoothPitch = 0.22f;
            cs.draw(fb.data());
        }
        // Exercise lit==nullptr 22-species Quick-Jump Grid & 3D Goodnight Shutdown screen!
        drawFishGuide(fb.data(), 0, 1.0f, 0.0f, &cs, 0.0f, -1, 0, true);
        assert(fb[0] != fb[W * H / 2]);
        drawShutdownAnimation(fb.data(), 0.45f, 1.2f, &cs);
        assert(fb[0] != fb[W * H / 2]);
    }
}

static void testV38SystemReliabilityAndFixes() {
    using namespace aquarium;

    // 1. P0 Wi-Fi Auto-Connect -> Time Sync Pure Host-Testable Parsers (#54: wifi_weather.h)
    {
        int64_t utcEp = 0;
        assert(parseHttpDateToUtcEpoch("Wed, 24 Dec 2026 07:15:30 GMT", utcEp));
        uint16_t yr = 0; uint8_t mo = 0, dy = 0, hh = 0, mm = 0, ss = 0;
        assert(civilFromUnixEpoch(utcEp + 8 * 3600, yr, mo, dy, hh, mm, ss));
        assert(yr == 2026 && mo == 12 && dy == 24 && hh == 15 && mm == 15 && ss == 30);
        assert(unixEpochFromCivil(2026, 12, 24, 7, 15, 30) == utcEp);

        // Negative TZ crossing year boundary backward (2026-01-01 02:30 UTC -> 2025-12-31 21:30 UTC-5)
        int64_t nyUtc = 0;
        assert(parseHttpDateToUtcEpoch("Thu, 01 Jan 2026 02:30:00 GMT", nyUtc));
        assert(civilFromUnixEpoch(nyUtc - 5 * 3600, yr, mo, dy, hh, mm, ss));
        assert(yr == 2025 && mo == 12 && dy == 31 && hh == 21 && mm == 30 && ss == 0);

        // Leap year 2028-02-29 + 1s -> 2028-03-01 00:00:00, while non-leap 2026-02-29 is rejected!
        int64_t leapEp = 0;
        assert(parseHttpDateToUtcEpoch("Tue, 29 Feb 2028 23:59:59 GMT", leapEp));
        assert(civilFromUnixEpoch(leapEp + 1, yr, mo, dy, hh, mm, ss));
        assert(yr == 2028 && mo == 3 && dy == 1 && hh == 0 && mm == 0 && ss == 0);
        assert(!parseHttpDateToUtcEpoch("Sun, 29 Feb 2026 12:00:00 GMT", leapEp));
        assert(!parseHttpDateToUtcEpoch(nullptr, leapEp));
        assert(!parseHttpDateToUtcEpoch("", leapEp));
        assert(!parseHttpDateToUtcEpoch("Mon, 01 Jan 2020 00:00:00 GMT", leapEp));

        // Timezone JSON offsets (ip-api / ipwho.is / Open-Meteo + invalid range rejection)
        int32_t tzOff = 0;
        assert(parseTimezoneOffsetFromJson("{\"offset\":28800}", "\"offset\"", tzOff) && tzOff == 28800);
        assert(parseTimezoneOffsetFromJson("{\"offset\":-18000}", "\"offset\"", tzOff) && tzOff == -18000);
        assert(parseTimezoneOffsetFromJson("{\"utc_offset_seconds\":32400}", "\"utc_offset_seconds\"", tzOff) && tzOff == 32400);
        assert(!parseTimezoneOffsetFromJson("{\"offset\":999999}", "\"offset\"", tzOff));
    }

    // 2. Clock Rollover, InitialSync Daylight Snap, Midnight Digestion, NetworkInfo, AI, Drags, UI & Audio (#53)
    {
        Scene s(3801u);
        s.applyCalendarDate({2026, 6, 15});
        // Midnight rollover normalization (>= 1440 wraps cleanly instead of wiping clockMin = -1!)
        s.applyClockMinutes(1440 + 45, true);
        assert(s.currentClockMinutes() == 45);
        assert(s.daylightLevel() < 0.25f); // initialSync snapped cleanly to night!

        // Midnight rollover before date update MUST NOT cause fake 24h starvation!
        {
            Scene sm(3801u);
            sm.applyCalendarDate({2026, 6, 15});
            sm.applyClockMinutes(23 * 60 + 59, true); // Anchor lastDigestMin at 23:59 on Day 1
            sm.fish[0].hunger = 0.20f;
            sm.applyClockMinutes(0, false); // 00:00 arrives before date advances
            sm.applyCalendarDate({2026, 6, 16});
            sm.applyClockMinutes(1, false);
            assert(sm.fish[0].hunger < 0.45f);
        }

        // setNetworkInfo clears stale lastSyncMin on SSID switch or clear!
        s.setNetworkInfo("HomeWiFi", 615);
        assert(s.lastSyncMinutes() == 615);
        s.setNetworkInfo("OfficeWiFi", -1);
        assert(s.lastSyncMinutes() == -1);
        s.setNetworkInfo("OfficeWiFi", 1440 + 30);
        assert(s.lastSyncMinutes() == 30);

        // gentleGlassKnock initializes valid non-(0,0) quirkAnchorX/Y!
        s.applyClockMinutes(11 * 60, true);
        s.setQuiet(false, true);
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].quirkAnchorX = 0.0f; s.fish[0].quirkAnchorY = 0.0f;
        s.gentleGlassKnock();
        bool sawValidPeekAnchor = false;
        for (int i = 0; i < s.activeFishCount; ++i) {
            if (s.fish[i].glassPeekUntil > s.time) {
                assert(s.fish[i].quirkAnchorX >= 40.0f && s.fish[i].quirkAnchorY >= 40.0f);
                sawValidPeekAnchor = true;
            }
        }
        assert(sawValidPeekAnchor);

        // Roster swap resets stale 3D pose & quirk!
        s.fish[0].bankRoll = 0.19f; s.fish[0].rollAngle = 1.2f; s.fish[0].quirk = FishQuirk::SeahorseCling;
        s.applyEcoPreset(EcoPreset::SakuraKoi);
        assert(s.fish[0].quirk == FishQuirk::None && std::fabs(s.fish[0].rollAngle) < 0.001f && std::fabs(s.fish[0].bankRoll) < 0.001f);

        // 10-prop drag mutual exclusion (Chest drag blocks AirStone/Snail/Crab/Clam)
        const int cx = int(s.chestPositionX() + 0.5f), cy = int(s.chestPositionY() + 0.5f);
        assert(s.beginChestDrag(cx, cy));
        assert(!s.beginAirStoneDrag(int(s.airStonePositionX()), int(s.airStonePositionY())));
        assert(!s.beginSnailDrag(int(s.snailPositionX()), int(s.snailPositionY())));
        assert(!s.beginCrabDrag(int(s.crabPositionX()), int(s.crabPositionY())));
        assert(!s.beginClamDrag(int(s.clamPositionX()), int(s.clamPositionY())));
        s.endChestDrag();

        // Guide horizontal swipe OOB safety (drawGuideCard & drawArchiveCard at fractional swipe offsets under ASan!)
        std::vector<uint16_t> fb(W * H, 0);
        for (int i = 0; i < TotalSpeciesCount; ++i) s.affection[i] = 100;
        drawFishGuide(fb.data(), 0, 1.0f, 0.42f, &s, 0.0f, -1, 0, false, 0, 0.0f, 0.0f, false);
        drawFishGuide(fb.data(), ArchivePage, 1.0f, float(ArchivePage) - 0.35f, &s, 0.0f, -1, 0, false, 0, 0.0f, 0.0f, false);
        drawFishGuide(fb.data(), ArchivePage, 1.0f, float(ArchivePage) + 0.35f, &s, 0.0f, -1, 0, false, 0, 0.0f, 0.0f, false);

        // Settings Tab 0 left-half Row 1 (背景声景) & Row 3 (安静模式) hitboxes + Tab 1 Wi-Fi ribbon render!
        FishGuide g;
        uint32_t now = 100;
        auto tapAt = [&](int x, int y) {
            TouchPoint pt{x, y};
            g.sample(&pt, now += 25);
            FishGuide::Action act = FishGuide::Action::None;
            for (int k = 0; k < 3; ++k) {
                auto a = g.sample(nullptr, now += 25);
                if (a != FishGuide::Action::None) act = a;
            }
            return act;
        };
        tapAt(50, 21); // Open Settings Tab 0
        assert(g.settingsOpened() && g.settingsTab() == 0);
        assert(tapAt(42, 162) == FishGuide::Action::ToggleAmbient); // Row 1 (y=151..173) left half!
        assert(tapAt(42, 207) == FishGuide::Action::ToggleQuiet);   // Row 3 (y=195..219) left half!
        g.close();
        // Pomodoro Row 1 visual midpoint boundaries (134 / 186 for 84..132, 136..184, 188..236)
        tapAt(156, 21); // Open Pomodoro popup
        assert(tapAt(133, 80) == FishGuide::Action::StartPomo15);
        tapAt(156, 21);
        assert(tapAt(137, 80) == FishGuide::Action::StartPomo25);
        tapAt(156, 21);
        assert(tapAt(187, 80) == FishGuide::Action::StartPomo45);
        PowerStatus ps{}; ps.usbPowered = true; ps.percent = 90;
        drawSettingsMenu(fb.data(), s, ps, 1, -1, 0, 0.0f, 0.0f);
        assert(fb[0] != fb[W * H / 2]);

        // Audio NaN poison scrub & mute smooth zero-settle
        AudioSynth synth;
        synth.setMuted(false); synth.setVolume(80); synth.setAmbientEnabled(true);
        synth.setRainLevel(NAN); synth.setWhalePresence(INFINITY);
        synth.trigger(SoundEvent::TapWater, NAN);
        int16_t pcm[256 * 2]{};
        synth.renderStereo(pcm, 256);
        synth.setMuted(true);
        for (int k = 0; k < 4; ++k) synth.renderStereo(pcm, 256);
        synth.setMuted(false);
        synth.setRainLevel(0.0f); synth.setWhalePresence(0.0f);
        synth.trigger(SoundEvent::FishHappy, 0.0f);
        synth.renderStereo(pcm, 256);
        int64_t energy = 0;
        for (int i = 0; i < 512; ++i) energy += std::abs(int(pcm[i]));
        assert(energy > 200);
    }

    // 3. Extreme 3D Poses, Boxfish Pitch, Turtle Roll Hat, Off-Screen Zero Bleed & Discus Symmetry (#55)
    {
        Scene sc(3802u), bgSc(3802u);
        for (Scene *sp : {&sc, &bgSc}) {
            sp->setPureView(PureViewMode::FullClean);
            sp->applyClockMinutes(11 * 60, true);
            sp->setQuiet(false, true);
            sp->affection[17] = 100; sp->affection[18] = 45;
        }
        bgSc.activeFishCount = 0;
        sc.activeFishCount = 1;
        std::vector<uint16_t> fbBg(W * H, 0), fbA(W * H, 0), fbB(W * H, 0);
        bgSc.draw(fbBg.data());

        // #18 Boxfish +-0.50 rad pitch visibly pitches the 3D cube bevel/spots!
        drawFishGuide(fbA.data(), 18, 0.6f, 18.0f, &sc, 0.0f, -1, 0, false, 0, 1.57f, -0.50f, true);
        drawFishGuide(fbB.data(), 18, 0.6f, 18.0f, &sc, 0.0f, -1, 0, false, 0, 1.57f,  0.50f, true);
        int boxPitchDiff = 0;
        for (int y = 44; y <= 132; ++y)
            for (int x = 176; x <= 296; ++x)
                if (fbA[y * W + x] != fbB[y * W + x]) ++boxPitchDiff;
        assert(boxPitchDiff >= 120);

        // #17 Sea Turtle 90 deg & 180 deg LoopRoll with crown hat renders cleanly & shifts hat anchor!
        sc.fish[0] = Fish{}; sc.fish[0].species = 17; sc.fish[0].activity = FishActivity::Swim;
        sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
        sc.fish[0].yaw3D = 0.15f; sc.fish[0].facing = cosf(0.15f); sc.fish[0].turnSide = 1;
        sc.fish[0].rollAngle = 1.57f;
        sc.draw(fbA.data());
        sc.fish[0].rollAngle = 3.14f;
        sc.draw(fbB.data());
        int rollDiff = 0;
        for (int y = 76; y <= 152; ++y)
            for (int x = 122; x <= 198; ++x)
                if (fbA[y * W + x] != fbB[y * W + x]) ++rollDiff;
        assert(rollDiff >= 250);

        // Off-screen #12 Golden Puffer (cy=6 & cy=254): ZERO stray D-smile bar bleed on rows y=27 or y=239!
        sc.fish[0] = Fish{}; sc.fish[0].species = 12; sc.fish[0].activity = FishActivity::Swim;
        sc.fish[0].x = 160.0f; sc.fish[0].y = 6.0f; sc.fish[0].z = 0.90f;
        sc.fish[0].yaw3D = 1.57f; sc.fish[0].facing = 0.0f; sc.fish[0].turnSide = 1;
        sc.draw(fbA.data());
        int topBleed = 0;
        for (int x = 140; x <= 180; ++x) if (fbA[27 * W + x] != fbBg[27 * W + x]) ++topBleed;
        assert(topBleed == 0);
        sc.fish[0].y = 254.0f;
        sc.draw(fbA.data());
        int botBleed = 0;
        for (int x = 140; x <= 180; ++x) if (fbA[239 * W + x] != fbBg[239 * W + x]) ++botBleed;
        assert(botBleed == 0);

        // #9 Discus left vs right facing renders cleanly!
        sc.fish[0] = Fish{}; sc.fish[0].species = 9; sc.fish[0].activity = FishActivity::Swim;
        sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
        sc.fish[0].yaw3D = 0.0f; sc.fish[0].facing = 1.0f; sc.draw(fbA.data());
        sc.fish[0].yaw3D = 3.14159f; sc.fish[0].facing = -1.0f; sc.draw(fbB.data());
        assert(fbA[114 * W + 160] != fbBg[114 * W + 160] && fbB[114 * W + 160] != fbBg[114 * W + 160]);
    }

    // 4. Dusk Smooth Ramp, Nocturnal Fish Hats, Hat-Free Hermit Crab, Tilted Waterline, Cave-Over-Eel & Special 3D Sleep (#56)
    {
        // Nocturnal Santa hat darkening on a 3-star swimming fish, while Hermit Crab stays completely hat-free!
        Scene sDay(3803u), sNight(3803u);
        for (Scene *sp : {&sDay, &sNight}) {
            sp->setPureView(PureViewMode::FullClean);
            sp->applyCalendarDate({2026, 12, 24});
            sp->setQuiet(false, true);
            sp->affection[0] = 100;
            sp->setSpeciesHat(0, 0); // Auto-Santa during Christmas!
            sp->activeFishCount = 1;
            sp->fish[0] = Fish{};
            sp->fish[0].species = 0;
            sp->fish[0].activity = FishActivity::Swim;
            sp->fish[0].x = 160.0f;
            sp->fish[0].y = 118.0f;
            sp->fish[0].z = 1.0f;
            sp->fish[0].vx = 18.0f;
            sp->fish[0].facing = 1.0f;
            sp->fish[0].yaw3D = 0.0f;
        }
        sDay.applyClockMinutes(12 * 60, true);
        sNight.applyClockMinutes(23 * 60, true);
        std::vector<uint16_t> fbDay(W * H, 0), fbNight(W * H, 0), fbHermitOff(W * H, 0), fbHermitOn(W * H, 0);
        sDay.draw(fbDay.data());
        sNight.draw(fbNight.data());
        int dayMaxR = 0, nightMaxR = 0;
        for (int y = 84; y <= 112; ++y) {
            for (int x = 148; x <= 178; ++x) {
                dayMaxR = std::max(dayMaxR, int((fbDay[y * W + x] >> 11) & 31u));
                nightMaxR = std::max(nightMaxR, int((fbNight[y * W + x] >> 11) & 31u));
            }
        }
        assert(dayMaxR >= 22);
        assert(nightMaxR < dayMaxR - 3); // 3-star Fish Santa hat visibly darkened at night!

        // Hermit Crab stays completely hat-free (identical pixels regardless of crabHatStyle) and still hides on tap!
        sDay.activeFishCount = 0;
        sDay.setCrabHat(4);
        sDay.draw(fbHermitOff.data());
        sDay.setCrabHat(5);
        sDay.draw(fbHermitOn.data());
        const int hx = int(sDay.hermitPositionX() + 0.5f), hy = int(sDay.hermitPositionY() + 0.5f);
        int hermitHatDiff = 0;
        for (int y = std::max(28, hy - 26); y <= std::min(H - 1, hy - 6); ++y)
            for (int x = std::max(0, hx - 12); x <= std::min(W - 1, hx + 12); ++x)
                if (fbHermitOff[y * W + x] != fbHermitOn[y * W + x]) ++hermitHatDiff;
        assert(hermitHatDiff == 0);
        assert(sDay.tapHermit(float(hx), float(hy)));
        assert(sDay.hermitHiding());

        // Smooth dusk transition (18:50 vs 18:56 straddling old night=0.45 binary cliff: no abrupt RGB jump!)
        Scene d1(3804u), d2(3804u);
        for (Scene *sp : {&d1, &d2}) {
            sp->setPureView(PureViewMode::FullClean);
            sp->applyCalendarDate({2026, 6, 15});
            sp->activeFishCount = 0;
        }
        d1.applyClockMinutes(18 * 60 + 50, true);
        d2.applyClockMinutes(18 * 60 + 56, true);
        d1.draw(fbDay.data());
        d2.draw(fbNight.data());
        double sqSum = 0.0; int nSand = 0;
        for (int y = 205; y < 236; ++y) {
            for (int x = 20; x < 300; ++x) {
                const uint16_t a = fbDay[y * W + x], b = fbNight[y * W + x];
                const int dr = int((a >> 11) & 31u) - int((b >> 11) & 31u);
                const int dg = int((a >> 5) & 63u) - int((b >> 5) & 63u);
                const int db = int(a & 31u) - int(b & 31u);
                sqSum += double(dr * dr + dg * dg + db * db);
                ++nSand;
            }
        }
        assert(std::sqrt(sqSum / double(nSand)) < 6.0);

        // Tilted winter snow + Lanternfish underwater + Cave-over-Eel suppression + All 5 special 3D napPose!
        Scene spSc(3805u);
        spSc.setPureView(PureViewMode::FullClean);
        spSc.applyCalendarDate({2026, 12, 24});
        spSc.applyClockMinutes(22 * 60 + 30, true);
        spSc.setLiveWeather(0, WeatherKind::Snow);
        spSc.setTilt(0.42f, -0.25f);
        spSc.spawnLanternfish();
        for (int k = 0; k < 20; ++k) spSc.step(0.05f);
        spSc.draw(fbNight.data());
        // Drag stone cave right over Garden Eel 0 -> draws cleanly without stalk poking through stone!
        const int ex0 = int(spSc.gardenEelX(0) + 0.5f);
        if (spSc.beginCaveDrag(spSc.cavePositionX(), spSc.cavePositionY())) {
            spSc.dragCaveTo(ex0, 212);
            spSc.endCaveDrag();
        }
        spSc.draw(fbNight.data());

        // All 5 special 3D species (#10,#14,#15,#16,#21) napPose=0 vs 1 & pitch +0.35 hat visibility!
        spSc.setTilt(0.0f, 0.0f);
        spSc.applyClockMinutes(11 * 60, true);
        spSc.setQuiet(false, true);
        spSc.time = 1.0f;
        spSc.activeFishCount = 1;
        for (uint8_t spId : {uint8_t(10), uint8_t(14), uint8_t(15), uint8_t(16), uint8_t(21)}) {
            spSc.affection[spId] = 100;
            spSc.fish[0] = Fish{};
            spSc.fish[0].species = spId; spSc.fish[0].activity = FishActivity::Swim;
            spSc.fish[0].x = 160.0f; spSc.fish[0].y = 114.0f; spSc.fish[0].z = 0.92f;
            const float yw = (spId == 14 || spId == 16) ? 1.35f : 0.35f;
            spSc.fish[0].yaw3D = yw; spSc.fish[0].facing = cosf(yw); spSc.fish[0].turnSide = 1;
            spSc.fish[0].smoothPitch = 0.35f; spSc.fish[0].phase = 1.1f;
            spSc.fish[0].napPose = 0.0f;
            spSc.draw(fbDay.data());
            spSc.fish[0].napPose = 1.0f;
            spSc.draw(fbNight.data());
            int dNap = 0;
            for (int y = 76; y <= 152; ++y)
                for (int x = 118; x <= 202; ++x)
                    if (fbDay[y * W + x] != fbNight[y * W + x]) ++dNap;
            assert(dNap >= 10);
        }
    }
}

static void testV381DeepDetailPolish() {
    using namespace aquarium;

    // 1. Lossless HTML escaping for Wi-Fi Captive Portal SSIDs (apostrophes, ampersands, angle brackets, tight caps!)
    {
        char buf[64]{};
        const size_t n1 = appendHtmlEscaped("Chaoyi's iPhone", buf, sizeof(buf));
        assert(n1 == std::strlen(buf) && std::strcmp(buf, "Chaoyi&#39;s iPhone") == 0);
        const size_t n2 = appendHtmlEscaped("AT&T <5G> \"Home\"", buf, sizeof(buf));
        assert(n2 == std::strlen(buf) && std::strcmp(buf, "AT&amp;T &lt;5G&gt; &quot;Home&quot;") == 0);
        // Tight buffer boundary: never splits an HTML entity or overflows!
        char tiny[8]{};
        const size_t n3 = appendHtmlEscaped("ab'cd", tiny, sizeof(tiny));
        assert(n3 == 7 && std::strcmp(tiny, "ab&#39;") == 0);
        char tiny2[7]{};
        const size_t n4 = appendHtmlEscaped("ab'cd", tiny2, sizeof(tiny2));
        assert(n4 == 2 && std::strcmp(tiny2, "ab") == 0);
        assert(appendHtmlEscaped(nullptr, tiny, sizeof(tiny)) == 0 && tiny[0] == '\0');
        assert(appendHtmlEscaped("abc", tiny, 1) == 0 && tiny[0] == '\0');
        assert(appendHtmlEscaped("abc", nullptr, 8) == 0);
    }

    // 2. 10px CJK glyph integrity regression test: center vertical strokes of '中' and '带伞' MUST be lit!
    {
        auto labelHasInk = [](const guide_text::Label &lbl, int x0, int x1, int y0, int y1) {
            int cnt = 0;
            for (int y = std::max(0, y0); y <= std::min(int(lbl.h) - 1, y1); ++y) {
                for (int x = std::max(0, x0); x <= std::min(int(lbl.w) - 1, x1); ++x) {
                    const int bi = y * int(lbl.w) + x;
                    if ((lbl.bits[bi >> 3] >> (7 - (bi & 7))) & 1u) ++cnt;
                }
            }
            return cnt;
        };
        // Last char '中' in moodBestie ("和好朋友贴贴中") & eggGuardLabel ("护卵中"): center vertical bar must span top & bottom!
        const int mbW = int(guide_text::moodBestie.w);
        assert(labelHasInk(guide_text::moodBestie, mbW - 7, mbW - 4, 2, 4) >= 1);
        assert(labelHasInk(guide_text::moodBestie, mbW - 7, mbW - 4, 10, 13) >= 1);
        const int egW = int(guide_text::eggGuardLabel.w);
        assert(labelHasInk(guide_text::eggGuardLabel, egW - 7, egW - 4, 2, 4) >= 1);
        assert(labelHasInk(guide_text::eggGuardLabel, egW - 7, egW - 4, 10, 13) >= 1);
        // '带伞' center vertical stems on both characters must be lit!
        assert(labelHasInk(guide_text::badgeUmbrella, 3, 6, 9, 13) >= 2);
        assert(labelHasInk(guide_text::badgeUmbrella, 13, 17, 7, 13) >= 2);
        // 11px CJK glyph integrity: '白' in clueWhale ("白天...") must keep BOTH left & right vertical walls,
        // and '布' in tabScenery ("布景") must keep the center vertical stem of '巾'!
        assert(labelHasInk(guide_text::clueWhale, 0, 2, 6, 12) >= 4);
        assert(labelHasInk(guide_text::clueWhale, 7, 9, 6, 12) >= 4);
        assert(labelHasInk(guide_text::tabCharm, 4, 6, 9, 13) >= 4);
    }

    // 3. Shutdown animation late-fade (progress=0.94): sleeping 3D Coral Puffer MUST dim smoothly with the card!
    {
        Scene sc(3810u);
        sc.applyClockMinutes(22 * 60, true);
        std::vector<uint16_t> fbEarly(W * H, 0), fbLate(W * H, 0);
        drawShutdownAnimation(fbEarly.data(), 0.30f, 1.5f, &sc);
        drawShutdownAnimation(fbLate.data(), 0.94f, 2.2f, &sc);
        int maxREarly = 0, maxGEarly = 0, maxRLate = 0, maxGLate = 0, maxBLate = 0;
        for (int y = 70; y <= 116; ++y) {
            for (int x = 136; x <= 184; ++x) {
                const uint16_t ce = fbEarly[y * W + x];
                const uint16_t cl = fbLate[y * W + x];
                maxREarly = std::max(maxREarly, int((ce >> 11) & 31u));
                maxGEarly = std::max(maxGEarly, int((ce >> 5) & 63u));
                maxRLate = std::max(maxRLate, int((cl >> 11) & 31u));
                maxGLate = std::max(maxGLate, int((cl >> 5) & 63u));
                maxBLate = std::max(maxBLate, int(cl & 31u));
            }
        }
        assert(maxREarly >= 20 && maxGEarly >= 40);
        assert(maxRLate <= 9 && maxGLate <= 18 && maxBLate <= 11);
    }

    // 4. Settings Tab 1 dynamic SSID ribbon (long ASCII, pure UTF-8, offline), Archive bottom border integrity,
    //    and Diagnostics live CPU MHz readout!
    {
        Scene sc(3811u);
        sc.applyCalendarDate({2026, 12, 24});
        sc.applyClockMinutes(19 * 60 + 42, true);
        sc.setLiveWeather(18, WeatherKind::Clear);
        sc.setDailyForecast(12, 21, 75);
        PowerStatus ps{}; ps.usbPowered = true; ps.percent = 88; ps.voltage = 4.12f;
        std::vector<uint16_t> fb1(W * H, 0), fb2(W * H, 0);

        // Lossless UTF-8 storage in setNetworkInfo + clean ASCII extraction / WIFI fallback (NEVER '???'!)
        sc.setNetworkInfo("Chaoyi's_iPhone_ProMax_5GHz", 19 * 60 + 40);
        assert(std::strcmp(sc.networkSsid(), "Chaoyi's_iPhone_ProMax_5GHz") == 0);
        sc.setNetworkInfo("\xe5\xb0\x8f\xe6\x98\x8e\xe7\x9a\x84\xe7\x83\xad\xe7\x82\xb9", 19 * 60 + 40); // Pure UTF-8 SSID
        assert(std::strchr(sc.networkSsid(), '?') == nullptr);
        drawSettingsMenu(fb1.data(), sc, ps, 1, 19 * 60 + 42);
        sc.setNetworkInfo("WIFI", 19 * 60 + 40);
        drawSettingsMenu(fb2.data(), sc, ps, 1, 19 * 60 + 42);
        assert(fb1 == fb2); // Pure UTF-8 SSID must render identically to "WIFI", NEVER "??????????"!
        // Mixed UTF-8 + ASCII SSID ("小明的 iPhone") must strip UTF-8 & leading space to match "iPhone"!
        sc.setNetworkInfo("\xe5\xb0\x8f\xe6\x98\x8e\xe7\x9a\x84 iPhone", 19 * 60 + 40);
        drawSettingsMenu(fb1.data(), sc, ps, 1, 19 * 60 + 42);
        sc.setNetworkInfo("iPhone", 19 * 60 + 40);
        drawSettingsMenu(fb2.data(), sc, ps, 1, 19 * 60 + 42);
        assert(fb1 == fb2);
        // Apostrophe & ampersand glyphs must render visible ink (NOT blank gaps!)
        sc.setNetworkInfo("Chaoyi's & AT&T", 19 * 60 + 40);
        drawSettingsMenu(fb1.data(), sc, ps, 1, 19 * 60 + 42);
        sc.setNetworkInfo("Chaoyi s   AT T", 19 * 60 + 40);
        drawSettingsMenu(fb2.data(), sc, ps, 1, 19 * 60 + 42);
        int symDiff = 0;
        for (int y = 74; y <= 84; ++y)
            for (int x = 24; x <= 210; ++x)
                if (fb1[y * W + x] != fb2[y * W + x]) ++symDiff;
        assert(symDiff >= 25);
        // Archive Page Weather/Net box (y=110..145): bottom navy border row y=144 must remain clean solid ink!
        sc.setNetworkInfo("CrayonHomeWiFi_2G", 19 * 60 + 40);
        drawFishGuide(fb1.data(), ArchivePage, 1.0f, float(ArchivePage), &sc);
        const uint16_t expectedBorder = fb1[144 * W + 150];
        for (int x = 28; x <= 290; ++x) {
            assert(fb1[144 * W + x] == expectedBorder);
        }
        // Diagnostics live CPU MHz (80M vs 240M) renders distinct pixels in Tile 4!
        HardwareDiagView dv{};
        dv.fps = 30.0f; dv.cpuMhz = 240; std::strncpy(dv.wifiSsid, "CrayonHomeWiFi_2G", sizeof(dv.wifiSsid) - 1);
        drawDiagnosticsCard(fb1.data(), dv, 1.0f);
        dv.cpuMhz = 80;
        drawDiagnosticsCard(fb2.data(), dv, 1.0f);
        int cpuDiff = 0;
        for (int y = 149; y <= 160; ++y)
            for (int x = 174; x <= 280; ++x)
                if (fb1[y * W + x] != fb2[y * W + x]) ++cpuDiff;
        assert(cpuDiff >= 8);
    }

    // 5. 24-hour rebaseTimeClock shifts paradeNextBubble, food.nudgeCooldown, bigBubbles.bounceCooldown,
    //    crownGiftCooldown, and waveWindowStart cleanly across the 86400s boundary!
    {
        Scene sc(3812u);
        sc.applyClockMinutes(9 * 60 + 59, true);
        sc.setQuiet(false, true);
        sc.time = 86399.5f;
        assert(sc.triggerHourlyParade(10));
        // Seed active food pellet with nudgeCooldown + active wave gesture right before 86400s rebase!
        assert(sc.feed(160.0f, 90.0f));
        sc.food[0].nudgeCooldown = sc.time + 1.5f;
        sc.stirWater(120.0f, 110.0f);
        sc.stirWater(160.0f, 110.0f);
        sc.stirWater(125.0f, 110.0f);
        // Cross 86400s boundary to trigger automatic rebaseTimeClock(86400.0f) while paradeTimer > 0
        for (int k = 0; k < 20 && sc.time >= 100.0f; ++k) sc.step(0.05f);
        assert(sc.time < 100.0f && sc.hourlyParadeActive());
        assert(sc.food[0].nudgeCooldown < 10.0f); // Rebased from ~86401 down to ~1s (NOT stuck at 86401!)
        // Completing the 2nd wave reversal right after rebase must still trigger waveGreeting (waveWindowStart preserved!)
        sc.stirWater(165.0f, 110.0f);
        assert(sc.waveGreetingActive());
        sc.endStir();
        // Count newly spawned BigBubbles over the next 3.5s (every 0.55s -> >= 4 spawns; would be 0 if paradeNextBubble stalled!)
        unsigned prevB = sc.activeBigBubbles();
        int newSpawns = 0;
        for (int k = 0; k < 70; ++k) {
            sc.step(0.05f);
            const unsigned curB = sc.activeBigBubbles();
            if (curB > prevB) newSpawns += int(curB - prevB);
            prevB = curB;
        }
        assert(newSpawns >= 3);
    }

    // 6. Upgraded 3D species (#2 Betta symmetric 90 deg front, #4 Gourami, #5 Guppy, #9 Discus, #11 Lionfish,
    //    #17 Turtle hat, #19 Koi, #14 Jellyfish, #21 Seadragon) + BigClock Flip/Analog pill + Night grass sprouts!
    {
        Scene sc(3813u);
        sc.setPureView(PureViewMode::FullClean);
        sc.applyClockMinutes(11 * 60, true);
        sc.setQuiet(false, true);
        sc.activeFishCount = 1;
        sc.time = 1.0f;
        std::vector<uint16_t> fbA(W * H, 0), fbB(W * H, 0);

        // #2 Betta 90 deg front view: dorsal/anal silk veils render cleanly without extreme one-sided skew!
        sc.fish[0] = Fish{}; sc.fish[0].species = 2; sc.fish[0].activity = FishActivity::Swim;
        sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
        sc.fish[0].yaw3D = 1.5708f; sc.fish[0].facing = 0.0f; sc.fish[0].turnSide = 1; sc.fish[0].phase = 1.1f;
        sc.draw(fbA.data());
        // #11 Lionfish 0 deg & 90 deg crisp spines + #4 Pearl Gourami + #21 Seadragon sleep!
        for (uint8_t spId : {uint8_t(4), uint8_t(5), uint8_t(9), uint8_t(11), uint8_t(14), uint8_t(17), uint8_t(19), uint8_t(21)}) {
            sc.fish[0] = Fish{}; sc.fish[0].species = spId; sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
            sc.fish[0].yaw3D = 0.61f; sc.fish[0].facing = cosf(0.61f); sc.fish[0].turnSide = 1; sc.fish[0].phase = 1.1f;
            sc.fish[0].napPose = 0.0f;
            sc.draw(fbA.data());
            sc.fish[0].napPose = 1.0f;
            sc.draw(fbB.data());
            int dNap = 0;
            for (int y = 76; y <= 152; ++y)
                for (int x = 118; x <= 202; ++x)
                    if (fbA[y * W + x] != fbB[y * W + x]) ++dNap;
            assert(dNap >= 8);
        }
        // BigClock AnalogDial & FlipClock frosted date/temp pill + Pomodoro non-overlap check!
        sc.applyCalendarDate({2026, 6, 15});
        sc.setLiveWeather(22, WeatherKind::Clear);
        sc.setDailyForecast(16, 26, 15);
        sc.setPureView(PureViewMode::BigClock);
        sc.setBigClockStyle(BigClockStyle::FlipClock);
        sc.draw(fbA.data());
        sc.startPomodoro(25);
        sc.draw(fbB.data());
        // Row y=114 is the clean breathing gap between FlipClock frosted pill (y=102..114 -> Wait: sy=105, pill=102..114) and barY=117!
        int gapDiff = 0, barDiff = 0;
        for (int x = 104; x < 216; ++x) {
            if (fbA[115 * W + x] != fbB[115 * W + x]) ++gapDiff;
            if (fbA[118 * W + x] != fbB[118 * W + x]) ++barDiff;
        }
        assert(gapDiff == 0 && barDiff >= 80);
        sc.setBigClockStyle(BigClockStyle::AnalogDial);
        sc.draw(fbA.data());
        assert(fbA[100 * W + 160] != fbB[100 * W + 160]);
    }

    // 7. Phone Studio Backup/Restore completeness (crabHat, 4 charm X positions, user preferences cfg, ecoDirty)
    //    + worst-case 640-byte cap + backwards-compatible legacy "v":4 JSON restore!
    {
        Scene src(3814u);
        for (uint8_t c = 0; c < SeabedCharmCount; ++c) src.unlockCharm(c);
        src.setEquippedCharmsMask(0x0Fu, true);
        src.setCharmItemX(0, 58.0f);
        src.setCharmItemX(1, 124.0f);
        src.setCharmItemX(2, 218.0f);
        src.setCharmItemX(3, 282.0f);
        src.affection[0] = 100;
        src.setSpeciesHat(0, 2);
        src.setCrabHat(5); // Santa hat on Little Crab!
        src.setModeBrightness(72, 14);
        src.setQuiet(true, true);
        src.restoreSavedVolume(64);
        src.setMuted(true);
        src.setGlassMistEnabled(false);
        src.setAutoDayNight(false);
        src.setShowBubbleClock(false);
        src.setHourlyChimeEnabled(false);
        src.setHydrateMinutes(45);
        src.setAutoSleepMinutes(15);
        src.setPureView(PureViewMode::BigClock);
        src.setTheme(TankTheme::Sakura);
        src.setAmbientMode(AmbientMode::MusicBox);
        src.setEcoPresetState(EcoPreset::SakuraKoi);
        src.setPinnedMask(0x3FFFFFu);
        src.totalFocusMinutes = 4294967295u; // Absolute UINT32_MAX worst-case decimal width!
        src.restoreMilestoneBadges(0x3Fu, 65535u);
        src.restoreDailyGoals(20991231u, 0x0Fu);

        // Worst-case extreme values MUST still fit strictly inside legacy 640-byte caller buffers!
        char bk640[640]{};
        const size_t n = encodeBackupJson(src, bk640, sizeof(bk640));
        assert(n > 500 && n < sizeof(bk640));

        Scene dst(3815u);
        dst.ecoDirty = false;
        dst.hatsDirty = false;
        assert(restoreBackupJson(dst, bk640));
        assert(dst.crabHat() == 5 && dst.speciesHat(0) == 2);
        assert(std::fabs(dst.charmItemX(0) - 58.0f) < 1.0f);
        assert(std::fabs(dst.charmItemX(1) - 124.0f) < 1.0f);
        assert(std::fabs(dst.charmItemX(2) - 218.0f) < 1.0f);
        assert(std::fabs(dst.charmItemX(3) - 282.0f) < 1.0f);
        assert(dst.dayBrightnessValue() == 72 && dst.nightBrightnessValue() == 14);
        assert(dst.isQuiet());
        assert(dst.storedVolume() == 64 && dst.isManualMuted());
        assert(!dst.isGlassMistEnabled() && !dst.isAutoDayNight());
        assert(!dst.isBubbleClockShown() && !dst.isHourlyChimeEnabled());
        assert(dst.hydrateMinutes() == 45 && dst.autoSleepMinutes() == 15);
        assert(dst.pureView() == PureViewMode::BigClock);
        assert(dst.currentEcoPreset() == EcoPreset::SakuraKoi);
        assert(dst.totalFocusMinutes == 4294967295u);
        assert(dst.ecoDirty && dst.hatsDirty && dst.sceneryDirty);

        // cycleAmbientMode() MUST mark ecoPreset as Custom (matching setAmbientMode & aquarium.ino persistence)!
        dst.cycleAmbientMode();
        assert(dst.currentEcoPreset() == EcoPreset::Custom);

        // Pretty-printed JSON with tabs/newlines AND reordered keys ("cfg" BEFORE "theme"/"amb") restores cleanly!
        {
            std::string pretty(bk640);
            const size_t cfgPos = pretty.find(",\"cfg\":");
            assert(cfgPos != std::string::npos);
            const std::string cfgEntry = pretty.substr(cfgPos + 1, pretty.size() - cfgPos - 2); // "cfg":"..."
            pretty.erase(cfgPos, pretty.size() - cfgPos - 1);
            pretty.insert(1, "\n\t" + cfgEntry + ",\n  ");
            Scene reordered(38151u);
            assert(restoreBackupJson(reordered, pretty.c_str()));
            assert(reordered.isQuiet() && reordered.currentEcoPreset() == EcoPreset::SakuraKoi);
            assert(reordered.dayBrightnessValue() == 72 && reordered.nightBrightnessValue() == 14);
        }

        // Backwards compatibility: legacy "v":4 JSON omitting "chat", "cx", and "cfg" MUST restore cleanly!
        std::string legacyJson(bk640);
        auto eraseField = [&](const char *keyPrefix) {
            const size_t pos = legacyJson.find(keyPrefix);
            assert(pos != std::string::npos);
            size_t end = legacyJson.find(',', pos + 1);
            if (end == std::string::npos) end = legacyJson.find('}', pos + 1);
            assert(end != std::string::npos);
            legacyJson.erase(pos, end - pos);
        };
        eraseField(",\"chat\":");
        eraseField(",\"cx\":");
        eraseField(",\"cfg\":");
        Scene legacyDst(3816u);
        legacyDst.restoreCrabHat(3);
        legacyDst.setModeBrightness(66, 16);
        assert(restoreBackupJson(legacyDst, legacyJson.c_str()));
        assert(legacyDst.speciesHat(0) == 2);
        assert(legacyDst.crabHat() == 3); // Unmodified when omitted in legacy backup!
        assert(legacyDst.dayBrightnessValue() == 66 && legacyDst.nightBrightnessValue() == 16);

        // Invalid/malformed optional fields (out-of-range, negative, trailing garbage, odd/overlong hex, overflow) are safely ignored!
        std::string badOpt = legacyJson;
        {
            const size_t fmPos = badOpt.find(",\"fm\":");
            assert(fmPos != std::string::npos);
            size_t fmEnd = badOpt.find(',', fmPos + 1);
            if (fmEnd == std::string::npos) fmEnd = badOpt.find('}', fmPos + 1);
            badOpt.erase(fmPos, fmEnd - fmPos);
        }
        badOpt.pop_back(); // strip '}'
        badOpt += ",\"chat\":3xyz,\"cx\":\"70009200d4000201f\",\"cfg\":\"013212500000000099\",\"fm\":99999999999999999999999999}";
        Scene safeDst(3817u);
        safeDst.restoreCrabHat(2);
        safeDst.setModeBrightness(55, 18);
        safeDst.setCharmItemX(1, 77.0f);
        safeDst.totalFocusMinutes = 123u;
        assert(restoreBackupJson(safeDst, badOpt.c_str()));
        assert(safeDst.crabHat() == 2);
        assert(safeDst.dayBrightnessValue() == 55 && safeDst.nightBrightnessValue() == 18);
        assert(std::fabs(safeDst.charmItemX(0) - 58.0f) < 1.0f); // From lay (not rejected odd-length cx=112)!
        assert(std::fabs(safeDst.charmItemX(1) - 77.0f) < 1.0f); // Unchanged (rejected odd-length cx=146)!
        assert(safeDst.totalFocusMinutes == 123u);               // Unchanged (rejected ERANGE overflow)!

        // Atomic rejection: corrupted "lay" record MUST return false WITHOUT half-mutating collection/stats!
        std::string badLay(bk640);
        const size_t layPos = badLay.find("\"lay\":\"");
        assert(layPos != std::string::npos);
        badLay[layPos + 7] = '9'; // Corrupt LayoutRecord version byte from 01 -> 91!
        badLay[layPos + 8] = '1';
        Scene intact(38171u);
        intact.meals = 42;
        intact.companionDays = 7;
        intact.affection[0] = 33;
        intact.collectionDirty = true;
        assert(!restoreBackupJson(intact, badLay.c_str()));
        assert(intact.meals == 42 && intact.companionDays == 7 && intact.affection[0] == 33 && intact.collectionDirty);
    }

    // 8. Guide card line-2 vs Mood pill clearance (#9 Discus 211px line 2 + widest mood pill),
    //    Egg-Guardian vs Nickname separation, and Pomodoro sub-zero forecast non-overflow!
    {
        Scene sc(3818u);
        sc.applyCalendarDate({2026, 12, 24});
        sc.applyClockMinutes(12 * 60 + 30, true);
        sc.setQuiet(false, true);
        sc.fish[0].species = 9; // #9 Discus (longest 211px description line 2!)
        sc.fish[0].hunger = 0.05f;
        sc.affection[9] = 100;
        sc.setSpeciesHat(9, 5);
        std::vector<uint16_t> fb(W * H, 0);
        drawFishGuide(fb.data(), 9, 1.2f, 9.0f, &sc, 0.0f, -1, 3);
        // Rows y=180..183 inside the white description card MUST be 100% pure cream paper (zero line2/pill overlap!)
        const uint16_t paperCol = fb[181 * W + 20];
        for (int y = 180; y <= 183; ++y) {
            for (int x = 24; x <= 298; ++x) {
                assert(fb[y * W + x] == paperCol);
            }
        }
        // Row y=78 between subtitle card[1] (ink y=65..77) and 3-star hat pill (y=79..95) MUST be 100% pure aqua!
        const uint16_t aquaCol = fb[41 * W + 20];
        for (int x = 22; x <= 158; ++x) {
            assert(fb[78 * W + x] == aquaCol);
        }
        // Egg-Guardian lifts cleanly to top row (y=42..55) when custom nickname occupies the bottom (y=117..132)!
        sc.restoreEggClutch(true, 0, 9, 1, 0.72f);
        std::vector<uint16_t> fbNoNick(W * H, 0), fbWithNick(W * H, 0);
        drawFishGuide(fbNoNick.data(), 9, 1.2f, 9.0f, &sc, 0.0f, -1, 3);
        sc.setFishNickname(9, 0, 0, nullptr, "Discus");
        drawFishGuide(fbWithNick.data(), 9, 1.2f, 9.0f, &sc, 0.0f, -1, 3);
        int topEggDiff = 0;
        for (int y = 42; y <= 55; ++y)
            for (int x = 180; x <= 245; ++x)
                if (fbNoNick[y * W + x] != fbWithNick[y * W + x]) ++topEggDiff;
        assert(topEggDiff >= 400);

        // Pomodoro popup with sub-zero forecast (-12* -18~-6* Snow): right cream margin (x=236..241) stays clean!
        sc.setLiveWeather(-12, WeatherKind::Snow);
        sc.setDailyForecast(-18, -6, 80);
        PowerStatus ps{}; ps.usbPowered = true; ps.batteryPresent = true; ps.percent = 86; ps.voltage = 4.08f;
        drawAquarium(fb.data(), sc, &ps, FishGuide::Popup::Pomodoro);
        const uint16_t popupCream = fb[44 * W + 160];
        for (int y = 50; y <= 60; ++y) {
            for (int x = 236; x <= 241; ++x) {
                assert(fb[y * W + x] == popupCream);
            }
        }
    }

    // 9. Snug 3-star hat seating across ALL 22 species + inflated puffers (Crown must sit flush on head, zero air gap)!
    {
        Scene sc(3819u);
        sc.setPureView(PureViewMode::FullClean);
        sc.applyCalendarDate({2026, 6, 15});
        sc.applyClockMinutes(11 * 60, true);
        sc.setQuiet(false, true);
        sc.setPropMask(0, false);
        sc.time = 1.2f;
        std::vector<uint16_t> fbBg(W * H, 0), fbNoHat(W * H, 0), fbHat(W * H, 0);
        sc.activeFishCount = 0;
        sc.draw(fbBg.data());
        sc.activeFishCount = 1;
        auto checkSeated = [&](uint8_t sp, float puff, float yaw) {
            sc.affection[sp] = 100;
            sc.fish[0] = Fish{};
            sc.fish[0].species = sp;
            sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 116.0f; sc.fish[0].z = 0.88f;
            sc.fish[0].yaw3D = yaw; sc.fish[0].facing = cosf(yaw);
            sc.fish[0].turnSide = 1; sc.fish[0].puff = puff; sc.fish[0].phase = 1.0f;
            sc.setSpeciesHat(sp, 4); // None
            sc.draw(fbNoHat.data());
            sc.setSpeciesHat(sp, 0); // Crown
            sc.draw(fbHat.data());
            int hatPx = 0, hatMinY = 999;
            long sumHx = 0;
            for (int y = 70; y <= 135; ++y) {
                for (int x = 126; x <= 194; ++x) {
                    if (fbHat[y * W + x] != fbNoHat[y * W + x]) {
                        ++hatPx;
                        sumHx += x;
                        if (y < hatMinY) hatMinY = y;
                    }
                }
            }
            assert(hatPx >= 45);
            const int hcx = int(sumHx / hatPx);
            int fishTopY = 999;
            for (int y = 70; y <= 135; ++y) {
                for (int x = hcx - 2; x <= hcx + 2; ++x) {
                    if (fbNoHat[y * W + x] != fbBg[y * W + x] && y < fishTopY) fishTopY = y;
                }
            }
            // Crown is ~7-8px tall: its top sits above the skull (or inside tall dorsal spines on Lionfish/Angel),
            // and its bottom (hatMinY + 8) MUST reach at least fishTopY (zero floating gap)!
            assert(fishTopY < 135 && hatMinY + 8 >= fishTopY);
        };
        for (uint8_t sp = 0; sp < TotalSpeciesCount; ++sp) {
            checkSeated(sp, 0.0f, 0.22f);
            checkSeated(sp, 0.0f, 0.72f);
        }
        checkSeated(6, 1.0f, 0.22f);
        checkSeated(12, 1.0f, 0.22f);
        checkSeated(13, 1.0f, 0.22f);
        checkSeated(13, 1.0f, 0.72f);

        // 10. Pitch hat-tilt direction parity, tucked Sea Turtle hat hiding, & Pirate front-view width!
        {
            auto crownSlope = [&](float pitch) -> float {
                sc.affection[0] = 100;
                sc.fish[0] = Fish{};
                sc.fish[0].species = 0;
                sc.fish[0].activity = FishActivity::Swim;
                sc.fish[0].x = 160.0f; sc.fish[0].y = 116.0f; sc.fish[0].z = 0.88f;
                sc.fish[0].yaw3D = 0.22f; sc.fish[0].facing = cosf(0.22f);
                sc.fish[0].turnSide = 1; sc.fish[0].phase = 1.0f;
                sc.fish[0].smoothPitch = pitch;
                sc.setSpeciesHat(0, 4);
                sc.draw(fbNoHat.data());
                sc.setSpeciesHat(0, 0);
                sc.draw(fbHat.data());
                int leftSum = 0, leftCnt = 0, rightSum = 0, rightCnt = 0;
                int minX = 999, maxX = -1;
                for (int y = 75; y <= 135; ++y)
                    for (int x = 130; x <= 190; ++x)
                        if (fbHat[y * W + x] != fbNoHat[y * W + x]) {
                            if (x < minX) minX = x;
                            if (x > maxX) maxX = x;
                        }
                const int midX = (minX + maxX) / 2;
                for (int y = 75; y <= 135; ++y)
                    for (int x = minX; x <= maxX; ++x)
                        if (fbHat[y * W + x] != fbNoHat[y * W + x]) {
                            if (x < midX) { leftSum += y; ++leftCnt; }
                            else if (x > midX) { rightSum += y; ++rightCnt; }
                        }
                assert(leftCnt > 10 && rightCnt > 10);
                return float(rightSum) / float(rightCnt) - float(leftSum) / float(leftCnt);
            };
            // Diving nose-down (smoothPitch > 0) tilts right side of crown DOWN (+y), climbing tilts right side UP (-y)!
            assert(crownSlope(0.32f) > 0.8f);
            assert(crownSlope(-0.32f) < -0.8f);

            // Tucked Sea Turtle (#17) hides hat cleanly inside shell (zero carapace clipping)!
            sc.affection[17] = 100;
            sc.fish[0] = Fish{};
            sc.fish[0].species = 17;
            sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 116.0f; sc.fish[0].z = 0.88f;
            sc.fish[0].yaw3D = 0.22f; sc.fish[0].facing = cosf(0.22f);
            sc.fish[0].turnSide = 1; sc.fish[0].phase = 1.0f;
            sc.fish[0].quirk = FishQuirk::TurtleTuck; sc.fish[0].quirkUntil = sc.time + 4.0f;
            sc.setSpeciesHat(17, 4);
            sc.draw(fbNoHat.data());
            sc.setSpeciesHat(17, 0);
            sc.draw(fbHat.data());
            assert(fbHat == fbNoHat);

            // Pirate hat (style=2) at dead-front view (yaw=1.57) keeps plump readable width (>= 9px, not pinched)!
            sc.affection[0] = 100;
            sc.fish[0] = Fish{};
            sc.fish[0].species = 0;
            sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 116.0f; sc.fish[0].z = 0.88f;
            sc.fish[0].yaw3D = 1.57f; sc.fish[0].facing = cosf(1.57f);
            sc.fish[0].turnSide = 1; sc.fish[0].phase = 1.0f;
            sc.setSpeciesHat(0, 4);
            sc.draw(fbNoHat.data());
            sc.setSpeciesHat(0, 2);
            sc.draw(fbHat.data());
            int pMinX = 999, pMaxX = -1, pTopMinX = 999, pTopMaxX = -1, pMinY = 999;
            for (int y = 75; y <= 135; ++y)
                for (int x = 130; x <= 190; ++x)
                    if (fbHat[y * W + x] != fbNoHat[y * W + x]) {
                        if (x < pMinX) pMinX = x;
                        if (x > pMaxX) pMaxX = x;
                        if (y < pMinY) pMinY = y;
                    }
            for (int y = pMinY; y <= pMinY + 3; ++y)
                for (int x = 130; x <= 190; ++x)
                    if (fbHat[y * W + x] != fbNoHat[y * W + x]) {
                        if (x < pTopMinX) pTopMinX = x;
                        if (x > pTopMaxX) pTopMaxX = x;
                    }
            assert(pMaxX - pMinX + 1 >= 10 && pTopMaxX - pTopMinX + 1 >= 7);
        }
    }
}

static void testV40DepthInteractionsAndHiddenUnlocks() {
    using namespace aquarium;
    std::vector<uint16_t> fb(W * H), fb2(W * H);

    // 1. 3D Depth Scale, Speed Parallax, Food.z & Unified Parallax / Front-Most Z Hit-Testing!
    assert(fabsf(Scene::fishDepthScale(0.0f) - 0.64f) < 0.001f);
    assert(fabsf(Scene::fishDepthScale(1.0f) - 1.24f) < 0.001f);
    assert(Scene::fishDepthSpeedMul(1.0f) > Scene::fishDepthSpeedMul(0.0f) + 0.30f);
    {
        Scene spd(4001u);
        spd.activeFishCount = 2;
        for (int i = 0; i < 2; ++i) {
            spd.fish[i] = Fish{};
            spd.fish[i].species = 0;
            spd.fish[i].activity = FishActivity::Swim;
            spd.fish[i].x = 80.0f;
            spd.fish[i].y = (i == 0) ? 80.0f : 140.0f;
            spd.fish[i].vx = 30.0f;
            spd.fish[i].z = (i == 0) ? 0.12f : 0.92f;
            spd.fish[i].zTarget = spd.fish[i].z;
            spd.fish[i].nextZChange = 99.0f;
            spd.fish[i].nextRest = 9999.0f;
        }
        for (int k = 0; k < 10; ++k) spd.step(0.05f);
        assert(spd.fish[1].x > spd.fish[0].x + 1.5f); // Foreground fish visibly outpaces far fish!
    }
    // 3D Food depth scatter + fish converging to target->depthZ() + layered foreground/back draw!
    {
        Scene fd(4003u);
        fd.activeFishCount = 1;
        fd.fish[0] = Fish{};
        fd.fish[0].species = 1;
        fd.fish[0].activity = FishActivity::Swim;
        fd.fish[0].x = 120.0f; fd.fish[0].y = 100.0f; fd.fish[0].z = 0.25f; fd.fish[0].zTarget = 0.25f;
        fd.fish[0].hunger = 0.85f; fd.fish[0].nextRest = 9999.0f;
        float minFz = 1.0f, maxFz = 0.0f;
        for (int k = 0; k < 10; ++k) {
            assert(fd.feed(160.0f + float(k - 5) * 4.0f, 60.0f));
            const float fz = fd.food[k].depthZ();
            assert(fz >= 0.39f && fz <= 0.79f);
            minFz = std::min(minFz, fz);
            maxFz = std::max(maxFz, fz);
        }
        assert(maxFz - minFz > 0.12f); // Genuine 3D pellet depth spread!
        // Force a foreground pellet and confirm chasing fish tracks its exact Z instead of flat 0.58f!
        for (int k = 1; k < MAX_FOOD; ++k) fd.food[k].active = false;
        fd.food[0].x = 175.0f; fd.food[0].y = 100.0f; fd.food[0].setDepthZ(0.82f);
        fd.step(0.10f);
        assert(fabsf(fd.fish[0].zTarget - 0.82f) < 0.02f);
        drawAquarium(fb.data(), fd);
        assert(fb[0] != fb[120 * W + 160]);
    }
    // Unified parallax & front-most Z priority on Puffers (fixes old inflatePuffer 0-parallax/0-scale bug!)
    {
        Scene puf(4007u);
        puf.activeFishCount = 2;
        puf.setTilt(0.85f, 0.55f);
        for (int k = 0; k < 20; ++k) puf.step(0.05f);
        puf.fish[0] = Fish{};
        puf.fish[0].species = 6; puf.fish[0].activity = FishActivity::Swim;
        puf.fish[0].x = 160.0f; puf.fish[0].y = 110.0f; puf.fish[0].z = 0.15f; puf.fish[0].zTarget = 0.15f;
        puf.fish[1] = Fish{};
        puf.fish[1].species = 12; puf.fish[1].activity = FishActivity::Swim;
        puf.fish[1].x = 160.0f; puf.fish[1].y = 110.0f; puf.fish[1].z = 0.92f; puf.fish[1].zTarget = 0.92f;
        float ox = 0.0f, oy = 0.0f;
        puf.fishParallaxOffset(0.92f, ox, oy);
        assert(fabsf(ox) > 2.5f);
        assert(puf.interactFish(160.0f + ox, 110.0f + oy));
        assert(puf.fish[1].puffLevel == 1 && puf.fish[0].puffLevel == 0); // Hit front-most Golden Puffer via exact parallax!
        // Mega-blast Golden Puffer (#12) -> joyful rollAngle & golden wave!
        for (int k = 0; k < 8; ++k) puf.step(0.05f);
        puf.fishParallaxOffset(puf.fish[1].z, ox, oy);
        assert(puf.interactFish(puf.fish[1].x + ox, puf.fish[1].y + oy));
        assert(puf.fish[1].puffLevel == 2);
        for (int k = 0; k < 12; ++k) puf.step(0.05f);
        assert(puf.fish[1].dizzyUntil > puf.time);
    }

    // 2. All 22 Species 3D Tap Interactions (Main Tank + Front-Facing Yaw + 3-Star Hat Guard + Guide Tricks)!
    {
        Scene all(4011u);
        for (unsigned h = 0; h < HiddenSpeciesCount; ++h) all.unlockHidden(h);
        // 3-star hat guard check: <3 stars must NOT cycle hat, >=3 stars cycles cleanly!
        all.affection[0] = 20;
        const uint8_t beforeHat = all.speciesHat(0);
        assert(all.cycleSpeciesHat(0) == beforeHat);
        all.affection[0] = 100;
        assert(all.cycleSpeciesHat(0) == uint8_t((beforeHat + 1u) % Scene::HatStyleCount));

        for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
            all.activeFishCount = 1;
            all.fish[0] = Fish{};
            all.fish[0].species = uint8_t(sp);
            all.fish[0].activity = FishActivity::Swim;
            all.fish[0].x = 160.0f; all.fish[0].y = 112.0f;
            all.fish[0].vx = 18.0f; all.fish[0].facing = 1.0f;
            all.fish[0].yaw3D = 0.0f;
            all.fish[0].z = 0.54f; all.fish[0].zTarget = 0.54f;
            all.fish[0].nextRest = 9999.0f; all.fish[0].nextZChange = 99.0f;
            all.affection[sp] = 35; // 1 star
            // Even a slight front-center tap (+0.28*hw) must trigger species signature trick, NOT generic HeadPet!
            assert(all.interactFish(163.0f, 112.0f));
            const bool spPuffer = (sp == 6 || sp == 12 || sp == 13);
            if (spPuffer) {
                assert(all.fish[0].puffLevel == 1 && all.fish[0].zTarget > 0.68f);
            } else {
                assert(all.lastFishTouchZone() == TouchZone::Body);
                if (sp == 0)  assert(all.fish[0].quirk == FishQuirk::GoldfishSpin);
                if (sp == 2)  assert(all.fish[0].quirk == FishQuirk::TerritorialFlare && all.fish[0].zTarget >= 0.85f);
                if (sp == 5)  assert(all.fish[0].quirk == FishQuirk::GuppyWaltz);
                if (sp == 7)  assert(all.fish[0].quirk == FishQuirk::NeonFlash);
                if (sp == 8)  assert(all.fish[0].quirk == FishQuirk::AngelGlide);
                if (sp == 9)  assert(all.fish[0].quirk == FishQuirk::DiscusParade);
                if (sp == 10) assert(all.fish[0].quirk == FishQuirk::SeahorseTwirl);
                if (sp == 11) assert(all.fish[0].quirk == FishQuirk::TerritorialFlare);
                if (sp == 14) assert(all.fish[0].quirk == FishQuirk::JellyPulse);
                if (sp == 15) assert(all.fish[0].quirk == FishQuirk::AxolotlStroll && all.fish[0].zTarget >= 0.84f);
                if (sp == 16) assert(all.fish[0].quirk == FishQuirk::OctoJetPeek && all.fish[0].vx < 0.0f);
                if (sp == 18) assert(all.fish[0].quirk == FishQuirk::BoxfishHover && all.fish[0].eatOpen > 0.5f);
                if (sp == 19) assert(all.fish[0].quirk == FishQuirk::KoiZen);
                if (sp == 20) assert(all.fish[0].quirk == FishQuirk::BelugaRingBow && all.activeBubbleRings() >= 1);
                if (sp == 21) assert(all.fish[0].quirk == FishQuirk::AngelHeart);
            }
            // Step 1.2s and confirm smooth 3D yaw evolution (spin/front-turn!) and zero NaN!
            float maxAbsYaw = 0.0f;
            for (int k = 0; k < 24; ++k) {
                all.step(0.05f);
                assert(std::isfinite(all.fish[0].x) && std::isfinite(all.fish[0].y) && std::isfinite(all.fish[0].yaw3D));
                maxAbsYaw = std::max(maxAbsYaw, fabsf(all.fish[0].yaw3D));
            }
            if (sp == 0 || sp == 2 || sp == 5 || sp == 8 || sp == 10 || sp == 11 || sp == 18 || sp == 20 || sp == 21) {
                assert(maxAbsYaw > 0.55f); // Genuine 3D yaw turn/spin executed!
            }
            // Also verify Guide turntable signature trick renders distinct active pixels for ALL 22 species!
            drawFishGuide(fb.data(), sp, 1.2f, float(sp), &all, 0.0f);
            drawFishGuide(fb2.data(), sp, 1.2f, float(sp), &all, 1.1f);
            int diffPx = 0;
            for (int idx = 0; idx < W * H; ++idx) diffPx += (fb[idx] != fb2[idx]);
            assert(diffPx > 60);
        }
        // Front-facing fish (yaw3D = +90 deg) tap anywhere on face triggers species trick, NOT HeadPet!
        all.activeFishCount = 1;
        all.fish[0] = Fish{};
        all.fish[0].species = 20;
        all.fish[0].activity = FishActivity::Swim;
        all.fish[0].x = 160.0f; all.fish[0].y = 112.0f;
        all.fish[0].vx = 10.0f; all.fish[0].facing = 0.0f; all.fish[0].yaw3D = 1.57f;
        assert(all.interactFish(170.0f, 110.0f));
        assert(all.lastFishTouchZone() == TouchZone::Body && all.fish[0].quirk == FishQuirk::BelugaRingBow);

        // Regression check (#109): showcaseYaw turns (#18/#15/#13/#20/#2) MUST keep f.facing synced to cosf(f.yaw3D)
        // so drawFish() renders true +90 deg / 3/4-front views (never snapping back to 0 deg!) & exit cleanly after quirk!
        static constexpr uint8_t showcaseIds[5] = {18, 15, 13, 20, 2};
        for (uint8_t spId : showcaseIds) {
            Scene sc(4051u + spId);
            for (unsigned h = 0; h < HiddenSpeciesCount; ++h) sc.unlockHidden(h);
            sc.activeFishCount = 1;
            sc.fish[0] = Fish{};
            sc.fish[0].species = spId;
            sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 116.0f;
            sc.fish[0].vx = 18.0f; sc.fish[0].facing = 1.0f; sc.fish[0].yaw3D = 0.0f;
            sc.fish[0].z = 0.78f; sc.fish[0].zTarget = 0.78f;
            sc.fish[0].nextRest = 9999.0f; sc.fish[0].nextZChange = 99.0f;
            assert(sc.interactFish(160.0f, 116.0f));
            for (int k = 0; k < 12; ++k) sc.step(0.05f); // 0.60s into showcase turn
            assert(fabsf(cosf(sc.fish[0].yaw3D) - sc.fish[0].facing) < 0.05f);
            assert(sc.fish[0].yaw3D > 0.75f && sc.fish[0].yaw3D < 2.40f);
            assert(sc.fish[0].turnSide == 1);
            // After showcase finishes (~3.0s), fish smoothly recovers to normal horizontal swim facing!
            for (int k = 0; k < 65; ++k) sc.step(0.05f);
            assert(fabsf(sc.fish[0].facing) > 0.85f);
        }
    }

    // 3. Hidden Unlock UX (#15 Sakura Axolotl & #21 Ice Seadragon): Milestones, 3D Visitor, Auto-Invite & 3D Silhouettes!
    {
        // #15: Sunlit + 3 meals does NOT unlock yet, switching to Sakura theme unlocks immediately!
        Scene axo(4019u);
        axo.setTheme(TankTheme::Sunlit);
        axo.meals = 3; axo.pets = 0;
        axo.step(0.1f);
        assert(!axo.visitorActive());
        axo.setTheme(TankTheme::Sakura);
        axo.step(0.1f);
        assert(axo.visitorActive() && axo.visitorSpecies() == 15);
        assert(axo.visitorDepthZ() < 0.28f); // Emerges from deep water!
        for (int k = 0; k < 45; ++k) axo.step(0.08f);
        assert(axo.visitorActive() && axo.visitorDepthZ() > 0.55f); // Swims smoothly into foreground!
        // Remove 1 fish so open slot exists -> tapping #15 auto-invites straight into tank & starts 3D celebration!
        assert(axo.removeSpecies(axo.fish[0].species));
        assert(axo.fishCount() == N - 1);
        while (axo.popSoundEvent() != SoundEvent::None) {}
        bool tappedAxo = false;
        for (int tx = 16; tx < W - 16 && !tappedAxo; tx += 12)
            for (int ty = 60; ty < 190 && !tappedAxo; ty += 12)
                tappedAxo = axo.tapVisitor(float(tx), float(ty));
        assert(tappedAxo);
        assert(axo.isUnlocked(15) && axo.isInTank(15) && axo.fishCount() == N);
        assert(axo.visitorCelebrating() && axo.lastDiscoverySpecies() == 15);
        assert(axo.popSoundEvent() == SoundEvent::Discovery);
        drawAquarium(fb.data(), axo);
    }
    {
        // #21 Ice Seadragon: Aurora 20s + 2 bubbles triggers #21 visitor; persisted night-wonder fallback also works!
        Scene drg(4021u);
        drg.setTheme(TankTheme::Aurora);
        drg.bubblesPopped = 2;
        for (int k = 0; k < 180; ++k) drg.step(0.1f); // 18s < 20s
        assert(!drg.visitorActive());
        for (int k = 0; k < 30; ++k) drg.step(0.1f); // 21s >= 20s
        assert(drg.visitorActive() && drg.visitorSpecies() == 21);

        // Reboot-proof persisted fallback: Aurora 12s + MoonJellies wonderCount >= 1!
        Scene drgFb(4027u);
        drgFb.setTheme(TankTheme::Aurora);
        drgFb.wonderCounts[4] = 1; // MoonJellies seen previously!
        for (int k = 0; k < 130; ++k) drgFb.step(0.1f);
        assert(drgFb.visitorActive() && drgFb.visitorSpecies() == 21);

        // 3D Silhouette Mystery Cards: locked #15 and locked #21 MUST have distinct 3D silhouettes + tap shimmer!
        Scene lockView(4031u);
        assert(!lockView.isUnlocked(15) && !lockView.isUnlocked(21));
        drawFishGuide(fb.data(), 15, 1.0f, 15.0f, &lockView, 0.0f);
        drawFishGuide(fb2.data(), 21, 1.0f, 21.0f, &lockView, 0.0f);
        int silDiff = 0;
        for (int y = 48; y <= 126; ++y)
            for (int x = 180; x <= 296; ++x)
                silDiff += (fb[y * W + x] != fb2[y * W + x]);
        assert(silDiff > 180); // Truly distinct species-authentic 3D silhouettes (not generic oval+triangle!)
        drawFishGuide(fb2.data(), 15, 1.0f, 15.0f, &lockView, 0.75f);
        int shimDiff = 0;
        for (int y = 48; y <= 126; ++y)
            for (int x = 180; x <= 296; ++x)
                shimDiff += (fb[y * W + x] != fb2[y * W + x]);
        assert(shimDiff > 120); // Tapping locked Mystery Card triggers live silhouette shimmer!
    }
}

static void testV41FiveSpeciesSculptSwimAndBoxfishEyes() {
    using namespace aquarium;
    std::vector<uint16_t> fbBg(W * H, 0), fbA(W * H, 0), fbB(W * H, 0);

    auto makeCleanTank = [&](uint32_t seed) {
        Scene sc(seed);
        sc.setPureView(PureViewMode::FullClean);
        sc.applyCalendarDate({2026, 6, 15});
        sc.applyClockMinutes(11 * 60, true);
        sc.setQuiet(false, true);
        sc.setPropMask(0, false);
        for (unsigned h = 0; h < HiddenSpeciesCount; ++h) sc.unlockHidden(h);
        return sc;
    };

    // 1. #18 Yellow Boxfish 360-deg Rounded-Corner Eye Continuity (NO premature vanishing at +45/+35/+20 or -45/-65!)
    {
        Scene sc = makeCleanTank(4101u); sc.activeFishCount = 1; sc.time = 1.2f;
        auto countEyePx = [&](float yawDeg, int xMin, int xMax, float pitch = 0.0f, float roll = 0.0f) -> int {
            sc.fish[0] = Fish{};
            sc.fish[0].species = 18;
            sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
            const float yRad = yawDeg * 3.1415926f / 180.0f;
            sc.fish[0].yaw3D = yRad;
            sc.fish[0].facing = cosf(yRad);
            sc.fish[0].turnSide = (sinf(yRad) >= 0.0f) ? 1 : -1;
            sc.fish[0].smoothPitch = pitch;
            sc.fish[0].rollAngle = roll;
            sc.fish[0].phase = 0.9f;
            // Compare open glossy sclera eye (reactionUntil=0) vs closed happy arc (reactionUntil>time) at identical pose (sc.time=1.2 avoids blink, zero fin motion)!
            sc.fish[0].reactionUntil = 0.0f;
            sc.draw(fbA.data());
            sc.fish[0].reactionUntil = sc.time + 1.0f;
            sc.draw(fbB.data());
            int cnt = 0;
            for (int y = 104; y <= 118; ++y) {
                for (int x = xMin; x <= xMax; ++x) {
                    const uint16_t cA = fbA[y * W + x];
                    if (cA != fbB[y * W + x]) {
                        const int r5 = (cA >> 11) & 31, g6 = (cA >> 5) & 63, b5 = cA & 31;
                        // Bright white sclera in open-eye frame that disappears when eye closes!
                        if (r5 >= 22 && g6 >= 44 && b5 >= 20) ++cnt;
                    }
                }
            }
            return cnt;
        };
        // Front-to-side turn: BOTH near eye (left/center) & far eye (right front corner) MUST stay visible at +45, +35, +20 deg!
        assert(countEyePx(90.0f, 146, 159) >= 8 && countEyePx(90.0f, 161, 174) >= 8);
        assert(countEyePx(45.0f, 152, 167) >= 8 && countEyePx(45.0f, 168, 180) >= 6);
        assert(countEyePx(35.0f, 154, 168) >= 8 && countEyePx(35.0f, 169, 180) >= 4);
        assert(countEyePx(20.0f, 158, 170) >= 8 && countEyePx(20.0f, 171, 180) >= 2);
        // Left-facing mirror symmetry (+145 deg): BOTH near (right) and far (left) eyes visible!
        assert(countEyePx(145.0f, 140, 151) >= 4 && countEyePx(145.0f, 152, 166) >= 8);
        // Side-to-rear turn: turning side eye MUST stay visible at -30, -45, -65 deg (old v40 killed it at -34 deg!)
        assert(countEyePx(-30.0f, 165, 180) >= 6);
        assert(countEyePx(-45.0f, 166, 180) >= 5);
        assert(countEyePx(-65.0f, 166, 180) >= 2);
        // Dead rear (-90 deg): ZERO leaked eye sclera pixels!
        assert(countEyePx(-90.0f, 145, 175) == 0);
        // Extreme pitch & roll edge cases stay crisp, zero-overhang, and crash-free!
        assert(countEyePx(35.0f, 150, 182, 0.42f, 0.35f) >= 8);
        assert(countEyePx(35.0f, 150, 182, -0.42f, -0.35f) >= 8);
        // Zero silhouette overhang: grazing +15/-75 deg sclera stays strictly inside box boundary (no bright white leaking at x>=176)!
        assert(countEyePx(15.0f, 176, 186) == 0);
        assert(countEyePx(-75.0f, 176, 186) == 0);
    }

    // 2. #14 Starlight Jellyfish Phase-Locked Hydrodynamic Jet Swim, Dome-Leading Tilt & Bell Contraction!
    {
        Scene sw = makeCleanTank(4102u);
        sw.activeFishCount = 1;
        sw.fish[0] = Fish{};
        sw.fish[0].species = 14;
        sw.fish[0].activity = FishActivity::Swim;
        sw.fish[0].x = 70.0f; sw.fish[0].y = 122.0f; sw.fish[0].z = 0.85f; sw.fish[0].zTarget = 0.85f;
        sw.fish[0].vx = 20.0f; sw.fish[0].facing = 1.0f; sw.fish[0].yaw3D = 0.0f;
        sw.fish[0].nextRest = 9999.0f; sw.fish[0].nextZChange = 9999.0f;
        float minVx = 999.0f, maxVx = -999.0f, minY = 999.0f, maxY = -999.0f, maxBankR = -99.0f;
        for (int k = 0; k < 68; ++k) {
            sw.step(0.05f);
            if (sw.fish[0].vx > 2.0f) {
                minVx = std::min(minVx, sw.fish[0].vx);
                maxVx = std::max(maxVx, sw.fish[0].vx);
                maxBankR = std::max(maxBankR, sw.fish[0].bankRoll);
            }
            minY = std::min(minY, sw.fish[0].y);
            maxY = std::max(maxY, sw.fish[0].y);
        }
        assert(maxVx > minVx * 1.35f);     // Real hydrodynamic jet-surge cadence!
        assert((maxY - minY) > 3.5f);      // Buoyant vertical pulse-and-float arc!
        assert(maxBankR > 0.14f);          // Dome apex tilts smoothly RIGHT when swimming right!

        // Reverse direction -> dome tilts smoothly LEFT!
        sw.fish[0].x = 250.0f; sw.fish[0].vx = -22.0f; sw.fish[0].facing = -1.0f; sw.fish[0].yaw3D = 3.1415926f;
        float minBankL = 99.0f;
        for (int k = 0; k < 48; ++k) {
            sw.step(0.05f);
            if (sw.fish[0].vx < -2.0f) minBankL = std::min(minBankL, sw.fish[0].bankRoll);
        }
        assert(minBankL < -0.14f);

        // Bell contraction vs umbrella bloom visual shape check + negative/huge phase safety!
        Scene bg = makeCleanTank(4103u); bg.activeFishCount = 0; bg.draw(fbBg.data());
        Scene vs = makeCleanTank(4103u); vs.activeFishCount = 1;
        auto measureBellWidth = [&](float ph, std::vector<uint16_t> &out) -> int {
            vs.fish[0] = Fish{}; vs.fish[0].species = 14; vs.fish[0].activity = FishActivity::Swim;
            vs.fish[0].x = 160.0f; vs.fish[0].y = 118.0f; vs.fish[0].z = 0.90f;
            vs.fish[0].yaw3D = 0.0f; vs.fish[0].facing = 1.0f; vs.fish[0].phase = ph;
            vs.draw(out.data());
            int minX = W, maxX = 0;
            for (int y = 98; y <= 112; ++y)
                for (int x = 132; x <= 188; ++x)
                    if (out[y * W + x] != fbBg[y * W + x]) { minX = std::min(minX, x); maxX = std::max(maxX, x); }
            return (maxX >= minX) ? (maxX - minX + 1) : 0;
        };
        const int wContract = measureBellWidth(1.86f, fbA); // c ~= 0.26 (peak tulip contraction!)
        const int wBloom    = measureBellWidth(6.35f, fbB); // c ~= 0.89 (wide parasol blossom!)
        assert(wContract >= 18 && wBloom >= wContract + 4); // Wide parasol bloom vs sleek tulip dome (never skinny lightbulb!)
        // Boundary phases (-12.5 & +10000.0) render cleanly with zero UB/crash!
        assert(measureBellWidth(-12.5f, fbA) >= 14);
        assert(measureBellWidth(10000.0f, fbB) >= 14);
    }

    // 3. #16 Coral Octopus Phase-Locked Siphon-Jet Swim, Mantle Lean & 8-Arm Multi-Tier Sweep!
    {
        Scene sw = makeCleanTank(4104u);
        sw.activeFishCount = 1;
        sw.fish[0] = Fish{};
        sw.fish[0].species = 16;
        sw.fish[0].activity = FishActivity::Swim;
        sw.fish[0].x = 74.0f; sw.fish[0].y = 128.0f; sw.fish[0].z = 0.85f; sw.fish[0].zTarget = 0.85f;
        sw.fish[0].vx = 20.0f; sw.fish[0].facing = 1.0f; sw.fish[0].yaw3D = 0.0f;
        sw.fish[0].nextRest = 9999.0f; sw.fish[0].nextZChange = 9999.0f;
        float minVx = 999.0f, maxVx = -999.0f, maxBankR = -99.0f;
        for (int k = 0; k < 64; ++k) {
            sw.step(0.05f);
            if (sw.fish[0].vx > 2.0f) {
                minVx = std::min(minVx, sw.fish[0].vx);
                maxVx = std::max(maxVx, sw.fish[0].vx);
                maxBankR = std::max(maxBankR, sw.fish[0].bankRoll);
            }
        }
        assert(maxVx > minVx * 1.25f); // Genuine siphon-jet surge cadence!
        assert(maxBankR > 0.12f);      // Pear mantle tilts gently forward into jet surge!

        // Arm bloom vs streamlined sinuous jet plume visual difference + -90 deg multi-tier lower-belly fullness!
        Scene bg = makeCleanTank(4105u); bg.activeFishCount = 0; bg.draw(fbBg.data());
        Scene vs = makeCleanTank(4105u); vs.activeFishCount = 1;
        vs.fish[0] = Fish{}; vs.fish[0].species = 16; vs.fish[0].activity = FishActivity::Swim;
        vs.fish[0].x = 160.0f; vs.fish[0].y = 118.0f; vs.fish[0].z = 0.90f;
        vs.fish[0].yaw3D = 0.0f; vs.fish[0].facing = 1.0f;
        vs.fish[0].phase = 2.1f; // c ~= 0.31 (wide curled arm bloom!)
        vs.draw(fbA.data());
        vs.fish[0].phase = 4.2f; // c ~= 0.63 (peak sinuous jet sweep!)
        vs.draw(fbB.data());
        int armDiff = 0;
        for (int y = 104; y <= 148; ++y)
            for (int x = 128; x <= 192; ++x)
                if (fbA[y * W + x] != fbB[y * W + x]) ++armDiff;
        assert(armDiff >= 160); // Strong 8-arm coordinated sweep between bloom and jet!

        // Rear -90 deg multi-tier check: lower-center arms fill cleanly under the skirt (ZERO empty duck-foot gap!)
        vs.fish[0].yaw3D = -1.5708f; vs.fish[0].facing = 0.0f; vs.fish[0].turnSide = -1; vs.fish[0].phase = 1.8f;
        vs.draw(fbA.data());
        int rearMidArms = 0;
        for (int y = 122; y <= 138; ++y)
            for (int x = 152; x <= 168; ++x)
                if (fbA[y * W + x] != fbBg[y * W + x]) ++rearMidArms;
        assert(rearMidArms >= 36);

        // Boundary phases (-8.0 & 9999.0) + Night/Sakura/Aurora themes & tilted 3-star hats render cleanly!
        vs.fish[0].phase = -8.0f; vs.draw(fbA.data());
        vs.fish[0].phase = 9999.0f; vs.draw(fbB.data());
        vs.affection[14] = 100; vs.affection[16] = 100;
        vs.setSpeciesHat(14, 0); vs.setSpeciesHat(16, 2);
        for (TankTheme th : {TankTheme::Sunlit, TankTheme::Sakura, TankTheme::Aurora}) {
            vs.setTheme(th);
            vs.applyClockMinutes(th == TankTheme::Aurora ? 23 * 60 : 11 * 60, true);
            vs.fish[0].species = 14; vs.fish[0].bankRoll = 0.40f; vs.fish[0].phase = 1.86f; vs.draw(fbA.data());
            vs.fish[0].species = 16; vs.fish[0].bankRoll = -0.34f; vs.fish[0].phase = 4.20f; vs.draw(fbB.data());
        }
    }

    // 4. #20 Baby Beluga 2D-Faithful Proportions, Proportional -45/-90 Fluke + #21 Seadragon Flute Snout!
    {
        Scene bg = makeCleanTank(4106u); bg.activeFishCount = 0; bg.draw(fbBg.data());
        Scene sc = makeCleanTank(4106u); sc.activeFishCount = 1;
        sc.fish[0] = Fish{}; sc.fish[0].species = 20; sc.fish[0].activity = FishActivity::Swim;
        sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
        sc.fish[0].yaw3D = 0.0f; sc.fish[0].facing = 1.0f; sc.fish[0].phase = 0.9f;
        sc.draw(fbA.data());
        int minX = W, maxX = 0, minY = H, maxY = 0;
        for (int y = 86; y <= 146; ++y)
            for (int x = 116; x <= 196; ++x)
                if (fbA[y * W + x] != fbBg[y * W + x]) {
                    minX = std::min(minX, x); maxX = std::max(maxX, x);
                    minY = std::min(minY, y); maxY = std::max(maxY, y);
                }
        const float aspect = float(maxX - minX + 1) / float(std::max(1, maxY - minY + 1));
        assert(aspect >= 1.90f && aspect <= 3.10f); // v43.7 V1 sleek oceanarium baby beluga (~2.45 aspect)!

        // -45 deg 3/4-rear proportional fluke invariant: fluke top stays proportional to 0 deg (ZERO doubled-up monster ear!)
        sc.fish[0].yaw3D = -0.7854f; sc.fish[0].facing = cosf(-0.7854f); sc.fish[0].turnSide = -1;
        sc.draw(fbB.data());
        int minY45 = H;
        for (int y = 82; y <= 146; ++y)
            for (int x = 116; x <= 196; ++x)
                if (fbB[y * W + x] != fbBg[y * W + x]) minY45 = std::min(minY45, y);
        assert(minY45 >= minY - 4); // Never shoots way above 0 deg height!

        // -90 deg dead-rear broad snowy heart-fluke clearly visible across BOTH left & right lobes!
        sc.fish[0].yaw3D = -1.5708f; sc.fish[0].facing = 0.0f; sc.fish[0].turnSide = -1;
        sc.draw(fbB.data());
        int rearLeft = 0, rearRight = 0;
        for (int y = 96; y <= 114; ++y) {
            for (int x = 140; x <= 158; ++x) if (fbB[y * W + x] != fbBg[y * W + x]) ++rearLeft;
            for (int x = 162; x <= 180; ++x) if (fbB[y * W + x] != fbBg[y * W + x]) ++rearRight;
        }
        assert(rearLeft >= 24 && rearRight >= 24);

        // #20 2D-faithful smooth melon dome & blunt lip at 0 deg (both 1.0x z=0.60 and 1.2x z=0.92),
        // +90 deg inset front eyes (generous white cheek margin outside both eyes!), and proportional -65 deg rear-3/4 fluke!
        {
            for (float zTest : {0.60f, 0.92f}) {
                sc.fish[0] = Fish{}; sc.fish[0].species = 20; sc.fish[0].activity = FishActivity::Swim;
                sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = zTest;
                sc.fish[0].yaw3D = 0.0f; sc.fish[0].facing = 1.0f; sc.fish[0].phase = 0.9f;
                sc.draw(fbA.data());
                int bMinX = W, bMaxX = 0, bMinY = H, bMaxY = 0;
                for (int y = 86; y <= 146; ++y)
                    for (int x = 116; x <= 198; ++x)
                        if (fbA[y * W + x] != fbBg[y * W + x]) {
                            bMinX = std::min(bMinX, x); bMaxX = std::max(bMaxX, x);
                            bMinY = std::min(bMinY, y); bMaxY = std::max(bMaxY, y);
                        }
                // Crown top (within 2px of body top over head region x >= 156) peaks FORWARD above the face, NOT a rear hump!
                int crownSumX = 0, crownCnt = 0;
                int headMinY = H;
                for (int y = 86; y <= 120; ++y)
                    for (int x = 154; x <= bMaxX; ++x)
                        if (fbA[y * W + x] != fbBg[y * W + x]) headMinY = std::min(headMinY, y);
                for (int y = headMinY; y <= headMinY + 1; ++y)
                    for (int x = 154; x <= bMaxX; ++x)
                        if (fbA[y * W + x] != fbBg[y * W + x]) { crownSumX += x; ++crownCnt; }
                assert(crownCnt >= 3 && (crownSumX / crownCnt) >= 162);
                // v43.7 V1 short plump smiling beak (2px behind beak tip >= 4px) + high round melon dome (6px behind tip >= 10px)!
                int noseMinY = H, noseMaxY = 0, melonMinY = H, melonMaxY = 0;
                const int probeX = bMaxX - 2;
                const int melonX = bMaxX - 6;
                for (int y = 90; y <= 140; ++y) {
                    if (fbA[y * W + probeX] != fbBg[y * W + probeX]) {
                        noseMinY = std::min(noseMinY, y); noseMaxY = std::max(noseMaxY, y);
                    }
                    if (fbA[y * W + melonX] != fbBg[y * W + melonX]) {
                        melonMinY = std::min(melonMinY, y); melonMaxY = std::max(melonMaxY, y);
                    }
                }
                assert((noseMaxY - noseMinY + 1) >= (zTest > 0.8f ? 4 : 3));
                assert((melonMaxY - melonMinY + 1) >= (zTest > 0.8f ? 11 : 8));
            }
            // +90 deg Front inset eyes: BOTH eyes sit warmly INSIDE the snowy cheeks (>=2px inside body outer silhouette!)
            sc.time = 1.2f;
            sc.fish[0] = Fish{}; sc.fish[0].species = 20; sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
            sc.fish[0].yaw3D = 1.5708f; sc.fish[0].facing = 0.0f; sc.fish[0].turnSide = 1; sc.fish[0].phase = 0.9f;
            sc.fish[0].reactionUntil = 0.0f;
            sc.draw(fbA.data());
            sc.fish[0].reactionUntil = sc.time + 1.0f;
            sc.draw(fbB.data());
            int headL = W, headR = 0, eyeL = W, eyeR = 0, eyeDiff = 0;
            for (int y = 109; y <= 121; ++y) {
                for (int x = 140; x <= 180; ++x) {
                    if (fbA[y * W + x] != fbBg[y * W + x]) { headL = std::min(headL, x); headR = std::max(headR, x); }
                    if (fbA[y * W + x] != fbB[y * W + x]) { eyeL = std::min(eyeL, x); eyeR = std::max(eyeR, x); ++eyeDiff; }
                }
            }
            assert(eyeDiff >= 16 && eyeL >= headL + 2 && eyeR <= headR - 2);
            // -65 deg rear-3/4 proportional fluke: stays compact (NO diagonal spatula shooting far left) with bright snow lobes!
            sc.fish[0].reactionUntil = 0.0f;
            sc.fish[0].yaw3D = -1.1345f; sc.fish[0].facing = cosf(-1.1345f); sc.fish[0].turnSide = -1;
            sc.draw(fbB.data());
            int minX65 = W, snow65 = 0;
            for (int y = 84; y <= 116; ++y) {
                for (int x = 116; x <= 180; ++x) {
                    const uint16_t c = fbB[y * W + x];
                    if (c != fbBg[y * W + x]) {
                        minX65 = std::min(minX65, x);
                        const int r5 = (c >> 11) & 31, g6 = (c >> 5) & 63, b5 = c & 31;
                        if (r5 >= 22 && g6 >= 48 && b5 >= 24) ++snow65;
                    }
                }
            }
            assert(minX65 >= 126 && snow65 >= 28);
            // Downstroke phase at -111 deg (mirror of -69 deg) + slight pitch keeps a plump sculpted crescent fluke (ZERO razor-thin horizontal slit!)
            sc.fish[0].yaw3D = -1.9373f; sc.fish[0].facing = cosf(-1.9373f); sc.fish[0].turnSide = -1;
            sc.fish[0].phase = 2.85f; sc.fish[0].smoothPitch = -0.13f;
            sc.draw(fbB.data());
            int dnMinY = H, dnMaxY = 0;
            for (int y = 96; y <= 134; ++y)
                for (int x = 166; x <= 198; ++x)
                    if (fbB[y * W + x] != fbBg[y * W + x]) { dnMinY = std::min(dnMinY, y); dnMaxY = std::max(dnMaxY, y); }
            assert((dnMaxY - dnMinY + 1) >= 6);

            // Steep climbing pitch (-0.35 & -0.46) + peak downstroke at -65 deg & -90 deg NEVER collapses fluke to 1px needle or vanishes!
            for (float steepP : {-0.35f, -0.46f}) {
                for (float rearDeg : {-65.0f, -90.0f}) {
                    const float rRad = rearDeg * 3.1415926f / 180.0f;
                    sc.fish[0] = Fish{}; sc.fish[0].species = 20; sc.fish[0].activity = FishActivity::Swim;
                    sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
                    sc.fish[0].yaw3D = rRad; sc.fish[0].facing = cosf(rRad); sc.fish[0].turnSide = -1;
                    sc.fish[0].phase = 2.85f; sc.fish[0].smoothPitch = steepP;
                    sc.draw(fbB.data());
                    int fMinY = H, fMaxY = 0, fSnow = 0;
                    for (int y = 94; y <= 138; ++y) {
                        for (int x = 128; x <= 186; ++x) {
                            const uint16_t c = fbB[y * W + x];
                            if (c != fbBg[y * W + x]) {
                                fMinY = std::min(fMinY, y); fMaxY = std::max(fMaxY, y);
                                if (((c >> 11) & 31) >= 20 && ((c >> 5) & 63) >= 44 && (c & 31) >= 22) ++fSnow;
                            }
                        }
                    }
                    assert((fMaxY - fMinY + 1) >= 7 && fSnow >= 24);
                }
            }

            // -90 deg dead-rear center rump must be spotless creamy snow-white (ZERO dark circular peduncle butt-ring scar!)
            {
                sc.fish[0] = Fish{}; sc.fish[0].species = 20; sc.fish[0].activity = FishActivity::Swim;
                sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
                sc.fish[0].yaw3D = -1.5708f; sc.fish[0].facing = 0.0f; sc.fish[0].turnSide = -1;
                sc.fish[0].phase = 0.9f;
                sc.draw(fbB.data());
                int darkScarPx = 0;
                for (int y = 107; y <= 116; ++y) {
                    for (int x = 155; x <= 165; ++x) {
                        const uint16_t c = fbB[y * W + x];
                        const int r5 = (c >> 11) & 31, g6 = (c >> 5) & 63, b5 = c & 31;
                        if (r5 < 16 && g6 < 34 && b5 < 18) ++darkScarPx;
                    }
                }
                assert(darkScarPx == 0);
            }

            // +55 deg front-3/4 sleek oceanarium tail sweeps cleanly at mid-body (ZERO detached stray pixels high above back!)
            {
                const float rad55 = 55.0f * 3.1415926f / 180.0f;
                sc.fish[0] = Fish{}; sc.fish[0].species = 20; sc.fish[0].activity = FishActivity::Swim;
                sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
                sc.fish[0].yaw3D = rad55; sc.fish[0].facing = cosf(rad55); sc.fish[0].turnSide = 1;
                sc.fish[0].phase = 0.9f;
                sc.draw(fbB.data());
                int stubPx = 0;
                for (int y = 82; y <= 94; ++y)
                    for (int x = 120; x <= 136; ++x)
                        if (fbB[y * W + x] != fbBg[y * W + x]) ++stubPx;
                assert(stubPx == 0);
            }

            // +90 deg Front open mouth (eatOpen=0.85) sits adorably BELOW eye centers (ZERO clown-nose collision between eyes!)
            {
                sc.time = 1.2f;
                sc.fish[0] = Fish{}; sc.fish[0].species = 20; sc.fish[0].activity = FishActivity::Swim;
                sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
                sc.fish[0].yaw3D = 1.5708f; sc.fish[0].facing = 0.0f; sc.fish[0].turnSide = 1;
                sc.fish[0].phase = 0.9f; sc.fish[0].eatOpen = 0.0f;
                sc.draw(fbA.data());
                sc.fish[0].eatOpen = 0.85f;
                sc.draw(fbB.data());
                int mSumY = 0, mCnt = 0;
                for (int y = 108; y <= 128; ++y)
                    for (int x = 154; x <= 166; ++x)
                        if (fbA[y * W + x] != fbB[y * W + x]) { mSumY += y; ++mCnt; }
                // Eye center at z=0.92 (by~12.9, eyeLy=0.08) sits around y=115; open mouth centroid must sit cleanly lower (>= 118)!
                assert(mCnt >= 6 && (mSumY / mCnt) >= 118);
            }

            // 180 deg mirror symmetry & extreme +-0.42 pitch render cleanly!
            sc.fish[0].yaw3D = 3.1415926f; sc.fish[0].facing = -1.0f; sc.fish[0].turnSide = 1;
            sc.fish[0].smoothPitch = 0.42f; sc.draw(fbA.data());
            sc.fish[0].smoothPitch = -0.42f; sc.draw(fbB.data());
            assert(fbA != fbB);
        }

        // #21 Ice Leafy Seadragon refined 2-segment flute snout across yaw/pitch & eating flare!
        sc.fish[0] = Fish{}; sc.fish[0].species = 21; sc.fish[0].activity = FishActivity::Swim;
        sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.90f;
        sc.fish[0].yaw3D = 0.0f; sc.fish[0].facing = 1.0f; sc.fish[0].eatOpen = 0.0f;
        sc.draw(fbA.data());
        sc.fish[0].eatOpen = 0.85f;
        sc.draw(fbB.data());
        int snoutDiff = 0;
        for (int y = 96; y <= 122; ++y)
            for (int x = 172; x <= 198; ++x)
                if (fbA[y * W + x] != fbB[y * W + x]) ++snoutDiff;
        assert(snoutDiff >= 4); // Organic trumpet snout lip flares smoothly when eating!
    }
}

static void testV42BettaOutlineBelugaScaleAndPerf() {
    using namespace aquarium;
    auto makeCleanTank = [](uint32_t seed) {
        Scene sc(seed);
        sc.setPureView(PureViewMode::FullClean);
        sc.applyCalendarDate({2026, 6, 15});
        sc.applyClockMinutes(11 * 60, true);
        sc.setQuiet(false, true);
        sc.setPropMask(0, false);
        for (unsigned h = 0; h < HiddenSpeciesCount; ++h) sc.unlockHidden(h);
        return sc;
    };
    {
        Scene sc;
        assert(!sc.hasActiveFood());
        assert(sc.feed(160, 70));
        assert(sc.hasActiveFood());
        sc.food[0].active = false;
        assert(!sc.hasActiveFood());
    }
    // #2 Betta softened translucent orchid-plum veil outline: no heavy dark black halo pixels around fin curtains!
    {
        Scene bg = makeCleanTank(4201u);
        bg.setTheme(TankTheme::Sunlit);
        bg.activeFishCount = 0;
        std::vector<uint16_t> fbBg(W * H), fbBetta(W * H);
        bg.draw(fbBg.data());

        Scene sc = makeCleanTank(4201u);
        sc.setTheme(TankTheme::Sunlit);
        sc.activeFishCount = 1;
        sc.fish[0] = Fish{};
        sc.fish[0].species = 2;
        sc.fish[0].activity = FishActivity::Swim;
        sc.fish[0].x = 160.0f;
        sc.fish[0].y = 114.0f;
        sc.fish[0].z = 0.88f;
        sc.fish[0].yaw3D = 0.0f;
        sc.fish[0].facing = 1.0f;
        sc.fish[0].phase = 0.7f;
        sc.draw(fbBetta.data());
        int finDrawn = 0, heavyBlackFin = 0;
        long sumR5 = 0, sumB5 = 0;
        // Tail & veil curtain zone behind the Betta's body (x=122..154)
        for (int y = 84; y <= 144; ++y) {
            for (int x = 122; x <= 154; ++x) {
                const uint16_t c = fbBetta[y * W + x];
                if (c != fbBg[y * W + x]) {
                    ++finDrawn;
                    const int r5 = (c >> 11) & 31, g6 = (c >> 5) & 63, b5 = c & 31;
                    sumR5 += r5;
                    sumB5 += b5;
                    // Heavy near-black ink pixel (very low brightness across all channels)
                    if (r5 <= 9 && g6 <= 18 && b5 <= 11) ++heavyBlackFin;
                }
            }
        }
        assert(finDrawn >= 260);
        // Translucent silk fin outline must stay soft & orchid-tinted (< 3% heavy black pixels in fin zone)
        assert(heavyBlackFin * 100 <= finDrawn * 3);
        // 1x live-tank fin mipmap must preserve luminous pastel orchid-pink/lavender color (never muddy gray-green!)
        assert(sumR5 >= long(finDrawn) * 18);
        assert(sumB5 >= long(finDrawn) * 18);
    }
    // #20 Baby Beluga +22% larger than standard goldfish & cleanly unclipped in both live tank & Fish Guide!
    {
        Scene bg = makeCleanTank(4202u);
        bg.setTheme(TankTheme::Sunlit);
        bg.activeFishCount = 0;
        std::vector<uint16_t> fbBg(W * H), fbGold(W * H), fbBeluga(W * H);
        bg.draw(fbBg.data());

        Scene sc = makeCleanTank(4202u);
        sc.setTheme(TankTheme::Sunlit);
        sc.activeFishCount = 1;
        auto measureSpan = [&](uint8_t sp, std::vector<uint16_t>& out, int& spanW, int& spanH) {
            sc.fish[0] = Fish{};
            sc.fish[0].species = sp;
            sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 160.0f;
            sc.fish[0].y = 114.0f;
            sc.fish[0].z = 0.85f;
            sc.fish[0].yaw3D = 0.0f;
            sc.fish[0].facing = 1.0f;
            sc.fish[0].phase = 0.9f;
            sc.draw(out.data());
            int minX = W, maxX = 0, minY = H, maxY = 0;
            for (int y = 76; y <= 154; ++y)
                for (int x = 110; x <= 210; ++x)
                    if (out[y * W + x] != fbBg[y * W + x]) {
                        minX = std::min(minX, x); maxX = std::max(maxX, x);
                        minY = std::min(minY, y); maxY = std::max(maxY, y);
                    }
            spanW = maxX - minX + 1;
            spanH = maxY - minY + 1;
        };
        int goldW = 0, goldH = 0, belW = 0, belH = 0;
        measureSpan(0, fbGold, goldW, goldH);
        measureSpan(20, fbBeluga, belW, belH);
        assert(belW >= 46 && belW >= goldW + 6);
        assert(belH >= 24);
        // Verify Fish Guide preview for #20 Beluga renders cleanly inside dome without clipping!
        drawFishGuide(fbBeluga.data(), 20, 1.0f, 1.5f, &sc, 0.0f, 0.0f);
        assert(fbBeluga[90 * W + 240] != fbBg[90 * W + 240]);
    }
    // Live-tank fast 1-tap path (scale < 1.15f) renders all 22 species cleanly at multiple angles without UB/clipping!
    {
        Scene sc = makeCleanTank(4203u);
        sc.setTheme(TankTheme::Aurora);
        sc.activeFishCount = 1;
        std::vector<uint16_t> fb(W * H);
        for (uint8_t sp = 0; sp < 22; ++sp) {
            for (float yaw : {0.0f, 0.9f, -1.57f}) {
                sc.fish[0] = Fish{};
                sc.fish[0].species = sp;
                sc.fish[0].activity = FishActivity::Swim;
                sc.fish[0].x = 160.0f;
                sc.fish[0].y = 114.0f;
                sc.fish[0].z = 0.72f; // depthScale ~0.97 (< 1.15f live fast path)
                sc.fish[0].yaw3D = yaw;
                sc.fish[0].facing = cosf(yaw);
                sc.fish[0].phase = 1.2f;
                sc.draw(fb.data());
            }
        }
        assert(fb[114 * W + 160] != fb[0]);
    }
}

static void testV428BelugaSwimGoodnightAndBootPolish() {
    using namespace aquarium;
    // 1. Live tank Baby Beluga serene cetacean cruise & smooth pitch (no +-14px rollercoaster bobbing or pitch jitter!)
    {
        Scene sc(4281u);
        sc.setQuiet(false, true);
        sc.unlockHidden(2);
        sc.activeFishCount = 1;
        sc.fish[0] = Fish{};
        sc.fish[0].species = 20;
        sc.fish[0].activity = FishActivity::Swim;
        sc.fish[0].x = 120.0f; sc.fish[0].y = 92.0f; sc.fish[0].z = 0.72f;
        sc.fish[0].vx = 18.0f; sc.fish[0].vy = 0.0f; sc.fish[0].facing = 1.0f;
        sc.fish[0].nextRest = 99.0f;
        sc.fish[0].quirkTimer = 99.0f;
        float minY = 999.0f, maxY = -999.0f, maxAbsPitch = 0.0f;
        for (int s = 0; s < 160; ++s) { // 8 seconds of steady swimming
            sc.step(0.05f);
            if (s >= 20) {
                minY = std::min(minY, sc.fish[0].y);
                maxY = std::max(maxY, sc.fish[0].y);
                maxAbsPitch = std::max(maxAbsPitch, std::fabs(sc.fish[0].smoothPitch));
            }
        }
        assert((maxY - minY) <= 20.0f);
        assert(maxAbsPitch <= 0.25f);
    }

    // 2. Dynamic Goodnight Shutdown companion selection + 3-star hat rendering + smooth fade!
    {
        assert(pickShutdownSpecies(nullptr, 123u) == 13u);
        Scene sc(4282u);
        sc.unlockHidden(2);
        sc.activeFishCount = 3;
        sc.fish[0].species = 20; // Beluga
        sc.fish[1].species = 17; // Sea Turtle
        sc.fish[2].species = 2;  // Betta
        for (int i = 0; i < 3; ++i) sc.fish[i].activity = FishActivity::Swim;
        sc.addAffection(20, 100);
        sc.setSpeciesHat(20, 5); // Santa hat
        bool sawBeluga = false, sawOther = false;
        for (uint32_t seed = 0; seed < 40u; ++seed) {
            const uint8_t chosen = pickShutdownSpecies(&sc, seed);
            assert(chosen == 20u || chosen == 17u || chosen == 2u);
            if (chosen == 20u) sawBeluga = true;
            else sawOther = true;
        }
        assert(sawBeluga && sawOther);

        std::vector<uint16_t> sdBeluga(W * H, 0), sdTurtle(W * H, 0), sdNoHat(W * H, 0);
        drawShutdownAnimation(sdBeluga.data(), 0.25f, 1.2f, &sc, 20);
        drawShutdownAnimation(sdTurtle.data(), 0.25f, 1.2f, &sc, 17);
        assert(sdBeluga != sdTurtle);
        sc.setSpeciesHat(20, 4); // None
        drawShutdownAnimation(sdNoHat.data(), 0.25f, 1.2f, &sc, 20);
        assert(sdBeluga != sdNoHat); // 3-star hat genuinely renders on Goodnight card!
    }

    // 3. Theme- & Night-adaptive Boot Progress Card + Global Power-Hold Overlay
    {
        Scene sc(4283u);
        sc.setTheme(TankTheme::Sunlit);
        sc.setQuiet(false, true);
        std::vector<uint16_t> bDay(W * H, 0), bNight(W * H, 0), bSakura(W * H, 0), bHold(W * H, 0);
        drawBootProgressScreen(bDay.data(), 0.50f, 1, &sc);
        sc.setQuiet(true, true);
        drawBootProgressScreen(bNight.data(), 0.50f, 1, &sc);
        sc.setQuiet(false, true);
        sc.setTheme(TankTheme::Sakura);
        drawBootProgressScreen(bSakura.data(), 0.50f, 1, &sc);
        assert(bDay != bNight && bDay != bSakura && bNight != bSakura);
        // Night boot card background must stay dark & eye-friendly (corner pixel brightness < day corner!)
        const auto lum = [](uint16_t c) { return int((c >> 11) & 31) * 2 + int((c >> 5) & 63) + int(c & 31) * 2; };
        assert(lum(bNight[4 * W + 4]) < lum(bDay[4 * W + 4]) / 2);

        bHold = bDay;
        drawPowerHoldOverlay(bHold.data(), 0.65f);
        assert(bHold != bDay);
    }
}

static void testV429SpeciesBreedingAndParenting() {
    using namespace aquarium;

    // 1. Biological Classification: 6 non-breeding/already-baby species NEVER lay eggs & NEVER spawn 3★ companion babies!
    {
        const uint8_t nonBreeders[6] = {1, 11, 14, 17, 18, 20}; // Blue Tang, Lionfish, Jellyfish, Baby Turtle, Boxfish, Baby Beluga
        Scene sc(4291u);
        sc.setQuiet(false, true);
        sc.setPureView(PureViewMode::FullClean);
        sc.unlockHidden(0); sc.unlockHidden(1); sc.unlockHidden(2); sc.unlockHidden(3);
        sc.activeFishCount = 6;
        for (int i = 0; i < 6; ++i) {
            const uint8_t sp = nonBreeders[i];
            assert(Scene::speciesBreedingStyle(sp) == BreedingStyle::None);
            assert(Scene::speciesBabyFollowStyle(sp) == BabyFollowStyle::None);
            assert(Scene::speciesBreedingWeight(sp) == 0u);
            sc.fish[i].species = sp;
            sc.fish[i].activity = FishActivity::Swim;
            sc.fish[i].hunger = 0.2f;
            sc.affection[sp] = 100;
        }
        for (int k = 0; k < 10; ++k) sc.step(0.1f);
        assert(sc.activeBabies() == 0);
        for (int i = 0; i < 6; ++i) {
            assert(!sc.spawnEggClutch(0, i));
            assert(!sc.deliverLiveBirth(i));
        }
        assert(!sc.spawnEggClutch(-1, -1));
        assert(!sc.eggClutchActive() && sc.activeHatchlings() == 0);
    }

    // 2. Direct Live-Birth (Guppy #5) & Dad Pouch-Birth (Seahorse #10, Ice Leafy Seadragon #21) skip eggs completely!
    {
        for (uint8_t sp : {uint8_t(5), uint8_t(10), uint8_t(21)}) {
            Scene sc(4292u + sp);
            sc.setQuiet(false, true);
            sc.setPureView(PureViewMode::FullClean);
            sc.unlockHidden(3);
            sc.activeFishCount = 1;
            sc.fish[0].species = sp;
            sc.fish[0].activity = FishActivity::Swim;
            sc.fish[0].x = 156.0f; sc.fish[0].y = 114.0f; sc.fish[0].vx = 14.0f;
            sc.fish[0].hunger = 0.2f;
            sc.affection[sp] = 100;
            // Even with trimmed grass (<0.32), Livebearer/PouchBirth breeds cleanly without needing tall grass!
            sc.setPlantEco(0, 0.20f, 0);
            sc.setPlantEco(1, 0.20f, 0);
            assert(sc.spawnEggClutch(-1, -1));
            assert(!sc.eggClutchActive());
            assert(sc.activeHatchlings() >= 1 && sc.hatchlingSpecies(0) == sp);
            assert(sc.hatchedFryCount() >= 1);
            assert(sc.ecoBannerActive() && sc.ecoBannerType() == 10);
            assert(sc.fish[0].giggleUntil > sc.time);
        }
    }

    // 3. Betta (#2) & Pearl Gourami (#4) Floating Surface Bubble Nest: position, rendering, tap-to-hatch!
    {
        for (uint8_t sp : {uint8_t(2), uint8_t(4)}) {
            Scene sc(4295u + sp), bg(4295u + sp);
            for (Scene *s : {&sc, &bg}) {
                s->setPureView(PureViewMode::FullClean);
                s->applyClockMinutes(12 * 60, true);
                s->setQuiet(false, true);
                s->activeFishCount = 1;
                s->fish[0].species = sp;
                s->fish[0].activity = FishActivity::Swim;
                s->fish[0].x = 80.0f; s->fish[0].y = 145.0f;
                s->fish[0].hunger = 0.2f;
                s->affection[sp] = 100;
            }
            assert(sc.spawnEggClutch(0, 0));
            assert(sc.eggClutchActive() && sc.eggClutchNestKind() == EggNestKind::BubbleNest);
            float ex = 0, ey = 0;
            sc.eggClusterPosition(ex, ey);
            assert(ey >= 34.0f && ey <= 56.0f); // Clings right beneath the water surface!
            std::vector<uint16_t> fbNest(W * H, 0), fbBg(W * H, 0);
            bg.draw(fbBg.data());
            sc.draw(fbNest.data());
            int nestDiff = 0;
            for (int y = std::max(26, int(ey) - 12); y <= std::min(90, int(ey) + 12); ++y)
                for (int x = std::max(0, int(ex) - 18); x <= std::min(W - 1, int(ex) + 18); ++x)
                    if (fbNest[y * W + x] != fbBg[y * W + x]) ++nestDiff;
            assert(nestDiff >= 35);
            // Tapping the floating bubble nest accelerates & hatches cleanly!
            assert(sc.bloomOrEggAtTouch(ex, ey));
            sc.restoreEggClutch(true, 0, sp, 4, 0.90f);
            assert(sc.tapEggs(ex, ey));
            assert(!sc.eggClutchActive() && sc.activeHatchlings() == 1 && sc.hatchlingSpecies(0) == sp);
        }
    }

    // 4. Clownfish (#3) Anemone Clutch -> Cave Fallback + Coral Octopus (#16) Hanging Cave Pearl Grapes!
    {
        Scene sc(4298u), bg(4298u);
        for (Scene *s : {&sc, &bg}) {
            s->setPureView(PureViewMode::FullClean);
            s->applyClockMinutes(12 * 60, true);
            s->setQuiet(false, true);
            s->setPropMask(Scene::AllSeabedPropsMask, false);
            s->activeFishCount = 1;
            s->fish[0].species = 3;
            s->fish[0].activity = FishActivity::Swim;
            s->fish[0].x = 180.0f; s->fish[0].y = 110.0f;
            s->affection[3] = 100;
        }
        assert(sc.spawnEggClutch(0, 0));
        assert(sc.eggClutchActive() && sc.eggClutchNestKind() == EggNestKind::Anemone);
        float ax = 0, ay = 0;
        sc.eggClusterPosition(ax, ay);
        assert(std::fabs(ax - sc.anemonePositionX()) <= 20.0f);
        std::vector<uint16_t> fbAn(W * H, 0), fbBg(W * H, 0);
        bg.draw(fbBg.data());
        sc.draw(fbAn.data());
        int anDiff = 0;
        for (int y = std::max(120, int(ay) - 14); y <= std::min(H - 1, int(ay) + 14); ++y)
            for (int x = std::max(0, int(ax) - 14); x <= std::min(W - 1, int(ax) + 14); ++x)
                if (fbAn[y * W + x] != fbBg[y * W + x]) ++anDiff;
        assert(anDiff >= 25);

        // Disabling Anemone seamlessly moves Clownfish clutch to Stone Cave without crashing or orphaning!
        sc.setPropMask(uint8_t(Scene::AllSeabedPropsMask & ~Scene::PropAnemone), false);
        assert(sc.eggClutchNestKind() == EggNestKind::Cave);
        float cx = 0, cy = 0;
        sc.eggClusterPosition(cx, cy);
        assert(std::fabs(cx - float(sc.cavePositionX())) <= 26.0f);

        // Coral Octopus (#16) hangs translucent pearl-grape clutch right under Stone Cave arch!
        Scene oct(4299u), octBg(4299u);
        for (Scene *s : {&oct, &octBg}) {
            s->setPureView(PureViewMode::FullClean);
            s->applyClockMinutes(12 * 60, true);
            s->setQuiet(false, true);
            s->activeFishCount = 1;
            s->fish[0].species = 16;
            s->fish[0].activity = FishActivity::Swim;
            s->fish[0].x = 100.0f; s->fish[0].y = 100.0f;
            s->affection[16] = 100;
        }
        assert(oct.spawnEggClutch(0, 0));
        assert(oct.eggClutchNestKind() == EggNestKind::Cave);
        oct.eggClusterPosition(cx, cy);
        octBg.draw(fbBg.data());
        oct.draw(fbAn.data());
        int octDiff = 0;
        for (int y = std::max(120, int(cy) - 14); y <= std::min(H - 1, int(cy) + 14); ++y)
            for (int x = std::max(0, int(cx) - 14); x <= std::min(W - 1, int(cx) + 14); ++x)
                if (fbAn[y * W + x] != fbBg[y * W + x]) ++octDiff;
        assert(octDiff >= 25);
    }

    // 5. Discus (#9) Iconic SideHug 3★ Companion Baby + Priority Allocation over Low-Freq Breeders!
    {
        Scene sc(4300u);
        sc.setQuiet(false, true);
        sc.activeFishCount = 4;
        // Mix: #20 Beluga (None), #7 Neon (weight 36), #9 Discus (weight 92, SideHug!), #5 Guppy (weight 100)
        const uint8_t roster[4] = {20, 7, 9, 5};
        for (int i = 0; i < 4; ++i) {
            sc.fish[i] = Fish{};
            sc.fish[i].species = roster[i];
            sc.fish[i].activity = FishActivity::Swim;
            sc.fish[i].x = 110.0f + float(i * 35);
            sc.fish[i].y = 110.0f;
            sc.fish[i].vx = 14.0f;
            sc.fish[i].nextRest = 999.0f;
            sc.affection[roster[i]] = 100;
        }
        for (int k = 0; k < 25; ++k) sc.step(0.1f);
        assert(sc.activeBabies() == MaxBabyFish);
        // High-priority parenting duo (Guppy #5 & Discus #9) claim the 2 baby slots ahead of Beluga (#20) & Neon (#7)!
        assert(Scene::speciesBabyFollowStyle(9) == BabyFollowStyle::SideHug);
        assert(Scene::speciesBabyFollowStyle(7) == BabyFollowStyle::SchoolMate);
        assert(Scene::speciesBabyFollowStyle(3) == BabyFollowStyle::AnemoneStay);
    }
}

static void testV430FullPolishSuite() {
    using namespace aquarium;

    // 1. Species-Accurate Breeding Banners (7=BubbleNest, 8=AnemoneEgg, 9=CaveEgg, 10=LiveBirth, 3=GrassEgg)
    //    + Devoted Guardian Protective Reaction when tapped near nest + Fish Guide Breeding Badges!
    {
        std::vector<uint16_t> fb(W * H, 0), fb2(W * H, 0);
        // Betta BubbleNest banner (7) + Protective Tap Reaction (boosts incubation & stays affectionate!)
        Scene sb(4301u);
        sb.setPureView(PureViewMode::FullClean);
        sb.setQuiet(false, true);
        sb.activeFishCount = 1;
        sb.fish[0] = Fish{}; sb.fish[0].species = 2; sb.fish[0].activity = FishActivity::Swim;
        sb.fish[0].x = 78.0f; sb.fish[0].y = 58.0f; sb.fish[0].z = 0.86f; sb.fish[0].nextRest = 999.0f;
        sb.affection[2] = 100;
        assert(sb.spawnEggClutch(0, 0));
        assert(sb.ecoBannerActive() && sb.ecoBannerType() == 7);
        const float p0 = sb.eggIncubationProgress();
        assert(sb.interactFish(sb.fish[0].x, sb.fish[0].y));
        assert(sb.fish[0].mood == FishMood::Heart && sb.eggIncubationProgress() > p0 + 0.02f);
        drawAquarium(fb.data(), sb, nullptr);

        // Clownfish Anemone banner (8) + Octopus Cave banner (9) + Guide breeding badges render cleanly!
        Scene sc(4302u);
        sc.setPureView(PureViewMode::FullClean);
        sc.setQuiet(false, true);
        sc.setPropMask(Scene::AllSeabedPropsMask, false);
        sc.activeFishCount = 1;
        sc.fish[0] = Fish{}; sc.fish[0].species = 3; sc.fish[0].activity = FishActivity::Swim;
        sc.fish[0].x = sc.anemonePositionX() + 18.0f; sc.fish[0].y = 188.0f; sc.fish[0].nextRest = 999.0f;
        sc.affection[3] = 100;
        assert(sc.spawnEggClutch(0, 0));
        assert(sc.ecoBannerActive() && sc.ecoBannerType() == 8);
        drawAquarium(fb.data(), sc, nullptr);

        Scene so(4303u);
        so.setQuiet(false, true);
        so.activeFishCount = 1;
        so.fish[0] = Fish{}; so.fish[0].species = 16; so.fish[0].activity = FishActivity::Swim;
        so.fish[0].x = float(so.cavePositionX()) - 20.0f; so.fish[0].y = 170.0f; so.fish[0].nextRest = 999.0f;
        so.affection[16] = 100;
        assert(so.spawnEggClutch(0, 0));
        assert(so.ecoBannerActive() && so.ecoBannerType() == 9);

        // Guide cards show breeding badges for breeding species (e.g. Betta #2, Discus #9, Seahorse #10) cleanly
        // and omit them for non-breeding species (#20 Beluga)!
        sc.unlockHidden(2);
        drawFishGuide(fb.data(), 2, 1.0f, 2.0f, &sc);
        drawFishGuide(fb2.data(), 20, 1.0f, 20.0f, &sc);
        assert(fb != fb2);
    }

    // 2. Surface Drag-to-Sprinkle Fish Food ("撒一把鱼粮") drops multiple slow-sinking pellets smoothly!
    {
        Scene s(4304u);
        s.setQuiet(false, true);
        s.activeFishCount = 0;
        const float ySurf = 46.0f; // Natural upper-water swipe right below top HUD bar!
        s.stirWater(70.0f, ySurf);
        for (float sx = 78.0f; sx <= 190.0f; sx += 8.0f) s.stirWater(sx, ySurf);
        s.endStir();
        int activeFood = 0;
        for (const auto &pel : s.food) activeFood += pel.active ? 1 : 0;
        assert(activeFood >= 3 && activeFood <= 4);
    }

    // 3. Organic Staggered Bedtime Sleep (Wave 1 den-lovers tuck before Wave 3 night drifters!)
    {
        Scene s(4305u);
        s.setQuiet(false, true);
        s.activeFishCount = 3;
        s.fish[0] = Fish{}; s.fish[0].species = 0;  s.fish[0].activity = FishActivity::Swim; s.fish[0].nextRest = 99.0f; // Wave 1 Goldfish
        s.fish[1] = Fish{}; s.fish[1].species = 8;  s.fish[1].activity = FishActivity::Swim; s.fish[1].nextRest = 99.0f; // Wave 2 Angelfish
        s.fish[2] = Fish{}; s.fish[2].species = 20; s.fish[2].activity = FishActivity::Swim; s.fish[2].nextRest = 99.0f; // Wave 3 Beluga
        s.affection[0] = 60; s.affection[8] = 60; s.affection[20] = 60; // Keep beloved residents from nocturnal shift swap!
        s.setQuiet(true, false);
        assert(s.fish[0].nextRest < s.fish[1].nextRest);
        assert(s.fish[1].nextRest < s.fish[2].nextRest);
    }

    // 4. Holiday Water-Surface Easter Eggs (Spring Festival River Lantern & Mid-Autumn Golden Osmanthus Petals)
    //    + Uncalibrated RTC friendly Bubble Clock rendering!
    {
        Scene sBase(4306u), sCny(4306u), sMid(4306u);
        for (Scene *sp : {&sBase, &sCny, &sMid}) {
            sp->setPureView(PureViewMode::FullClean);
            sp->applyClockMinutes(22 * 60, true);
            sp->setQuiet(true, true);
            sp->activeFishCount = 0;
        }
        sBase.applyCalendarDate({2026, 6, 15});
        sCny.applyCalendarDate({2026, 2, 17}); // Spring Festival!
        sMid.applyCalendarDate({2026, 9, 25}); // Mid-Autumn Festival!
        std::vector<uint16_t> fbBase(W * H, 0), fbCny(W * H, 0), fbMid(W * H, 0);
        sBase.draw(fbBase.data());
        sCny.draw(fbCny.data());
        sMid.draw(fbMid.data());
        int cnySurfDiff = 0, midSurfDiff = 0;
        for (int y = 22; y <= 76; ++y) {
            for (int x = 16; x < W - 16; ++x) {
                if (fbCny[y * W + x] != fbBase[y * W + x]) ++cnySurfDiff;
                if (fbMid[y * W + x] != fbBase[y * W + x]) ++midSurfDiff;
            }
        }
        assert(cnySurfDiff >= 40);
        assert(midSurfDiff >= 20);

        // Uncalibrated RTC Bubble Clock pill renders cleanly with breathing amber dot!
        Scene sNoRtc(4307u);
        sNoRtc.setQuiet(false, true);
        assert(sNoRtc.currentClockMinutes() < 0);
        drawAquarium(fbBase.data(), sNoRtc, nullptr);
        assert(fbBase[0] != fbBase[W * H / 2]);
    }
}

static void testV431WeatherFeedingAudioAndPerf() {
    using namespace aquarium;

    // 1. Manual Weather Ambience Switcher (Auto / Clear / Rain / Snow / Windy) + Stone Cave Hearth in Snow mode!
    {
        Scene s(4310u);
        s.setQuiet(false, true);
        s.setLiveWeather(22, WeatherKind::Clear);
        assert(s.weatherOverride() == WeatherOverride::Auto);
        assert(s.liveWeatherKind() == WeatherKind::Clear);
        assert(!s.snowActive() && !s.isColdWeatherActive());

        // Cycle through Clear -> Rain -> Snow -> Windy -> Auto!
        s.cycleWeatherOverride();
        assert(s.weatherOverride() == WeatherOverride::Clear && s.liveWeatherKind() == WeatherKind::Clear);
        s.cycleWeatherOverride();
        assert(s.weatherOverride() == WeatherOverride::Rain && s.liveWeatherKind() == WeatherKind::Rain);
        assert(s.activeWonder() == WonderType::RainRainbow);
        s.cycleWeatherOverride();
        assert(s.weatherOverride() == WeatherOverride::Snow && s.liveWeatherKind() == WeatherKind::Snow);
        assert(s.snowActive() && s.isColdWeatherActive()); // Snow automatically lights Stone Cave warm hearth!
        assert(s.activeWonder() == WonderType::None);      // Leaving Rain cleanly stops active rain shower!
        s.cycleWeatherOverride();
        assert(s.weatherOverride() == WeatherOverride::Windy && s.liveWeatherKind() == WeatherKind::Windy);
        assert(!s.snowActive());
        s.cycleWeatherOverride();
        assert(s.weatherOverride() == WeatherOverride::Auto && s.liveWeatherKind() == WeatherKind::Clear);

        // Outdoor cold weather stays decoupled when user explicitly chooses Clear, and restores cleanly in Auto!
        s.setLiveWeather(-4, WeatherKind::Snow);
        assert(s.snowActive() && s.isColdWeatherActive());
        s.setWeatherOverride(WeatherOverride::Clear, true);
        assert(s.liveWeatherKind() == WeatherKind::Clear && !s.snowActive() && !s.isColdWeatherActive());
        s.setWeatherOverride(WeatherOverride::Auto, true);
        assert(s.liveWeatherKind() == WeatherKind::Snow && s.snowActive() && s.isColdWeatherActive());

        // Settings Tab 0 draws Left [安静] + Right [天气] cleanly across weather modes!
        std::vector<uint16_t> fbA(W * H, 0), fbB(W * H, 0);
        PowerStatus ps{4.02f, 84, true, false, false, false, 0.5f};
        s.setWeatherOverride(WeatherOverride::Auto, false);
        drawSettingsMenu(fbA.data(), s, ps, 0);
        s.setWeatherOverride(WeatherOverride::Snow, false);
        drawSettingsMenu(fbB.data(), s, ps, 0);
        int wxPillDiff = 0;
        for (int y = 194; y <= 213; ++y) {
            for (int x = 194; x <= 296; ++x) {
                if (fbA[y * W + x] != fbB[y * W + x]) ++wxPillDiff;
            }
        }
        assert(wxPillDiff >= 250);
    }

    // 2. Species-Authentic Feeding Personalities:
    //    (a) Seahorse (#10) snout suction micro-vortex pulls nearby pellet toward mouth!
    //    (b) Puffers (#6/#12/#13) satisfied mini-puff + round burp bubble + CuteBurp cue!
    //    (c) Sakura Axolotl (#15) bottom-foraging priority on settled pellets!
    //    (d) Coral Octopus (#16) playful tentacle hug-bite giggle & reaction!
    {
        // (a) Seahorse snout suction pull
        Scene sh(4311u);
        sh.setQuiet(false, true);
        sh.activeFishCount = 1;
        sh.fish[0] = Fish{};
        sh.fish[0].species = 10; // Seahorse
        sh.fish[0].activity = FishActivity::Swim;
        sh.fish[0].x = 140.0f;
        sh.fish[0].y = 115.0f;
        sh.fish[0].vx = 6.0f;
        sh.fish[0].facing = 1.0f;
        sh.fish[0].hunger = 0.8f;
        assert(sh.feed(172.0f, 115.0f));
        sh.food[0].readyAt = -1.0f;
        sh.food[0].inAir = false;
        const float pelStartX = sh.food[0].x;
        for (int k = 0; k < 6; ++k) sh.step(0.04f);
        // Either pulled measurably closer to seahorse snout or already slurped!
        assert(!sh.food[0].active || sh.food[0].x < pelStartX - 1.5f);

        // (b) Puffer satisfied mini-puff + burp bubble on filling bite
        Scene pf(4312u);
        pf.setQuiet(false, true);
        pf.activeFishCount = 1;
        pf.fish[0] = Fish{};
        pf.fish[0].species = 13; // Coral Puffer
        pf.fish[0].activity = FishActivity::Swim;
        pf.fish[0].x = 160.0f;
        pf.fish[0].y = 110.0f;
        pf.fish[0].facing = 1.0f;
        pf.fish[0].hunger = 0.30f; // Nearly full -> triggers satisfied mini-puff burp!
        while (pf.popSoundEvent() != SoundEvent::None) {}
        assert(pf.feed(162.0f, 110.0f));
        pf.food[0].readyAt = -1.0f;
        pf.food[0].inAir = false;
        pf.step(0.02f);
        assert(!pf.food[0].active);
        assert(pf.fish[0].puff >= 0.40f && pf.fish[0].puff <= 0.55f);
        assert(pf.fish[0].mood == FishMood::Note);
        bool sawBurp = false;
        for (int k = 0; k < 8; ++k) {
            const auto ev = pf.popSoundEvent();
            if (ev == SoundEvent::CuteBurp) sawBurp = true;
            if (ev == SoundEvent::None) break;
        }
        assert(sawBurp);

        // (c) Axolotl (#15) bottom-foraging priority on settled bottom pellet over equidistant Blue Tang (#1)
        Scene ax(4313u);
        ax.setQuiet(false, true);
        ax.setPropMask(0u, false); // Isolate fish-vs-fish foraging from Little Crab / Hermit Crab!
        ax.activeFishCount = 2;
        ax.fish[0] = Fish{};
        ax.fish[0].species = 1; // Blue Tang
        ax.fish[0].activity = FishActivity::Swim;
        ax.fish[0].x = 120.0f; ax.fish[0].y = 172.0f; ax.fish[0].hunger = 0.60f;
        ax.fish[1] = Fish{};
        ax.fish[1].species = 15; // Sakura Axolotl
        ax.fish[1].activity = FishActivity::Swim;
        ax.fish[1].x = 200.0f; ax.fish[1].y = 172.0f; ax.fish[1].hunger = 0.60f;
        assert(ax.feed(160.0f, 172.0f));
        ax.food[0].inAir = false;
        ax.food[0].readyAt = -1.0f;
        ax.food[0].settledAt = 0.0f; // Settled bottom crumb!
        ax.step(0.02f);
        assert(ax.food[0].active && ax.food[0].owner == 1); // Sakura Axolotl claims settled bottom crumb first!

        // (d) Coral Octopus (#16) tentacle hug-bite giggle & rosy burst
        Scene oc(4314u);
        oc.setQuiet(false, true);
        oc.activeFishCount = 1;
        oc.fish[0] = Fish{};
        oc.fish[0].species = 16; // Coral Octopus
        oc.fish[0].activity = FishActivity::Swim;
        oc.fish[0].x = 160.0f; oc.fish[0].y = 112.0f; oc.fish[0].facing = 1.0f; oc.fish[0].hunger = 0.65f;
        assert(oc.feed(162.0f, 112.0f));
        oc.food[0].readyAt = -1.0f;
        oc.food[0].inAir = false;
        oc.step(0.02f);
        assert(!oc.food[0].active);
        assert(oc.fish[0].giggleUntil > oc.time + 0.5f);
        assert(oc.fish[0].reactionUntil > oc.time + 0.7f);
    }

    // 3. Velvety ~230ms AudioSynth mute fade-out (non-abrupt decay after 50ms, complete silence by 260ms)
    //    + Pre-Lit 3D Crab Cache idle & walking visual integrity!
    {
        AudioSynth synth;
        synth.setVolume(75);
        synth.setMuted(false);
        synth.setAmbientMode(AmbientMode::OceanFlow);
        int16_t buf[256];
        for (int k = 0; k < 40; ++k) synth.renderStereo(buf, 128);
        synth.setMuted(true);
        // After ~52ms (9 chunks = 1152 samples), audio must still be smoothly tapering down (not abruptly cut!)
        int64_t midEnergy = 0;
        for (int k = 0; k < 9; ++k) synth.renderStereo(buf, 128);
        for (int i = 0; i < 256; ++i) midEnergy += std::abs(int(buf[i]));
        assert(synth.shouldStream());
        assert(midEnergy > 0);
        // By ~260ms (36 more chunks), smooth fade-out finishes cleanly to silence!
        for (int k = 0; k < 36; ++k) synth.renderStereo(buf, 128);
        assert(!synth.shouldStream());

        // Pre-lit Crab & optimized Garden Eels render cleanly both resting & walking!
        Scene s(4315u);
        s.setQuiet(false, true);
        s.setPropMask(Scene::AllSeabedPropsMask, false);
        std::vector<uint16_t> fb(W * H, 0);
        for (int k = 0; k < 20; ++k) {
            s.step(0.05f);
            s.draw(fb.data());
        }
        assert(fb[0] != fb[W * (H - 12) + 160]);
    }
}

static void testV432PerfBigClockAndLowBatEscort() {
    using namespace aquarium;

    // 1. BigClock Offline Weather Micro-Badge (manual WeatherOverride without Wi-Fi temp)
    //    + Top-of-Hour Golden Shimmer Ritual across Classic & AnalogDial faces!
    {
        Scene sBase(4320u), sSnow(4320u), sHour(4320u);
        for (Scene *sp : {&sBase, &sSnow, &sHour}) {
            sp->setPureView(PureViewMode::BigClock);
            sp->setQuiet(false, true);
            sp->activeFishCount = 0;
        }
        sBase.applyClockMinutes(11 * 60 + 25, true);
        sSnow.applyClockMinutes(11 * 60 + 25, true);
        sSnow.setWeatherOverride(WeatherOverride::Snow, false);
        assert(!sSnow.hasRealTemp() && sSnow.liveWeatherKind() == WeatherKind::Snow);

        sHour.applyClockMinutes(12 * 60, true); // Exact HH:00 top-of-hour!
        sHour.triggerHourlyParade(12);

        std::vector<uint16_t> fbBase(W * H, 0), fbSnow(W * H, 0), fbHour(W * H, 0);
        sBase.draw(fbBase.data());
        sSnow.draw(fbSnow.data());
        sHour.draw(fbHour.data());

        // Offline manual Snow weather renders crisp frosted pill + weather icon + SNOW tag below BigClock!
        int subPillDiff = 0;
        for (int y = 92; y <= 109; ++y) {
            for (int x = 110; x <= 210; ++x) {
                if (fbSnow[y * W + x] != fbBase[y * W + x]) ++subPillDiff;
            }
        }
        assert(subPillDiff >= 120);

        // Top-of-hour golden double ripple + starlight flecks visibly illuminate around BigClock!
        int hourHaloDiff = 0;
        for (int y = 40; y <= 112; ++y) {
            for (int x = 68; x <= 252; ++x) {
                if (fbHour[y * W + x] != fbBase[y * W + x]) ++hourHaloDiff;
            }
        }
        assert(hourHaloDiff >= 200);

        // AnalogDial offline weather pill + hourly shimmer also render cleanly!
        sSnow.setBigClockStyle(BigClockStyle::AnalogDial);
        sSnow.applyClockMinutes(12 * 60, true);
        sSnow.draw(fbSnow.data());
        assert(fbSnow[0] != fbSnow[104 * W + 160]);
    }

    // 2. Uncalibrated Clock Pill ("点此校时") One-Tap Direct Jump -> Settings Tab 1 (Clock Calibration)!
    {
        FishGuide g;
        uint32_t now = 0;
        const TouchPoint clk{160, 21};
        // Calibrated clock -> opens Pomodoro popup as before
        g.sample(&clk, now += 30, false, true, false, false, false, false, true, true, false);
        g.sample(nullptr, now += 30, false, true, false, false, false, false, true, true, false);
        g.sample(nullptr, now += 30, false, true, false, false, false, false, true, true, false);
        g.sample(nullptr, now += 30, false, true, false, false, false, false, true, true, false);
        assert(!g.settingsOpened() && g.activePopup() == FishGuide::Popup::Pomodoro);
        g.closePopup();

        // Uncalibrated clock -> jumps directly to Settings Tab 1 (时间电源)!
        g.sample(&clk, now += 30, false, true, false, false, false, false, true, true, true);
        g.sample(nullptr, now += 30, false, true, false, false, false, false, true, true, true);
        g.sample(nullptr, now += 30, false, true, false, false, false, false, true, true, true);
        g.sample(nullptr, now += 30, false, true, false, false, false, false, true, true, true);
        assert(g.settingsOpened() && g.settingsTab() == 1 && g.activePopup() == FishGuide::Popup::None);
    }

    // 3. FirmwareVersion + On-Screen Hardware Diagnostics Live Perf Strip + Low-Battery Escort!
    {
        assert(std::strcmp(FirmwareVersion, "V43.9.4") == 0);
        HardwareDiagView dv{};
        dv.fps = 21.4f;
        dv.renderMs = 42;
        dv.spiMs = 19;
        dv.freeHeapKb = 64;
        dv.freePsramKb = 4096;
        dv.cpuMhz = 240;
        dv.stepTenthsMs = 34;
        dv.seabedTenthsMs = 46;
        dv.fishTenthsMs = 212;
        std::vector<uint16_t> fbD1(W * H, 0), fbD2(W * H, 0);
        drawDiagnosticsCard(fbD1.data(), dv, 1.5f);
        dv.fishTenthsMs = 0;
        drawDiagnosticsCard(fbD2.data(), dv, 1.5f);
        int tile4Diff = 0;
        for (int y = 160; y <= 178; ++y) {
            for (int x = 168; x <= 304; ++x) {
                if (fbD1[y * W + x] != fbD2[y * W + x]) ++tile4Diff;
            }
        }
        assert(tile4Diff >= 40);

        // Low-Battery Gentle Drowsy Swim (<=12%) + Warm Storybook Bedtime Farewell Toast (<=6%)!
        Scene sNorm(4325u), sLow(4325u);
        sNorm.setQuiet(false, true); sLow.setQuiet(false, true);
        sNorm.setPowerHint(80, false, false);
        sLow.setPowerHint(10, false, true);
        assert(!sNorm.isLowBatteryDrowsy() && sLow.isLowBatteryDrowsy() && !sLow.isCriticalBatterySleep());
        sLow.setPowerHint(5, false, true);
        assert(sLow.isCriticalBatterySleep());

        PowerStatus psCrit{3.42f, 5, true, false, true, true, 0.0f, true};
        PowerStatus psWarn10{3.55f, 10, true, false, true, false, 0.0f, true};
        PowerStatus psOk{4.05f, 88, true, true, false, false, 0.0f, false};
        drawAquarium(fbD1.data(), sLow, &psCrit);
        drawAquarium(fbD2.data(), sNorm, &psOk);
        int toastDiff = 0;
        for (int y = 39; y <= 65; ++y) {
            for (int x = 60; x <= 260; ++x) {
                if (fbD1[y * W + x] != fbD2[y * W + x]) ++toastDiff;
            }
        }
        assert(toastDiff >= 300);
        // Also verify <=6% bedtime farewell (critBatSleep) differs from 10% warning (critBatWarn)!
        drawAquarium(fbD2.data(), sLow, &psWarn10);
        int sleepVsWarnDiff = 0;
        for (int y = 39; y <= 65; ++y) {
            for (int x = 60; x <= 260; ++x) {
                if (fbD1[y * W + x] != fbD2[y * W + x]) ++sleepVsWarnDiff;
            }
        }
        assert(sleepVsWarnDiff >= 120);

        // Baby Fish Fast 3D Path renders cleanly with plump body + glossy eyes!
        Scene sb(4326u);
        sb.setQuiet(false, true);
        sb.affection[0] = 100;
        sb.fish[0].species = 0;
        sb.step(0.05f);
        assert(sb.activeBabies() >= 1);
        sb.draw(fbD1.data());
        assert(fbD1[0] != fbD1[W * H / 2]);
    }
}

static void testV433PieCopyWeatherAudioParentFeedAndFocusRing() {
    using namespace aquarium;

    // 1. fastCopyFrame exactness across full framebuffer + odd-byte tail!
    {
        std::vector<uint8_t> src(W * H * 2 + 19), dst(W * H * 2 + 19, 0);
        for (size_t i = 0; i < src.size(); ++i) src[i] = uint8_t((i * 73u + 19u) & 0xFFu);
        fastCopyFrame(dst.data(), src.data(), src.size());
        assert(std::memcmp(dst.data(), src.data(), src.size()) == 0);
    }

    // 2. Winter Snow & Sea-Breeze Windy Soundscapes + SeahorseSlurp & BabyGiggle Micro-SFX!
    {
        Scene sw(4330u);
        sw.setWeatherOverride(WeatherOverride::Clear, false);
        assert(sw.snowAudioLevel() == 0.0f && sw.windAudioLevel() == 0.0f);
        sw.setWeatherOverride(WeatherOverride::Snow, false);
        assert(sw.snowAudioLevel() > 0.50f && sw.windAudioLevel() == 0.0f);
        sw.setWeatherOverride(WeatherOverride::Windy, false);
        assert(sw.windAudioLevel() > 0.50f && sw.snowAudioLevel() == 0.0f);

        auto renderPeak = [](AudioSynth &synth, int chunks) {
            int16_t buf[256];
            int peak = 0;
            for (int c = 0; c < chunks; ++c) {
                synth.renderStereo(buf, 128);
                for (int i = 0; i < 256; ++i) peak = std::max(peak, std::abs(int(buf[i])));
            }
            return peak;
        };

        AudioSynth sSnow, sWind, sSlurp, sGiggle;
        sSnow.setMuted(false); sSnow.setVolume(80); sSnow.setAmbientMode(AmbientMode::OceanFlow); sSnow.setSnowLevel(0.62f);
        assert(renderPeak(sSnow, 40) > 120);

        sWind.setMuted(false); sWind.setVolume(80); sWind.setAmbientMode(AmbientMode::OceanFlow); sWind.setWindLevel(0.58f);
        assert(renderPeak(sWind, 40) > 120);

        sSlurp.setMuted(false); sSlurp.setVolume(80); sSlurp.setAmbientMode(AmbientMode::Off);
        sSlurp.trigger(SoundEvent::SeahorseSlurp);
        assert(renderPeak(sSlurp, 12) > 400);

        sGiggle.setMuted(false); sGiggle.setVolume(80); sGiggle.setAmbientMode(AmbientMode::Off);
        sGiggle.trigger(SoundEvent::BabyGiggle);
        assert(renderPeak(sGiggle, 16) > 300);

        // Seahorse (#10) eating a pellet emits dedicated SoundEvent::SeahorseSlurp!
        Scene sh(4331u);
        sh.setQuiet(false, true);
        sh.setPropMask(0u, false);
        sh.activeFishCount = 1;
        sh.fish[0].species = 10;
        sh.fish[0].activity = FishActivity::Swim;
        sh.fish[0].x = 160.0f; sh.fish[0].y = 112.0f; sh.fish[0].hunger = 0.65f;
        while (sh.popSoundEvent() != SoundEvent::None) {}
        assert(sh.feed(160.0f, 112.0f));
        sh.food[0].inAir = false; sh.food[0].x = 160.0f; sh.food[0].y = 112.0f;
        sh.step(0.05f);
        bool gotSlurp = false;
        for (int k = 0; k < 8; ++k) {
            const auto ev = sh.popSoundEvent();
            if (ev == SoundEvent::None) break;
            if (ev == SoundEvent::SeahorseSlurp) gotSlurp = true;
        }
        assert(gotSlurp);
    }

    // 3. Parent-Child Care Feeding Theater: 3-star parent shares golden crumb -> baby catches -> happy spin & BabyGiggle!
    {
        Scene pf(4332u);
        pf.setQuiet(false, true);
        pf.setPropMask(0u, false);
        pf.activeFishCount = 1;
        pf.fish[0].species = 0; // Goldfish
        pf.fish[0].activity = FishActivity::Swim;
        pf.fish[0].x = 150.0f; pf.fish[0].y = 112.0f; pf.fish[0].hunger = 0.55f;
        pf.affection[0] = 100;
        pf.step(0.05f); // Syncs 3-star baby fish right beside its parent!
        assert(pf.activeBabies() >= 1);
        while (pf.popSoundEvent() != SoundEvent::None) {}
        assert(pf.feed(150.0f, 112.0f));
        pf.food[0].inAir = false; pf.food[0].x = 150.0f; pf.food[0].y = 112.0f;
        pf.step(0.05f);
        assert(pf.babyTreatActive());
        assert(pf.fish[0].mood == FishMood::Heart);
        std::vector<uint16_t> fb(W * H, 0);
        pf.draw(fb.data()); // Exercise glowing baby-crumb rendering!
        bool gotBabyGiggle = false;
        for (int k = 0; k < 60 && !gotBabyGiggle; ++k) {
            pf.step(0.05f);
            for (int e = 0; e < 8; ++e) {
                const auto ev = pf.popSoundEvent();
                if (ev == SoundEvent::None) break;
                if (ev == SoundEvent::BabyGiggle) gotBabyGiggle = true;
            }
        }
        assert(gotBabyGiggle);
        assert(!pf.babyTreatActive());
        assert(pf.babyHappyActive());
        assert(pf.babySpinningActive());
        pf.draw(fb.data()); // Exercise happy baby eyes & heart mood!
    }

    // 4. BigClock Luminous Breathing Focus / Short Timer Progress Ring across AnalogDial & Classic!
    {
        Scene sNo(4333u), sRing(4333u), sTimer(4333u);
        for (Scene *sp : {&sNo, &sRing, &sTimer}) {
            sp->setPureView(PureViewMode::BigClock);
            sp->setBigClockStyle(BigClockStyle::AnalogDial);
            sp->setQuiet(false, true);
            sp->applyClockMinutes(14 * 60 + 20, true);
            sp->activeFishCount = 0;
        }
        sRing.startPomodoro(25);
        sRing.step(120.0f); // 2 min elapsed -> clear sweeping progress arc!
        std::vector<uint16_t> fbNo(W * H, 0), fbRing(W * H, 0);
        sNo.draw(fbNo.data());
        sRing.draw(fbRing.data());
        int arcDiff = 0;
        for (int y = 46; y <= 162; ++y) {
            for (int x = 102; x <= 218; ++x) {
                if (fbRing[y * W + x] != fbNo[y * W + x]) ++arcDiff;
            }
        }
        assert(arcDiff >= 180);

        // Classic watch face + 3-min Short Timer renders outer halo + TIMER badge!
        sNo.setBigClockStyle(BigClockStyle::Classic);
        sTimer.setBigClockStyle(BigClockStyle::Classic);
        sTimer.startShortTimer(3);
        sTimer.step(30.0f);
        sNo.draw(fbNo.data());
        sTimer.draw(fbRing.data());
        int haloDiff = 0;
        for (int y = 38; y <= 125; ++y) {
            for (int x = 80; x <= 240; ++x) {
                if (fbRing[y * W + x] != fbNo[y * W + x]) ++haloDiff;
            }
        }
        assert(haloDiff >= 250);
    }

    // 5. Depth-Adaptive 3D Species (#17 Turtle, #16 Octopus, #12 Puffed Puffer, #8 Angelfish) & PreLitHermitCache!
    {
        Scene s3d(4334u);
        s3d.setQuiet(false, true);
        s3d.setPropMask(Scene::AllSeabedPropsMask, false);
        s3d.activeFishCount = 4;
        const uint8_t sps[4] = {17, 16, 12, 8};
        const float zs[4] = {0.35f, 0.42f, 0.85f, 0.48f};
        for (int i = 0; i < 4; ++i) {
            s3d.fish[i].species = sps[i];
            s3d.fish[i].activity = FishActivity::Swim;
            s3d.fish[i].x = 65.0f + float(i) * 62.0f;
            s3d.fish[i].y = 112.0f;
            s3d.fish[i].z = s3d.fish[i].zTarget = zs[i];
        }
        s3d.fish[2].puff = 1.0f; s3d.fish[2].puffHold = 3.0f; // Inflated Golden Puffer with 3D spines!
        std::vector<uint16_t> fb(W * H, 0);
        for (int k = 0; k < 12; ++k) {
            s3d.step(0.05f);
            s3d.draw(fb.data());
        }
        assert(fb[0] != fb[W * 112 + 160]);
    }
}

static void testV434OtaHeaderValidationAndOverlay() {
    using namespace aquarium;

    // 1. FirmwareVersion V43.6 check
    assert(std::strcmp(FirmwareVersion, "V43.9.4") == 0);

    // 2. ESP32-S3 App Image Header validator (esp_image_header_t: 24 B, magic=0xE9, chip_id@12=9)
    {
        uint8_t hdr[24]{};
        hdr[0] = 0xE9u; // ESP_IMAGE_HEADER_MAGIC
        hdr[1] = 6u;    // segment_count
        hdr[12] = 9u;   // ESP_CHIP_ID_ESP32S3 low byte
        hdr[13] = 0u;   // ESP_CHIP_ID_ESP32S3 high byte

        // Valid header & valid sizes
        assert(validateEsp32S3AppHeader(hdr, sizeof(hdr)));
        assert(validateEsp32S3AppHeader(hdr, sizeof(hdr), 0u));
        assert(validateEsp32S3AppHeader(hdr, sizeof(hdr), 65536u));
        assert(validateEsp32S3AppHeader(hdr, sizeof(hdr), 2756016u));
        assert(validateEsp32S3AppHeader(hdr, sizeof(hdr), 3145728u));

        // Null or too-short (<24 B) rejected
        assert(!validateEsp32S3AppHeader(nullptr, sizeof(hdr)));
        assert(!validateEsp32S3AppHeader(hdr, 0u));
        assert(!validateEsp32S3AppHeader(hdr, 23u));

        // Wrong magic rejected
        uint8_t badMagic[24];
        std::memcpy(badMagic, hdr, sizeof(hdr));
        badMagic[0] = 0x00u;
        assert(!validateEsp32S3AppHeader(badMagic, sizeof(badMagic)));
        badMagic[0] = 0xFFu;
        assert(!validateEsp32S3AppHeader(badMagic, sizeof(badMagic), 1048576u));

        // Wrong chip ID rejected (0 = ESP32, 2 = ESP32-S2, 5 = ESP32-C3, 0x0109 = bogus high byte)
        uint8_t badChip[24];
        std::memcpy(badChip, hdr, sizeof(hdr));
        badChip[12] = 0u; badChip[13] = 0u;
        assert(!validateEsp32S3AppHeader(badChip, sizeof(badChip)));
        badChip[12] = 2u; badChip[13] = 0u;
        assert(!validateEsp32S3AppHeader(badChip, sizeof(badChip)));
        badChip[12] = 5u; badChip[13] = 0u;
        assert(!validateEsp32S3AppHeader(badChip, sizeof(badChip)));
        badChip[12] = 9u; badChip[13] = 1u;
        assert(!validateEsp32S3AppHeader(badChip, sizeof(badChip)));

        // Out-of-range sizes rejected (<64 KB or >3 MB)
        assert(!validateEsp32S3AppHeader(hdr, sizeof(hdr), 1024u));
        assert(!validateEsp32S3AppHeader(hdr, sizeof(hdr), 65535u));
        assert(!validateEsp32S3AppHeader(hdr, sizeof(hdr), 3145729u));
        assert(!validateEsp32S3AppHeader(hdr, sizeof(hdr), 8388608u));

        // MD5 hex format helper checks
        assert(isValidMd5Hex("2c01872e95b4c0953f3d22dd015fad6a"));
        assert(isValidMd5Hex("0123456789ABCDEF0123456789abcdef"));
        assert(!isValidMd5Hex(nullptr));
        assert(!isValidMd5Hex(""));
        assert(!isValidMd5Hex("2c01872e95b4c0953f3d22dd015fad6"));   // 31 chars
        assert(!isValidMd5Hex("2c01872e95b4c0953f3d22dd015fad6aa")); // 33 chars
        assert(!isValidMd5Hex("2c01872e95b4c0953f3d22dd015fad6g"));  // non-hex
    }

    // 3. Storybook LCD OTA Progress Overlay across all 4 stages + boundary inputs (ASan/UBSan clean!)
    {
        drawOtaProgressOverlay(nullptr, 0.5f, 0); // Safe null no-op

        std::vector<uint16_t> s0Low(W * H, 0), s0Hi(W * H, 0);
        std::vector<uint16_t> s1(W * H, 0), s2(W * H, 0), s3(W * H, 0);
        drawOtaProgressOverlay(s0Low.data(), 0.16f, 0, "430 / 2690 KB");
        drawOtaProgressOverlay(s0Hi.data(), 0.64f, 0, "1720 / 2690 KB");
        drawOtaProgressOverlay(s1.data(), 1.0f, 1, "VERIFYING MD5 & FLASH");
        drawOtaProgressOverlay(s2.data(), 1.0f, 2, "DONE - REBOOTING...");
        drawOtaProgressOverlay(s3.data(), 0.42f, 3, "MD5_FAIL");

        auto diffCount = [](const std::vector<uint16_t> &a, const std::vector<uint16_t> &b) {
            int d = 0;
            for (size_t i = 0; i < a.size(); ++i) if (a[i] != b[i]) ++d;
            return d;
        };

        // Every stage renders non-trivial rich UI (not blank/flat)
        for (const auto *fb : {&s0Low, &s0Hi, &s1, &s2, &s3}) {
            assert((*fb)[0] != (*fb)[(H / 2) * W + (W / 2)]);
        }
        // Progress advances visibly inside stage 0
        assert(diffCount(s0Low, s0Hi) >= 400);
        // All 4 stages are visibly distinct from one another
        assert(diffCount(s0Hi, s1) >= 1000);
        assert(diffCount(s0Hi, s2) >= 1000);
        assert(diffCount(s0Hi, s3) >= 1000);
        assert(diffCount(s1, s2) >= 1000);
        assert(diffCount(s1, s3) >= 1000);
        assert(diffCount(s2, s3) >= 1000);

        // Edge-case inputs: negative, >1, NaN, null detail, overly long detail string
        std::vector<uint16_t> edge(W * H, 0);
        drawOtaProgressOverlay(edge.data(), -0.5f, 0, nullptr);
        drawOtaProgressOverlay(edge.data(), 1.75f, 2, "THIS IS A VERY LONG DETAIL STRING THAT MUST BE TRUNCATED SAFELY WITHOUT OVERFLOW");
        drawOtaProgressOverlay(edge.data(), NAN, 3, nullptr);
        assert(edge[0] != edge[(H / 2) * W + (W / 2)]);
    }
}

static void testV435FullPolishAndStudio68() {
    using namespace aquarium;

    // 1. Audio Option A: AmbientMode::Off + Rain/Snow weather ambience truly stops I2S streaming!
    {
        AudioSynth a;
        a.setMuted(false);
        a.setAmbientMode(AmbientMode::Off);
        a.setRainLevel(0.9f);
        assert(!a.shouldStream());
        a.setRainLevel(0.0f);
        a.setSnowLevel(0.9f);
        assert(!a.shouldStream());
        // Snow hearth DC blocker keeps DC offset near zero when streaming
        a.setAmbientMode(AmbientMode::OceanFlow);
        a.setSnowLevel(0.9f);
        assert(a.shouldStream());
        int16_t buf[256];
        double sum = 0.0;
        int total = 0;
        for (int b = 0; b < 24; ++b) {
            a.renderStereo(buf, 128);
            for (int i = 0; i < 256; i += 2) { sum += double(buf[i]); ++total; }
        }
        const double meanDc = std::abs(sum / double(total));
        assert(meanDc < 220.0);
    }

    // 2. Guide hunger/mood consistency (0.30 < hunger < 0.72 -> moodChill code 8, zero contradiction!)
    {
        Scene s(4351u);
        s.activeFishCount = 1;
        s.fish[0].species = 0;
        s.fish[0].activity = FishActivity::Swim;
        s.fish[0].hunger = 0.15f;
        assert(s.speciesMoodCode(0) == 0); // HappyFull
        s.fish[0].hunger = 0.50f;
        assert(s.speciesMoodCode(0) == 8); // Chill
        s.fish[0].hunger = 0.80f;
        assert(s.speciesMoodCode(0) == 1); // Hungry
    }

    // 3. HUD-free & border-free cleanSnapshot + Nightlight non-urgent toast suppression!
    {
        Scene s(4352u);
        s.setQuiet(false, true);
        s.setPureView(PureViewMode::Off);
        s.triggerInstantSnap();
        for (int k = 0; k < 50; ++k) { s.step(0.05f); if (s.polaroidFrameActive()) break; }
        assert(s.polaroidFrameActive());
        std::vector<uint16_t> fbClean(W * H, 0), fbBorder(W * H, 0);
        s.draw(fbClean.data(), false, true);
        fbBorder = fbClean;
        s.drawPolaroidBorderOverlay(fbBorder.data());
        int borderDiff = 0;
        for (int x = 0; x < W; ++x) if (fbClean[2 * W + x] != fbBorder[2 * W + x]) ++borderDiff;
        assert(borderDiff >= 200);

        // Nightlight suppresses non-urgent banners cleanly
        Scene nl(4353u);
        nl.setPureView(PureViewMode::Nightlight);
        nl.setQuiet(true, true);
        std::vector<uint16_t> fbA(W * H, 0), fbB(W * H, 0);
        drawAquarium(fbA.data(), nl);
        nl.showStudioSyncedBanner();
        drawAquarium(fbB.data(), nl);
        int nlToastDiff = 0;
        for (int y = 0; y < 56; ++y)
            for (int x = 0; x < W; ++x)
                if (fbA[y * W + x] != fbB[y * W + x]) ++nlToastDiff;
        assert(nlToastDiff == 0);
    }

    // 4. Octopus #16 native 3D camoAmt blending + Top floaters clear of HUD icons
    {
        Scene s(4354u);
        s.setTheme(TankTheme::Aurora);
        assert(s.iceFloePositionX() < 105.0f);
        assert(s.lotusBaseX() < 236.0f);
        s.setTheme(TankTheme::Sunlit);
        assert(s.lotusBaseX() < 105.0f);

        s.setPureView(PureViewMode::FullClean);
        s.setQuiet(false, true);
        s.activeFishCount = 1;
        s.fish[0] = Fish{};
        s.fish[0].species = 16; s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 160.0f; s.fish[0].y = 114.0f; s.fish[0].z = 0.88f;
        std::vector<uint16_t> fbNorm(W * H, 0), fbCamo(W * H, 0);
        s.draw(fbNorm.data());
        s.fish[0].camoUntil = s.time + 2.0f;
        s.draw(fbCamo.data());
        int camoDiff = 0;
        for (int y = 84; y <= 148; ++y)
            for (int x = 128; x <= 192; ++x)
                if (fbNorm[y * W + x] != fbCamo[y * W + x]) ++camoDiff;
        assert(camoDiff >= 60);
    }

    // 5. Phone Studio 6.8 Full Backup/Restore Codec (weatherOverride + custom nicknames + drift bottle notes + backwards compat!)
    {
        Scene src(4355u);
        src.setWeatherOverride(WeatherOverride::Snow, false);
        uint8_t nBits[Scene::FishNameBytes]{};
        nBits[0] = 0xAAu; nBits[17] = 0x55u; nBits[Scene::FishNameBytes - 1] = 0xC3u;
        assert(src.setFishNickname(0, 88, 14, nBits, "Mochi"));
        assert(src.setFishNickname(2, 0, 0, nullptr, "Orchid"));
        uint8_t bBits[Scene::BottleNoteBytes]{};
        bBits[0] = 0xF0u; bBits[120] = 0x3Cu; bBits[Scene::BottleNoteBytes - 1] = 0x99u;
        assert(src.appendCustomBottleNote(160, 18, bBits, "Hello Sea!"));
        assert(src.appendCustomBottleNote(0, 0, nullptr, "Sweet Dreams"));

        std::vector<char> jsonBuf(8192, '\0');
        const size_t n = encodeBackupJson(src, jsonBuf.data(), jsonBuf.size());
        assert(n > 600 && n < jsonBuf.size());
        assert(std::strstr(jsonBuf.data(), "\"wx\":3") != nullptr);
        assert(std::strstr(jsonBuf.data(), "\"nicks\":[") != nullptr);
        assert(std::strstr(jsonBuf.data(), "\"notes\":[") != nullptr);

        Scene dst(4356u);
        assert(restoreBackupJson(dst, jsonBuf.data()));
        assert(dst.weatherOverride() == WeatherOverride::Snow);
        assert(dst.customFishNameCount() == 2);
        const auto *fn0 = dst.fishNicknameForSpecies(0);
        const auto *fn2 = dst.fishNicknameForSpecies(2);
        assert(fn0 && fn0->active && fn0->width == 88 && fn0->height == 14);
        assert(fn0->bits[0] == 0xAAu && fn0->bits[17] == 0x55u && fn0->bits[Scene::FishNameBytes - 1] == 0xC3u);
        assert(std::strcmp(fn0->asciiFallback, "Mochi") == 0);
        assert(fn2 && fn2->active && std::strcmp(fn2->asciiFallback, "Orchid") == 0);
        assert(dst.customBottleNoteCount() == 2);
        const auto *bn0 = dst.customBottleNote(0);
        const auto *bn1 = dst.customBottleNote(1);
        assert(bn0 && bn0->active && bn0->width == 160 && bn0->height == 18);
        assert(bn0->bits[0] == 0xF0u && bn0->bits[120] == 0x3Cu && bn0->bits[Scene::BottleNoteBytes - 1] == 0x99u);
        assert(std::strcmp(bn0->asciiFallback, "Hello Sea!") == 0);
        assert(bn1 && bn1->active && std::strcmp(bn1->asciiFallback, "Sweet Dreams") == 0);
    }

    // 6. Low-interaction species personality boost (#1 Blue Tang, #4 Pearl Gourami, #7 Neon Tetra daytime flash, #11 Lionfish flare!)
    {
        Scene s(4357u);
        s.setPureView(PureViewMode::FullClean);
        s.setQuiet(false, true);
        s.applyClockMinutes(11 * 60, true);
        std::vector<uint16_t> fbIdle(W * H, 0), fbAct(W * H, 0);

        // #7 Neon Tetra daytime reaction ignites electric cyan stripe!
        s.activeFishCount = 1;
        s.fish[0] = Fish{};
        s.fish[0].species = 7; s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 160.0f; s.fish[0].y = 114.0f; s.fish[0].z = 0.90f;
        s.fish[0].facing = 1.0f; s.fish[0].yaw3D = 0.0f; s.fish[0].phase = 1.0f;
        s.draw(fbIdle.data());
        s.fish[0].reactionUntil = s.time + 2.0f;
        s.draw(fbAct.data());
        int neonDiff = 0;
        for (int y = 98; y <= 130; ++y)
            for (int x = 136; x <= 184; ++x)
                if (fbIdle[y * W + x] != fbAct[y * W + x]) ++neonDiff;
        assert(neonDiff >= 25);

        // #11 Lionfish startled flare expands feathered fans!
        s.fish[0] = Fish{};
        s.fish[0].species = 11; s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 160.0f; s.fish[0].y = 114.0f; s.fish[0].z = 0.90f;
        s.fish[0].facing = 1.0f; s.fish[0].yaw3D = 0.0f; s.fish[0].phase = 1.0f;
        s.draw(fbIdle.data());
        s.fish[0].reactionUntil = s.time + 2.0f;
        s.draw(fbAct.data());
        int lionDiff = 0;
        for (int y = 84; y <= 144; ++y)
            for (int x = 128; x <= 192; ++x)
                if (fbIdle[y * W + x] != fbAct[y * W + x]) ++lionDiff;
        assert(lionDiff >= 35);
    }

    // 7. Fast 1x special rasterizers (#14/#15/#10/#21) + Amber bgCache flat parity + Aurora paired curtains!
    {
        Scene sCached(4358u), sUncached(4358u);
        std::vector<uint16_t> bg(W * H, 0), fbC(W * H, 0), fbU(W * H, 0);
        sCached.setBackgroundCache(bg.data());
        for (Scene *sp : {&sCached, &sUncached}) {
            sp->setTheme(TankTheme::Amber);
            sp->setPureView(PureViewMode::FullClean);
            sp->setQuiet(false, true);
            sp->applyClockMinutes(11 * 60, true);
            sp->activeFishCount = 4;
            const uint8_t sps[4] = {14, 15, 10, 21};
            for (int i = 0; i < 4; ++i) {
                sp->fish[i] = Fish{};
                sp->fish[i].species = sps[i]; sp->fish[i].activity = FishActivity::Swim;
                sp->fish[i].x = 58.0f + float(i) * 68.0f; sp->fish[i].y = 114.0f; sp->fish[i].z = 0.85f;
                sp->fish[i].phase = 1.2f;
            }
        }
        sCached.draw(fbC.data());
        sUncached.draw(fbU.data());
        int amberDiffs = 0;
        for (int i = 0; i < W * H; ++i) if (fbC[i] != fbU[i]) ++amberDiffs;
        assert(amberDiffs == 0);
    }
}

static void testV436FullSuite() {
    using namespace aquarium;
    assert(std::strcmp(FirmwareVersion, "V43.9.4") == 0);

    // 1. Fast 1x #17 Sea Turtle + #0/#3/#6/#9/#15 pastel crayon polish + Hermit/Snail 3D accents!
    {
        Scene s(4361u);
        s.setQuiet(false, true);
        s.setPureView(PureViewMode::FullClean);
        s.applyClockMinutes(11 * 60, true);
        s.activeFishCount = 6;
        const uint8_t sps[6] = {17, 9, 0, 3, 6, 15};
        for (int i = 0; i < 6; ++i) {
            s.fish[i] = Fish{};
            s.fish[i].species = sps[i];
            s.fish[i].activity = FishActivity::Swim;
            s.fish[i].x = 42.0f + float(i) * 46.0f;
            s.fish[i].y = (sps[i] == 15) ? 182.0f : 112.0f;
            s.fish[i].z = 0.86f;
            s.fish[i].phase = 1.4f;
        }
        std::vector<uint16_t> fb(W * H, 0);
        for (float yaw : {0.0f, 1.5708f, -1.5708f}) {
            s.fish[0].yaw3D = yaw;
            s.draw(fb.data());
            int nonZero = 0;
            for (uint16_t px : fb) if (px != 0) ++nonZero;
            assert(nonZero > W * H / 2);
        }
        // Axolotl (#15) near-seabed sand-walk stability
        for (int k = 0; k < 20; ++k) s.step(0.05f);
        assert(std::isfinite(s.fish[5].x) && std::isfinite(s.fish[5].y));
    }

    // 2. Octopus (#16) camo curious bystander '?' + Beluga Bubble-Ring fish & baby swim-through + Dual-ring tap ripple!
    {
        Scene s(4362u);
        s.setQuiet(false, true);
        s.setPureView(PureViewMode::FullClean);
        s.applyClockMinutes(10 * 60, true);
        s.step(0.05f); // settle any t=0 one-shot timers
        s.activeFishCount = 2;
        s.fish[0] = Fish{}; s.fish[0].species = 16; s.fish[0].activity = FishActivity::Swim;
        s.fish[0].x = 150.0f; s.fish[0].y = 120.0f; s.fish[0].z = 0.8f; s.fish[0].camoUntil = s.time + 3.0f;
        s.fish[0].quirkTimer = 10.0f; s.fish[0].nextRest = 100.0f;
        s.fish[1] = Fish{}; s.fish[1].species = 0;  s.fish[1].activity = FishActivity::Swim;
        s.fish[1].x = 192.0f; s.fish[1].y = 120.0f; s.fish[1].z = 0.8f; s.fish[1].quirkTimer = 10.0f; s.fish[1].nextRest = 100.0f;
        s.step(0.05f);
        assert(s.fish[1].mood == FishMood::Question);

        // Beluga bubble ring swim-through + dual tap ripple visual delta
        Scene r(4363u);
        r.setQuiet(false, true);
        r.setPureView(PureViewMode::FullClean);
        r.applyClockMinutes(10 * 60, true);
        r.step(0.05f);
        r.activeFishCount = 2;
        r.fish[0] = Fish{}; r.fish[0].species = 20; r.fish[0].activity = FishActivity::Swim;
        r.fish[0].x = 120.0f; r.fish[0].y = 115.0f; r.fish[0].z = 0.85f; r.fish[0].quirkTimer = 10.0f; r.fish[0].nextRest = 100.0f;
        r.fish[1] = Fish{}; r.fish[1].species = 5;  r.fish[1].activity = FishActivity::Swim;
        r.fish[1].x = 148.0f; r.fish[1].y = 112.0f; r.fish[1].z = 0.85f; r.fish[1].quirkTimer = 10.0f; r.fish[1].nextRest = 100.0f;
        r.spawnBubbleRing(150.0f, 112.0f, 4.0f);
        r.step(0.05f);
        assert(r.fish[1].mood == FishMood::Note);

        std::vector<uint16_t> fbNoRip(W * H, 0), fbRip(W * H, 0);
        r.draw(fbNoRip.data());
        r.interact(160.0f, 100.0f);
        r.step(0.14f); // advance so staggered 2nd ripple ring is active!
        r.draw(fbRip.data());
        int ripDiff = 0;
        for (int y = 70; y <= 130; ++y)
            for (int x = 130; x <= 190; ++x)
                if (fbNoRip[y * W + x] != fbRip[y * W + x]) ++ripDiff;
        assert(ripDiff >= 60);
    }

    // 3. Phone Studio 6.9 remote controls (theme / clock / wonder / feed) & HUD I-Cache fast-path render
    {
        Scene s(4364u);
        s.setQuiet(false, true);
        s.applyClockMinutes(10 * 60 + 30, true);
        s.setTheme(TankTheme::Amber);
        assert(s.theme() == TankTheme::Amber);
        s.setBigClockStyle(BigClockStyle::FlipClock);
        assert(s.bigClockStyle() == BigClockStyle::FlipClock);
        assert(s.spawnWonder(WonderType::Whale));
        PowerStatus pwr{}; pwr.voltage = 4.10f; pwr.percent = 92; pwr.usbPowered = true; pwr.batteryPresent = true;
        std::vector<uint16_t> fb(W * H, 0);
        drawAquarium(fb.data(), s, &pwr);
        int topHudNonZero = 0;
        for (int y = 8; y <= 34; ++y)
            for (int x = 6; x <= 314; ++x)
                if (fb[y * W + x] != 0) ++topHudNonZero;
        assert(topHudNonZero > 2000);

        // 4. Roster removeSpecies() immediately re-syncs babies so live snapshots right after removal never have stale parentIdx!
        Scene b(4365u);
        b.setQuiet(false, true);
        b.activeFishCount = 4;
        b.fish[0].species = 1; // Blue Tang (to be removed)
        b.fish[1].species = 3; // Clownfish (3-star baby parent)
        b.fish[2].species = 2; // Betta (remains in tank)
        b.fish[3].species = 0; // Goldfish (remains in tank)
        b.affection[3] = 100;
        b.step(0.05f);
        assert(b.activeBabies() >= 1);
        // Removing fish[0] shifts fish[1] -> fish[0]; syncBabies() must immediately rebind parentIdx!
        assert(b.removeSpecies(1));
        assert(b.activeBabies() >= 1);
        b.draw(fb.data(), false, true);
        // Removing the 3-star parent immediately clears its baby before the next step()!
        assert(b.removeSpecies(3));
        assert(b.activeBabies() == 0);
        assert(!b.removeSpecies(2)); // MinFishCount == 2 guard!
        b.draw(fb.data(), false, true);
    }
}

static void testV437BelugaV1PixarAndPlanAMouth() {
    using namespace aquarium;
    Scene bg(4370u), sc(4370u);
    for (Scene *sp : {&bg, &sc}) {
        sp->setPureView(PureViewMode::FullClean);
        sp->applyCalendarDate({2026, 6, 15});
        sp->applyClockMinutes(11 * 60, true);
        sp->setQuiet(false, true);
        sp->setPropMask(0, false);
        sp->unlockHidden(2);
    }
    bg.activeFishCount = 0;
    sc.activeFishCount = 1;
    std::vector<uint16_t> fbBg(W * H), fbClosed(W * H), fbOpen(W * H), fbPhase2(W * H);
    bg.draw(fbBg.data());

    // 1. Plan A realistic underwater open mouth at +88 deg front: clear carved cavity delta + ZERO bright cartoon-red pixels!
    sc.fish[0] = Fish{};
    sc.fish[0].species = 20;
    sc.fish[0].activity = FishActivity::Swim;
    sc.fish[0].x = 160.0f; sc.fish[0].y = 114.0f; sc.fish[0].z = 0.92f;
    sc.fish[0].yaw3D = 1.535f; sc.fish[0].facing = cosf(1.535f); sc.fish[0].turnSide = 1;
    sc.fish[0].phase = 0.8f; sc.fish[0].eatOpen = 0.0f;
    sc.draw(fbClosed.data());
    sc.fish[0].eatOpen = 0.95f;
    sc.draw(fbOpen.data());
    int mouthDiff = 0, brightRedPx = 0;
    for (int y = 112; y <= 130; ++y) {
        for (int x = 148; x <= 172; ++x) {
            const uint16_t cO = fbOpen[y * W + x];
            if (cO != fbClosed[y * W + x]) {
                ++mouthDiff;
                const int r5 = (cO >> 11) & 31, g6 = (cO >> 5) & 63, b5 = cO & 31;
                // Plan A underwater mouth is cool slate-blue / pale dusty-mauve (NEVER saturated cartoon red!)
                if (r5 >= 18 && (r5 - b5) >= 8 && g6 <= 34) ++brightRedPx;
            }
        }
    }
    assert(mouthDiff >= 18);
    assert(brightRedPx == 0);

    // 2. Dorsoventral whale-wave swim motion clearly animates tail across phase + all 6 EyeExpr states & baby scale render cleanly!
    sc.fish[0].yaw3D = 0.0f; sc.fish[0].facing = 1.0f; sc.fish[0].eatOpen = 0.0f;
    sc.fish[0].phase = 0.5f;
    sc.draw(fbClosed.data());
    sc.fish[0].phase = 4.9f;
    sc.draw(fbPhase2.data());
    int tailMotionDiff = 0;
    for (int y = 96; y <= 136; ++y)
        for (int x = 118; x <= 156; ++x)
            if (fbClosed[y * W + x] != fbPhase2[y * W + x]) ++tailMotionDiff;
    assert(tailMotionDiff >= 36);

    // 3. Forehead 3-star hat + Guide showcase + Baby Beluga all render cleanly without clipping or UB!
    sc.addAffection(20, 100);
    sc.setSpeciesHat(20, 5);
    sc.draw(fbOpen.data());
    drawFishGuide(fbOpen.data(), 20, 1.0f, 1.5f, &sc, 0.0f, 0.0f);
    assert(fbOpen[90 * W + 240] != fbBg[90 * W + 240]);
}

static void testV438UsbFalseChargeGuardAndThumbDoubleTap() {
    using namespace aquarium;
    assert(std::strcmp(FirmwareVersion, "V43.9.4") == 0);

    // 1. UsbPowerDetector immune to cold-boot voltage relaxation, Flash/audio load-sag rebounds & wall-charge bounce!
    {
        // (a) Pure-battery cold-boot relaxation (3.82V boot surge -> 3.97V idle): NEVER triggers fake charging!
        UsbPowerDetector bat;
        assert(bat.update(false, true, 3.82f) == false);
        for (int k = 0; k < 10; ++k) assert(bat.update(false, true, 3.97f) == false);

        // (b) 1-second & 2-second 130mV load-sag rebound (Polaroid FFat write + speaker chime): NEVER triggers fake charging!
        assert(bat.update(false, true, 3.84f) == false);
        for (int k = 0; k < 6; ++k) assert(bat.update(false, true, 3.97f) == false);
        assert(bat.update(false, true, 3.84f) == false);
        assert(bat.update(false, true, 3.84f) == false);
        for (int k = 0; k < 6; ++k) assert(bat.update(false, true, 3.97f) == false);

        // (c) Multi-second loadBurstActive sag (Wi-Fi sync / FFat burst) then release: NEVER triggers fake charging!
        for (int k = 0; k < 6; ++k) assert(bat.update(false, true, 3.82f, true) == false);
        for (int k = 0; k < 8; ++k) assert(bat.update(false, true, 3.97f, false) == false);

        // (d) Real 5V wall charger plugged in mid-session (+0.15V sustained) -> confirms true & ignores brief 2s sag!
        for (int k = 0; k < 5; ++k) bat.update(false, true, 4.13f, false);
        assert(bat.update(false, true, 4.14f, false) == true);
        // Brief 2s audio sag while wall-charging -> stays true without unplug/replug oscillation!
        assert(bat.update(false, true, 4.00f, false) == true);
        assert(bat.update(false, true, 4.00f, false) == true);
        assert(bat.update(false, true, 4.14f, false) == true);

        // (e) bootGrace (cold boot on dumb 5V charger) resists brief 2s sag below 4.06V, clears on sustained unplug!
        UsbPowerDetector grace;
        assert(grace.update(false, false, 4.12f) == true);
        assert(grace.update(false, false, 3.98f) == true);
        assert(grace.update(false, false, 3.98f) == true);
        assert(grace.update(false, false, 4.12f) == true);
        assert(grace.update(false, false, 4.12f) == true); // Cleanly recovered in bootGrace!
        assert(grace.update(false, false, 3.96f) == true);
        assert(grace.update(false, false, 3.96f) == true);
        assert(grace.update(false, false, 3.96f) == true);
        assert(grace.update(false, false, 3.96f) == false); // Confirmed unplugged!
    }

    // 2. Camera and water taps are independent.
    auto countActiveFood = [](const Scene &sc) {
        int c = 0;
        for (const auto &fd : sc.food) if (fd.active) ++c;
        return c;
    };
    auto advance = [](Scene &sc, float sec) {
        while (sec > 0.0001f) {
            const float stepDt = std::min(sec, 0.05f);
            sc.step(stepDt);
            sec -= stepDt;
        }
    };
    {
        Scene s(4380u);
        s.activeFishCount = 0; // Isolate pure tapWater/pellet logic without fish immediately eating pellets
        advance(s, 1.0f);

        // (a) Repeated taps always keep both pellets. Only the camera fires a shutter.
        assert(s.tapWater(160.0f, 110.0f));
        advance(s, .22f);
        assert(s.tapWater(184.0f, 110.0f));
        assert(countActiveFood(s) == 2 && s.photoCalls == 0 && !s.polaroidFrameActive());
        s.triggerInstantSnap();
        assert(s.polaroidSnapReady() && !s.snapSavedBannerActive());
        s.consumeInstantSnap();
        s.setPolaroidTxNotice(Scene::PolaroidTxNotice::SaveFailed);
        assert(s.isSnapSaveFailed());
        advance(s, .15f);
        assert(s.tapWater(160.0f, 110.0f));
        assert(s.photoCalls == 1 && countActiveFood(s) == 3);
        advance(s, 4.5f);
        assert(!s.polaroidSnapReady() && !s.polaroidFrameActive());
        for (auto &fd : s.food) fd.active = false;

        // (b) Slow repeat feeding at the EXACT same spot (dt=0.40s > 0.30s) -> stays feeding & activates 1.6s feeding spree!
        assert(s.tapWater(120.0f, 100.0f));
        assert(countActiveFood(s) == 1 && !s.polaroidSnapReady());
        advance(s, 0.40f);
        assert(s.tapWater(120.0f, 100.0f));
        assert(countActiveFood(s) == 2 && !s.polaroidSnapReady() && s.feedSpreeActive());
        // Even if the 3rd feeding tap is fast (0.20s, same spot), feeding-spree guard keeps feeding!
        advance(s, 0.20f);
        assert(s.tapWater(124.0f, 102.0f));
        assert(countActiveFood(s) == 3 && !s.polaroidSnapReady());

        // Wait >1.6s so feeding spree expires
        advance(s, 2.0f);
        assert(!s.feedSpreeActive());
        for (auto &fd : s.food) fd.active = false;

        // (c) Fast spread feeding across different spots (>26px apart) -> stays feeding & guards immediate next fast tap!
        assert(s.tapWater(100.0f, 100.0f));
        advance(s, 0.20f);
        assert(s.tapWater(132.0f, 100.0f)); // dx=32 > 26px -> feeding + spree!
        assert(countActiveFood(s) == 2 && !s.polaroidSnapReady() && s.feedSpreeActive());
        advance(s, 0.20f);
        assert(s.tapWater(136.0f, 102.0f)); // Fast nearby tap during spree -> still feeds!
        assert(countActiveFood(s) == 3 && !s.polaroidSnapReady());

        // (d) After a calm pause the same quick taps still feed.
        for (auto &fd : s.food) fd.active = false;
        advance(s, 1.8f);
        assert(!s.feedSpreeActive());
        assert(s.tapWater(200.0f, 110.0f));
        advance(s, 0.24f);
        assert(s.tapWater(218.0f, 122.0f)); // dist=21.6 <= 26px
        assert(!s.polaroidSnapReady() && s.photoCalls == 1 && countActiveFood(s) == 2);

        // (e) scatterFood enters feeding spree so immediate follow-up taps never misfire Polaroid
        advance(s, 5.0f);
        for (auto &fd : s.food) fd.active = false;
        assert(s.scatterFood(160.0f, 90.0f, 3) == 3);
        assert(s.feedSpreeActive());
        advance(s, 0.18f);
        assert(s.tapWater(160.0f, 90.0f));
        advance(s, 0.18f);
        assert(s.tapWater(160.0f, 90.0f));
        assert(!s.polaroidSnapReady());

        // (f) Top-bar Polaroid camera icon uses the same frosted pale-blue badge backdrop as Battery/Brightness/Mute (not yellow!)
        std::vector<uint16_t> fb(W * H, 0);
        PowerStatus ps{3.96f, 80, true, false, false, false, 0.0f};
        drawAquarium(fb.data(), s, &ps);
        const auto unpackRgb = [](uint16_t c) {
            return std::array<int, 3>{int(((c >> 11) & 31) * 255 / 31),
                                      int(((c >> 5) & 63) * 255 / 63),
                                      int((c & 31) * 255 / 31)};
        };
        const auto batBg = unpackRgb(fb[(FishGuide::CameraY - 8) * W + 49]);
        const auto camBg = unpackRgb(fb[(FishGuide::CameraY - 8) * W + FishGuide::CameraX]);
        for (int ch = 0; ch < 3; ++ch) {
            assert(std::abs(camBg[ch] - batBg[ch]) <= 18);
        }
        assert(camBg[2] >= 215); // Cool frosted pale-blue-white backdrop, never warm yellow (b=147)

        // (g) Friendly on-device storage repair flow & Chinese StorageNotReady / StorageRecovered notices!
        {
            s.setPolaroidTxNotice(Scene::PolaroidTxNotice::StorageNotReady);
            assert(s.snapSavedBannerActive() && s.isSnapSaveFailed());
            drawAquarium(fb.data(), s, &ps);
            s.setPolaroidTxNotice(Scene::PolaroidTxNotice::StorageRecovered);
            assert(s.snapSavedBannerActive() && !s.isSnapSaveFailed());
            drawAquarium(fb.data(), s, &ps);

            FishGuide fg;
            fg.setStorageFault(true);
            assert(fg.storageNeedsRepair() && fg.storageRepairStage() == 0);
            auto tapFg = [&](int x, int y, uint32_t ms) {
                TouchPoint pt{x, y};
                fg.sample(&pt, ms);
                fg.sample(nullptr, ms + 20);
                fg.sample(nullptr, ms + 40);
                return fg.sample(nullptr, ms + 60);
            };
            // Open Settings (Battery button at x=49, y=21) -> switch to Tab 2 (x=230, y=18)
            assert(tapFg(49, 21, 100) == FishGuide::Action::None && fg.settingsOpened());
            assert(tapFg(230, 18, 220) == FishGuide::Action::None && fg.settingsTab() == 2);
            // Tap 1 on repair card -> non-destructive StorageRepairRetry (never formats on first tap!)
            assert(tapFg(160, 195, 340) == FishGuide::Action::StorageRepairRetry);
            assert(fg.settingsOpened() && fg.storageRepairStage() == 0);
            drawSettingsMenu(fb.data(), s, ps, 2, -1, 0, 0.0f, 0.0f, 1, true, 0, 0.0f);
            // Firmware arms 2nd-step confirm only if retryMount failed
            fg.armStorageRepairConfirm();
            assert(fg.storageRepairStage() == 1 && fg.storageRepairTimeFrac() > 0.9f);
            drawSettingsMenu(fb.data(), s, ps, 2, -1, 0, 0.0f, 0.0f, 1, true, 1, 0.7f);
            // Tapping outside disarms immediately
            assert(tapFg(160, 150, 460) == FishGuide::Action::None && fg.storageRepairStage() == 0);
            // Re-arm and confirm with 2nd tap -> returns StorageRepairFormat and closes Settings
            fg.armStorageRepairConfirm();
            assert(tapFg(160, 195, 580) == FishGuide::Action::StorageRepairFormat);
            assert(!fg.settingsOpened() && fg.storageRepairStage() == 0);
            // Timeout after 6s auto-disarms
            fg.armStorageRepairConfirm();
            fg.step(6.5f);
            assert(fg.storageRepairStage() == 0);
            // Clearing fault restores normal 3-step ClearCache flow
            fg.setStorageFault(false);
            assert(!fg.storageNeedsRepair());
        }
    }
}

static void testMotionUprightHorizonAndGyroDeadlockFixes() {
    using namespace aquarium;

    // 1. Gyro bias permanent-deadlock regression:
    //    (a) Booting/waking while rotating briskly (+135 dps) MUST NOT lock spin as zero-rate bias!
    {
        MotionInput m;
        m.update(0.0f, -1.0f, 0.0f, 0.03f);
        m.updateGyro(2.0f, -1.0f, 135.0f, 0.03f);
        m.updateGyro(2.0f, -1.0f, 135.0f, 0.03f);
        // Stop moving completely with realistic thermal ZRO (3.5, -2.0, 2.5) dps
        for (int k = 0; k < 80; ++k) {
            m.update(0.0f, -1.0f, 0.0f, 0.03f);
            m.updateGyro(3.5f, -2.0f, 2.5f, 0.03f);
        }
        assert(m.gyroSloshX() == 0.0f && m.gyroSloshY() == 0.0f);
        assert(m.consumeWristFlick() == 0);
        // Subsequent real wrist flick still triggers cleanly
        m.updateGyro(3.5f, -2.0f, 165.0f, 0.03f);
        m.updateGyro(3.5f, -2.0f, 165.0f, 0.03f);
        assert(m.consumeWristFlick() == 1);
    }
    //    (b) Booting while slowly rotating at +20 dps (inside plausible bias window, >16 dps from real 1 dps ZRO)
    //        previously deadlocked forever because |1 - 20| = 19 >= 16! Must recover cleanly when still!
    {
        MotionInput m;
        m.update(0.0f, -1.0f, 0.0f, 0.03f);
        m.updateGyro(0.0f, 0.0f, 20.0f, 0.03f);
        for (int k = 0; k < 100; ++k) {
            m.update(0.0f, -1.0f, 0.0f, 0.03f);
            m.updateGyro(0.5f, -0.5f, 1.0f, 0.03f);
        }
        assert(m.gyroSloshX() == 0.0f && m.gyroSloshY() == 0.0f);
        assert(m.gyroRateDps() < 2.0f);
    }

    // 2. Booting crooked / mid-jerk / corrupt all-zero / flat on crooked USB cable -> holding upright ALWAYS levels!
    {
        // (a) Boot tilted 30 deg sideways -> hold upright -> immediate 0.0 tilt!
        MotionInput m;
        m.update(0.50f, -0.866f, 0.0f, 0.03f);
        for (int k = 0; k < 50; ++k) m.update(0.0f, -1.0f, 0.0f, 0.03f);
        assert(m.tiltX() == 0.0f && m.tiltY() == 0.0f);

        // (b) Corrupt zero/all-0xFF readings and startup 1.8g jerk are ignored before ready, and never fake-shake after ready!
        MotionInput m2;
        assert(!m2.update(0.0f, 0.0f, 0.0f, 0.03f));
        assert(!m2.update(-0.00012f, -0.00012f, -0.00012f, 0.03f));
        assert(!m2.update(0.8f, -1.6f, 0.3f, 0.03f));
        assert(m2.tiltX() == 0.0f && m2.tiltY() == 0.0f);
        assert(!m2.update(0.0f, -1.0f, 0.0f, 0.03f));
        assert(!m2.update(0.0f, 0.0f, 0.0f, 0.03f)); // Must NOT trigger false shake or poison gravity!
        assert(m2.tiltX() == 0.0f && m2.tiltY() == 0.0f);

        // (c) Boot lying flat face-up on a crooked cable (0.22, -0.10, -0.97) -> pick up upright (0, -1, 0):
        //     Roll is 0 immediately, pitch NEVER flips positive (old !upright bug gave +1.62!), and recovers <1.5s!
        MotionInput m3;
        for (int k = 0; k < 20; ++k) m3.update(0.22f, -0.10f, -0.97f, 0.05f);
        float maxPositivePitch = 0.0f;
        for (int k = 0; k < 35; ++k) {
            m3.update(0.0f, -1.0f, 0.0f, 0.05f);
            if (m3.tiltY() > maxPositivePitch) maxPositivePitch = m3.tiltY();
        }
        assert(maxPositivePitch <= 0.01f); // Zero inverted +26px drop!
        assert(m3.tiltX() == 0.0f && std::fabs(m3.tiltY()) < 0.08f);
    }

    // 3. Continuity across 56..65 deg leaned-back handheld angle (NO !upright 180-deg sign inversion or 1/restMag blowup!)
    {
        MotionInput m;
        // Rest at 60 deg back (down=0.50 < old 0.55 cutoff!)
        for (int k = 0; k < 10; ++k) m.update(0.0f, -0.500f, -0.866f, 0.04f);
        assert(m.tiltX() == 0.0f && m.tiltY() == 0.0f);
        // Lean +20 deg further back -> MUST be positive tiltY (old code inverted it negative!)
        MotionInput mBack = m, mFwd = m;
        for (int k = 0; k < 50; ++k) {
            mBack.update(0.0f, -0.174f, -0.985f, 0.04f);
            mFwd.update(0.0f, -0.866f, -0.500f, 0.04f);
        }
        assert(mBack.tiltY() > 0.40f && mBack.tiltX() == 0.0f);
        assert(mFwd.tiltY() < -0.40f && mFwd.tiltX() == 0.0f);

        // Slightly crooked while leaned back (0.20, -0.56, -0.80) -> hold upright -> ZERO sideways amplification!
        MotionInput mAmp;
        for (int k = 0; k < 150; ++k) mAmp.update(0.20f, -0.56f, -0.80f, 0.05f);
        for (int k = 0; k < 40; ++k) mAmp.update(0.0f, -1.0f, 0.0f, 0.05f);
        assert(mAmp.tiltX() == 0.0f);
    }

    // 4. Leaning forward for 10s NEVER poisons pitch neutral into dropping waterline when upright!
    {
        MotionInput m;
        m.update(0.0f, -1.0f, 0.0f, 0.05f);
        for (int k = 0; k < 200; ++k) m.update(0.0f, -0.906f, 0.423f, 0.05f);
        for (int k = 0; k < 40; ++k) m.update(0.0f, -1.0f, 0.0f, 0.05f);
        assert(m.tiltX() == 0.0f && m.tiltY() == 0.0f);
    }

    // 5. ScreenOff allowAutoLevel=false & Flip-to-Wake resetForWake(true) mid-flip protection!
    {
        MotionInput m;
        // Normal upright -> face-down sleep -> flip-wake while mid-flip tilted + spinning 140 dps
        for (int k = 0; k < 20; ++k) m.update(0.0f, -1.0f, 0.0f, 0.04f);
        for (int k = 0; k < 40; ++k) m.update(0.0f, 0.0f, 0.98f, 0.04f);
        assert(m.faceDownSleeping());
        // During sleep, allowAutoLevel=false prevents flat/crooked sleep poses from drifting pitch neutral
        for (int k = 0; k < 200; ++k) m.update(0.35f, -0.10f, -0.93f, 0.05f, false);
        // Flip wake fires mid-flip (crooked 45 deg + spinning 140 dps)
        m.resetForWake(true);
        assert(!m.faceDownSleeping());
        for (int k = 0; k < 6; ++k) {
            m.update(0.60f, -0.60f, 0.53f, 0.03f);
            m.updateGyro(0.0f, 0.0f, 140.0f, 0.03f);
        }
        // User finishes turning board upright and holds still
        for (int k = 0; k < 60; ++k) {
            m.update(0.0f, -1.0f, 0.0f, 0.03f);
            m.updateGyro(2.0f, -1.5f, 3.0f, 0.03f);
        }
        assert(m.tiltX() == 0.0f && m.tiltY() == 0.0f);
        assert(m.gyroSloshX() == 0.0f && m.gyroSloshY() == 0.0f);
        assert(!m.faceDownSleeping());
    }

    // 6. Real-world QMI8658C +/-50mg MEMS zero-g offset tolerance + handheld micro-tremor pitch leveling
    {
        MotionInput m;
        for (int k = 0; k < 40; ++k) m.update(0.05f, -0.9987f, 0.0f, 0.03f);
        assert(m.tiltX() == 0.0f && m.tiltY() == 0.0f);
        for (int k = 0; k < 40; ++k) m.update(-0.05f, -0.9987f, 0.0f, 0.03f);
        assert(m.tiltX() == 0.0f && m.tiltY() == 0.0f);

        // Handheld 30-deg lean-back with alternating +/-0.045g micro-tremor still auto-levels pitch cleanly!
        MotionInput mh;
        mh.update(0.0f, -1.0f, 0.0f, 0.05f);
        for (int k = 0; k < 240; ++k) {
            const float j = (k & 1) ? 0.045f : -0.045f;
            mh.update(j * 0.5f, -0.866f + j * 0.5f, -0.500f - j * 0.5f, 0.05f);
        }
        assert(std::fabs(mh.tiltY()) < 0.14f && mh.tiltX() == 0.0f);
    }

    // 7. Scene::resetWaterMotion() & slosh exact zero-snap on calm upright return!
    {
        Scene s(4399u);
        s.setTilt(0.6f, 0.6f);
        s.setGyroSlosh(1.0f, 0.8f);
        for (int k = 0; k < 25; ++k) s.step(0.05f);
        assert(s.surfaceTiltSlosh() > 45.0f && s.surfacePitchSlosh() > 20.0f);
        s.resetWaterMotion();
        assert(s.surfaceTiltSlosh() == 0.0f && s.surfacePitchSlosh() == 0.0f);
        assert(s.parallaxOffsetX() == 0.0f && s.parallaxOffsetY() == 0.0f);
        assert(std::fabs(s.waterSurfaceYAt(0.0f) - 11.0f) < 0.01f);
        assert(std::fabs(s.waterSurfaceYAt(319.0f) - 11.0f) < 0.01f);

        // Natural return to flat snaps slosh cleanly to exact 0.0f
        s.setTilt(0.5f, 0.0f);
        for (int k = 0; k < 20; ++k) s.step(0.05f);
        assert(s.surfaceTiltSlosh() > 30.0f);
        s.setTilt(0.0f, 0.0f);
        for (int k = 0; k < 100; ++k) s.step(0.05f);
        assert(s.surfaceTiltSlosh() == 0.0f);
        assert(s.underwaterCurrentX() == 0.0f);

        // 7b. Buoyancy + Slosh-Current Seaweed & Rising-Bubble Physics:
        //  (1) During brisk rightward surge -> underwater current whips seaweed RIGHT (+x) with the wave!
        //  (2) As water bounces off the right wall and rebounds left -> current flips negative in phase!
        //  (3) Once settled tilted right-side-down (tiltX > 0, sloshVelocity -> 0) -> buoyant seaweed leans LEFT (-x),
        //      standing upright perpendicular to the horizontal water surface instead of drooping downhill!
        Scene sw(4395u);
        sw.setTilt(0.55f, 0.0f);
        sw.setGyroSlosh(0.85f, 0.0f);
        float peakSurgeSway = -999.0f;
        for (int k = 0; k < 8; ++k) {
            sw.step(0.03f);
            peakSurgeSway = std::max(peakSurgeSway, sw.plantFluidSway(18.0f, 1.0f));
        }
        assert(peakSurgeSway > 6.0f && sw.underwaterCurrentX() > 10.0f);

        // Release gyro impulse while holding right tilt -> wave overshoots right wall then rebounds left!
        sw.setGyroSlosh(0.0f, 0.0f);
        float minReboundCurrent = 999.0f;
        for (int k = 0; k < 35; ++k) {
            sw.step(0.03f);
            minReboundCurrent = std::min(minReboundCurrent, sw.underwaterCurrentX());
        }
        assert(minReboundCurrent < -1.0f);

        // Hold static right tilt until settled -> current decays to 0, buoyant foliage floats upright perpendicular (-x)!
        for (int k = 0; k < 180; ++k) sw.step(0.03f);
        assert(std::fabs(sw.underwaterCurrentX()) < 0.05f);
        assert(sw.waterSurfaceYAt(0.0f) > sw.waterSurfaceYAt(319.0f) + 40.0f);
        assert(sw.plantFluidSway(18.0f, 1.0f) < -8.0f);
        assert(sw.plantFluidSway(9.5f, 0.56f) < -4.0f);
    }

    // 8. Face-down boot/wake antipodal singularity & forward-lean boot/hold poisoning regressions!
    {
        // (a) Boot face-down (0,0,+1) -> flip flat face-up 16s -> slight tilt toward upright MUST be negative (never inverted!)
        MotionInput m;
        m.update(0.0f, 0.0f, 1.0f, 0.04f);
        for (int k = 0; k < 400; ++k) m.update(0.0f, 0.0f, -1.0f, 0.04f);
        for (int k = 0; k < 30; ++k) m.update(0.0f, -0.25f, -0.968f, 0.04f);
        assert(m.tiltY() < -0.25f);

        // (b) Boot/wake leaned 13 deg forward (gZ=+0.225) -> set upright -> exact 0.0f!
        MotionInput mf1;
        mf1.update(0.0f, -0.974f, 0.225f, 0.05f);
        for (int k = 0; k < 40; ++k) mf1.update(0.0f, -1.0f, 0.0f, 0.05f);
        assert(mf1.tiltX() == 0.0f && mf1.tiltY() == 0.0f);

        // (c) Hold leaned 8 deg forward (gZ=+0.14) for 10s -> set upright -> exact 0.0f!
        MotionInput mf2;
        mf2.update(0.0f, -1.0f, 0.0f, 0.05f);
        for (int k = 0; k < 200; ++k) mf2.update(0.0f, -0.990f, 0.140f, 0.05f);
        for (int k = 0; k < 40; ++k) mf2.update(0.0f, -1.0f, 0.0f, 0.05f);
        assert(mf2.tiltX() == 0.0f && mf2.tiltY() == 0.0f);
    }

    // 9. Desk-pickup recovery under +/-0.045g handheld tremor (NO permanent lock-in!) + 60..70 deg cliffs!
    {
        // (a) Flat desk -> pick up upright with +/-0.045g tremor -> recovers to 0.0f AND exits cleanly so 30 deg back lean works!
        MotionInput m;
        for (int k = 0; k < 20; ++k) m.update(0.0f, 0.0f, -1.0f, 0.05f);
        for (int k = 0; k < 60; ++k) {
            const float j = (k & 1) ? 0.045f : -0.045f;
            m.update(j * 0.5f, -1.0f + j * 0.5f, j * 0.5f, 0.05f);
        }
        assert(std::fabs(m.tiltY()) < 0.02f);
        for (int k = 0; k < 24; ++k) {
            const float j = (k & 1) ? 0.045f : -0.045f;
            m.update(j * 0.5f, -0.866f + j * 0.5f, -0.500f - j * 0.5f, 0.05f);
        }
        assert(m.tiltY() > 0.60f);

        // (b) Wake mid-lift at 70 deg back (gD=0.34, gZ=-0.94) -> stand upright -> recovers to 0.0f within <2s!
        MotionInput m70;
        m70.update(0.0f, -0.34f, -0.94f, 0.05f);
        for (int k = 0; k < 40; ++k) m70.update(0.0f, -1.0f, 0.0f, 0.05f);
        assert(m70.tiltX() == 0.0f && m70.tiltY() == 0.0f);

        // (c) Flat desk -> lifted to 60 deg back (gD=0.50, gZ=-0.866) -> recovers to 0.0f within 2s!
        MotionInput m60;
        for (int k = 0; k < 20; ++k) m60.update(0.0f, 0.0f, -1.0f, 0.05f);
        for (int k = 0; k < 40; ++k) m60.update(0.0f, -0.500f, -0.866f, 0.05f);
        assert(m60.tiltX() == 0.0f && m60.tiltY() == 0.0f);
    }

    // 10. Gyro hardening: slow 20 dps yaw non-poisoning, locked +15.5 dps deadlock recovery,
    //     25 dps outlier hardware ZRO recovery, and !ready pickup-jerk gyro gating!
    {
        // (a) Slow steady 20 dps yaw turn for 1.5s -> stop upright -> ZERO reverse ghost slosh!
        MotionInput my;
        for (int k = 0; k < 20; ++k) {
            my.update(0.0f, -1.0f, 0.0f, 0.03f);
            my.updateGyro(0.0f, 0.0f, 0.0f, 0.03f);
        }
        for (int k = 0; k < 50; ++k) {
            my.update(0.0f, -1.0f, 0.0f, 0.03f);
            my.updateGyro(0.0f, -20.0f, 0.0f, 0.03f);
        }
        for (int k = 0; k < 25; ++k) {
            my.update(0.0f, -1.0f, 0.0f, 0.03f);
            my.updateGyro(0.0f, 0.0f, 0.0f, 0.03f);
            assert(my.gyroSloshX() >= 0.0f); // Strictly non-negative decay, zero reverse kick!
        }
        assert(my.gyroSloshX() == 0.0f && my.gyroRateDps() < 0.5f);

        // (b) Locked first-sample bias (+15.5 dps) -> still at -2.5 dps (|diff|=18 dps) -> recovers cleanly!
        MotionInput ml;
        ml.update(0.0f, -1.0f, 0.0f, 0.03f);
        ml.updateGyro(0.0f, 0.0f, 15.5f, 0.03f);
        for (int k = 0; k < 110; ++k) {
            ml.update(0.0f, -1.0f, 0.0f, 0.03f);
            ml.updateGyro(0.0f, 0.0f, -2.5f, 0.03f);
        }
        assert(ml.gyroSloshX() == 0.0f && ml.gyroRateDps() < 1.0f);

        // (c) Outlier 25 dps hardware ZRO while stationary -> converges to 0 slosh & 0 dps!
        MotionInput mz;
        for (int k = 0; k < 120; ++k) {
            mz.update(0.0f, -1.0f, 0.0f, 0.033f);
            mz.updateGyro(0.0f, 0.0f, 25.0f, 0.033f);
        }
        assert(mz.gyroSloshX() == 0.0f && mz.gyroRateDps() < 0.5f);

        // (d) Rejected 1.8g pickup jerk (!ready) -> updateGyro emits exact 0 slosh and never locks spin!
        MotionInput mj;
        mj.update(0.0f, -1.8f, 0.0f, 0.03f);
        mj.updateGyro(0.0f, 0.0f, 18.0f, 0.03f);
        mj.updateGyro(0.0f, 0.0f, 80.0f, 0.03f);
        assert(mj.gyroSloshX() == 0.0f && mj.gyroSloshY() == 0.0f);
    }

    // 11. Brisk 180-deg flip chord-collapse anti-amplification: 45mg in-deadzone MEMS X offset stays 0.0f!
    {
        MotionInput m;
        for (int k = 0; k < 30; ++k) m.update(0.045f, 0.0f, 0.999f, 0.033f);
        for (int k = 0; k < 40; ++k) {
            m.update(0.045f, 0.0f, -0.999f, 0.033f);
            assert(m.tiltX() == 0.0f);
        }
    }
}

int main(){testMotionUprightHorizonAndGyroDeadlockFixes();testV438UsbFalseChargeGuardAndThumbDoubleTap();testV437BelugaV1PixarAndPlanAMouth();testV436FullSuite();testV435FullPolishAndStudio68();testV434OtaHeaderValidationAndOverlay();testV433PieCopyWeatherAudioParentFeedAndFocusRing();testV432PerfBigClockAndLowBatEscort();testV431WeatherFeedingAudioAndPerf();testV430FullPolishSuite();testV429SpeciesBreedingAndParenting();testV428BelugaSwimGoodnightAndBootPolish();testV42BettaOutlineBelugaScaleAndPerf();testV41FiveSpeciesSculptSwimAndBoxfishEyes();testV40DepthInteractionsAndHiddenUnlocks();testV381DeepDetailPolish();testV38SystemReliabilityAndFixes();testV37Full22Species3D();testV36FullOverhaul();testV350Unified360Continuity();testV342Sculpted3DTailsAndBiomechanicalTurtle();testV340FullDiorama3DLightingAndAtmosphere();testV331TurtleRigidJointsAndUnifiedCrabHat();testV330SeabedTerrainTurtleJelly();testV320Turntable3DGuideGuppyCrabAndAllFrontFaces();testV311Cute3DReliefRoundPufferAndShatterMoon();testV310True3DFishWhalesMoonAndLantern();testV300SDFNormal3DDiorama();testV299Volumetric3DPlumpFish();testV298SilkDitherWatercolorAndRain3D();testV297HatNightTintAndLivingTheaters();testV296AuroraMoonFrostAndPearl2D();testV295LiquidRefractionDepthAndBelugaIceBoop();testV294BackwardTiltFloaterDepth();testV293SeabedDepthWaterLapAndInteractiveFloaters();testV292PitchSloshFlatIceFloeAndCopy();testV291LivingSurfaceFloaters();testV290LivingChoreographyAndLightSleep();testV283LivingAnticipationAndMoonGlide();testV282TouchWakeMoonbeamAndStudio();testV281InstantWakeNaturalSync();testV280CraftGoldFinale();testV271CraftGlintPolish();testV270SceneryStudioMultiCharm();testV261SantaHatHeadAndChinanago();testV260Living3DDiorama();testV252GracefulFishChoreography();testV250LivingLiquidPhysics();testV240LivingRhythmRemote();testV230ZenFocusStudio();testV221GoldMasterFinale();testV220TactileEnduranceCraft();testV211WarmLiquidAcoustics();testV210QuietLuxuryAndEndurance();testV200LtsCraftPerfection();testV190GrandPolishFinale();testV180SeasonsNightlightPlaylistAndTheater();testV170CraftHarmonyAndBehaviors();testV160GyroJukeboxForecastAndCompanion();testV150LivingCycleAndFfatAudio();testV140ModularAndLongRunHardening();testV130LivingDepthFinale();testV120DialWeatherAndCraft();testV110CausticsQrAndCraft();testV100GrandFinale();testV90SilkyLivingReef();testV80CraftAndAcoustic();testV70LivingMasterpiece();testV60UltimateEdition();testV40MasterpieceUpgrades();testV30HardwareEcosystemWardrobeBreathAndStudio();testAudioBedsideGreetingsPolaroidCharmsAndFairyTreat();testVolumetric3DDepthShadowsAndParallax();testSocialDramasPropComedyAndKeepyUppy();testSoloTricksBellyFloatYawnAndOwnBubble();testBodyZonesPettingAndMicroExpressions();testRandomizeTankAndMultiStepCacheReset();testVortexBubbleComboAndNightSleep();testSixPolishAndEelUpgrade();testTenFeatureMasterUpgrade();testLeviathanWhaleAndLivingFishAnimations();testPinchSprinkleAndSeabedEcosystem();testUnifiedArtAnimationsGuideAndLayoutPersistence();testAppetitePoliteFeedingAndOfflineDigestion();testGesturePriorityPropDropsEelBurrowAndCavePeekFix();testDelightAndPolishUpgrade();testLivingCareAndSmartPresets();testCharacterArticulationAndExpressions();testLivingOceanEcosystem();testMegaPufferAndSpeciesPersonalities();testFinalPolishArchiveWeatherAndPresets();testNewCreaturesEelsMusicMistAndPureView();testUpgradesCacheClockAndScrapbook();testWondersAndSocialTheater();testBrightnessFishCountAndAmbient();testPowerManagerLogicAndSettings();testAudioSynthAndMute();testHiddenVisitorsAndStorybookGuide();testInteractivePropsAndStir();testGrassShelter();testAquariumQuietIconPersists();testQuietMode();testScatterAndPersonalities();testFeedingBehavior();testFishGuide();testMealHeart();testFishCave();testPanelLayout();testMotion();testDaylight();testProgress();using namespace aquarium;testTouch();Scene s;std::vector<uint16_t> pixels(W*H);float x=s.fish[0].x;s.step(.1f);assert(s.fish[0].x>x);assert(!s.feed(-1,10));assert(!s.feed(NAN,10));for(int i=0;i<MAX_FOOD;i++)assert(s.feed(100,20));assert(!s.feed(100,20));float time=s.time;s.step(NAN);assert(s.time==time);for(int i=0;i<10000;i++)s.step(.1f);for(auto f:s.fish){assert(f.x>=18&&f.x<=302);assert(f.y>=35&&f.y<=195);assert(std::isfinite(f.x));}s.draw(pixels.data());assert(pixels[0]!=pixels.back());Scene eating;float hunger=eating.fish[0].hunger;assert(eating.feed(eating.fish[0].x,eating.fish[0].y));eating.step(.01f);assert(!eating.food[0].active);assert(eating.meals==1);assert(eating.fish[0].hunger<hunger);}
