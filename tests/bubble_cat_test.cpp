#include "../src/scene.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace aquarium;

static bool drainContains(Scene &s, SoundEvent want) {
    bool found = false;
    for (;;) {
        const SoundEvent ev = s.popSoundEvent();
        if (ev == SoundEvent::None) break;
        if (ev == want) found = true;
    }
    return found;
}

static size_t diffPixels(const std::vector<uint16_t> &a, const std::vector<uint16_t> &b) {
    assert(a.size() == b.size());
    size_t n = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i] != b[i]) ++n;
    }
    return n;
}

static void writePpm(const char *path, const uint16_t *fb) {
    FILE *f = std::fopen(path, "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; ++i) {
        const uint16_t c = fb[i];
        uint8_t px[3] = {
            static_cast<uint8_t>(((c >> 11) & 31) * 255 / 31),
            static_cast<uint8_t>(((c >> 5) & 63) * 255 / 63),
            static_cast<uint8_t>((c & 31) * 255 / 31)
        };
        std::fwrite(px, 1, 3, f);
    }
    std::fclose(f);
}

static void testNightlightGuardAndNaturalLifecycle() {
    Scene s(77u);
    s.setPureView(PureViewMode::Nightlight);
    assert(!s.spawnBubbleCat());
    for (int i = 0; i < 2000; ++i) s.step(0.1f); // 200s in Nightlight -> never spawns
    assert(!s.bubbleCatActive());

    // Switch back to normal view and verify natural automatic appearance within 200s
    s.setPureView(PureViewMode::Off);
    bool spawned = false;
    for (int i = 0; i < 2200; ++i) {
        s.step(0.1f);
        if (s.bubbleCatActive()) { spawned = true; break; }
    }
    assert(spawned);
    assert(!s.spawnBubbleCat()); // already active

    // Let it cruise and gracefully leave on its own if untouched
    bool departed = false;
    for (int i = 0; i < 700; ++i) {
        s.step(0.1f);
        if (!s.bubbleCatActive()) { departed = true; break; }
    }
    assert(departed);
}

static void testThreePokeEscalationRelaxAndPop() {
    Scene s(88u);
    s.applyClockMinutes(11 * 60 + 30);
    for (int i = 0; i < 60; ++i) s.step(1.0f / 30.0f);
    assert(s.spawnBubbleCat(+1));
    assert(s.bubbleCatActive() && !s.bubbleCatPopped());

    // Let cat float comfortably into center
    for (int i = 0; i < 90; ++i) s.step(1.0f / 30.0f);
    float cx = 0.0f, cy = 0.0f;
    s.bubbleCatPosition(cx, cy);
    assert(cx > 60.0f && cx < 260.0f && cy > 55.0f && cy < 165.0f);

    // Miss tap far outside bubble does NOT poke the cat
    s.tapBubbleCat(cx + 80.0f, cy + 80.0f);
    assert(s.bubbleCatPokeCount() == 0u);

    // Poke 1/3 -> playful purr + heart, NOT popped
    drainContains(s, SoundEvent::None);
    assert(s.interact(cx + 14.0f, cy - 4.0f));
    assert(s.bubbleCatPokeCount() == 1u);
    assert(!s.bubbleCatPopped() && !s.bubbleCatPrePopping());
    assert(drainContains(s, SoundEvent::PetPurr));

    for (int i = 0; i < 30; ++i) s.step(1.0f / 30.0f);
    s.bubbleCatPosition(cx, cy);

    // Poke 2/3 -> nervous airplane ears + fragile trembling bubble + KeepyBoop
    assert(s.interact(cx - 12.0f, cy + 4.0f));
    assert(s.bubbleCatPokeCount() == 2u);
    assert(!s.bubbleCatPopped() && !s.bubbleCatPrePopping());
    assert(drainContains(s, SoundEvent::KeepyBoop));

    // Verify relaxation if user stops poking for > 6 seconds
    for (int i = 0; i < 205; ++i) s.step(1.0f / 30.0f);
    assert(s.bubbleCatActive() && !s.bubbleCatPopped());
    assert(s.bubbleCatPokeCount() == 0u);

    // Now do full 3-poke burst!
    s.bubbleCatPosition(cx, cy);
    assert(s.interact(cx + 10.0f, cy));
    assert(s.bubbleCatPokeCount() == 1u);
    for (int i = 0; i < 20; ++i) s.step(1.0f / 30.0f);
    s.bubbleCatPosition(cx, cy);
    assert(s.interact(cx - 10.0f, cy));
    assert(s.bubbleCatPokeCount() == 2u);
    for (int i = 0; i < 20; ++i) s.step(1.0f / 30.0f);
    s.bubbleCatPosition(cx, cy);

    // Poke 3/3 -> enters 0.22s Pre-Pop Squish anticipation!
    assert(s.interact(cx, cy));
    assert(s.bubbleCatPokeCount() == 3u);
    assert(s.bubbleCatPrePopping() && !s.bubbleCatPopped());
    // Extra taps during pre-pop are cleanly ignored
    assert(!s.tapBubbleCat(cx, cy));

    // Step through 0.22s pre-pop -> bursts into doggy-paddle escape!
    bool sawPopSound = false, sawWhooshSound = false;
    for (int i = 0; i < 12; ++i) {
        s.step(1.0f / 30.0f);
        for (;;) {
            const SoundEvent ev = s.popSoundEvent();
            if (ev == SoundEvent::None) break;
            if (ev == SoundEvent::BubblePop) sawPopSound = true;
            if (ev == SoundEvent::FlipWhoosh) sawWhooshSound = true;
        }
    }
    assert(s.bubbleCatPopped() && !s.bubbleCatPrePopping());
    assert(sawPopSound && sawWhooshSound);

    // Verify smooth escape off-screen and clean despawn
    bool escaped = false;
    for (int i = 0; i < 240; ++i) {
        s.step(1.0f / 30.0f);
        if (!s.bubbleCatActive()) { escaped = true; break; }
    }
    assert(escaped);
}

static void testShakePopAndDoubleShakeSnap() {
    // 1) Nighttime single shake -> ~0.95s bracing -> 0.22s pre-pop -> pop & escape!
    Scene n(109u);
    n.applyClockMinutes(22 * 60 + 15);
    for (int i = 0; i < 60; ++i) n.step(1.0f / 30.0f);
    assert(n.spawnBubbleCat(-1));
    for (int i = 0; i < 90; ++i) n.step(1.0f / 30.0f);

    n.shake();
    assert(n.bubbleCatShaking() && !n.bubbleCatPopped());
    for (int i = 0; i < 20; ++i) n.step(1.0f / 30.0f);
    assert(n.bubbleCatShaking() && !n.bubbleCatPopped());

    // Continue past 0.95s shake brace + 0.22s pre-pop -> popped!
    for (int i = 0; i < 30; ++i) n.step(1.0f / 30.0f);
    assert(n.bubbleCatPopped());

    bool escaped = false;
    for (int i = 0; i < 240; ++i) {
        n.step(1.0f / 30.0f);
        if (!n.bubbleCatActive()) { escaped = true; break; }
    }
    assert(escaped);

    // 2) Rapid double shake immediately triggers pre-pop!
    assert(n.spawnBubbleCat(+1));
    for (int i = 0; i < 60; ++i) n.step(1.0f / 30.0f);
    n.shake();
    assert(n.bubbleCatShaking());
    n.step(0.05f);
    n.shake();
    assert(n.bubbleCatPrePopping() && !n.bubbleCatPopped());
    for (int i = 0; i < 12; ++i) n.step(1.0f / 30.0f);
    assert(n.bubbleCatPopped());
}

static void testClockRebaseAndRendering() {
    Scene base(88u), withCat(88u);
    base.applyClockMinutes(11 * 60 + 30);
    withCat.applyClockMinutes(11 * 60 + 30);
    for (int i = 0; i < 60; ++i) { base.step(1.0f / 30.0f); withCat.step(1.0f / 30.0f); }
    assert(withCat.spawnBubbleCat(+1));
    for (int i = 0; i < 105; ++i) { base.step(1.0f / 30.0f); withCat.step(1.0f / 30.0f); }

    // 24h clock rebase must not disturb Bubble-Cat!
    withCat.rebaseTimeClock(86400.0f);
    assert(withCat.bubbleCatActive() && !withCat.bubbleCatPopped());

    std::vector<uint16_t> fbBase(W * H, 0), fbCat(W * H, 0), fbSnap(W * H, 0);
    base.draw(fbBase.data());
    withCat.draw(fbCat.data());
    // Bubble + 3D cat should affect a substantial mid-tank area (~2500-5500 px)
    const size_t changed = diffPixels(fbBase, fbCat);
    assert(changed > 1800u && changed < 18000u);

    // Polaroid cleanSnapshot also includes Bubble-Cat cleanly!
    withCat.draw(fbSnap.data(), false, true);
    assert(diffPixels(fbBase, fbSnap) > 1500u);

    const bool dumpQa = (std::getenv("DUMP_CAT_QA") != nullptr);
    if (dumpQa) {
        writePpm("/tmp/qa_real_day_idle.ppm", fbCat.data());
        float cx = 0.0f, cy = 0.0f;
        withCat.bubbleCatPosition(cx, cy);
        withCat.interact(cx + 12.0f, cy);
        for (int i = 0; i < 18; ++i) withCat.step(1.0f / 30.0f);
        withCat.bubbleCatPosition(cx, cy);
        withCat.interact(cx - 12.0f, cy);
        for (int i = 0; i < 18; ++i) withCat.step(1.0f / 30.0f);
        withCat.draw(fbCat.data());
        writePpm("/tmp/qa_real_day_poke2.ppm", fbCat.data());

        withCat.bubbleCatPosition(cx, cy);
        withCat.interact(cx, cy);
        for (int i = 0; i < 12; ++i) withCat.step(1.0f / 30.0f);
        withCat.draw(fbCat.data());
        writePpm("/tmp/qa_real_day_pop.ppm", fbCat.data());

        Scene nightS(109u);
        nightS.applyClockMinutes(22 * 60 + 15);
        for (int i = 0; i < 60; ++i) nightS.step(1.0f / 30.0f);
        nightS.spawnBubbleCat(-1);
        for (int i = 0; i < 95; ++i) nightS.step(1.0f / 30.0f);
        nightS.draw(fbCat.data());
        writePpm("/tmp/qa_real_night_sleep.ppm", fbCat.data());
    }
}

static void testRareVisits() {
    using Visit = Scene::CatVisit;
    int counts[4]{};
    std::vector<uint16_t> frame(W * H);
    for (unsigned seed = 1; seed <= 1000; ++seed) {
        Scene s(seed);
        s.applyClockMinutes(720);
        s.activeFishCount = 0;
        assert(s.spawnBubbleCat(+1));
        const Visit visit = s.bubbleCatVisit();
        if (++counts[unsigned(visit)] > 1) continue;
        float x, y;
        for (int k = 0; k < 110; ++k) {
            s.step(.05f);
            assert(s.bubbleCatVisit() == visit);
            s.bubbleCatPosition(x, y);
            if (k == 21) assert((x < 32.f) == (visit == Visit::Peek));
            if (k == 21 || k == 65) s.draw(frame.data(), false, true);
        }
        assert(x > 60.f && x < W - 60.f);
        for (int i = 0; i < 3; ++i) assert(s.tapBubbleCat(x, y));
        for (int i = 0; i < 10; ++i) s.step(.05f);
        assert(s.bubbleCatPopped());
        s.draw(frame.data(), false, true);
    }
    assert(counts[0] > 850 && counts[0] < 950);
    for (int i = 1; i < 4; ++i) assert(counts[i] > 0);
}

static void testCrabSandOcclusion() {
    std::vector<uint16_t> frame(W * H), withoutCrab(W * H);
    for (bool night : {false, true}) {
        Scene s(41);
        s.setQuiet(night, true);
        s.activeFishCount = 0;
        s.setPropMask(Scene::PropCrab, false);
        const float x = s.crabPositionX(), y = s.crabPositionY();
        assert(s.tapCrab(x, y - 8));
        for (int k = 0; k < 66; ++k) {
            s.step(.05f);
            if (k == 20) {
                assert(s.tapCrab(x, y - 8));
                assert(!s.beginCrabDrag(int(x), int(y - 8))); // Buried crab cannot be yanked out by a sloppy drag!
                assert(s.isCrabShy() && s.crabTaps == 1);
            }
            if (k != 12 && k != 21 && k != 50) continue;
            s.draw(frame.data(), false, true);
            s.setPropMask(0, false);
            s.draw(withoutCrab.data(), false, true);
            s.setPropMask(Scene::PropCrab, false);
            assert(diffPixels(frame, withoutCrab) > 40);
            // No feet below the lip or red pixels showing through its base.
            for (int py = int(y) + 5; py < H; ++py)
                for (int px = int(x) - 21; px <= int(x) + 21; ++px)
                    assert(frame[py * W + px] == withoutCrab[py * W + px]);
        }
        assert(!s.isCrabShy());
    }
}

int main() {
    testRareVisits();
    testCrabSandOcclusion();
    testNightlightGuardAndNaturalLifecycle();
    testThreePokeEscalationRelaxAndPop();
    testShakePopAndDoubleShakeSnap();
    testClockRebaseAndRendering();
    std::printf("PASS bubble_cat_test (all 3D Bubble-Cat lifecycle, 3-poke, shake-pop, rebase & render checks passed!)\n");
    return 0;
}
