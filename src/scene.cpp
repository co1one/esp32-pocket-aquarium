#include "scene.h"
#include "fish_guide.h"
#include "guide_text.h"
#include "fish_sprite_data.h"
#include "background_sprite_data.h"
#include <math.h>
#include <algorithm>
namespace aquarium {
static uint16_t rgb(int r,int g,int b){return ((r>>3)<<11)|((g>>2)<<5)|(b>>3);}
static float clampf(float v,float a,float b){return v<a?a:v>b?b:v;}
namespace {
constexpr float HeartLifetime = 2.0f;
constexpr float FoodLifetime = 12.0f;
constexpr float FoodBottomHold = 4.0f;
constexpr int CaveDefaultX = 252, CaveDefaultY = 189, CaveExitOffset = 37;
bool isPuffer(uint8_t id) { return id == 6 || id == 12 || id == 13; }
struct GrassPatch { int restY, exitDirection, nightSlots, root; };
struct WaterPlant { int rootY, stalks; };
// Fixed background weeds are separate from movable shelter clumps: their
// light stems sway with tilt/current, while the foreground clumps can be dragged.
constexpr WaterPlant WaterPlants[] = {{210, 3}, {202, 2}};
// A low foreground meadow on the left and a higher, recessed garden to the
// right create two distinct peek-out corners with opposing exit directions.
constexpr GrassPatch Grass[] = {{184, 1, 2, 216}, {158, -1, 2, 207}};
constexpr int MaxGrassSlots = 2;
constexpr int GrassCount = GrassPatchCount;

bool inCave(FishActivity activity) {
    return activity == FishActivity::EnterCave || activity == FishActivity::Hidden
        || activity == FishActivity::LeaveCave;
}

// Move at a fixed speed without overshooting a doorway or losing facing.
bool swimTo(Fish &fish, float x, float y, float speed, float dt) {
    const float dx = x - fish.x, dy = y - fish.y;
    const float distance = hypotf(dx, dy);
    if (distance <= speed * dt) {
        fish.x = x;
        fish.y = y;
        return true;
    }
    fish.vx = dx * speed / distance;
    fish.vy = dy * speed / distance;
    fish.x += fish.vx * dt;
    fish.y += fish.vy * dt;
    return false;
}

struct Species {
    uint16_t body, fins, accent;
    uint8_t width, height;
    float speed;
    int preferredDepth;
    float hesitation;
    float schooling;
    float startle;

};
// Puffer stays at index 6: its interaction and saved demo behavior use this ID.
const Species species[SpeciesCount] = {
    {rgb(255,164,88), rgb(243,111,92), rgb(255,226,160), 15,11, 1.0f, 109, 0.12f, 0.25f, 0.65f},
    {rgb(105,187,249), rgb(250,224,106), rgb(58,110,175), 16,10, 1.2f, 78, 0.00f, 0.70f, 0.50f},
    {rgb(190,140,231), rgb(104,103,194), rgb(242,174,215), 13, 8, .84f, 61, 0.35f, 0.00f, 0.65f},
    {rgb(247,133,94), rgb(200,91,75), rgb(255,246,214), 15,10, 1.0f, 122, 0.12f, 0.00f, 0.58f},
    {rgb(250,223,230), rgb(177,157,209), rgb(255,248,244), 12,10, .91f, 75, 0.45f, 0.20f, 0.82f},
    {rgb(112,209,180), rgb(248,148,183), rgb(255,208,132), 12, 8, 1.3f, 72, 0.00f, 0.80f, 0.65f},
    {rgb(250,217,135), rgb(196,145,89), rgb(141,107,83),  12,12, .72f, 151, 0.85f, 0.00f, 1.00f},
    {rgb(104,184,217), rgb(246,141,129), rgb(179,248,241), 14, 6, 1.25f, 103, 0.38f, 1.00f, 1.00f},
    {rgb(245,236,185), rgb(145,169,185), rgb(105,129,157), 12,14, .80f, 120, 0.45f, 0.30f, 0.73f},
    {rgb(115,214,182), rgb(70,170,158), rgb(250,125,119), 15,15, .76f, 119, 0.16f, 0.76f, 0.35f},
    {rgb(126,209,173), rgb(244,139,147), rgb(255,224,145), 11,17, .60f, 143, 0.34f, 0.08f, 0.92f},
    {rgb(235,139,112), rgb(249,212,166), rgb(58,70,96), 17,15, .70f, 116, 0.30f, 0.05f, 0.78f},
    {rgb(247,213,89), rgb(246,151,91), rgb(40,179,184), 15,13, .70f, 142, 0.78f, 0.00f, 1.00f},
    {rgb(239,136,143), rgb(72,186,169), rgb(255,238,206), 16,14, .66f, 134, 0.62f, 0.00f, 0.96f},
};
}

uint32_t Scene::random() {
    randomState ^= randomState << 13;
    randomState ^= randomState >> 17;
    randomState ^= randomState << 5;
    return randomState;
}

Scene::Scene(uint32_t seed) : randomState(seed ? seed : 0x1d5a0be5) {
    uint8_t pool[SpeciesCount];
    for (int i = 0; i < SpeciesCount; ++i) pool[i] = i;
    for (int i = SpeciesCount - 1; i > 0; --i) std::swap(pool[i], pool[random() % (i + 1)]);
    int puffersInTank = 0;
    for (int i = 0; i < N; ++i) puffersInTank += isPuffer(pool[i]);
    // Always show two different puffer varieties, while the remaining fish
    // stay randomized across the larger species catalogue.
    for (int i = N; i < SpeciesCount && puffersInTank < 2; ++i) {
        if (!isPuffer(pool[i])) continue;
        int replace = N - 1;
        while (replace >= 0 && isPuffer(pool[replace])) --replace;
        if (replace >= 0) { std::swap(pool[replace], pool[i]); ++puffersInTank; }
    }
    for (int i = 0; i < N; ++i) {
        fish[i] = {float(35 + i * 35), float(65 + (i % 3) * 43),
                   float(i % 2 ? -12 - i : 12 + i), float(i * 1.8), 0, .35f, pool[i]};
        fish[i].nextRest = 10 + i * 5 + random() % 7;
    }
}
static bool inside(float x, float y) {
    return isfinite(x) && isfinite(y) && x >= 0 && x < W && y >= 0 && y < H;
}

bool Scene::addPellet(float x, float y, float drift, float sink) {
    for (auto &pellet : food) {
        if (pellet.active) continue;
        // Match the fishes' reachable water volume; never put food under the sand.
        const float depth = clampf(y, 24, 175);
        pellet = {clampf(x, 18, 302), depth, true, -1, drift, sink, time};
        return true;
    }
    return false;
}

void Scene::splash(float x, float y) {
    rippleX = x;
    rippleY = y;
    rippleTime = .45f;
    int wakeRank = 0;
    for (auto &f : fish) {
        if (f.activity == FishActivity::HiddenGrass) {
            f.wakeTime = std::min(f.wakeTime, time + .45f + wakeRank++ * .3f);
        } else if (f.activity == FishActivity::Hidden) {
            const float wake = time + .45f + wakeRank++ * .65f + (f.hiding ? 1.1f : 0.0f);
            f.wakeTime = std::min(f.wakeTime, wake);
        } else if (f.activity == FishActivity::EnterCave && !f.hiding) {
            if (f.x > caveX - 30 && fabsf(f.y - caveY) < 14) {
                f.activity = FishActivity::LeaveCave;
            } else {
                f.activity = FishActivity::Swim;
                f.nextRest = time + 12 + random() % 12;
            }
        }
    }
}

bool Scene::feed(float x, float y) {
    if (!inside(x, y) || !addPellet(x, y, 0, 13)) return false;
    splash(x, y);
    return true;
}

bool Scene::inflatePuffer(float x, float y) {
    if (!inside(x, y)) return false;
    int selected = -1;
    float closest = 1.0f;
    for (int i = 0; i < N; ++i) {
        const auto &f = fish[i];
        if (!isPuffer(f.species) || f.activity == FishActivity::Hidden ||
            f.activity == FishActivity::HiddenGrass || f.activity == FishActivity::PeekGrass) continue;
        const bool atCave = inCave(f.activity) && f.x > caveX - 30 && fabsf(f.y - caveY) < 14;
        const float visualScale = atCave ? clampf((caveX - f.x) / 25, .24f, 1) : 1;
        const float dx = (x - f.x) / (19.0f * visualScale);
        const float dy = (y - f.y) / (17.0f * visualScale);
        const float distance = dx * dx + dy * dy;
        if (distance <= closest) { selected = i; closest = distance; }
    }
    if (selected < 0) return false;

    auto &puffer = fish[selected];
    puffer.puff = std::max(puffer.puff, .08f);
    puffer.puffHold = 1.45f;
    puffer.fedUntil = std::max(puffer.fedUntil, time + 2.8f);
    puffer.reactionUntil = time + 1.6f;
    rippleX = puffer.x;
    rippleY = puffer.y;
    rippleTime = .45f;
    return true;
}

bool Scene::interactFish(float x, float y) {
    if (!inside(x, y)) return false;
    int selected = -1;
    float closest = 1.25f;
    for (int i = 0; i < N; ++i) {
        const auto &f = fish[i];
        if (f.activity == FishActivity::Hidden || f.activity == FishActivity::HiddenGrass ||
            f.activity == FishActivity::PeekGrass) continue;
        const auto &sprite = fish_sprites::sprites[f.species];
        const bool atCave = inCave(f.activity) && f.x > caveX - 30 && fabsf(f.y - caveY) < 14;
        const float scale = atCave ? clampf((caveX - f.x) / 25, .24f, 1) : 1;
        const float height = sprite.displayHeight * scale;
        const float width = sprite.width * height / sprite.height;
        const float dx = (x - f.x) / std::max(8.0f, width * .58f);
        const float dy = (y - f.y) / std::max(8.0f, height * .58f);
        const float distance = dx * dx + dy * dy;
        if (distance < closest) { selected = i; closest = distance; }
    }
    if (selected < 0) return false;
    auto &f = fish[selected];
    if (isPuffer(f.species)) return inflatePuffer(x, y);
    f.reactionUntil = time + 2.6f;
    rippleX = f.x;
    rippleY = f.y;
    rippleTime = .48f;
    if (species[f.species].schooling >= .45f) {
        rallyX = f.x;
        rallyY = f.y;
        rallyUntil = time + 2.6f;
    }
    return true;
}

unsigned Scene::scatterFood(float x, float y) {
    if (!inside(x, y)) return 0;
    const float center = clampf(x, 70, W - 70);
    const float depth = clampf(y, 31, 152);
    constexpr float offset[] = {0, -23, 23, -44, 44};
    constexpr float stagger[] = {0, -8, 10, 20, -5};
    unsigned count = 0;
    for (unsigned i = 0; i < 5; ++i) {
        if (!addPellet(center + offset[i], depth + stagger[i], offset[i] * .36f, 9 + i * 1.3f)) break;
        ++count;
    }
    if (count) splash(x, y);
    return count;
}
void Scene::setDaylight(float value) {
    if (isfinite(value)) daylightTarget = clampf(value, 0, 1);
}
void Scene::setQuiet(bool enabled, bool immediate) {
    if (quiet != enabled && enabled) {
        for (int i = 0; i < N; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim) continue;
            f.nextRest = std::min(f.nextRest, time + .8f + i * .65f);
        }
    }
    if (quiet && !enabled) {
        unsigned wakeRank = 0;
        for (auto &f : fish) {
            const bool asleep = f.activity == FishActivity::Hidden
                             || f.activity == FishActivity::HiddenGrass;
            if (asleep && !f.hiding) {
                f.wakeTime = std::min(f.wakeTime, time + .4f + wakeRank++ * .65f);
            }
        }
    }
    quiet = enabled;
    if (immediate) {
        quietBlend = quiet ? 1.0f : 0.0f;
        daylight = daylightTarget * (1 - .82f * quietBlend);
    }
}

uint8_t Scene::brightness() const {
    return static_cast<uint8_t>(50 - 32 * quietBlend + .5f);
}

void Scene::setTilt(float x, float y) {
    if (!isfinite(x) || !isfinite(y)) return;
    tiltX = clampf(x, -0.6f, 0.6f);
    tiltY = clampf(y, -0.6f, 0.6f);
}

int Scene::grassAtTouch(int x, int y) const {
    int selected = -1;
    int foregroundRoot = -1;
    for (int patch = 0; patch < GrassCount; ++patch) {
        const int root = Grass[patch].root + int(grassY[patch] - Grass[patch].restY);
        const bool withinCanopy = x >= grassX[patch] - 34 && x <= grassX[patch] + 34
                               && y >= root - 72 && y <= root + 8;
        if (withinCanopy && root > foregroundRoot) {
            selected = patch;
            foregroundRoot = root;
        }
    }
    return selected;
}

bool Scene::caveAtTouch(int x, int y) const {
    return x >= caveX - 42 && x <= caveX + 42
        && y >= caveY - 27 && y <= caveY + 25;
}

int Scene::waterPlantAtTouch(int x, int y) const {
    int selected = -1;
    for (int plant = 0; plant < 2; ++plant) {
        const int rootX = waterPlantX[plant], rootY = int(waterPlantY[plant]);
        const int reach = plant ? 92 : 88;
        if (x >= rootX - 25 && x <= rootX + 25 && y >= rootY - reach && y <= rootY + 7)
            selected = plant;
    }
    return selected;
}

bool Scene::beginWaterPlantDrag(int plant, int touchX, int touchY) {
    if (plant < 0 || plant >= 2 || draggedWaterPlant >= 0 || waterPlantSettling[plant] ||
        draggedGrass >= 0 || caveDragged) return false;
    draggedWaterPlant = plant;
    waterPlantDragOffsetX = waterPlantX[plant] - touchX;
    waterPlantDragOffsetY = int(waterPlantY[plant] + .5f) - touchY;
    return true;
}

void Scene::dragWaterPlantTo(int touchX, int touchY) {
    if (draggedWaterPlant < 0) return;
    waterPlantX[draggedWaterPlant] = std::max(24, std::min(W - 24, touchX + waterPlantDragOffsetX));
    waterPlantY[draggedWaterPlant] = std::max(72.0f, std::min(float(H - 22),
        float(touchY + waterPlantDragOffsetY)));
}

void Scene::endWaterPlantDrag() {
    const int released = draggedWaterPlant;
    draggedWaterPlant = -1;
    waterPlantDragOffsetX = waterPlantDragOffsetY = 0;
    if (released >= 0 && fabsf(waterPlantY[released] - WaterPlants[released].rootY) > 0.5f) {
        waterPlantSettling[released] = true;
        waterPlantFallVelocity[released] = 0;
    }
}

bool Scene::beginCaveDrag(int touchX, int touchY) {
    if (caveDragged || caveSettling || draggedGrass >= 0 || draggedWaterPlant >= 0 ||
        !caveAtTouch(touchX, touchY)) return false;
    caveDragged = true;
    caveDragOffsetX = caveX - touchX;
    caveDragOffsetY = caveY - touchY;
    // Evacuate every cave resident from the old entrance before it moves.
    // Keep the exit point fixed in world space so fish don't chase a moving den.
    caveExitX = caveX - CaveExitOffset;
    caveExitY = caveY - 4;
    int stagger = 0;
    for (auto &f : fish) {
        if (!inCave(f.activity)) continue;
        f.activity = FishActivity::LeaveCave;
        f.hiding = false;
        f.x = caveX - 8 - (stagger % 2) * 3;
        f.y = caveY - 7 + (stagger / 2) * 7;
        f.vx = -18;
        f.nextRest = time + 12 + stagger++ * 3;
    }
    return true;
}

void Scene::dragCaveTo(int touchX, int touchY) {
    if (!caveDragged) return;
    caveX = std::max(48, std::min(W - 48, touchX + caveDragOffsetX));
    caveY = std::max(95, std::min(H - 30, touchY + caveDragOffsetY));
}

void Scene::endCaveDrag() {
    if (!caveDragged) return;
    caveDragged = false;
    caveDragOffsetX = caveDragOffsetY = 0;
    if (caveY != CaveDefaultY) {
        caveSettling = true;
        caveFallVelocity = 0;
    }
}

bool Scene::beginGrassDrag(int patch, int touchX, int touchY) {
    if (patch < 0 || patch >= GrassCount || draggedGrass >= 0 || grassSettling[patch] ||
        caveDragged || draggedWaterPlant >= 0) return false;
    for (auto &resident : fish) {
        if (resident.grassPatch != patch) continue;
        // Let the residents leave from the old position instead of locking
        // the clump or dragging hidden fish through the water.
        resident.activity = FishActivity::Swim;
        resident.grassPatch = -1;
        resident.hiding = false;
        resident.x = grassX[patch] + Grass[patch].exitDirection * 10;
        resident.y = grassY[patch] - 18;
        resident.vx = Grass[patch].exitDirection * 18;
        resident.nextRest = time + 12 + random() % 6;
    }
    draggedGrass = patch;
    grassDragOffset = grassX[patch] - touchX;
    grassDragOffsetY = int(grassY[patch] + .5f) - touchY;
    return true;
}

void Scene::dragGrassTo(int touchX, int touchY) {
    if (draggedGrass < 0) return;
    grassX[draggedGrass] = std::max(30, std::min(W - 30, touchX + grassDragOffset));
    const float minY = std::max(58, Grass[draggedGrass].restY - 92);
    const float maxY = std::min(float(H - 24), float(Grass[draggedGrass].restY + 16));
    grassY[draggedGrass] = std::max(minY, std::min(maxY, float(touchY + grassDragOffsetY)));
}

void Scene::endGrassDrag() {
    const int releasedGrass = draggedGrass;
    draggedGrass = -1;
    grassDragOffset = 0;
    grassDragOffsetY = 0;
    if (releasedGrass >= 0 && fabsf(grassY[releasedGrass] - Grass[releasedGrass].restY) > .5f) {
        grassSettling[releasedGrass] = true;
        grassFallVelocity[releasedGrass] = 0;
    }
}

void Scene::shake() {
    // A shake must remain visible in quiet/night mode as well as daytime.
    disturbance = 1.0f;
    const float impulse = 105;
    sloshVelocity = sloshVelocity > 0 ? -impulse : impulse;
    bool occupied[GrassCount]{};
    for (auto &f : fish) {
        if (f.activity == FishActivity::Swim) f.scareUntil = time + 1.7f;
        if (f.grassPatch < 0) continue;
        occupied[f.grassPatch] = true;
        if (!f.hiding) continue;
        if (f.activity == FishActivity::PeekGrass || f.activity == FishActivity::LeaveGrass) {
            f.activity = FishActivity::EnterGrass;
        } else if (f.activity == FishActivity::HiddenGrass) {
            f.wakeTime = time + 1.5f;
        }
    }
    for (int patch = 0; patch < GrassCount; ++patch) {
        if (occupied[patch] || draggedGrass == patch || grassSettling[patch]) continue;
        Fish *timid = nullptr;
        float best = 118;
        for (auto &f : fish) {
            if (f.activity != FishActivity::Swim || species[f.species].startle < .8f) continue;
            const float distance = hypotf(f.x - grassX[patch], f.y - grassY[patch]);
            // Fish settle into cover closer to their preferred water depth.
            const float comfort = fabsf(species[f.species].preferredDepth - grassY[patch]) * .30f;
            const float score = distance + comfort;
            if (score < best) { timid = &f; best = score; }
        }
        if (timid) {
            timid->activity = FishActivity::EnterGrass;
            timid->grassPatch = patch;
            timid->grassSlot = 0;
            timid->hiding = true;
        }
    }

    if (caveDragged || caveSettling) return;
    int reserved = 0;
    for (const auto &f : fish) reserved += inCave(f.activity);
    if (reserved >= CaveCapacity) return;

    // One fish close to the shelter takes cover; the rest remain visible and scatter.
    Fish *nearest = nullptr;
    float best = 115 * 115;
    for (auto &f : fish) {
        if (f.activity != FishActivity::Swim) continue;
        const float dx = f.x - caveX, dy = f.y - caveY;
        const float distance = dx * dx + dy * dy;
        if (distance < best) { nearest = &f; best = distance; }
    }
    if (nearest) {
        nearest->activity = FishActivity::EnterCave;
        nearest->hiding = true;
    }
}

void Scene::step(float dt) {
    if (!isfinite(dt) || dt <= 0) return;
    dt = clampf(dt, 0, .1f);
    time += dt;
    bool evacuatingCave = false;
    for (const auto &f : fish) evacuatingCave |= f.activity == FishActivity::LeaveCave;
    if (!caveDragged && !evacuatingCave) {
        caveExitX = caveX - CaveExitOffset;
        caveExitY = caveY - 4;
    }
    if (caveSettling) {
        const float targetY = CaveDefaultY;
        const float acceleration = caveY < targetY ? 180.0f : -120.0f;
        caveFallVelocity += (acceleration - caveFallVelocity * 3.0f) * dt;
        caveY += int(caveFallVelocity * dt);
        const bool crossed = (caveY <= targetY && caveFallVelocity < 0)
                          || (caveY >= targetY && caveFallVelocity > 0);
        if (crossed || fabsf(caveY - targetY) < .5f) {
            caveY = CaveDefaultY;
            caveFallVelocity = 0;
            caveSettling = false;
        }
    }
    for (int plant = 0; plant < 2; ++plant) {
        if (!waterPlantSettling[plant]) continue;
        const float targetY = WaterPlants[plant].rootY;
        const float acceleration = waterPlantY[plant] < targetY ? 150.0f : -105.0f;
        waterPlantFallVelocity[plant] += (acceleration - waterPlantFallVelocity[plant] * 2.7f) * dt;
        waterPlantY[plant] += waterPlantFallVelocity[plant] * dt;
        const bool crossed = (waterPlantY[plant] <= targetY && waterPlantFallVelocity[plant] < 0)
                          || (waterPlantY[plant] >= targetY && waterPlantFallVelocity[plant] > 0);
        if (crossed || fabsf(waterPlantY[plant] - targetY) < .5f) {
            waterPlantY[plant] = targetY;
            waterPlantFallVelocity[plant] = 0;
            waterPlantSettling[plant] = false;
        }
    }
    for (int patch = 0; patch < GrassCount; ++patch) {
        if (!grassSettling[patch]) continue;
        // Water resistance slows the return, so lifted grass visibly sinks
        // instead of snapping straight back to its rooted rest position.
        const float targetY = Grass[patch].restY;
        const float acceleration = grassY[patch] < targetY ? 180.0f : -120.0f;
        grassFallVelocity[patch] += (acceleration - grassFallVelocity[patch] * 3.0f) * dt;
        grassY[patch] += grassFallVelocity[patch] * dt;
        const bool crossedRest = (grassY[patch] <= targetY && grassFallVelocity[patch] < 0)
                              || (grassY[patch] >= targetY && grassFallVelocity[patch] > 0);
        if (crossedRest) {
            grassY[patch] = targetY;
            grassFallVelocity[patch] = 0;
            grassSettling[patch] = false;
        }
    }
    const float quietTarget = quiet ? 1.0f : 0.0f;
    quietBlend += (quietTarget - quietBlend) * std::min(1.0f, dt * 2.6f);
    if (fabsf(quietTarget - quietBlend) < .002f) quietBlend = quietTarget;
    ambientTime += dt * (1 - .62f * quietBlend);
    const float light = daylightTarget * (1 - .82f * quietBlend);
    daylight += (light - daylight) * dt * 1.6f;
    disturbance = std::max(0.0f, disturbance - dt * .88f);
    // A damped swing around the tilt-driven equilibrium; no camera motion.
    const float targetSlosh = 22 * tiltX;
    sloshVelocity += (44 * (targetSlosh - slosh) - 6 * sloshVelocity) * dt;
    slosh += sloshVelocity * dt;
    rippleTime = std::max(0.0f, rippleTime - dt);
    for (auto &heart : hearts) {
        if (!heart.active) continue;
        heart.age += dt;
        if (heart.age >= HeartLifetime) heart.active = false;
    }
    for (auto &pellet : food) {
        if (!pellet.active) continue;
        if (time - pellet.readyAt >= FoodLifetime ||
            (pellet.settledAt >= 0 && time - pellet.settledAt >= FoodBottomHold)) {
            pellet.active = false;
            continue;
        }
        if (pellet.settledAt >= 0) continue;
        pellet.x = clampf(pellet.x + (tiltX * 44 + sloshVelocity * .10f + pellet.drift) * dt, 18, 302);
        pellet.drift *= 1 - dt * .9f;
        const float nextY = pellet.y + dt * (pellet.sink + tiltY * 15);
        // Don't let food pass through the fishes' reachable depth band.
        // It settles just above the sand and remains available for a while.
        if (nextY >= 203) {
            pellet.y = 203;
            pellet.settledAt = time;
            pellet.drift = 0;
        } else {
            pellet.y = nextY;
        }
    }
    // Each pellet invites one fish. Keep its assignment until eaten or the
    // owner leaves, so nearby fish don't all target the very same pixel.
    Food *targets[N]{};
    bool foodAvailable = false;
    for (auto &pellet : food) {
        if (!pellet.active) continue;
        foodAvailable = true;
        if (pellet.owner >= 0 && fish[pellet.owner].activity == FishActivity::Swim &&
            time >= fish[pellet.owner].fedUntil && !targets[pellet.owner]) {
            targets[pellet.owner] = &pellet;
        } else {
            pellet.owner = -1;
        }
    }
    for (auto &pellet : food) {
        if (!pellet.active || pellet.owner >= 0) continue;
        float best = 90000;
        for (int i = 0; i < N; ++i) {
            const auto &f = fish[i];
            if (targets[i] || f.activity != FishActivity::Swim || time < f.fedUntil) continue;
            const float dx = pellet.x - f.x, dy = pellet.y - f.y;
            const auto &profile = species[f.species];
            if (dx * dx + dy * dy > 30 * 30 &&
                time - pellet.readyAt < profile.hesitation * (1 - .65f * f.hunger)) continue;
            const float distance = dx * dx + dy * dy - f.hunger * 2200;
            if (distance < best) { best = distance; pellet.owner = i; }
        }
        if (pellet.owner >= 0) targets[pellet.owner] = &pellet;
    }

    float avoidX[N]{}, avoidY[N]{};
    for (int i = 0; i < N; ++i) {
        if (fish[i].activity != FishActivity::Swim) continue;
        for (int j = i + 1; j < N; ++j) {
            if (fish[j].activity != FishActivity::Swim) continue;
            const float dx = fish[i].x - fish[j].x;
            const float dy = fish[i].y - fish[j].y;
            if (fabsf(dx) >= 39 || fabsf(dy) >= 25) continue;
            const float distance = dx * dx / (39 * 39) + dy * dy / (25 * 25);
            if (distance >= 1) continue;
            const float push = (1 - distance) * 28;
            // The closer two swimmers are, the more they yield vertically.
            const float side = dy == 0 ? (dx < 0 ? -1 : 1) : copysignf(1, dy);
            avoidY[i] += side * push;
            avoidY[j] -= side * push;
            avoidX[i] += dx * push / 39;
            avoidX[j] -= dx * push / 39;
        }
    }

    // Reserve individual spots as the fish start swimming toward cover.
    // At night the two cave spots plus three grass spots leave three fish out.
    bool grassOccupied[GrassCount][MaxGrassSlots]{};
    for (const auto &f : fish) {
        if (f.grassPatch >= 0) grassOccupied[f.grassPatch][f.grassSlot] = true;
    }
    int reserved = 0;
    for (const auto &f : fish) reserved += inCave(f.activity);
    for (int i = 0; i < N; ++i) {
        auto &f = fish[i];
        if (f.puffHold > 0) {
            f.puffHold = std::max(0.0f, f.puffHold - dt);
            f.puff += (1.0f - f.puff) * std::min(1.0f, dt * 8.0f);
        } else if (f.puff > 0) {
            f.puff = std::max(0.0f, f.puff - dt * .72f);
        }
        if (quiet && f.activity == FishActivity::Swim &&
            time >= f.nextRest && !foodAvailable) {
            int bestPatch = -1, bestSlot = 0;
            const float caveDistance = hypotf(f.x - caveX, f.y - caveY);
            float closest = !caveDragged && !caveSettling && reserved < CaveCapacity
                          ? caveDistance : 1000;
            for (int patch = 0; patch < GrassCount; ++patch) {
                if (draggedGrass == patch || grassSettling[patch]) continue;
                const float distance = hypotf(f.x - grassX[patch], f.y - grassY[patch])
                    + fabsf(species[f.species].preferredDepth - grassY[patch]) * .30f;
                for (int slot = 0; slot < Grass[patch].nightSlots; ++slot) {
                    if (grassOccupied[patch][slot] || distance >= closest) continue;
                    closest = distance;
                    bestPatch = patch;
                    bestSlot = slot;
                }
            }
            if (bestPatch >= 0) {
                f.activity = FishActivity::EnterGrass;
                f.grassPatch = bestPatch;
                f.grassSlot = bestSlot;
                f.hiding = false;
                grassOccupied[bestPatch][bestSlot] = true;
            }
        }
        if (f.grassPatch >= 0) {
            const auto &patch = Grass[f.grassPatch];
            const int patchX = grassX[f.grassPatch];
            const float patchY = grassY[f.grassPatch];
            const float exitX = patchX + patch.exitDirection * 40;
            switch (f.activity) {
                case FishActivity::EnterGrass: {
                    f.phase += 9 * dt;
                    const int bedX = patchX - f.grassSlot * 10;
                    const int bedY = int(patchY + f.grassSlot * 7);
                    if (swimTo(f, bedX, bedY, f.hiding ? 83 : 38, dt)) {
                        f.activity = FishActivity::HiddenGrass;
                        // Startled fish stay tucked away long enough to feel
                        // hidden, then cautiously peek instead of popping out.
                        f.wakeTime = f.hiding ? time + 4.0f + (random() % 36) * .10f
                                             : time + (quiet ? 58 : 4) + random() % 23;
                    }
                    break;
                }
                case FishActivity::HiddenGrass:
                    if (time >= f.wakeTime && disturbance < .08f) {
                        f.activity = FishActivity::PeekGrass;
                        // Let the fish linger at the edge and watch for a
                        // while before deciding the water is safe.
                        f.wakeTime = time + 2.5f + (random() % 16) * .15f;
                    }
                    break;
                case FishActivity::PeekGrass:
                    if (swimTo(f, patchX + patch.exitDirection * 14, patchY, 42, dt) &&
                        time >= f.wakeTime) {
                        f.activity = FishActivity::LeaveGrass;
                    }
                    break;
                case FishActivity::LeaveGrass:
                    f.phase += 4 * dt;
                    if (swimTo(f, exitX, patchY - 9, 35, dt)) {
                        f.activity = FishActivity::Swim;
                        f.grassPatch = -1;
                        f.nextRest = std::max(f.nextRest, time + (quiet ? 6u + random() % 7 : 6u));
                    }
                    break;
                default: break;
            }
            continue;
        }
        if (f.activity == FishActivity::Swim && !caveDragged && !caveSettling &&
            reserved < CaveCapacity && time >= f.nextRest && !foodAvailable) {
            f.activity = FishActivity::EnterCave;
            f.hiding = false;
            ++reserved;
        }
        if (f.activity == FishActivity::Hidden && time >= f.wakeTime) {
            f.activity = FishActivity::LeaveCave;
        }
        if (f.activity != FishActivity::Swim) {
            if (f.activity != FishActivity::Hidden) {
                const bool entering = f.activity == FishActivity::EnterCave;
                const float dx = (entering ? caveX : caveExitX) - f.x;
                const float dy = (entering ? caveY : caveExitY - (i % 3) * 7) - f.y;
                const float length = hypotf(dx, dy);
                const float distance = (f.hiding ? 67 : 42) * dt;
                f.phase += 6 * dt;
                if (length <= distance) {
                    f.x += dx;
                    f.y += dy;
                    if (entering) {
                        f.activity = FishActivity::Hidden;
                        f.wakeTime = time + (f.hiding ? 3 : quiet ? 53 : 10) + random() % (quiet && !f.hiding ? 23 : 5);
                    } else {
                        f.activity = FishActivity::Swim;
                        f.nextRest = time + (quiet ? 12 + random() % 12 : 24 + random() % 24);
                        --reserved;
                    }
                } else {
                    f.vx = dx * distance / (length * dt);
                    f.vy = dy * distance / (length * dt);
                    f.x += f.vx * dt;
                    f.y += f.vy * dt;
                }
            }
            continue;
        }
        f.phase += dt * ((2.6f + i * .13f) * (1 - .35f * quietBlend) + disturbance * 8);
        f.hunger = clampf(f.hunger + dt * .0007f, 0, 1);
        const auto &profile = species[f.species];
        float targetY = profile.preferredDepth + 13 * sinf(time * .16f + i) + tiltY * 42;
        Food *target = targets[i];
        const float cruise = (14 + i) * profile.speed * (1 - .36f * quietBlend)
                           * (1 - .38f * f.puff);
        float desired = f.vx > 0 ? cruise : -cruise;
        if (disturbance > .05f) {
            desired += (f.x < W / 2 ? -1 : 1) * disturbance * (47 + 70 * profile.startle);
            targetY += (i % 2 ? -1 : 1) * disturbance * 60;
        } else if (time < rallyUntil && profile.schooling >= .45f) {
            desired = clampf((rallyX - f.x) * 1.1f, -35, 35);
            targetY = rallyY;
        } else if (target) {
            const float dx = target->x - f.x, dy = target->y - f.y;
            desired = clampf(dx * 3, -40, 40);
            targetY = target->y;
            // Match the visible body + pellet footprint instead of requiring
            // near-perfect center-to-center overlap.
            if (dx * dx + dy * dy < 196) {
                target->active = false;
                f.fedUntil = time + .75f;
                ++meals;
                MealHeart *heart = nullptr;
                for (auto &candidate : hearts) {
                    if (!candidate.active) { heart = &candidate; break; }
                }
                if (!heart) {
                    heart = &hearts[0];
                    for (auto &candidate : hearts) {
                        if (candidate.age > heart->age) heart = &candidate;
                    }
                }
                const int offset = int(heartSequence % 5) - 2;
                *heart = {clampf(f.x + offset * 3.0f, 12, W - 13),
                          f.y - 14 - int(heartSequence % 2) * 3, 0, true};
                ++heartSequence;
                f.hunger = clampf(f.hunger - .18f, 0, 1);
            }
        } else if (profile.schooling > 0) {
            float groupX = 0, groupY = 0, groupV = 0;
            unsigned peers = 0;
            for (const auto &other : fish) {
                if (&other == &f || other.activity != FishActivity::Swim ||
                    species[other.species].schooling < .45f ||
                    fabsf(other.x - f.x) > 115 || fabsf(other.y - f.y) > 80) continue;
                groupX += other.x;
                groupY += other.y;
                groupV += other.vx;
                ++peers;
            }
            if (peers) {
                desired += profile.schooling * (clampf((groupX / peers - f.x) * .13f, -13, 13)
                    + clampf((groupV / peers - desired) * .35f, -9, 9));
                targetY += profile.schooling * clampf((groupY / peers - targetY) * .6f, -24, 24);
            }
        } else if (f.species == 2 || f.species == 3 || isPuffer(f.species) ||
                   f.species == 10 || f.species == 11) {
            // Solitary species keep a recognizable home: betta near the
            // surface, clownfish by the cave, puffer low, seahorse by grass,
            // and lionfish near the left reef.
            float home = f.species == 2 ? 85 : f.species == 3 ? 228
                       : isPuffer(f.species) ? 215 : 58;
            if (f.species == 10) {
                const int patch = fabsf(f.x - grassX[0]) < fabsf(f.x - grassX[1]) ? 0 : 1;
                home = grassX[patch];
                targetY = grassY[patch] - 20;
            }
            if (f.x < home - 48) desired = cruise;
            if (f.x > home + 48) desired = -cruise;
        }
        if (f.puffHold > 0) {
            desired = f.vx * .14f;
            targetY = f.y;
        }
        const float yield = target ? .36f : 1.0f;
        desired += tiltX * (target ? 22 : 54) + sloshVelocity * .14f
                 + clampf(avoidX[i], -21, 21) * yield;
        if (f.x < 33 && desired < 0) desired = 16 + i;
        if (f.x > 287 && desired > 0) desired = -16 - i;
        f.vx += (desired - f.vx) * clampf(dt * (1.5f + disturbance * 4), 0, 1);
        f.vy += (clampf((targetY - f.y) * .8f + clampf(avoidY[i], -28, 28) * yield, -36, 36) - f.vy) * clampf(dt * 2, 0, 1);
        f.x = clampf(f.x + f.vx * dt, 18, 302);
        f.y = clampf(f.y + f.vy * dt, 35, 195);
    }
}
static void span(uint16_t *pixels, int y, int left, int right, uint16_t color) {
    if (y < 0 || y >= H) return;
    left = std::max(0, left);
    right = std::min(W, right);
    if (left < right) std::fill(pixels + y * W + left, pixels + y * W + right, color);
}

static void rect(uint16_t *pixels, int x, int y, int width, int height, uint16_t color) {
    for (int row = y; row < y + height; ++row) span(pixels, row, x, x + width, color);
}

static void line(uint16_t *pixels, int x, int y, int endX, int endY, uint16_t color) {
    const int dx = std::abs(endX - x), dy = -std::abs(endY - y);
    const int stepX = x < endX ? 1 : -1, stepY = y < endY ? 1 : -1;
    int error = dx + dy;
    for (;;) {
        rect(pixels, x, y, 2, 2, color);
        if (x == endX && y == endY) break;
        const int doubled = 2 * error;
        if (doubled >= dy) { error += dy; x += stepX; }
        if (doubled <= dx) { error += dx; y += stepY; }
    }
}

static void ellipse(uint16_t *pixels, int cx, int cy, int rx, int ry, uint16_t color) {
    const int radiusX2 = rx * rx;
    const int radiusY2 = ry * ry;
    int halfWidth = rx;
    for (int y = 0; y <= ry; ++y) {
        const int limit = radiusX2 * (radiusY2 - y * y);
        while (halfWidth * halfWidth * radiusY2 > limit) --halfWidth;
        span(pixels, cy + y, cx - halfWidth, cx + halfWidth + 1, color);
        if (y) span(pixels, cy - y, cx - halfWidth, cx + halfWidth + 1, color);
    }
}


struct PixelPoint { int x, y; };

static void triangle(uint16_t *p, PixelPoint a, PixelPoint b, PixelPoint c, uint16_t color) {
    if (a.y > b.y) std::swap(a, b);
    if (b.y > c.y) std::swap(b, c);
    if (a.y > b.y) std::swap(a, b);
    const auto xAt = [](PixelPoint from, PixelPoint to, int y) {
        return from.y == to.y ? from.x : from.x + (to.x - from.x) * (y - from.y) / (to.y - from.y);
    };
    for (int y = std::max(0, a.y); y <= std::min(H - 1, c.y); ++y) {
        const int left = xAt(a, c, y);
        const int right = y < b.y ? xAt(a, b, y) : xAt(b, c, y);
        span(p, y, std::min(left, right), std::max(left, right) + 1, color);
    }
}

static void drawFish(uint16_t *p, unsigned id, int x, int y, int direction,
                     float size, float phase, bool blink, float puff = 0,
                     float reaction = 0, float scared = 0) {
    if (!p || id >= SpeciesCount) return;
    const auto &sprite = fish_sprites::sprites[id];
    const float growth = (isPuffer(id) ? 1.0f + .55f * clampf(puff, 0, 1) : 1.0f) *
                         (id == 11 && reaction > 0 ? 1.12f : 1.0f);
    const int height = std::max(1, int(sprite.displayHeight * size * growth + .5f));
    const int width = std::max(1, int(sprite.width * height / sprite.height + .5f));
    const int left = x - width / 2, top = y - height / 2;
    const uint16_t ink = rgb(39, 47, 78);

    for (int dy = 0; dy < height; ++dy) {
        const int screenY = top + dy;
        if (screenY < 0 || screenY >= H) continue;
        const float v = (dy + .5f) / height;
        for (int dx = 0; dx < width; ++dx) {
            const int screenX = left + dx;
            if (screenX < 0 || screenX >= W) continue;
            const float u = (dx + .5f) / width;
            const float tail = direction >= 0 ? 1.0f - u : u;
            const float wave = tail > .42f
                ? sinf(phase + (tail - .42f) * 8.0f) * ((tail - .42f) / .58f) * 1.2f
                : 0.0f;
            const int sourceX = std::min(int(u * sprite.width), int(sprite.width) - 1);
            const int sourceY = int((v - wave / height) * sprite.height);
            if (sourceY < 0 || sourceY >= sprite.height) continue;
            const int mirroredX = direction >= 0 ? sourceX : int(sprite.width) - 1 - sourceX;
            const uint32_t packed = sprite.pixels[sourceY * sprite.width + mirroredX];
            const unsigned alpha = (packed >> 16) & 15;
            if (!alpha) continue;
            const uint16_t source = packed & 0xffff;
            auto &destination = p[screenY * W + screenX];
            if (alpha == 15) { destination = source; continue; }
            const unsigned inverse = 15 - alpha;
            const unsigned red = (((source >> 11) * alpha) + ((destination >> 11) * inverse) + 7) / 15;
            const unsigned green = ((((source >> 5) & 63) * alpha) + (((destination >> 5) & 63) * inverse) + 7) / 15;
            const unsigned blue = (((source & 31) * alpha) + ((destination & 31) * inverse) + 7) / 15;
            destination = uint16_t((red << 11) | (green << 5) | blue);
        }
    }

    // The source sprites are static illustrations; a small traveling wave
    // bends their trailing fins while preserving the recognizable silhouette.
    if (blink) {
        const int eyeX = x + direction * int(width * .31f);
        const int eyeY = y - int(height * .02f);
        line(p, eyeX - 2, eyeY, eyeX + 2, eyeY, ink);
    }
    if (isPuffer(id) && puff > .06f) {
        const int radiusX = std::max(5, int(width * .39f));
        const int radiusY = std::max(5, int(height * .38f));
        for (int spine = 0; spine < 8; ++spine) {
            const float angle = spine * .785398f;
            line(p, x + int(cosf(angle) * radiusX), y + int(sinf(angle) * radiusY),
                 x + int(cosf(angle) * (radiusX + 2 + puff * 2)),
                 y + int(sinf(angle) * (radiusY + 2 + puff * 2)), ink);
        }
        if (puff > .18f) ellipse(p, x + direction * int(width * .31f), y + int(height * .12f),
                                 2, 2, ink);
    }
    if (id == 0 && reaction > 0) {
        const auto sparkle = rgb(255, 239, 169);
        for (int i = 0; i < 3; ++i) {
            const int sx = x + (i - 1) * 7;
            const int sy = y - height / 2 - 2 - (i % 2) * 3;
            line(p, sx - 2, sy, sx + 2, sy, sparkle);
            line(p, sx, sy - 2, sx, sy + 2, sparkle);
        }
    } else if (id == 1 && reaction > 0) {
        const auto dash = rgb(189, 235, 244);
        for (int i = 0; i < 3; ++i)
            line(p, x - direction * (width / 2 + 3 + i * 3), y - 3 + i * 3,
                 x - direction * (width / 2 + 7 + i * 3), y - 3 + i * 3, dash);
    } else if (id == 2 && reaction > 0) {
        const auto flare = rgb(235, 193, 244);
        for (int i = 0; i < 5; ++i) {
            const int sy = y - height / 2 + i * 2;
            line(p, x - width / 2 - 2, sy, x - width / 2 - 5, sy - 2, flare);
            line(p, x + width / 2 + 2, sy, x + width / 2 + 5, sy - 2, flare);
        }
    } else if (id == 3 && reaction > 0) {
        // The clownfish makes a few tiny bubbles; a filled ellipse here used
        // to cover the fish and read like an explosion.
        const auto bubble = rgb(255, 242, 211);
        for (int i = 0; i < 3; ++i) {
            const int drift = int(fmodf(phase * 1.7f + i * 4, 9));
            const int bx = x - direction * (width / 2 + 3 + i % 2 * 3);
            const int by = y - height / 3 - drift;
            ellipse(p, bx, by, 1 + i % 2, 1 + i % 2, bubble);
            rect(p, bx - 1, by - 1, 1, 1, rgb(255, 255, 238));
        }
    } else if (id == 4 && reaction > 0) {
        const auto bubble = rgb(220, 249, 235);
        line(p, x + direction * (width / 3), y + 2,
             x + direction * (width / 2 + 4), y + 5, rgb(248, 230, 207));
        ellipse(p, x + direction * (width / 2 + 4), y + 3, 2, 2, bubble);
    } else if (id == 5 && reaction > 0) {
        const auto sparkle = rgb(255, 229, 169);
        rect(p, x - width / 2 - 3, y - height / 2 - 4, 2, 2, sparkle);
        rect(p, x + width / 2 + 2, y - height / 2, 2, 2, sparkle);
    } else if (id == 8 && reaction > 0) {
        const auto shimmer = rgb(238, 248, 224);
        line(p, x - 2, y - height / 2 - 3, x - 2, y + height / 2 + 3, shimmer);
        line(p, x + 2, y - height / 2 - 3, x + 2, y + height / 2 + 3, shimmer);
    } else if ((id == 7 || id == 9) && reaction > 0) {
        const auto glint = rgb(246, 254, 224);
        for (int dot = 0; dot < 8; ++dot) {
            const float angle = dot * .785398f + phase * .25f;
            rect(p, x + int(cosf(angle) * (width * .58f)),
                 y + int(sinf(angle) * (height * .58f)), 2, 2, glint);
        }
    } else if (id == 10 && reaction > 0) {
        const auto bubble = rgb(227, 250, 231);
        for (int i = 0; i < 3; ++i) {
            const int offset = int(fmodf(phase * 2 + i * 4, 8));
            ellipse(p, x + direction * int(width * .10f) + (i - 1) * 3,
                    y - int(height * .42f) - offset, 1 + i % 2, 1 + i % 2, bubble);
        }
    } else if (id == 11 && reaction > 0) {
        const auto flare = rgb(255, 228, 179);
        for (int ray = 0; ray < 10; ++ray) {
            const float angle = ray * .628319f;
            const int innerX = int(cosf(angle) * width * .44f);
            const int innerY = int(sinf(angle) * height * .40f);
            const int outerX = int(cosf(angle) * (width * .50f + 3));
            const int outerY = int(sinf(angle) * (height * .46f + 3));
            line(p, x + innerX, y + innerY, x + outerX, y + outerY, flare);
        }
    }
    if (scared > 0) {
        // A tiny warm exclamation makes the shake response legible at 320x240.
        const int markX = x - direction * int(width * .28f);
        const int markY = y - height / 2 - 4;
        const auto mark = rgb(255, 242, 177);
        rect(p, markX, markY, 2, 5, mark);
        rect(p, markX, markY + 7, 2, 2, mark);
    }
}

static void drawHeart(uint16_t *pixels, int cx, int cy, float size, unsigned opacity) {
    // Crisp silhouette, a warm highlight and a darker lower edge.
    static constexpr char sprite[11][14] = {
        "..ooo...ooo..",
        ".o**po.opppo.",
        "o***ppopppppo",
        "o*ppppppppppo",
        "opppppppppppo",
        ".oppppppppdo.",
        "..opppppddo..",
        "...opppddo...",
        "....opddo....",
        ".....odo.....",
        "......o......",
    };
    const uint16_t colors[] = {
        rgb(172, 62, 98), rgb(245, 103, 151), rgb(255, 218, 227), rgb(222, 81, 128)
    };
    int width = std::max(1, int(13 * size + .5f)), height = std::max(1, int(11 * size + .5f));
    const int left = cx - width / 2, top = cy - height / 2;
    for (int row = 0; row < height; ++row) {
        const int y = top + row;
        if (y < 0 || y >= H) continue;
        for (int col = 0; col < width; ++col) {
            const int x = left + col;
            if (x < 0 || x >= W) continue;
            const char mark = sprite[row * 11 / height][col * 13 / width];
            if (mark == '.') continue;
            const uint16_t color = colors[mark == '*' ? 2 : mark == 'p' ? 1 : mark == 'd' ? 3 : 0];
            auto &out = pixels[y * W + x];
            if (opacity == 16) { out = color; continue; }
            const unsigned base = out, remaining = 16 - opacity;
            const unsigned red = ((color >> 11) * opacity + (base >> 11) * remaining) >> 4;
            const unsigned green = (((color >> 5) & 63) * opacity + ((base >> 5) & 63) * remaining) >> 4;
            const unsigned blue = ((color & 31) * opacity + (base & 31) * remaining) >> 4;
            out = (red << 11) | (green << 5) | blue;
        }
    }
}

void Scene::draw(uint16_t *p, bool includeHearts) const {
    if (!p) return;
    const auto sceneColor = [this](int red, int green, int blue) {
        const float night = 1.0f - daylight;
        return rgb(red - static_cast<int>(red * .62f * night),
                   green - static_cast<int>(green * .54f * night),
                   blue - static_cast<int>(blue * .36f * night));
    };
    const float night = 1.0f - daylight;
    uint8_t redMap[32], greenMap[64], blueMap[32];
    for (int i = 0; i < 32; ++i) {
        redMap[i] = uint8_t(i * (1.0f - .62f * night) + .5f);
        blueMap[i] = uint8_t(i * (1.0f - .36f * night) + .5f);
    }
    for (int i = 0; i < 64; ++i) greenMap[i] = uint8_t(i * (1.0f - .54f * night) + .5f);
    for (int i = 0; i < W * H; ++i) {
        const uint16_t source = background_sprite::pixels[i];
        p[i] = uint16_t((redMap[(source >> 11) & 31] << 11) |
                        (greenMap[(source >> 5) & 63] << 5) | blueMap[source & 31]);
    }
    // A few animated surface glints preserve a sense of moving water over
    // the hand-painted backdrop without covering its paper texture.
    for (int ray = 0; ray < 5; ++ray) {
        const int x = 18 + ray * 68 + int(sinf(ambientTime * .35f + ray) * 3 + slosh * .08f);
        const int y = 38 + ray % 3 * 19 + int(sinf(ambientTime * .42f + ray * 1.7f) * 2);
        const auto glint = sceneColor(206, 249, 237);
        span(p, y, x, x + 8 + ray % 3 * 3, glint);
        span(p, y + 1, x + 2, x + 6 + ray % 3 * 3, glint);
    }
    for (int i = 0; i < 15; ++i) {
        const int x = (i * 73 + 17) % W;
        const int y = 202 - int(fmodf(ambientTime * (6 + i % 4) + i * 31, 190));
        ellipse(p, x + int(sinf(ambientTime + i) * 3), y, 2 + i % 2, 3 + i % 2, sceneColor(193, 234, 231));
        ellipse(p, x - 1 + int(sinf(ambientTime + i) * 3), y - 1, 1, 1, sceneColor(237, 250, 239));
    }
    for (unsigned plant = 0; plant < sizeof(WaterPlants) / sizeof(WaterPlants[0]); ++plant) {
        const auto &weed = WaterPlants[plant];
        const int rootX = waterPlantX[plant];
        const int rootY = int(waterPlantY[plant]);
        for (int stalk = 0; stalk < weed.stalks; ++stalk) {
            const int side = stalk - (weed.stalks - 1) / 2;
            const int height = 58 + (stalk * 17 + int(plant) * 13) % 34;
            const float phase = ambientTime * (.57f + stalk * .06f) + plant * 1.8f + stalk;
            const float wave = sinf(phase) * 5.0f;
            const int bend = int(tiltX * 22 + slosh * .16f + wave);
            const int baseX = rootX + side * 4;
            const int tipX = baseX + side * 3 + bend;
            const int tipY = rootY - height;
            const int quarterY = rootY - height / 4;
            const int threeQuarterY = rootY - height * 3 / 4;
            const int quarterX = baseX + bend / 6;
            const int threeQuarterX = baseX + bend * 2 / 3 + int(sinf(phase - .5f) * 2.5f);
            const auto stem = sceneColor(34, 99, 112);
            const auto blade = sceneColor(38 + stalk % 2 * 5, 126 + int(plant) * 4, 137 + stalk % 2 * 7);
            const auto highlight = sceneColor(113, 184, 169);
            // Long, separate ribbon blades with no shared mound or round side
            // leaves; this silhouette is deliberately unlike the shelter clumps.
            line(p, baseX, rootY, quarterX, quarterY, stem);
            line(p, quarterX, quarterY, threeQuarterX, threeQuarterY, blade);
            line(p, threeQuarterX, threeQuarterY, tipX, tipY, blade);
            line(p, baseX + 1, rootY - 5, quarterX + 1, quarterY + 4, highlight);
            line(p, quarterX + 1, quarterY + 4, threeQuarterX + 1, threeQuarterY + 4, highlight);
            line(p, threeQuarterX + 1, threeQuarterY + 4, tipX, tipY + 7, highlight);
        }
    }
    for (auto &pellet : food) if (pellet.active) ellipse(p, int(pellet.x), int(pellet.y), 2, 2, sceneColor(205, 139, 79));
    const auto rockShade = sceneColor(116, 115, 142);
    const auto rock = sceneColor(157, 151, 174);
    const auto entrance = sceneColor(48, 62, 88);
    ellipse(p, caveX + 4, caveY + 19, 37, 8, sceneColor(140, 134, 115));
    ellipse(p, caveX + 4, caveY, 34, 22, rockShade);
    ellipse(p, caveX + 2, caveY - 3, 31, 19, rock);
    ellipse(p, caveX + 3, caveY + 2, 18, 14, rockShade);
    ellipse(p, caveX, caveY + 2, 15, 12, entrance);
    ellipse(p, caveX + 15, caveY - 16, 8, 3, sceneColor(102, 170, 148));
    ellipse(p, caveX - 15, caveY - 17, 9, 3, sceneColor(127, 184, 150));
    ellipse(p, caveX - 23, caveY + 13, 9, 6, rock);

    for (int i = 0; i < N; ++i) {
        const auto &f = fish[i];
        if (f.activity == FishActivity::Hidden) {
            // Sleeping fish remain out of sight; a small Z drifts above the cave.
            if (!f.hiding) {
                const int x = caveX - 5 + i % 3 * 9;
                const int y = caveY - 27 - int(fmodf(time * 5 + i * 4, 14));
                const auto ink = sceneColor(216, 240, 229);
                line(p, x, y, x + 5, y, ink);
                line(p, x + 5, y, x, y + 5, ink);
                line(p, x, y + 5, x + 5, y + 5, ink);
            }
            continue;
        }
        if (f.activity == FishActivity::HiddenGrass || f.activity == FishActivity::PeekGrass) continue;
        const int x = int(f.x), y = int(f.y);
        const bool atCave = inCave(f.activity)
                          && x > caveX - 30 && abs(y - caveY) < 14;
        const float size = atCave ? clampf((caveX - f.x) / 25, .24f, 1) : 1;
        drawFish(p, f.species, x, y, f.vx >= 0 ? 1 : -1, size, f.phase,
                 fmodf(time + i * 1.7f, 7) < .16f, f.puff,
                 f.reactionUntil - time, f.scareUntil - time);
    }
    // Foreground leaves are drawn after the fish so entering and leaving
    // have real occlusion, without shrinking or teleporting the fish.
    // Lower roots are farther back in the aquarium. Draw them first so
    // overlapping gardens keep consistent foreground occlusion.
    const int grassOrder[GrassCount] = {
        Grass[0].root + int(grassY[0] - Grass[0].restY) < Grass[1].root + int(grassY[1] - Grass[1].restY) ? 0 : 1,
        Grass[0].root + int(grassY[0] - Grass[0].restY) < Grass[1].root + int(grassY[1] - Grass[1].restY) ? 1 : 0,
    };
    for (int order = 0; order < GrassCount; ++order) {
        const int i = grassOrder[order];
        const auto &patch = Grass[i];
        const int patchX = grassX[i];
        const auto rootShade = sceneColor(34, 81, 82);
        const auto deepLeaf = sceneColor(i ? 59 : 63, i ? 132 : 144, i ? 84 : 92);
        const auto leaf = sceneColor(i ? 99 : 111, i ? 177 : 190, i ? 101 : 113);
        const auto highlight = sceneColor(190, 226, 139);
        const int root = patch.root + int(grassY[i] - patch.restY);
        // Soft, overlapping ribbon leaves: varying heights and alternating
        // bends keep the silhouette garden-like instead of a row of spikes.
        for (int blade = 0; blade < 13; ++blade) {
            const int side = blade - 6;
            const int baseX = patchX + side * 3;
            const int height = (i ? 20 : 17) + ((blade * 11 + i * 13) % (i ? 18 : 16));
            const float phase = ambientTime * (i ? .72f : .91f) + blade * .63f + i * 1.7f;
            const int sway = int(4.2f * sinf(phase) + tiltX * 5);
            const int tipX = baseX + side * 2 + sway;
            const int tipY = root - height;
            const int shoulderY = root - height / 2;
            const int leafWidth = 4 + (blade % 3 == 0);
            // A slender stalk with a tapered, gently bowed blade.
            line(p, baseX, root - 2, baseX + sway / 3, shoulderY, deepLeaf);
            triangle(p, {baseX - 2, shoulderY + 7}, {tipX, tipY},
                     {baseX + 3, shoulderY + 5}, deepLeaf);
            triangle(p, {baseX - 1, shoulderY + 5}, {tipX, tipY + 2},
                     {baseX + leafWidth, shoulderY + 5}, leaf);
            line(p, baseX + 1, root - 7, tipX, tipY + 5, highlight);
            // Paired rounded side leaves make the lower canopy lush and soft.
            if (blade % 2 == 0) {
                const int leafY = root - 18 - (blade % 3) * 5;
                const int direction = (blade % 4 < 2) ? -1 : 1;
                ellipse(p, baseX + direction * (6 + sway / 3), leafY,
                        7, 4, blade % 3 ? leaf : highlight);
                line(p, baseX, leafY + 2, baseX + direction * 6, leafY, deepLeaf);
            }
        }
        // A small mossy mound visually anchors each garden in the substrate.
        ellipse(p, patchX, root, i ? 25 : 28, 5, rootShade);
        ellipse(p, patchX - 3, root - 2, i ? 15 : 17, 3, deepLeaf);
        // Tiny night-glow seed pods are restrained by day and softly visible
        // in quiet mode, giving the dark scene a readable, cozy focal point.
        const int glow = int((1.0f - daylight) * 90.0f);
        const auto bud = rgb(126 + glow / 2, 193 + glow / 4, 160 + glow / 2);
        for (int pod = 0; pod < 3; ++pod) {
            const int x = patchX + (pod - 1) * (i ? 11 : 13);
            const int y = root - 16 - ((pod + i) % 2) * 5;
            ellipse(p, x, y, 3, 4, bud);
            rect(p, x, y - 2, 1, 2, sceneColor(221, 243, 194));
        }
    }
    for (const auto &f : fish) {
        if (f.activity != FishActivity::PeekGrass) continue;
        const auto &patch = Grass[f.grassPatch];
        const int patchX = grassX[f.grassPatch];
        if (fabsf(f.x - patchX) < 10) continue;
        const int x = int(f.x) + patch.exitDirection * 9
                    + int(sinf(time * 2.4f + f.phase) * 2.0f);
        const int y = int(f.y) + 3 + int(sinf(time * 3.1f + f.phase) * 2.0f);
        const bool blinking = fmodf(time + f.phase * .17f, 4.1f) > 3.88f;
        ellipse(p, x, y, 6, 4, species[f.species].body);
        for (const int offset : {-2, 2}) {
            if (blinking) {
                line(p, x + offset - 1, y - 1, x + offset + 1, y - 1, rgb(38, 56, 73));
            } else {
                ellipse(p, x + offset, y - 1, 2, 2, rgb(38, 56, 73));
                rect(p, x + offset + patch.exitDirection, y - 2, 1, 1, rgb(250, 249, 227));
            }
        }
    }
    // Render the water-surface swing as layered highlights. Leave the stable
    // scene untouched until there is motion (and keep the display window fixed).
    if (std::fabs(slosh) > .45f || disturbance > .02f) {
        const uint16_t foam = sceneColor(192, 238, 231);
        const uint16_t crest = sceneColor(139, 219, 223);
        for (int x = 0; x < W; x += 4) {
            const float slope = (1.0f - 2.0f * x / (W - 1)) * slosh;
            const float wave = sinf(x * .058f - time * 9.0f) * disturbance;
            const int y = 13 + static_cast<int>(slope + 3 * wave);
            span(p, y, x, x + 4, foam);
            span(p, y + 3, x, x + 4, crest);
        }
        // Short-lived bubbles rise from the sand when the tank is shaken.
        if (disturbance > .02f) {
            for (int i = 0; i < 14; ++i) {
                const float age = 1 - disturbance;
                const int x = 25 + (i * 71) % 259 + static_cast<int>(slosh);
                const int y = 203 - (i % 4) * 6 - static_cast<int>(age * (49 + i * 2));
                const auto color = age < .7f ? foam : crest;
                ellipse(p, x, y, 1 + i % 3, 2 + i % 3, color);
            }
        }
    }
    // Same screen-space vector used by fish and food. The arrow points to the
    // side that is lower, not along the water surface (which rises on that side).
    const float tiltMagnitude = hypotf(tiltX, tiltY);
    if (tiltMagnitude > .08f) {
        constexpr int cx = 19, cy = 19;
        const float x = tiltX / tiltMagnitude, y = tiltY / tiltMagnitude;
        const int tipX = cx + lroundf(9 * x), tipY = cy + lroundf(9 * y);
        const auto ink = rgb(247, 252, 223);
        ellipse(p, cx, cy, 13, 13, rgb(26, 72, 87));
        line(p, cx - lroundf(6 * x), cy - lroundf(6 * y), tipX, tipY, ink);
        line(p, tipX, tipY, tipX + lroundf(-5 * x + 4 * y), tipY + lroundf(-5 * y - 4 * x), ink);
        line(p, tipX, tipY, tipX + lroundf(-5 * x - 4 * y), tipY + lroundf(-5 * y + 4 * x), ink);
    }
    // A glass ripple confirms the tap even if the food pool is full.
    if (rippleTime > 0) {
        const float radius = 4 + (.45f - rippleTime) * 43;
        const uint16_t color = rgb(239, 251, 233);
        for (int i = 0; i < 24; ++i) {
            const float angle = i * (6.2831853f / 24);
            rect(p, int(rippleX + cosf(angle) * radius),
                 int(rippleY + sinf(angle) * radius), 2, 2, color);
        }
    }
    if (includeHearts) drawHearts(p);
}

void Scene::drawHearts(uint16_t *p) const {
    if (!p) return;
    for (const auto &heart : hearts) {
        if (!heart.active) continue;
        int x = int(heart.x + sinf(heart.age * 3.5f) * 2);
        const int y = std::max(8, int(heart.y - heart.age * 19));
        // Keep upward-floating hearts out from behind the corner HUD.
        if (y < 48 && x < 42) x = 48;
        else if (y < 48 && x >= W - 82) x = W - 99;
        x = std::max(10, std::min(W - 10, x));
        const auto opacity = static_cast<unsigned>(clampf((HeartLifetime - heart.age) * 20, 0, 16));
        const float size = 1.15f + .28f * sinf(clampf(heart.age / .24f, 0, 1) * 3.14159f);
        drawHeart(p, x, y, size, opacity);
        if (heart.age > .09f && heart.age < .58f) {
            const auto sparkle = rgb(255, 230, 184);
            const int distance = 10 + int(heart.age * 8);
            rect(p, x - distance, y + 1, 2, 2, sparkle);
            rect(p, x + distance, y - 5, 2, 2, sparkle);
        }
    }
}
static void roundedCard(uint16_t *p, int x, int y, int w, int h, int radius, uint16_t color) {
    rect(p, x + radius, y, w - 2 * radius, h, color);
    rect(p, x, y + radius, w, h - 2 * radius, color);
    for (int column : {x + radius, x + w - radius - 1})
        for (int row : {y + radius, y + h - radius - 1})
            ellipse(p, column, row, radius, radius, color);
}

static void drawLabel(uint16_t *p, int x, int y, const guide_text::Label &label, uint16_t color) {
    for (unsigned row = 0; row < label.h; ++row) {
        for (unsigned col = 0; col < label.w; ++col) {
            const unsigned bit = row * label.w + col;
            if (label.bits[bit >> 3] & (128 >> (bit & 7))) {
                const int px = x + int(col), py = y + int(row);
                if (px >= 0 && px < W && py >= 0 && py < H) p[py * W + px] = color;
            }
        }
    }
}

static void chevron(uint16_t *p, int x, int y, int direction, uint16_t color) {
    line(p, x - 4 * direction, y - 5, x + 3 * direction, y, color);
    line(p, x + 3 * direction, y, x - 4 * direction, y + 5, color);
}

static void drawQuietButton(uint16_t *p, bool quiet) {
    // Kept separate from the tilt marker (left) and book button (right).
    const int x = W - 69, y = 21;
    const auto ink = rgb(33, 77, 96);
    const auto light = rgb(250, 231, 168);
    ellipse(p, x, y, 12, 12, ink);
    if (quiet) {
        ellipse(p, x, y, 4, 4, light);
        for (int dx : {-7, 0, 7}) for (int dy : {-7, 0, 7}) {
            if (dx || dy) rect(p, x + dx - 1, y + dy - 1, 2, 2, light);
        }
    } else {
        ellipse(p, x, y, 7, 7, light);
        ellipse(p, x + 4, y - 3, 6, 6, ink);
        rect(p, x + 6, y + 3, 2, 2, rgb(239, 249, 233));
    }
}

static void drawGuideButton(uint16_t *p) {
    const int x = W - 24, y = 21;
    const auto cover = rgb(32, 76, 91);
    const auto page = rgb(255, 247, 219);
    const auto shadedPage = rgb(234, 219, 182);
    const auto ruling = rgb(116, 158, 153);
    // The pages rise gently away from the spine; no outer badge competes
    // with the open-book silhouette at the panel's native resolution.
    for (int i = 0; i <= 15; ++i) {
        const int fold = (15 - i) * (15 - i) / 65;
        const int top = y - 10 + fold;
        rect(p, x - i, top - 1, 1, 23, cover);
        rect(p, x + i, top - 1, 1, 23, cover);
        if (i == 0 || i == 15) continue;
        rect(p, x - i, top, 1, 18, page);
        rect(p, x + i, top, 1, 18, page);
        rect(p, x - i, top + 18, 1, 2, shadedPage);
        rect(p, x + i, top + 18, 1, 2, shadedPage);
        if (i >= 4 && i <= 11) {
            rect(p, x - i, top + 6, 1, 1, ruling);
            rect(p, x - i, top + 10, 1, 1, ruling);
            rect(p, x + i, top + 10, 1, 1, ruling);
            if (i <= 8) rect(p, x + i, top + 14, 1, 1, ruling);
        }
    }
    const auto bookmark = rgb(220, 125, 105);
    rect(p, x + 9, y - 10, 3, 7, bookmark);
    rect(p, x + 9, y - 3, 1, 1, bookmark);
    rect(p, x + 11, y - 3, 1, 1, bookmark);
}

void drawAquarium(uint16_t *pixels, const Scene &scene) {
    scene.draw(pixels, false);
    drawGuideButton(pixels);
    drawQuietButton(pixels, scene.isQuiet());
    scene.drawHearts(pixels);
}

static void drawGuideCard(uint16_t *p, unsigned page, float time, int x) {
    const auto *card = guide_text::cards[page];
    const uint16_t paper = rgb(238, 250, 239), mint = rgb(161, 230, 201);
    const uint16_t dark = rgb(26, 59, 73), muted = rgb(102, 155, 159);
    roundedCard(p, x + 12, 41, 296, 90, 11, rgb(36, 89, 104));
    ellipse(p, x + 224, 85, 63, 38, rgb(47, 109, 118));
    for (int i = 0; i < 6; ++i) {
        const int bubbleX = x + 159 + i * 23, y = 119 - int(fmodf(time * 5 + i * 11, 66));
        ellipse(p, bubbleX, y, 2 + i % 2, 2 + i % 3, muted);
        rect(p, bubbleX - 1, y - 1, 1, 1, mint);
    }
    drawFish(p, page, x + 223, 83 + int(sinf(time * 2) * 2), 1, 1.5f, time * 3, false);
    drawLabel(p, x + 26, 51, card[0], paper);
    drawLabel(p, x + 26, 95, card[1], mint);

    roundedCard(p, x + 12, 138, 296, 64, 9, paper);
    drawLabel(p, x + 25, 144, card[2], dark);
    drawLabel(p, x + 25, 169, card[3], dark);
}

static void drawMysteryCard(uint16_t *p, int x) {
    const uint16_t paper = rgb(238, 250, 239), mint = rgb(161, 230, 201);
    const uint16_t dark = rgb(26, 59, 73);
    roundedCard(p, x + 12, 41, 296, 90, 11, rgb(36, 89, 104));
    ellipse(p, x + 224, 85, 42, 36, rgb(47, 109, 118));
    // A soft fish-shaped shadow keeps the entry mysterious without introducing
    // another species or exposing its silhouette; the question mark is the clue.
    ellipse(p, x + 224, 87, 25, 14, rgb(36, 79, 91));
    triangle(p, {x + 198, 87}, {x + 186, 78}, {x + 186, 96}, rgb(36, 79, 91));
    triangle(p, {x + 222, 72}, {x + 215, 65}, {x + 231, 66}, rgb(36, 79, 91));
    drawLabel(p, x + 214, 59, guide_text::mysteryMark, paper);
    drawLabel(p, x + 26, 51, guide_text::mysteryName, paper);
    drawLabel(p, x + 26, 95, guide_text::mysteryHabitat, mint);
    roundedCard(p, x + 12, 138, 296, 64, 9, paper);
    drawLabel(p, x + 25, 144, guide_text::mysteryLine1, dark);
    drawLabel(p, x + 25, 169, guide_text::mysteryLine2, dark);
}

static void drawGuidePage(uint16_t *p, unsigned page, float time, int x) {
    if (page < SpeciesCount) drawGuideCard(p, page, time, x);
    else drawMysteryCard(p, x);
}

static unsigned wrapGuidePage(int page) {
    const int wrapped = (page % GuidePageCount + GuidePageCount) % GuidePageCount;
    return static_cast<unsigned>(wrapped);
}

void drawFishGuide(uint16_t *p, unsigned page, float time, float position) {
    static_assert(sizeof(guide_text::cards) / sizeof(guide_text::cards[0]) == SpeciesCount);
    if (page >= GuidePageCount) return;
    const uint16_t paper = rgb(238, 250, 239), mint = rgb(161, 230, 201);
    const uint16_t dark = rgb(26, 59, 73), muted = rgb(102, 155, 159);
    std::fill(p, p + W * H, rgb(18, 47, 63));
    roundedCard(p, 12, 6, 39, 29, 7, dark);
    chevron(p, 27, 20, -1, mint);
    line(p, 22, 20, 39, 20, mint);
    drawLabel(p, (W - guide_text::title.w) / 2, 7, guide_text::title, paper);

    const float cursor = position < -GuidePageCount ? float(page) : position;
    const int rawLeft = static_cast<int>(floorf(cursor));
    const unsigned left = wrapGuidePage(rawLeft);
    const float fraction = cursor - rawLeft;
    const int offset = -lroundf(fraction * W);
    drawGuidePage(p, left, time, offset);
    if (offset != 0) drawGuidePage(p, wrapGuidePage(rawLeft + 1), time, offset + W);

    roundedCard(p, 13, 207, 37, 26, 6, dark);
    roundedCard(p, W - 50, 207, 37, 26, 6, dark);
    chevron(p, 31, 219, -1, page ? mint : muted);
    chevron(p, W - 31, 219, 1, page + 1 < GuidePageCount ? mint : muted);
    drawLabel(p, (W - guide_text::hint.w) / 2, 207, guide_text::hint, mint);
    for (unsigned i = 0; i < GuidePageCount; ++i) {
        ellipse(p, W / 2 + (int(i) - GuidePageCount / 2) * 10, 233,
                i == page ? 3 : 2, 2, i == page ? paper : muted);
    }
}

}
