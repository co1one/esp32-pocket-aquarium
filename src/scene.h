#pragma once
#include <stdint.h>

namespace aquarium {
constexpr int W = 320, H = 240, N = 8, MAX_FOOD = 12;
constexpr int SpeciesCount = 9, CaveCapacity = 2;
enum class FishActivity : uint8_t {
    Swim, EnterCave, Hidden, LeaveCave,
    EnterGrass, HiddenGrass, PeekGrass, LeaveGrass,
};

struct Fish {
    float x, y, vx, phase, vy, hunger;
    uint8_t species;
    FishActivity activity = FishActivity::Swim;
    float nextRest = 0;
    float wakeTime = 0;
    bool hiding = false;
    float fedUntil = 0;
    int8_t grassPatch = -1;
};
struct Food { float x, y; bool active; int8_t owner = -1; float drift = 0, sink = 13, readyAt = 0; };

class Scene {
public:
    Fish fish[N];
    Food food[MAX_FOOD]{};
    float time = 0;
    uint32_t meals = 0;
    explicit Scene(uint32_t seed = 0x1d5a0be5);
    void step(float dt);
    void draw(uint16_t *pixels) const;
    void setDaylight(float value);
    void setQuiet(bool enabled, bool immediate = false);
    bool isQuiet() const { return quiet; }
    uint8_t brightness() const;
    void setTilt(float x, float y);
    void shake();
    bool feed(float x, float y);
    unsigned scatterFood(float x, float y);

private:
    struct MealHeart { float x = 0, y = 0, age = 0; bool active = false; };
    MealHeart hearts[N]{};
    uint32_t randomState;
    uint32_t random();
    bool addPellet(float x, float y, float drift, float sink);
    void splash(float x, float y);
    float tiltX = 0, tiltY = 0, disturbance = 0;
    float slosh = 0, sloshVelocity = 0;
    float rippleX = 0, rippleY = 0, rippleTime = 0;
    float daylight = 1, daylightTarget = 1;
    bool quiet = false;
    float quietBlend = 0, ambientTime = 0;
};
}
