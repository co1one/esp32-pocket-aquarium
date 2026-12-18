#include "../src/scene.h"
#include "../src/fish_guide.h"
#include "../src/touch_input.h"
#include "../src/progress_state.h"
#include "../src/daylight.h"
#include "../src/motion.h"
#include "../src/panel_layout.h"
#include <algorithm>
#include <cassert>
#include <cmath>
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
    constexpr int arrowY = 19, arrowX = 19;
    assert(leftFrame[arrowY * W + arrowX - 9] == rightFrame[arrowY * W + arrowX + 9]);
    assert(leftFrame[arrowY * W + arrowX - 9] != rightFrame[arrowY * W + arrowX - 9]);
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
    calm.draw(calmFrame.data());
    shaken.draw(shakenFrame.data());
    assert(std::equal(calmFrame.begin(), calmFrame.begin() + 26 * W, shakenFrame.begin()));
}
static void testFishCave() {
    using namespace aquarium;
    Scene first(7), same(7), different(42);
    bool seen[SpeciesCount]{};
    bool changed = false;
    for (int i = 0; i < N; ++i) {
        const int species = first.fish[i].species;
        assert(species < SpeciesCount && !seen[species]);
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
    const TouchPoint water{150, 100}, book{299, 22}, left{78, 105}, right{248, 105};
    const TouchPoint back{28, 18}, next{292, 219}, previous{28, 219}, tall{81, 177};
    assert(sample(&water) == Action::None);
    assert(sample(&water) == Action::None);
    assert(release() == Action::Single);

    assert(sample(&water) == Action::None);
    now += 530;
    assert(sample(&water) == Action::Pinch);
    now += 700;
    assert(sample(&water) == Action::None);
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
    assert(scene.scatterFood(160, 70) == 2);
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
    const TouchPoint moon{251, 21};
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
    assert(calm.brightness() == 50 && low[W] == standard[W]);
    calm.setQuiet(true, true);
    assert(calm.brightness() == 18);
}
static void testAquariumQuietIconPersists() {
    using namespace aquarium;
    constexpr auto iconCenter = 21 * W + W - 69;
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
    for (int i = 0; i < 55; ++i) {
        scene.step(.1f);
        const auto &fish = scene.fish[0];
        hid |= fish.activity == FishActivity::HiddenGrass;
        peeked |= fish.activity == FishActivity::PeekGrass;
        left |= fish.activity == FishActivity::LeaveGrass;
    }
    assert(hid && peeked && left && scene.fish[0].activity == FishActivity::Swim);
    assert(scene.fish[0].grassPatch == -1);
}
int main(){testGrassShelter();testAquariumQuietIconPersists();testQuietMode();testScatterAndPersonalities();testFeedingBehavior();testFishGuide();testMealHeart();testFishCave();testPanelLayout();testMotion();testDaylight();testProgress();using namespace aquarium;testTouch();Scene s;std::vector<uint16_t> pixels(W*H);float x=s.fish[0].x;s.step(.1f);assert(s.fish[0].x>x);assert(!s.feed(-1,10));assert(!s.feed(NAN,10));for(int i=0;i<MAX_FOOD;i++)assert(s.feed(100,20));assert(!s.feed(100,20));float time=s.time;s.step(NAN);assert(s.time==time);for(int i=0;i<10000;i++)s.step(.1f);for(auto f:s.fish){assert(f.x>=18&&f.x<=302);assert(f.y>=35&&f.y<=195);assert(std::isfinite(f.x));}s.draw(pixels.data());assert(pixels[0]!=pixels.back());Scene eating;float hunger=eating.fish[0].hunger;assert(eating.feed(eating.fish[0].x,eating.fish[0].y));eating.step(.01f);assert(!eating.food[0].active);assert(eating.meals==1);assert(eating.fish[0].hunger<hunger);}
