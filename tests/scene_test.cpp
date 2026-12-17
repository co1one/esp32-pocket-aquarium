#include "../src/scene.h"
#include "../src/touch_input.h"
#include "../src/progress_state.h"
#include "../src/daylight.h"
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
    record[0] = 2;
    assert(!restoreProgress(second, record));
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
int main(){testDaylight();testProgress();using namespace aquarium;testTouch();Scene s;std::vector<uint16_t> pixels(W*H);float x=s.fish[0].x;s.step(.1f);assert(s.fish[0].x>x);assert(!s.feed(-1,10));assert(!s.feed(NAN,10));for(int i=0;i<MAX_FOOD;i++)assert(s.feed(100,20));assert(!s.feed(100,20));float time=s.time;s.step(NAN);assert(s.time==time);for(int i=0;i<10000;i++)s.step(.1f);for(auto f:s.fish){assert(f.x>=18&&f.x<=302);assert(f.y>=35&&f.y<=195);assert(std::isfinite(f.x));}s.draw(pixels.data());assert(pixels[0]!=pixels.back());Scene eating;float hunger=eating.fish[0].hunger;assert(eating.feed(eating.fish[0].x,eating.fish[0].y));eating.step(.01f);assert(!eating.food[0].active);assert(eating.meals==1);assert(eating.fish[0].hunger<hunger);}
