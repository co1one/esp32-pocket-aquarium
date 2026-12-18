#pragma once
#include <stdint.h>

namespace aquarium {
constexpr int W = 320, H = 240, N = 8, MAX_FOOD = 12;
constexpr int SpeciesCount = 14, CaveCapacity = 2;
constexpr int GuidePageCount = SpeciesCount + 1;
constexpr int GrassPatchCount = 2;
constexpr int MealHeartCapacity = 20;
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
    uint8_t grassSlot = 0;
    float puff = 0, puffHold = 0;
    float reactionUntil = 0, scareUntil = 0;
};
struct Food {
    float x, y;
    bool active;
    int8_t owner = -1;
    float drift = 0, sink = 13, readyAt = 0;
    float settledAt = -1;
};

class Scene {
public:
    Fish fish[N];
    Food food[MAX_FOOD]{};
    float time = 0;
    uint32_t meals = 0;
    explicit Scene(uint32_t seed = 0x1d5a0be5);
    void step(float dt);
    void draw(uint16_t *pixels, bool includeHearts = true) const;
    void drawHearts(uint16_t *pixels) const;
    void setDaylight(float value);
    void setQuiet(bool enabled, bool immediate = false);
    bool isQuiet() const { return quiet; }
    uint8_t brightness() const;
    void setTilt(float x, float y);
    int grassAtTouch(int x, int y) const;
    bool caveAtTouch(int x, int y) const;
    bool beginCaveDrag(int touchX, int touchY);
    void dragCaveTo(int touchX, int touchY);
    void endCaveDrag();
    int waterPlantAtTouch(int x, int y) const;
    bool beginWaterPlantDrag(int plant, int touchX, int touchY);
    void dragWaterPlantTo(int touchX, int touchY);
    void endWaterPlantDrag();
    bool beginGrassDrag(int patch, int touchX, int touchY);
    void dragGrassTo(int touchX, int touchY);
    void endGrassDrag();
    void shake();
    bool feed(float x, float y);
    bool inflatePuffer(float x, float y);
    bool interactFish(float x, float y);
    unsigned scatterFood(float x, float y);

private:
    struct MealHeart { float x = 0, y = 0, age = 0; bool active = false; };
    MealHeart hearts[MealHeartCapacity]{};
    uint32_t heartSequence = 0;
    uint32_t randomState;
    uint32_t random();
    int grassX[GrassPatchCount] = {44, 203};
    float grassY[GrassPatchCount] = {184, 158};
    float grassFallVelocity[GrassPatchCount]{};
    bool grassSettling[GrassPatchCount]{};
    int draggedGrass = -1, grassDragOffset = 0;
    int grassDragOffsetY = 0;
    int caveX = 252, caveY = 189;
    int caveDragOffsetX = 0, caveDragOffsetY = 0;
    bool caveDragged = false, caveSettling = false;
    float caveFallVelocity = 0;
    float caveExitX = 215, caveExitY = 185;
    int waterPlantX[2] = {103, 293};
    float waterPlantY[2] = {210, 202};
    float waterPlantFallVelocity[2]{};
    bool waterPlantSettling[2]{};
    int draggedWaterPlant = -1, waterPlantDragOffsetX = 0;
    int waterPlantDragOffsetY = 0;
    bool addPellet(float x, float y, float drift, float sink);
    void splash(float x, float y);
    float tiltX = 0, tiltY = 0, disturbance = 0;
    float slosh = 0, sloshVelocity = 0;
    float rippleX = 0, rippleY = 0, rippleTime = 0;
    float rallyX = 0, rallyY = 0, rallyUntil = 0;
    float daylight = 1, daylightTarget = 1;
    bool quiet = false;
    float quietBlend = 0, ambientTime = 0;
};
}
