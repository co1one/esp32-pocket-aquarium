#ifdef ARDUINO
#pragma GCC optimize("O2")
#include <esp_attr.h>
#define AQ_IRAM IRAM_ATTR
#else
#define AQ_IRAM
#endif
#include "scene.h"
#include "daylight.h"
#include "fish_guide.h"
#include "guide_text.h"
#include "fish_sprite_data.h"
#include "prop_sprite_data.h"
#include "wonder_sprite_data.h"
#include "v4_sprite_data.h"
#include "background_sprite_data.h"
#include "mini_qr.h"
#include <math.h>
#include <cstdio>
#include <cstring>
#include <algorithm>
namespace aquarium {
static uint16_t rgb(int r,int g,int b){return ((r>>3)<<11)|((g>>2)<<5)|(b>>3);}
static float clampf(float v,float a,float b){return v<a?a:v>b?b:v;}
// Ultra-fast continuous sine approximation (~0.001 max error, zero libm call overhead in per-scanline effects).
static inline float fastSin(float rad) {
    constexpr float TwoPi = 6.2831853f;
    constexpr float InvTwoPi = 0.15915494f;
    float t = rad - floorf(rad * InvTwoPi) * TwoPi;
    const float x = t - 3.14159265f;
    const float y = 1.27323954f * x - 0.40528473f * x * fabsf(x);
    return -(0.225f * (y * fabsf(y) - y) + y);
}
static inline float fastCos(float rad) { return fastSin(rad + 1.5707963f); }
namespace {
constexpr float HeartLifetime = 2.0f;
constexpr float FoodLifetime = 12.0f;
constexpr float FoodBottomHold = 5.5f;
constexpr int CaveDefaultX = 252, CaveDefaultY = 189, CaveExitOffset = 37;
constexpr float ClamDefaultY = 221.0f, AnemoneDefaultY = 216.0f, CharmDefaultY = 224.0f;
constexpr int CrabBottomY = 233;
constexpr float ClamOpenDuration = 5.5f;
constexpr float CrabShyDuration = 3.2f;
constexpr float PopBurstLifetime = 0.45f;
constexpr float TrailLifetime = 0.65f;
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
    float eyeU, eyeV;     // Primary eye center in right-facing sprite
    float eye2U, eye2V;   // Optional second visible eye (front/3/4 view species)
    float mouthU, mouthV; // Calibrated mouth center for open-mouth lunge & rhythmic chew!
    uint16_t faceCol;     // Local face fill color for crisp eyelid/expression overlays
    float pelletFill;     // Hunger reduced per normal pellet (smaller = bigger appetite!)
    float digestRate;     // Relative metabolism speed (1.25=big eater, 0.82=tiny eater)
};
// Puffer stays at index 6: its interaction and saved demo behavior use this ID.
// Entries 14..15 & 20..21 are unlockable hidden visitors; 16..19 are regular new crayon pals!
const Species species[TotalSpeciesCount] = {
    {rgb(255,164,88), rgb(243,111,92), rgb(255,226,160), 15,11, 1.0f, 109, 0.12f, 0.25f, 0.65f, 0.81f, 0.45f, 0.00f, 0.00f, 0.90f, 0.56f, rgb(252,134,46),  0.16f, 1.25f}, // 0 Goldfish (foodie!)
    {rgb(105,187,249), rgb(250,224,106), rgb(58,110,175), 16,10, 1.2f, 78, 0.00f, 0.70f, 0.50f, 0.81f, 0.43f, 0.00f, 0.00f, 0.92f, 0.56f, rgb(44,118,242),  0.20f, 1.05f}, // 1 Blue Tang
    {rgb(190,140,231), rgb(104,103,194), rgb(242,174,215), 13, 8, .84f, 61, 0.35f, 0.00f, 0.65f, 0.84f, 0.45f, 0.00f, 0.00f, 0.92f, 0.54f, rgb(186,138,214), 0.21f, 0.95f}, // 2 Betta
    {rgb(247,133,94), rgb(200,91,75), rgb(255,246,214), 15,10, 1.0f, 122, 0.12f, 0.00f, 0.58f, 0.84f, 0.46f, 0.00f, 0.00f, 0.92f, 0.56f, rgb(246,118,72),   0.20f, 1.00f}, // 3 Clownfish
    {rgb(250,223,230), rgb(177,157,209), rgb(255,248,244), 12,10, .91f, 75, 0.45f, 0.20f, 0.82f, 0.84f, 0.45f, 0.00f, 0.00f, 0.94f, 0.49f, rgb(236,178,198), 0.22f, 0.95f}, // 4 Pearl Gourami
    {rgb(112,209,180), rgb(248,148,183), rgb(255,208,132), 12, 8, 1.3f, 72, 0.00f, 0.80f, 0.65f, 0.90f, 0.46f, 0.00f, 0.00f, 0.96f, 0.52f, rgb(154,212,224), 0.28f, 0.85f}, // 5 Guppy (tiny belly)
    {rgb(250,217,135), rgb(196,145,89), rgb(141,107,83),  12,12, .72f, 151, 0.85f, 0.00f, 1.00f, 0.78f, 0.45f, 0.00f, 0.00f, 0.91f, 0.53f, rgb(156,206,112), 0.22f, 0.88f}, // 6 Congo Puffer
    {rgb(104,184,217), rgb(246,141,129), rgb(179,248,241), 14, 6, 1.25f, 103, 0.38f, 1.00f, 1.00f, 0.86f, 0.50f, 0.00f, 0.00f, 0.95f, 0.56f, rgb(172,218,238), 0.28f, 0.82f}, // 7 Neon Tetra (tiny!)
    {rgb(245,236,185), rgb(145,169,185), rgb(105,129,157), 12,14, .80f, 120, 0.45f, 0.30f, 0.73f, 0.84f, 0.49f, 0.00f, 0.00f, 0.95f, 0.52f, rgb(252,228,158), 0.20f, 0.96f}, // 8 Angelfish
    {rgb(115,214,182), rgb(70,170,158), rgb(250,125,119), 15,15, .76f, 119, 0.16f, 0.76f, 0.35f, 0.79f, 0.46f, 0.00f, 0.00f, 0.91f, 0.53f, rgb(106,204,178),  0.19f, 1.00f}, // 9 Discus
    {rgb(126,209,173), rgb(244,139,147), rgb(255,224,145), 11,17, .60f, 143, 0.34f, 0.08f, 0.92f, 0.66f, 0.25f, 0.00f, 0.00f, 0.84f, 0.30f, rgb(138,206,176), 0.28f, 0.82f}, // 10 Seahorse (tiny)
    {rgb(235,139,112), rgb(249,212,166), rgb(58,70,96), 17,15, .70f, 116, 0.30f, 0.05f, 0.78f, 0.80f, 0.45f, 0.00f, 0.00f, 0.91f, 0.55f, rgb(238,166,132),    0.19f, 0.95f}, // 11 Lionfish
    {rgb(247,213,89), rgb(246,151,91), rgb(40,179,184), 15,13, .70f, 142, 0.78f, 0.00f, 1.00f, 0.76f, 0.45f, 0.00f, 0.00f, 0.86f, 0.54f, rgb(250,218,88),     0.22f, 0.88f}, // 12 Golden Puffer
    {rgb(239,136,143), rgb(72,186,169), rgb(255,238,206), 16,14, .66f, 134, 0.62f, 0.00f, 0.96f, 0.65f, 0.45f, 0.84f, 0.45f, 0.76f, 0.53f, rgb(248,152,156),  0.22f, 0.88f}, // 13 Coral Puffer
    {rgb(218,186,245), rgb(156,238,232), rgb(255,240,176), 14,16, .62f, 82,  0.22f, 0.20f, 0.45f, 0.36f, 0.35f, 0.64f, 0.35f, 0.50f, 0.39f, rgb(238,192,228), 0.24f, 0.85f}, // 14 Starlight Jelly
    {rgb(252,188,198), rgb(244,132,148), rgb(255,232,226), 16,10, .82f, 152, 0.10f, 0.15f, 0.40f, 0.57f, 0.44f, 0.82f, 0.42f, 0.71f, 0.52f, rgb(252,190,204), 0.21f, 0.92f}, // 15 Sakura Axolotl
    {rgb(255,198,176), rgb(244,154,136), rgb(255,232,218), 13,13, .74f, 118, 0.26f, 0.10f, 0.72f, 0.49f, 0.42f, 0.71f, 0.39f, 0.61f, 0.46f, rgb(252,168,134), 0.23f, 0.88f}, // 16 Coral Octopus
    {rgb(154,210,150), rgb(106,168,120), rgb(236,246,196), 18,12, .62f, 106, 0.20f, 0.35f, 0.36f, 0.84f, 0.28f, 0.00f, 0.00f, 0.93f, 0.39f, rgb(186,226,154), 0.16f, 1.20f}, // 17 Sea Turtle (foodie!)
    {rgb(254,220,96),  rgb(118,86,62),   rgb(255,244,186), 14,11, .76f, 130, 0.28f, 0.15f, 0.68f, 0.76f, 0.45f, 0.00f, 0.00f, 0.93f, 0.56f, rgb(254,216,66),  0.22f, 0.96f}, // 18 Yellow Boxfish
    {rgb(252,246,236), rgb(238,88,68),   rgb(255,204,174), 17,12, .88f, 94,  0.14f, 0.35f, 0.42f, 0.79f, 0.50f, 0.00f, 0.00f, 0.92f, 0.57f, rgb(252,244,228), 0.16f, 1.25f}, // 19 Tancho Koi (foodie!)
    {rgb(246,250,255), rgb(186,216,238), rgb(255,212,216), 20,12, .78f, 88,  0.08f, 0.30f, 0.30f, 0.66f, 0.49f, 0.00f, 0.00f, 0.85f, 0.56f, rgb(248,250,246), 0.15f, 1.25f}, // 20 Baby Beluga (foodie!)
    {rgb(186,226,252), rgb(248,148,144), rgb(232,218,255), 14,15, .64f, 78,  0.18f, 0.15f, 0.40f, 0.85f, 0.32f, 0.00f, 0.00f, 0.96f, 0.44f, rgb(164,218,242), 0.28f, 0.82f}, // 21 Ice Leafy Seadragon (tiny)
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
    int pIdx = 0;
    for (int id = 0; id < TotalSpeciesCount; ++id) {
        if (hiddenSlotForSpecies(id) < 0) pool[pIdx++] = static_cast<uint8_t>(id);
    }
    for (int i = SpeciesCount - 1; i > 0; --i) std::swap(pool[i], pool[random() % (i + 1)]);
    int puffersInTank = 0;
    for (int i = 0; i < N; ++i) puffersInTank += isPuffer(pool[i]);
    // Always show two different puffer varieties, while the remaining fish
    // stay randomized across all 18 regular crayon species!
    for (int i = N; i < SpeciesCount && puffersInTank < 2; ++i) {
        if (!isPuffer(pool[i])) continue;
        int replace = N - 1;
        while (replace >= 0 && isPuffer(pool[replace])) --replace;
        if (replace >= 0) { std::swap(pool[replace], pool[i]); ++puffersInTank; }
    }
    static constexpr float initZ[N] = {0.22f, 0.54f, 0.82f, 0.30f, 0.64f, 0.88f, 0.42f, 0.74f};
    for (int i = 0; i < N; ++i) {
        fish[i] = {float(35 + i * 35), float(65 + (i % 3) * 43),
                   float(i % 2 ? -12 - i : 12 + i), float(i * 1.8), 0, .35f, pool[i]};
        fish[i].nextRest = 10 + i * 5 + random() % 7;
        fish[i].facing = fish[i].vx >= 0 ? 1.0f : -1.0f;
        fish[i].gaitPhase = float(i) * 0.93f;
        fish[i].breathePhase = float(i) * 1.37f;
        fish[i].z = fish[i].zTarget = initZ[i % N];
        fish[i].nextZChange = 3.0f + float(i) * 0.85f;
    }
    // 3 cute peeking seabed garden eels rooted near the sunny foreground sandy clearing!
    eels[0] = {178.0f, 222.0f, 16.0f, 0.0f, 0.0f, 0.0f, -0.8f, 0};
    eels[1] = {187.0f, 224.0f, 21.0f, 1.9f, 0.0f, 0.0f,  0.8f, 1};
    eels[2] = {196.0f, 221.0f, 14.0f, 3.6f, 0.0f, 0.0f,  0.8f, 0};
    // 2 subtle corner glass-mist patches (form gently after ~16-20 min if enabled).
    mist[0] = {44.0f, 108.0f, 29.0f, 25.0f, 0.0f};
    mist[1] = {276.0f, 102.0f, 28.0f, 24.0f, 0.0f};
    nextMistIn = 960.0f + float(random() % 240);
    nextWonderIn = 48.0f + float(random() % 30);
    nextRainIn = 1500.0f + float(random() % 600); // ~25-35 min (~30 min avg) natural rain cadence
}

size_t Scene::fishSpriteCachePixels() {
    size_t total = 0;
    for (int id = 0; id < TotalSpeciesCount; ++id) {
        const auto &s = fish_sprites::sprites[id];
        const int h = s.displayHeight;
        const int w = std::max(1, int(s.width * h / s.height + .5f));
        total += size_t(w) * size_t(h);
    }
    return total;
}

size_t Scene::propSpriteCachePixels() {
    using namespace prop_sprites;
    const PropSprite *list[7] = {&cave, &grass_left, &grass_right, &waterweed, &clam_closed, &clam_open, &crab};
    size_t total = 0;
    for (const auto *s : list) total += size_t(s->width) * size_t(s->height);
    return total;
}

size_t Scene::hotPropSramPixels() {
    using namespace prop_sprites;
    const PropSprite *list[4] = {&cave, &grass_left, &grass_right, &waterweed};
    size_t total = 0;
    for (const auto *s : list) {
        for (int y = 0; y < s->height; ++y) {
            const uint32_t *row = s->pixels + y * s->width;
            int minX = s->width, maxX = -1;
            for (int x = 0; x < s->width; ++x) {
                if (row[x] >= 0x10000u) {
                    if (x < minX) minX = x;
                    maxX = x;
                }
            }
            if (maxX >= minX) total += size_t(maxX - minX + 1);
        }
    }
    return total;
}

void Scene::setActiveFishSramCache(uint32_t *buffer, size_t capacityPixels) {
    activeFishSramBuf = (buffer && capacityPixels > 0) ? buffer : nullptr;
    activeFishSramCap = activeFishSramBuf ? capacityPixels : 0;
    fastFishMask = 0;
    for (int i = 0; i < TotalSpeciesCount; ++i) fastFishCache[i] = {};
}

void Scene::setHotPropSramCache(uint32_t *buffer, size_t capacityPixels) {
    hotPropCacheReady = false;
    for (int i = 0; i < 4; ++i) hotPropCache[i] = {};
    if (!buffer || capacityPixels < hotPropSramPixels()) return;
    using namespace prop_sprites;
    const PropSprite *list[4] = {&cave, &grass_left, &grass_right, &waterweed};
    size_t offset = 0;
    for (int i = 0; i < 4; ++i) {
        auto &tp = hotPropCache[i];
        tp.w = list[i]->width;
        tp.h = list[i]->height;
        tp.pixels = buffer + offset;
        size_t localOff = 0;
        for (int y = 0; y < tp.h && y < 88; ++y) {
            const uint32_t *row = list[i]->pixels + y * tp.w;
            int minX = tp.w, maxX = -1;
            for (int x = 0; x < tp.w; ++x) {
                if (row[x] >= 0x10000u) {
                    if (x < minX) minX = x;
                    maxX = x;
                }
            }
            if (maxX >= minX) {
                tp.rowMinX[y] = static_cast<uint8_t>(minX);
                tp.rowMaxX[y] = static_cast<uint8_t>(maxX);
                tp.rowOff[y] = static_cast<uint16_t>(localOff);
                const size_t span = size_t(maxX - minX + 1);
                std::copy_n(row + minX, span, buffer + offset + localOff);
                localOff += span;
            } else {
                tp.rowMinX[y] = 255;
                tp.rowMaxX[y] = 0;
                tp.rowOff[y] = 0;
            }
        }
        offset += localOff;
    }
    hotPropCacheReady = true;
}

void Scene::syncActiveFishSramCache() const {
    if (!activeFishSramBuf || !fishCacheReady) return;
    uint32_t mask = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].species < TotalSpeciesCount) mask |= (1u << fish[i].species);
    }
    for (const auto &b : babies) {
        if (b.active && b.species < TotalSpeciesCount) mask |= (1u << b.species);
    }
    if (mask == fastFishMask) return;
    fastFishMask = mask;
    for (int sp = 0; sp < TotalSpeciesCount; ++sp) fastFishCache[sp] = {};
    size_t offset = 0;
    for (int sp = 0; sp < TotalSpeciesCount; ++sp) {
        if (!(mask & (1u << sp))) continue;
        const auto &src = fishCache[sp];
        const size_t n = size_t(src.w) * size_t(src.h);
        if (!src.pixels || n == 0 || offset + n > activeFishSramCap) continue;
        std::copy_n(src.pixels, n, activeFishSramBuf + offset);
        fastFishCache[sp] = {src.w, src.h, activeFishSramBuf + offset};
        offset += n;
    }
}

void Scene::setFishSpriteCache(uint32_t *buffer, size_t capacityPixels) {
    fishCacheReady = false;
    if (!buffer || capacityPixels < fishSpriteCachePixels()) return;
    size_t offset = 0;
    for (int id = 0; id < TotalSpeciesCount; ++id) {
        const auto &s = fish_sprites::sprites[id];
        const int h = s.displayHeight;
        const int w = std::max(1, int(s.width * h / s.height + .5f));
        uint32_t *dst = buffer + offset;
        for (int dy = 0; dy < h; ++dy) {
            const int sy = std::min(int((dy + 0.5f) * s.height / h), int(s.height) - 1);
            const uint32_t *srcRow = s.pixels + sy * s.width;
            for (int dx = 0; dx < w; ++dx) {
                const int sx = std::min(int((dx + 0.5f) * s.width / w), int(s.width) - 1);
                dst[dy * w + dx] = srcRow[sx];
            }
        }
        fishCache[id] = {static_cast<uint8_t>(w), static_cast<uint8_t>(h), dst};
        offset += size_t(w) * size_t(h);
    }
    fishCacheReady = true;
}

void Scene::setPropSpriteCache(uint32_t *buffer, size_t capacityPixels) {
    propCacheReady = false;
    if (!buffer || capacityPixels < propSpriteCachePixels()) return;
    using namespace prop_sprites;
    const PropSprite *list[7] = {&cave, &grass_left, &grass_right, &waterweed, &clam_closed, &clam_open, &crab};
    size_t offset = 0;
    for (int i = 0; i < 7; ++i) {
        const size_t n = size_t(list[i]->width) * size_t(list[i]->height);
        std::copy_n(list[i]->pixels, n, buffer + offset);
        propCache[i] = {list[i]->width, list[i]->height, buffer + offset};
        offset += n;
    }
    propCacheReady = true;
}

void Scene::unlockCharm(uint8_t charmIndex) {
    if (charmIndex >= SeabedCharmCount) return;
    const uint8_t bit = static_cast<uint8_t>(1u << charmIndex);
    if (!(unlockedCharms & bit)) {
        unlockedCharms |= bit;
        wonderDirty = true;
    }
}

bool Scene::isCharmUnlocked(uint8_t charmIndex) const {
    return charmIndex < SeabedCharmCount && (unlockedCharms & (1u << charmIndex)) != 0;
}

bool Scene::equipCharm(uint8_t charmSlot) {
    if (charmSlot == 0) {
        if (equippedCharm != 0) {
            equippedCharm = 0;
            wonderDirty = true;
        }
        return true;
    }
    if (charmSlot > SeabedCharmCount || !isCharmUnlocked(charmSlot - 1)) return false;
    equippedCharm = charmSlot;
    wonderDirty = true;
    emitSound(SoundEvent::FishHappy);
    return true;
}

bool Scene::tapCave(float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y) || x < 0 || x >= W || y < 0 || y >= H) return false;
    if (caveDragged || caveSettling || !caveAtTouch(int(x), int(y))) return false;
    idleAttentionTimer = 0.0f;
    begAttentionIdx = -1;
    caveKnockBounce = 1.0f;
    emitSound(SoundEvent::CaveKnock);
    rippleX = float(caveX);
    rippleY = float(caveY - 4);
    rippleTime = 0.42f;
    spawnTrailDot(float(caveX - 10), float(caveY - 18), -6.0f, -14.0f, 3);
    spawnTrailDot(float(caveX + 8), float(caveY - 22), 5.0f, -16.0f, 2);
    // If a fish is resting inside the cave, it peeks its adorable head out to check who knocked!
    int resident = -1;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity == FishActivity::Hidden) { resident = i; break; }
    }
    if (resident >= 0) {
        cavePeekFishIdx = int8_t(resident);
        cavePeekSpecies = fish[resident].species;
        cavePeekUntil = time + 2.8f;
        // Keep this resident tucked inside the cave until it finishes peeking so it can NEVER clone itself!
        fish[resident].wakeTime = std::max(fish[resident].wakeTime, cavePeekUntil + 0.35f);
        addAffection(cavePeekSpecies, 2);
    } else {
        // Even if empty, gently invite the nearest swimming fish to drift over curiously!
        rallyX = float(caveX - 28);
        rallyY = float(caveY - 12);
        rallyUntil = time + 2.2f;
    }
    return true;
}

void Scene::setTheme(TankTheme t) {
    const uint8_t raw = static_cast<uint8_t>(t);
    tankTheme = raw < TankThemeCount ? t : TankTheme::Sunlit;
    cachedTheme = 255;
    ecoPreset = EcoPreset::Custom;
}

void Scene::cycleTheme() {
    const uint8_t next = (static_cast<uint8_t>(tankTheme) + 1) % TankThemeCount;
    setTheme(static_cast<TankTheme>(next));
    emitSound(SoundEvent::TapWater);
}

void Scene::startPomodoro(uint8_t minutes) {
    if (minutes == 0) { stopPomodoro(); return; }
    pomoIsShort = false;
    activePomoMinutes = minutes;
    pomoTotal = float(minutes) * 60.0f;
    pomoRemaining = pomoTotal;
    pomoBreakTotal = 0.0f;
    pomoBreakRemaining = 0.0f;
    pomoDoneUntil = 0.0f;
    shortDoneUntil = 0.0f;
    breakDoneUntil = -1.0f;
    emitSound(SoundEvent::TapWater);
}

void Scene::startShortTimer(uint8_t minutes) {
    if (minutes == 0) { stopPomodoro(); return; }
    pomoIsShort = true;
    activePomoMinutes = minutes;
    pomoTotal = float(minutes) * 60.0f;
    pomoRemaining = pomoTotal;
    pomoBreakTotal = 0.0f;
    pomoBreakRemaining = 0.0f;
    pomoDoneUntil = 0.0f;
    shortDoneUntil = 0.0f;
    breakDoneUntil = -1.0f;
    emitSound(SoundEvent::TapWater);
}

void Scene::stopPomodoro() {
    pomoTotal = 0.0f;
    pomoRemaining = 0.0f;
    pomoBreakTotal = 0.0f;
    pomoBreakRemaining = 0.0f;
    activePomoMinutes = 0;
    pomoIsShort = false;
}

uint16_t Scene::pomodoroRemainingSec() const {
    if (pomoRemaining <= 0.0f) return 0;
    return static_cast<uint16_t>(ceilf(pomoRemaining));
}

float Scene::pomodoroProgress() const {
    if (pomoTotal <= 0.0f || pomoRemaining <= 0.0f) return 0.0f;
    return clampf(1.0f - pomoRemaining / pomoTotal, 0.0f, 1.0f);
}

uint16_t Scene::pomodoroBreakRemainingSec() const {
    if (pomoBreakRemaining <= 0.0f) return 0;
    return static_cast<uint16_t>(ceilf(pomoBreakRemaining));
}

float Scene::pomodoroBreakProgress() const {
    if (pomoBreakTotal <= 0.0f || pomoBreakRemaining <= 0.0f) return 0.0f;
    return clampf(1.0f - pomoBreakRemaining / pomoBreakTotal, 0.0f, 1.0f);
}

void Scene::callFishToGlass(float x, float y) {
    photoRallyX = clampf(x, 42.0f, float(W - 42));
    photoRallyY = clampf(y, 52.0f, 178.0f);
    photoRallyUntil = time + 4.8f;
    photoShutterAt = time + 0.88f; // Cute Polaroid shutter fires once the fish gather in pose!
    ++photoCalls;
    rippleX = photoRallyX;
    rippleY = photoRallyY;
    rippleTime = 0.72f;
    emitSound(SoundEvent::GlassTap);
    spawnPopBurst(photoRallyX, photoRallyY, 2);
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity == FishActivity::Swim) {
            f.reactionUntil = std::max(f.reactionUntil, time + 2.0f);
            if (i % 2 == 0) spawnHeart(f.x, f.y - 12.0f);
        } else if (f.activity == FishActivity::PeekGrass) {
            f.wakeTime = std::min(f.wakeTime, time + 0.3f);
        }
    }
}

void Scene::onDeskKnock() {
    deskKnockUntil = time + 2.8f;
    rippleX = 160.0f;
    rippleY = 118.0f;
    rippleTime = 0.72f;
    emitSound(SoundEvent::GlassTap);
    spawnShockWave(160.0f, 118.0f, 44.0f, 0, 0.65f);
    spawnPopBurst(160.0f, 118.0f, 0);
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity == FishActivity::Swim) {
            f.zTarget = 0.92f; // Glide curiously forward to peek through the front glass!
            f.reactionUntil = std::max(f.reactionUntil, time + 2.2f);
            setFishMood(f, (i & 1) ? FishMood::Question : FishMood::Note, 1.9f);
        } else if (f.activity == FishActivity::PeekGrass) {
            f.wakeTime = std::min(f.wakeTime, time + 0.25f);
        }
    }
}

float Scene::snowglobeLift() const {
    if (time >= snowglobeUntil || time < snowglobeStart) return 0.0f;
    const float dur = std::max(0.1f, snowglobeUntil - snowglobeStart);
    const float frac = clampf((time - snowglobeStart) / dur, 0.0f, 1.0f);
    return sinf(frac * 3.14159265f);
}

void Scene::triggerSnowglobe() {
    snowglobeStart = time;
    snowglobeUntil = time + 6.5f;
    emitSound(SoundEvent::MermaidChime);
    spawnShockWave(160.0f, 120.0f, 88.0f, 1, 1.05f);
    for (int k = 0; k < 5; ++k) {
        spawnPopBurst(48.0f + k * 56.0f, 188.0f - (k % 2) * 18.0f, 2);
    }
    int rollers = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        f.reactionUntil = std::max(f.reactionUntil, time + 4.5f);
        setFishMood(f, (i % 2 == 0) ? FishMood::Question : FishMood::Note, 2.6f);
        if (rollers < 2 && f.quirk == FishQuirk::None) {
            f.quirk = FishQuirk::LoopRoll;
            f.quirkUntil = time + 1.35f;
            f.rollAngle = 0.0f;
            f.quirkMidFired = false;
            ++rollers;
        }
    }
}

bool Scene::tapWater(float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y) || x < 0 || x >= W || y < 0 || y >= H) return false;
    if (breathingActive()) {
        stopBreathingGuide();
        return true;
    }
    if (laserActive()) {
        moveLaserToy(x, y);
        return true;
    }
    if (shootingStarActive() && wishOnShootingStar(x, y)) return true;
    const float dx = x - lastWaterTapX, dy = y - lastWaterTapY;
    if (time - lastWaterTapTime <= 0.52f && dx * dx + dy * dy <= 38.0f * 38.0f) {
        lastWaterTapTime = -10.0f;
        callFishToGlass(x, y);
        return true;
    }
    lastWaterTapTime = time;
    lastWaterTapX = x;
    lastWaterTapY = y;
    return feed(x, y);
}

unsigned Scene::activeBabies() const {
    unsigned n = 0;
    for (const auto &b : babies) n += b.active;
    return n;
}

void Scene::syncBabies() {
    int slot = 0;
    for (int i = 0; i < activeFishCount && slot < MaxBabyFish; ++i) {
        const auto &parent = fish[i];
        if (affectionStars(parent.species) < 3) continue;
        auto &b = babies[slot];
        if (!b.active || b.species != parent.species || b.parentIdx != uint8_t(i)) {
            b.active = true;
            b.parentIdx = uint8_t(i);
            b.species = parent.species;
            const float back = parent.vx >= 0 ? -18.0f : 18.0f;
            b.x = clampf(parent.x + back, 20.0f, float(W - 20));
            b.y = clampf(parent.y + 5.0f, 38.0f, 190.0f);
            b.vx = parent.vx;
            b.phase = parent.phase + 1.4f;
            b.facing = b.vx >= 0 ? 1.0f : -1.0f;
        }
        ++slot;
    }
    for (; slot < MaxBabyFish; ++slot) babies[slot].active = false;
}

void Scene::stepBabies(float dt) {
    syncBabies();
    for (auto &b : babies) {
        if (!b.active) continue;
        if (b.parentIdx >= activeFishCount) { b.active = false; continue; }
        const auto &parent = fish[b.parentIdx];
        if (parent.activity != FishActivity::Swim) continue;
        const bool joinPet = time < parent.petBlissUntil && stirring;
        if (joinPet) {
            b.petJoinUntil = std::max(b.petJoinUntil, time + 1.2f);
            b.wandering = false;
        }
        // Mischievous baby fish occasionally wanders off to peek at Crab or Pearl Clam until Mom/Dad herds it back!
        if (b.wandering) {
            const float pdx = parent.x - b.x, pdy = parent.y - b.y;
            if (time >= b.wanderUntil || pdx * pdx + pdy * pdy < 26.0f * 26.0f) {
                b.wandering = false;
                if (pdx * pdx + pdy * pdy < 30.0f * 30.0f) {
                    spawnHeart((parent.x + b.x) * 0.5f, std::min(parent.y, b.y) - 10.0f);
                    setFishMood(fish[b.parentIdx], FishMood::Heart, 1.8f);
                    ++socialMoments;
                }
            }
        } else if (!quiet && !stirring && time > 22.0f && (random() % 1100) == 0 && fabsf(parent.x - crabX) > 48.0f) {
            b.wandering = true;
            b.wanderUntil = time + 5.0f;
            const bool toCrab = (random() & 1) == 0;
            b.wanderX = clampf(toCrab ? crabX : clamX, 34.0f, float(W - 34));
            b.wanderY = 178.0f;
            setFishMood(fish[b.parentIdx], FishMood::Surprised, 1.4f);
        }
        const float dir = parent.vx >= 0 ? 1.0f : -1.0f;
        const float tx = b.wandering ? b.wanderX
            : (time < b.petJoinUntil && stirring)
            ? clampf(stirX + (b.x >= stirX ? 14.0f : -14.0f), 20.0f, float(W - 20))
            : clampf(parent.x - dir * 19.0f, 20.0f, float(W - 20));
        const float ty = b.wandering ? b.wanderY
            : (time < b.petJoinUntil && stirring)
            ? clampf(stirY + 6.0f + sinf(time * 4.5f + b.phase) * 3.0f, 38.0f, 190.0f)
            : clampf(parent.y + 5.0f + sinf(time * 2.8f + b.phase) * 3.5f, 38.0f, 190.0f);
        const float desiredVx = clampf((tx - b.x) * 2.6f, -40.0f, 40.0f);
        b.vx += (desiredVx - b.vx) * std::min(1.0f, dt * 4.5f);
        b.x = clampf(b.x + b.vx * dt, 18.0f, float(W - 18));
        b.y = clampf(b.y + (ty - b.y) * std::min(1.0f, dt * 3.8f), 36.0f, 192.0f);
        b.phase += dt * (7.2f + fabsf(b.vx) * 0.14f);
        const float bTargetDir = b.vx >= 0.0f ? 1.0f : -1.0f;
        if (b.facing < bTargetDir) b.facing = std::min(bTargetDir, b.facing + dt * 13.0f);
        else if (b.facing > bTargetDir) b.facing = std::max(bTargetDir, b.facing - dt * 13.0f);
        // Cute baby fish occasionally does a goofy mini tail-chase spin!
        if (time < b.spinUntil) {
            const float pSpin = clampf((1.15f - (b.spinUntil - time)) / 1.15f, 0.0f, 1.0f);
            b.rollAngle = -(b.facing >= 0.0f ? 1.0f : -1.0f) * pSpin * 12.56637f;
            b.x = clampf(b.x + cosf(pSpin * 12.56637f) * 28.0f * dt, 18.0f, float(W - 18));
            b.y = clampf(b.y + sinf(pSpin * 12.56637f) * 22.0f * dt, 36.0f, 192.0f);
        } else {
            b.rollAngle = 0.0f;
            if (!quiet && time > 12.0f && (random() % 780) == 0) {
                b.spinUntil = time + 1.15f;
                spawnTrailDot(b.x, b.y - 4.0f, 0.0f, -14.0f, 1);
            }
        }
    }
}

bool Scene::replayWonder(uint8_t wonderSlot) {
    if (wonderSlot >= WonderKindCount || wonderCounts[wonderSlot] == 0) return false;
    return spawnWonder(static_cast<WonderType>(wonderSlot + 1));
}

void Scene::setAmbientMode(AmbientMode m) {
    const uint8_t raw = static_cast<uint8_t>(m);
    ambMode = raw <= 4 ? m : AmbientMode::OceanFlow;
    ecoPreset = EcoPreset::Custom;
}

void Scene::cycleAmbientMode() {
    ambMode = static_cast<AmbientMode>((static_cast<uint8_t>(ambMode) + 1) % 5);
    emitSound(SoundEvent::TapWater);
}

void Scene::setPureView(PureViewMode m) {
    const uint8_t raw = static_cast<uint8_t>(m);
    pureViewMode = raw <= 3 ? m : PureViewMode::Off;
    hudPeekUntil = 0.0f;
}

void Scene::cyclePureView() {
    // Natural cycle: Off -> ClockOnly -> BigClock (Desk/Bedside) -> FullClean -> Off
    pureViewMode = pureViewMode == PureViewMode::Off ? PureViewMode::ClockOnly
                 : pureViewMode == PureViewMode::ClockOnly ? PureViewMode::BigClock
                 : pureViewMode == PureViewMode::BigClock ? PureViewMode::FullClean
                 : PureViewMode::Off;
    hudPeekUntil = 0.0f;
    emitSound(SoundEvent::TapWater);
}

void Scene::togglePureViewQuick() {
    pureViewMode = (pureViewMode == PureViewMode::Off) ? PureViewMode::BigClock : PureViewMode::Off;
    hudPeekUntil = 0.0f;
    emitSound(SoundEvent::TapWater);
}

void Scene::peekHud(float sec) {
    if (sec > 0.0f) hudPeekUntil = std::max(hudPeekUntil, time + sec);
}

bool Scene::clockPillVisible() const {
    if (pureViewMode == PureViewMode::BigClock) return time < hudPeekUntil;
    if (pomodoroActive()) return true;
    if (!isBubbleClockShown()) return false;
    return pureViewMode != PureViewMode::FullClean || time < hudPeekUntil;
}

bool Scene::clamAtTouch(float x, float y) const {
    return x >= 0 && x < W && y >= 0 && y < H &&
           fabsf(x - clamX) <= 24.0f && y >= clamY - 38.0f && y <= clamY + 8.0f;
}

bool Scene::anemoneAtTouch(float x, float y) const {
    return x >= 0 && x < W && y >= 0 && y < H &&
           fabsf(x - anemoneX) <= 20.0f && y >= anemoneY - 24.0f && y <= anemoneY + 8.0f;
}

bool Scene::crabAtTouch(float x, float y) const {
    return x >= 0 && x < W && y >= 0 && y < H &&
           fabsf(x - crabX) <= 18.0f && y >= crabY - 22.0f && y <= crabY + 6.0f;
}

bool Scene::charmAtTouch(float x, float y) const {
    if (equippedCharm < 1 || equippedCharm > SeabedCharmCount) return false;
    return x >= 0 && x < W && y >= 0 && y < H &&
           fabsf(x - charmX) <= 16.0f && y >= charmY - 18.0f && y <= charmY + 12.0f;
}

bool Scene::tapCharm(float x, float y) {
    if (!charmAtTouch(x, y)) return false;
    idleAttentionTimer = 0.0f;
    begAttentionIdx = -1;
    rippleX = charmX;
    rippleY = charmY - 4.0f;
    rippleTime = 0.48f;
    charmAnimKind = equippedCharm;
    charmAnimAge = 0.0f;
    completeDailyGoal(DailyPlay);
    if (equippedCharm == 1) {
        // 1: Lucky Starfish -> cute sideways cartwheel roll across the sand!
        if (charmX > 248.0f) charmRollDir = -1;
        else if (charmX < 72.0f) charmRollDir = 1;
        else charmRollDir = -charmRollDir;
        spawnPopBurst(charmX, charmY - 6.0f, 0);
        spawnTrailDot(charmX, charmY - 4.0f, -charmRollDir * 10.0f, -12.0f, 2);
        emitSound(SoundEvent::FlipWhoosh);
    } else if (equippedCharm == 2) {
        // 2: Pink Scallop -> delicate shell chime + graceful spiral of 4 pink bubbles!
        spawnPopBurst(charmX, charmY - 8.0f, 0);
        for (int i = 0; i < 4; ++i) {
            spawnTrailDot(charmX + float(i - 1.5f) * 4.0f, charmY - 8.0f - i * 4.0f,
                          float(i - 1.5f) * 5.0f, -16.0f - i * 3.0f, (i & 1) ? 3 : 2);
        }
        spawnBigBubble(charmX, charmY - 12.0f, 6.2f, 0);
        emitSound(SoundEvent::MusicNote5);
    } else if (equippedCharm == 3) {
        // 3: Four-Leaf Lucky Clover -> emerald-gold luck aura + inspires a swimming fish to do a 360° flip!
        spawnShockWave(charmX, charmY - 4.0f, 34.0f, 0.72f, 1);
        for (int i = 0; i < 4; ++i) {
            spawnPetal(charmX + float(i - 1.5f) * 5.0f, charmY - 6.0f, float(i - 1.5f) * 8.0f, -14.0f, 1);
        }
        int pool[N]{};
        int cnt = 0;
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].activity == FishActivity::Swim && fish[i].puffHold <= 0.0f && !isPuffer(fish[i].species)) {
                pool[cnt++] = i;
            }
        }
        if (cnt > 0) {
            triggerFishTrick(FishQuirk::LoopRoll, pool[random() % cnt]);
        }
        emitSound(SoundEvent::LuckyPearl);
    } else {
        // 4: Mini Drift Bottle -> wobbles warmly and pops a random floating sticker mood!
        static constexpr FishMood stickers[4] = {FishMood::Heart, FishMood::Note, FishMood::Question, FishMood::Dizzy};
        charmBottleMood = stickers[random() % 4];
        spawnPopBurst(charmX, charmY - 12.0f, 2);
        spawnTrailDot(charmX, charmY - 14.0f, 0.0f, -15.0f, 2);
        emitSound(SoundEvent::BottleOpen);
    }
    return true;
}

bool Scene::triggerMusicBubbles() {
    clamOpenUntil = time + ClamOpenDuration + 2.0f;
    clamBounce = 1.0f;
    ++clamOpens;
    if (clamOpens >= 3) unlockCharm(1);
    musicNotesHit = 0;
    musicSessionUntil = time + 11.0f;
    bool lucky = false;
    if ((calDate.valid() && lastPearlDateCode != calDate.code()) || (!calDate.valid() && !dailyPearlClaimed)) {
        dailyPearlClaimed = true;
        if (calDate.valid()) { lastPearlDateCode = calDate.code(); lastPearlDirty = true; }
        luckyPearlFortune = uint8_t((calDate.valid() ? (calDate.day + calDate.month) : random()) & 3);
        luckyPearlBannerUntil = time + 4.8f;
        luckyPearlOrbAge = 0.0f;
        lucky = true;
        spawnPopBurst(clamX, clamY - 22.0f, 0);
        for (int i = 0; i < activeFishCount; ++i) {
            addAffection(fish[i].species, 4);
            if (fish[i].activity == FishActivity::Swim) setFishMood(fish[i], FishMood::Heart, 2.0f);
        }
    }
    emitSound(lucky ? SoundEvent::LuckyPearl : SoundEvent::ClamOpen);
    rippleX = clamX;
    rippleY = clamY - 16.0f;
    rippleTime = 0.55f;
    // Release 8 rainbow pentatonic musical bubbles (Do Re Mi Sol La Do' Re' Mi')!
    for (int i = 0; i < 8; ++i) {
        const float bx = clampf(44.0f + i * 33.0f + float(int(random() % 9) - 4), 24.0f, float(W - 24));
        const float by = 198.0f - (i % 3) * 14.0f;
        spawnBigBubble(bx, by, 7.2f, uint8_t(i % 3), int8_t(i));
    }
    return true;
}

void Scene::setHydrateMinutes(uint8_t mins) {
    hydrateIntervalMin = (mins == 45 || mins == 60) ? mins : 0;
    if (hydrateIntervalMin == 0) {
        hydratePrompt = false;
        hydrateFishIdx = -1;
        hydrateElapsed = 0.0f;
    }
}

void Scene::cycleHydrateMinutes() {
    if (hydrateIntervalMin == 0) setHydrateMinutes(45);
    else if (hydrateIntervalMin == 45) setHydrateMinutes(60);
    else setHydrateMinutes(0);
}

void Scene::triggerHydrateReminder() {
    int bestIdx = -1, bestScore = -1;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity != FishActivity::Swim) continue;
        const int sc = int(affection[fish[i].species]) + (fish[i].species == 20 || fish[i].species == 17 ? 15 : 0);
        if (sc > bestScore) { bestScore = sc; bestIdx = i; }
    }
    if (bestIdx < 0 && activeFishCount > 0) bestIdx = 0;
    if (bestIdx < 0) return;
    hydratePrompt = true;
    hydrateFishIdx = int8_t(bestIdx);
    hydratePromptAge = 0.0f;
    hydrateElapsed = 0.0f;
    fish[bestIdx].reactionUntil = std::max(fish[bestIdx].reactionUntil, time + 2.0f);
    emitSound(SoundEvent::HydrateCue);
}

bool Scene::tapHydratePrompt(float x, float y) {
    if (!hydratePrompt || hydrateFishIdx < 0 || hydrateFishIdx >= activeFishCount) return false;
    const auto &f = fish[hydrateFishIdx];
    const float dx = x - f.x;
    const float dy = y - (f.y - 14.0f);
    if (dx * dx + dy * dy > 42.0f * 42.0f) return false;
    hydratePrompt = false;
    hydrateFishIdx = -1;
    hydrateElapsed = 0.0f;
    hydrateDoneUntil = time + 4.0f;
    rippleX = f.x;
    rippleY = f.y;
    rippleTime = 0.52f;
    spawnPopBurst(f.x, f.y - 16.0f, 1);
    for (int i = 0; i < activeFishCount; ++i) {
        addAffection(fish[i].species, 3);
        if (fish[i].activity == FishActivity::Swim) {
            fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 2.2f);
            setFishMood(fish[i], FishMood::Heart, 2.0f);
            if (i % 2 == 0) spawnHeart(fish[i].x, fish[i].y - 12.0f);
        }
    }
    emitSound(SoundEvent::FishHappy);
    return true;
}

void Scene::setNetworkInfo(const char *ssid, int syncMinutes) {
    if (ssid && ssid[0]) {
        size_t n = 0;
        while (ssid[n] && n < sizeof(netSsid) - 1) {
            netSsid[n] = (ssid[n] >= 32 && ssid[n] <= 126) ? ssid[n] : '?';
            ++n;
        }
        netSsid[n] = '\0';
    } else {
        netSsid[0] = '\0';
    }
    if (syncMinutes >= 0 && syncMinutes < 1440) lastSyncMin = static_cast<int16_t>(syncMinutes);
}

float Scene::speciesHunger(unsigned id) const {
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].species == id) return fish[i].hunger;
    }
    return -1.0f;
}

void Scene::setDigestStamp(uint32_t dateCode, int16_t clockMinutes) {
    lastDigestDateCode = dateCode;
    lastDigestMin = (clockMinutes >= 0 && clockMinutes < 1440) ? clockMinutes : -1;
}

bool Scene::tankHasHungryFish() const {
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].hunger >= 0.72f) return true;
    }
    return false;
}

unsigned Scene::crownedFishCount() const {
    unsigned c = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        if (affectionStars(fish[i].species) >= 3) ++c;
    }
    return c;
}

float Scene::pickGardenEelColonyX(float oldBaseX) {
    float bestX = clampf(oldBaseX > 160.0f ? 96.0f : 224.0f, 46.0f, 274.0f);
    float bestScore = -1e9f;
    for (int tries = 0; tries < 20; ++tries) {
        const float cand = 46.0f + float(random() % 229);
        const float dOld = fabsf(cand - oldBaseX);
        if (dOld < 46.0f) continue;
        const float dCave = fabsf(cand - float(caveX));
        const float dClam = fabsf(cand - clamX);
        const float dAnem = fabsf(cand - anemoneX);
        const float minClear = std::min(dCave - 16.0f, std::min(dClam, dAnem));
        // Add random jitter so garden eels genuinely roam across varied sandy spots rather than oscillating!
        const float score = std::min(minClear, 44.0f) + float(random() % 34);
        if (score > bestScore) { bestScore = score; bestX = cand; }
    }
    return clampf(bestX, 46.0f, 274.0f);
}

void Scene::triggerGardenEelRelocate() {
    const float newBase = pickGardenEelColonyX(eels[1].x);
    for (int ei = 0; ei < GardenEelCount; ++ei) {
        eels[ei].hideUntil = std::max(eels[ei].hideUntil, time + 2.2f + ei * 0.24f);
        eels[ei].pendingRelocate = true;
        eels[ei].targetX = clampf(newBase + float(ei - 1) * 9.0f, 36.0f, float(W - 36));
        spawnTrailDot(eels[ei].x, eels[ei].y - 3.0f, float(ei - 1) * 4.0f, -10.0f, 2);
    }
    nextEelRelocateAt = time + 26.0f + float(random() % 18);
}

bool Scene::gardenEelAtTouch(float x, float y) const {
    if (!std::isfinite(x) || !std::isfinite(y) || x < 0 || x >= W || y < 0 || y >= H) return false;
    for (const auto &e : eels) {
        if (e.retract > 0.78f) continue;
        const float dx = x - e.x, dy = y - (e.y - e.maxH * 0.55f);
        if (fabsf(dx) <= 26.0f && fabsf(dy) <= 24.0f) return true;
    }
    return false;
}

bool Scene::tapGardenEels(float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y) || x < 0 || x >= W || y < 0 || y >= H) return false;
    bool nearEel = false;
    for (const auto &e : eels) {
        if (e.retract > 0.78f) continue;
        const float dx = x - e.x, dy = y - (e.y - e.maxH * 0.55f);
        if (dx * dx + dy * dy <= 30.0f * 30.0f) { nearEel = true; break; }
    }
    if (!nearEel) return false;
    // Always burrow down & tunnel to a fresh random sandy clearing whenever tapped!
    const float newBase = pickGardenEelColonyX(eels[1].x);
    for (int ei = 0; ei < GardenEelCount; ++ei) {
        eels[ei].hideUntil = std::max(eels[ei].hideUntil, time + 1.9f + ei * 0.24f);
        eels[ei].pendingRelocate = true;
        eels[ei].targetX = clampf(newBase + float(ei - 1) * 9.0f, 36.0f, float(W - 36));
        spawnTrailDot(eels[ei].x, eels[ei].y - 4.0f, float(ei - 1) * 6.0f, -13.0f, 2);
    }
    nextEelRelocateAt = time + 26.0f + float(random() % 18);
    rippleX = eels[1].x;
    rippleY = eels[1].y - 10.0f;
    rippleTime = 0.42f;
    completeDailyGoal(DailyPlay);
    emitSound(SoundEvent::CrabShy);
    return true;
}

void Scene::setGlassMistEnabled(bool enabled) {
    glassMistEnabled = enabled;
    if (!enabled) {
        for (auto &m : mist) m.density = 0.0f;
    }
}

bool Scene::glassMistActive() const {
    for (const auto &m : mist) {
        if (m.density > 0.05f) return true;
    }
    return false;
}

void Scene::spawnGlassMist() {
    if (!glassMistEnabled) return;
    mist[0].density = 0.85f;
    mist[1].density = 0.78f;
    nextMistIn = 960.0f + float(random() % 240);
}

bool Scene::wipeMist(float x, float y) {
    if (!glassMistEnabled || !glassMistActive()) return false;
    bool wiped = false;
    for (auto &m : mist) {
        if (m.density <= 0.02f) continue;
        const float dx = (x - m.x) / (m.rx + 12.0f);
        const float dy = (y - m.y) / (m.ry + 12.0f);
        if (dx * dx + dy * dy <= 1.0f) {
            m.density = std::max(0.0f, m.density - 0.34f);
            wiped = true;
            spawnTrailDot(x, y, float(int(random() % 15) - 7), -14.0f, 2);
        }
    }
    if (!wiped) return false;
    idleAttentionTimer = 0.0f;
    begAttentionIdx = -1;
    if (time >= mistWipeSfxUntil) {
        mistWipeSfxUntil = time + 0.16f;
        emitSound(SoundEvent::MistWipe);
    }
    if (!glassMistActive()) {
        // Crystal-clear glass reward: sparkles, hearts, whole-tank cheer (+3 affection) & faster wonder arrival!
        ++mistCleans;
        mistCleanUntil = time + 3.6f;
        mistBonusUntil = time + 120.0f;
        nextWonderIn = std::min(nextWonderIn, 18.0f);
        nextMistIn = 960.0f + float(random() % 240);
        completeDailyGoal(DailyPlay);
        emitSound(SoundEvent::ChimeBell);
        for (int i = 0; i < 3; ++i) {
            spawnPopBurst(72.0f + i * 88.0f, 88.0f + (i % 2) * 18.0f, uint8_t(i));
        }
        // v11.0: Freshly wiped glass leaves 2 sparkling gravity-sliding dewdrops!
        spawnGlassDewdrop(92.0f, 44.0f);
        spawnGlassDewdrop(226.0f, 52.0f);
        for (int i = 0; i < activeFishCount; ++i) {
            addAffection(fish[i].species, 3);
            if (fish[i].activity == FishActivity::Swim) {
                fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 2.4f);
                setFishMood(fish[i], FishMood::Note, 2.2f);
                if (i % 2 == 0) spawnHeart(fish[i].x, fish[i].y - 14.0f);
            }
        }
    }
    return true;
}

bool Scene::gardenEelsHidden() const {
    for (const auto &e : eels) {
        if (e.retract > 0.5f) return true;
    }
    return false;
}

void Scene::spawnInkPuff(float x, float y) {
    InkPuff *slot = &inkPuffs[0];
    for (auto &p : inkPuffs) {
        if (!p.active) { slot = &p; break; }
        if (p.age > slot->age) slot = &p;
    }
    *slot = {x, y, 0.0f, true};
}

void Scene::setFishMood(Fish &f, FishMood m, float duration) {
    f.mood = m;
    f.moodUntil = time + duration;
}

void Scene::spawnShockWave(float x, float y, float maxRadius, float duration, uint8_t style) {
    ShockWave *slot = &shockWaves[0];
    for (auto &w : shockWaves) {
        if (!w.active) { slot = &w; break; }
        if (w.age > slot->age) slot = &w;
    }
    *slot = {x, y, 0.0f, duration, maxRadius, style, true};
}

void Scene::spawnBubbleRing(float x, float y, float vx) {
    BubbleRing *slot = &bubbleRings[0];
    for (auto &r : bubbleRings) {
        if (!r.active) { slot = &r; break; }
        if (r.age > slot->age) slot = &r;
    }
    *slot = {clampf(x, 26.0f, float(W - 26)), clampf(y, 52.0f, 182.0f), vx, 7.0f, 0.0f, true};
}

void Scene::spawnPetal(float x, float y, float vx, float vy, uint8_t kind) {
    PetalSpark *slot = &petals[0];
    for (auto &pt : petals) {
        if (!pt.active) { slot = &pt; break; }
        if (pt.age > slot->age) slot = &pt;
    }
    *slot = {x, y, vx, vy, 0.0f, kind, true};
}

void Scene::spawnMiniRipple(float x, float y) {
    MiniRipple *slot = &miniRipples[0];
    for (auto &mr : miniRipples) {
        if (!mr.active) { slot = &mr; break; }
        if (mr.age > slot->age) slot = &mr;
    }
    *slot = {clampf(x, 16.0f, float(W - 16)), clampf(y, 26.0f, 44.0f), 0.0f, true};
}

unsigned Scene::activeMiniRipples() const {
    unsigned c = 0;
    for (const auto &mr : miniRipples) c += mr.active;
    return c;
}

void Scene::spawnBioGlow(float x, float y, float vx, float vy) {
    BioGlow *slot = &bioGlows[0];
    for (auto &bg : bioGlows) {
        if (!bg.active) { slot = &bg; break; }
        if (bg.age > slot->age) slot = &bg;
    }
    *slot = {clampf(x, 8.0f, float(W - 8)), clampf(y, 26.0f, 206.0f), vx, vy, 0.0f, true};
}

unsigned Scene::activeBioGlows() const {
    unsigned c = 0;
    for (const auto &bg : bioGlows) c += bg.active;
    return c;
}

bool Scene::triggerGlassPeek(int fishIdx) {
    int chosen = -1;
    if (fishIdx >= 0 && fishIdx < activeFishCount && fish[fishIdx].activity == FishActivity::Swim) {
        chosen = fishIdx;
    } else {
        uint8_t bestScore = 0;
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].activity != FishActivity::Swim || fish[i].puffHold > 0.0f) continue;
            if (time < fish[i].glassPeekUntil) return false;
            const uint8_t sc = uint8_t(affection[fish[i].species] + (random() % 35));
            if (chosen < 0 || sc > bestScore) { bestScore = sc; chosen = i; }
        }
    }
    if (chosen < 0) return false;
    auto &f = fish[chosen];
    f.glassPeekUntil = time + 3.4f;
    f.quirkAnchorX = clampf(112.0f + float(random() % 96), 108.0f, 212.0f);
    f.quirkAnchorY = clampf(94.0f + float(random() % 38), 92.0f, 134.0f);
    setFishMood(f, affectionStars(f.species) >= 2 ? FishMood::Heart : FishMood::Question, 2.2f);
    return true;
}

bool Scene::triggerFishLoopRoll(int fishIdx) {
    return triggerFishTrick(FishQuirk::LoopRoll, fishIdx);
}

bool Scene::triggerFishTrick(FishQuirk trick, int fishIdx) {
    int chosen = -1;
    if (fishIdx >= 0 && fishIdx < activeFishCount && fish[fishIdx].activity == FishActivity::Swim) {
        chosen = fishIdx;
    } else {
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].activity == FishActivity::Swim && fish[i].puffHold <= 0.0f) {
                chosen = i;
                break;
            }
        }
    }
    if (chosen < 0) return false;
    auto &f = fish[chosen];
    const float fDir = f.facing >= 0.0f ? 1.0f : -1.0f;
    f.quirkMidFired = false;
    switch (trick) {
        case FishQuirk::LoopRoll:
            f.quirk = FishQuirk::LoopRoll;
            f.quirkUntil = time + 1.15f;
            f.quirkAnchorX = clampf(f.x, 42.0f, float(W - 42));
            f.quirkAnchorY = clampf(f.y, 62.0f, 166.0f);
            f.rollAngle = 0.02f * fDir;
            f.reactionUntil = std::max(f.reactionUntil, time + 1.6f);
            setFishMood(f, FishMood::Note, 1.6f);
            spawnPopBurst(f.x, f.y - 6.0f, 0);
            return true;
        case FishQuirk::TailChase:
            f.quirk = FishQuirk::TailChase;
            f.quirkUntil = time + 1.55f;
            f.quirkAnchorX = clampf(f.x, 36.0f, float(W - 36));
            f.quirkAnchorY = clampf(f.y, 52.0f, 174.0f);
            f.rollAngle = 0.02f * fDir;
            setFishMood(f, FishMood::Note, 1.4f);
            return true;
        case FishQuirk::BellyFloat:
            f.quirk = FishQuirk::BellyFloat;
            f.quirkUntil = time + 2.10f;
            f.quirkAnchorX = f.x;
            f.quirkAnchorY = clampf(f.y, 52.0f, 168.0f);
            f.vx *= 0.25f;
            f.vy = -3.0f;
            f.rollAngle = 0.02f * fDir;
            setFishMood(f, FishMood::Note, 2.1f);
            return true;
        case FishQuirk::YawnStretch:
            f.quirk = FishQuirk::YawnStretch;
            f.quirkUntil = time + 0.95f;
            f.vx *= 0.25f;
            f.vy = 0.0f;
            return true;
        case FishQuirk::ChaseOwnBubble:
            f.quirk = FishQuirk::ChaseOwnBubble;
            f.quirkUntil = time + 2.25f;
            f.quirkAnchorX = clampf(f.x + fDir * 19.0f, 26.0f, float(W - 26));
            f.quirkAnchorY = clampf(f.y - 2.0f, 52.0f, 178.0f);
            f.vx *= 0.30f;
            spawnTrailDot(f.x + fDir * 11.0f, f.y - 2.0f, fDir * 7.0f, -9.0f, 2);
            return true;
        default:
            return false;
    }
}

bool Scene::anyFishInQuirk(FishQuirk q) const {
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity == FishActivity::Swim && fish[i].quirk == q) return true;
    }
    return false;
}

unsigned Scene::activeKeepyBalls() const {
    unsigned c = 0;
    for (const auto &b : bigBubbles) c += (b.active && b.keepyBall);
    return c;
}

bool Scene::nudgeBubble(float x, float y, float vx, float vy) {
    if (!isfinite(x) || !isfinite(y) || x < 0 || x >= W || y < 0 || y >= H) return false;
    int best = -1;
    float bestD2 = 1e9f;
    for (int i = 0; i < BigBubbleCapacity; ++i) {
        const auto &b = bigBubbles[i];
        if (!b.active || b.note >= 0) continue;
        const float dx = x - b.x, dy = y - b.y;
        const float reach = b.r + 16.0f;
        const float d2 = dx * dx + dy * dy;
        if (d2 <= reach * reach && d2 < bestD2) {
            best = i;
            bestD2 = d2;
        }
    }
    if (best < 0) return false;
    auto &b = bigBubbles[best];
    b.keepyBall = true;
    b.r = std::max(b.r, 7.2f);
    b.vx = clampf(vx * 0.78f, -54.0f, 54.0f);
    if (fabsf(b.vx) < 16.0f) b.vx = (vx >= 0.0f ? 22.0f : -22.0f);
    b.vy = clampf(vy * 0.35f - 14.0f, -34.0f, -6.0f);
    b.bounceCooldown = time + 0.30f;
    spawnTrailDot(b.x, b.y, -b.vx * 0.15f, -10.0f, 2);
    emitSound(SoundEvent::TapWater);
    return true;
}

bool Scene::triggerSocialDrama(uint8_t kind) {
    int swimIdx[N]{};
    int swimCount = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity == FishActivity::Swim && fish[i].puffHold <= 0.0f) {
            swimIdx[swimCount++] = i;
        }
    }
    if (kind == 0) {
        // 0: Conga-Line Follow Train (3-4 fish snaking smoothly nose-to-tail!)
        if (swimCount < 3) return false;
        const int leader = swimIdx[0];
        fish[leader].quirk = FishQuirk::DiscusParade;
        fish[leader].quirkUntil = time + 5.4f;
        fish[leader].vx = (fish[leader].x > float(W / 2)) ? -26.0f : 26.0f;
        setFishMood(fish[leader], FishMood::Note, 2.2f);
        const int cars = std::min(swimCount, 4);
        for (int c = 1; c < cars; ++c) {
            auto &car = fish[swimIdx[c]];
            car.quirk = FishQuirk::TrainFollow;
            car.quirkUntil = time + 5.4f;
            car.buddyIndex = static_cast<int8_t>(swimIdx[c - 1]);
            setFishMood(car, FishMood::Note, 1.8f);
        }
        ++socialMoments;
        return true;
    }
    if (kind == 1) {
        // 1: Playful Tag Chase (runner weaves around water plants; chaser tags & swaps roles!)
        if (swimCount < 2) return false;
        const int rIdx = swimIdx[0], cIdx = swimIdx[1];
        auto &runner = fish[rIdx];
        auto &chaser = fish[cIdx];
        runner.quirk = FishQuirk::TagRunner;
        chaser.quirk = FishQuirk::TagChaser;
        runner.quirkUntil = chaser.quirkUntil = time + 5.2f;
        runner.buddyIndex = static_cast<int8_t>(cIdx);
        chaser.buddyIndex = static_cast<int8_t>(rIdx);
        runner.quirkMidFired = chaser.quirkMidFired = false;
        setFishMood(runner, FishMood::Note, 1.6f);
        setFishMood(chaser, FishMood::Note, 1.6f);
        ++socialMoments;
        return true;
    }
    if (kind == 2) {
        // 2: Nose-to-Nose Territorial Squabble (freeze facing each other with comic 💢 + clash spark!)
        if (swimCount < 2) return false;
        const int aIdx = swimIdx[0], bIdx = swimIdx[1];
        auto &a = fish[aIdx], &b = fish[bIdx];
        a.quirk = b.quirk = FishQuirk::Squabble;
        a.quirkUntil = b.quirkUntil = time + 1.55f;
        a.buddyIndex = static_cast<int8_t>(bIdx);
        b.buddyIndex = static_cast<int8_t>(aIdx);
        a.quirkMidFired = b.quirkMidFired = false;
        const float midX = clampf((a.x + b.x) * 0.5f, 52.0f, float(W - 52));
        const float midY = clampf((a.y + b.y) * 0.5f, 58.0f, 166.0f);
        const bool aLeft = a.x <= b.x;
        a.quirkAnchorX = midX + (aLeft ? -16.0f : 16.0f);
        b.quirkAnchorX = midX + (aLeft ? 16.0f : -16.0f);
        a.quirkAnchorY = b.quirkAnchorY = midY;
        setFishMood(a, FishMood::Grumpy, 1.6f);
        setFishMood(b, FishMood::Grumpy, 1.6f);
        ++socialMoments;
        return true;
    }
    if (kind == 3) {
        // 3: Curious Fish Teases Sand Crab -> Crab snaps both claws -> startled upward hop!
        if (swimCount < 1) return false;
        int chosen = swimIdx[0];
        for (int k = 0; k < swimCount; ++k) {
            const uint8_t sp = fish[swimIdx[k]].species;
            if (sp == 18 || sp == 4 || sp == 16 || sp == 5 || sp == 3) { chosen = swimIdx[k]; break; }
        }
        auto &f = fish[chosen];
        f.quirk = FishQuirk::CrabTease;
        f.quirkUntil = time + 3.2f;
        f.quirkMidFired = false;
        setFishMood(f, FishMood::Question, 1.6f);
        return true;
    }
    if (kind == 4) {
        // 4: Mischievous 3-star Baby Fish wanders off to inspect Crab/Clam -> Parent rescues!
        syncBabies();
        for (auto &b : babies) {
            if (!b.active || b.parentIdx >= activeFishCount) continue;
            if (fish[b.parentIdx].activity != FishActivity::Swim) continue;
            b.wandering = true;
            b.wanderUntil = time + 5.2f;
            b.wanderX = clampf(crabX, 34.0f, float(W - 34));
            b.wanderY = 178.0f;
            setFishMood(fish[b.parentIdx], FishMood::Surprised, 1.6f);
            return true;
        }
        return false;
    }
    if (kind == 5) {
        // 5: Playful Water-Plant Weave (threads through tall ribbon kelp making stems sway!)
        if (swimCount < 1) return false;
        auto &f = fish[swimIdx[0]];
        const int wp = fabsf(f.x - float(waterPlantX[0])) < fabsf(f.x - float(waterPlantX[1])) ? 0 : 1;
        f.quirk = FishQuirk::PlantWeave;
        f.quirkUntil = time + 2.4f;
        f.quirkAnchorX = float(waterPlantX[wp]);
        f.quirkAnchorY = clampf(waterPlantY[wp] - 54.0f, 74.0f, 154.0f);
        setFishMood(f, FishMood::Note, 1.6f);
        return true;
    }
    return false;
}

unsigned Scene::activeShockWaves() const {
    unsigned c = 0;
    for (const auto &w : shockWaves) c += w.active;
    return c;
}

unsigned Scene::activeBubbleRings() const {
    unsigned c = 0;
    for (const auto &r : bubbleRings) c += r.active;
    return c;
}

void Scene::triggerPufferBlast(int pufferIdx) {
    if (pufferIdx < 0 || pufferIdx >= activeFishCount) return;
    auto &puffer = fish[pufferIdx];
    const float dir = puffer.vx >= 0 ? 1.0f : -1.0f;
    puffer.puffBlastAt = 0.0f;
    puffer.puffLevel = 2;
    puffer.puff = std::max(puffer.puff, 1.50f);
    puffer.puffHold = 0.0f;
    puffer.puffJetUntil = time + 1.35f;
    puffer.dizzyUntil = time + 2.85f;
    puffer.reactionUntil = time + 2.2f;
    puffer.vx = -dir * 82.0f;
    puffer.vy = -16.0f;
    setFishMood(puffer, FishMood::Dizzy, 2.85f);

    // Big comical underwater shockwave rings + radial burst of playful bubbles & sparkles!
    spawnShockWave(puffer.x, puffer.y, 76.0f, 0.72f, 0);
    spawnShockWave(puffer.x, puffer.y, 44.0f, 0.48f, 0);
    for (int i = 0; i < 6; ++i) {
        const float a = i * 1.0471975f + 0.3f;
        spawnBigBubble(clampf(puffer.x + cosf(a) * 18.0f, 20.0f, float(W - 20)),
                       clampf(puffer.y + sinf(a) * 14.0f, 44.0f, 195.0f),
                       5.2f + float(i % 3) * 1.1f, uint8_t(i % 3));
        spawnTrailDot(puffer.x + cosf(a) * 14.0f, puffer.y + sinf(a) * 12.0f,
                      cosf(a) * 26.0f, sinf(a) * 18.0f - 10.0f, 3);
    }
    spawnPopBurst(puffer.x, puffer.y, 0);
    spawnPopBurst(puffer.x + 14.0f, puffer.y - 10.0f, 1);
    spawnPopBurst(puffer.x - 14.0f, puffer.y + 8.0f, 2);

    // Subtle water surface jolt + gentle comical knockback on nearby swimming fish!
    disturbance = std::max(disturbance, 0.22f);
    sloshVelocity += -dir * 32.0f;
    for (int j = 0; j < activeFishCount; ++j) {
        if (j == pufferIdx) continue;
        auto &other = fish[j];
        if (other.activity != FishActivity::Swim) continue;
        const float dx = other.x - puffer.x;
        const float dy = other.y - puffer.y;
        const float d2 = dx * dx + dy * dy;
        if (d2 < 96.0f * 96.0f) {
            const float d = std::max(6.0f, sqrtf(d2));
            const float falloff = 1.0f - d / 96.0f;
            other.vx += (dx / d) * (34.0f + 42.0f * falloff);
            other.vy += (dy / d) * (18.0f + 20.0f * falloff) - 8.0f;
            other.scareUntil = std::max(other.scareUntil, time + 1.15f);
            setFishMood(other, FishMood::Surprised, 1.65f);
            // Chain-reaction surprise puff if another puffer is right next door!
            if (isPuffer(other.species) && other.puff < 0.2f && d < 66.0f) {
                other.puffLevel = 1;
                other.puff = 0.22f;
                other.puffHold = 1.8f;
            }
        }
    }
    emitSound(SoundEvent::PufferBlast);
}

bool Scene::tapAnemone(float x, float y) {
    if (!anemoneAtTouch(x, y)) return false;
    anemoneBounce = 1.0f;
    ++anemoneTaps;
    completeDailyGoal(DailyPlay);
    rippleX = anemoneX;
    rippleY = anemoneY - 12.0f;
    rippleTime = 0.42f;
    emitSound(SoundEvent::TapWater);
    for (int i = 0; i < 3; ++i) {
        spawnTrailDot(anemoneX + (i - 1) * 7.0f, anemoneY - 16.0f - i * 3.0f, (i - 1) * 5.0f, -15.0f, 3);
    }
    // Invite any Clownfish (species 3) in the tank to swim happily over to cuddle the anemone!
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].species == 3 && fish[i].activity == FishActivity::Swim) {
            fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 2.4f);
            fish[i].vx = (anemoneX >= fish[i].x ? 26.0f : -26.0f);
            spawnHeart(fish[i].x, fish[i].y - 12.0f);
            rallyX = anemoneX;
            rallyY = anemoneY - 24.0f;
            rallyUntil = time + 3.2f;
        }
    }
    return true;
}

static uint32_t dateCodeToJulianDay(uint32_t code) {
    const int y = int(code / 10000u);
    const int m = int((code / 100u) % 100u);
    const int d = int(code % 100u);
    if (y < 2000 || m < 1 || m > 12 || d < 1 || d > 31) return 0;
    const int a = (14 - m) / 12;
    const int yy = y + 4800 - a;
    const int mm = m + 12 * a - 3;
    return uint32_t(d + (153 * mm + 2) / 5 + 365 * yy + yy / 4 - yy / 100 + yy / 400 - 32045);
}

void Scene::syncOfflineDigestion() {
    if (!calDate.valid() || clockMin < 0) return;
    const uint32_t code = calDate.code();
    if (lastDigestDateCode == 0 || lastDigestMin < 0) {
        lastDigestDateCode = code;
        lastDigestMin = static_cast<int16_t>(clockMin);
        digestStampDirty = true;
        return;
    }
    const uint32_t j0 = dateCodeToJulianDay(lastDigestDateCode);
    const uint32_t j1 = dateCodeToJulianDay(code);
    if (j0 == 0 || j1 == 0) return;
    const int32_t dayDiff = int32_t(j1) - int32_t(j0);
    const int32_t deltaMin = dayDiff * 1440 + (clockMin - int32_t(lastDigestMin));
    if (deltaMin >= 5 && deltaMin <= 2880) {
        // Gentle resting metabolism while powered off or screen-sleeping (45% of awake rate, capped at 0.86
        // so fish greet you eagerly hungry without ever stripping crowns during same-day breaks!).
        const float baseOffline = float(deltaMin) * 60.0f * 0.00034f * 0.45f;
        for (int i = 0; i < activeFishCount; ++i) {
            const float add = baseOffline * species[fish[i].species].digestRate;
            fish[i].hunger = std::max(fish[i].hunger, std::min(0.86f, fish[i].hunger + add));
        }
    }
    if (deltaMin != 0) {
        lastDigestDateCode = code;
        lastDigestMin = static_cast<int16_t>(clockMin);
        digestStampDirty = true;
    }
}

void Scene::applyCalendarDate(const CalendarDate &date) {
    if (!date.valid()) return;
    calDate = date;
    const uint32_t code = date.code();
    if (lastDateCode == 0) {
        lastDateCode = code;
        if (companionDays == 0) companionDays = 1;
        statsDirty = true;
    } else if (code > lastDateCode) {
        const uint32_t dj0 = dateCodeToJulianDay(lastDateCode);
        const uint32_t dj1 = dateCodeToJulianDay(code);
        if (dj0 > 0 && dj1 > dj0) {
            offlineDaysGap = static_cast<uint16_t>(std::min<uint32_t>(999u, dj1 - dj0));
            if (offlineDaysGap >= 2) reunionGreeted = false;
        }
        lastDateCode = code;
        if (companionDays < 36500) ++companionDays;
        statsDirty = true;
        checkMilestoneBadges();
    }
    // Gentle multi-day neglect check: if 2+ real calendar days passed without feeding,
    // crowned besties softly lose some affection (down to 1-star floor 20) & swim eagerly to glass!
    if (lastFedDateCode == 0) {
        lastFedDateCode = code;
        lastFedDirty = true;
    } else if (code > lastFedDateCode) {
        const uint32_t j0 = dateCodeToJulianDay(lastFedDateCode);
        const uint32_t j1 = dateCodeToJulianDay(code);
        if (j0 > 0 && j1 > j0 + 1) {
            const uint32_t gapDays = j1 - j0;
            const uint8_t penalty = static_cast<uint8_t>(std::min<uint32_t>(55u, (gapDays - 1u) * 8u));
            for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
                if (affection[sp] > 20) decayAffection(sp, penalty, 20);
            }
            for (int i = 0; i < activeFishCount; ++i) {
                fish[i].hunger = std::max(fish[i].hunger, 0.84f);
            }
            syncBabies();
            lastFedDateCode = code;
            lastFedDirty = true;
        }
    }
    if (dailyGoalDateCode != 0 && code != dailyGoalDateCode) {
        dailyGoalDateCode = code;
        dailyGoals = 0;
        dailyGoalsDirty = true;
    } else if (dailyGoalDateCode == 0) {
        dailyGoalDateCode = code;
    }
    syncOfflineDigestion();
}

bool Scene::isPinned(unsigned id) const {
    return id < TotalSpeciesCount && (pinnedSpeciesMask & (1u << id)) != 0;
}

bool Scene::togglePinned(unsigned id) {
    if (id >= TotalSpeciesCount || !isInTank(id)) return false;
    const uint32_t bit = 1u << id;
    pinnedSpeciesMask ^= bit;
    pinnedDirty = true;
    emitSound((pinnedSpeciesMask & bit) ? SoundEvent::FishHappy : SoundEvent::TapWater);
    return true;
}

void Scene::restoreDailyGoals(uint32_t dateCode, uint8_t mask) {
    dailyGoalDateCode = dateCode;
    dailyGoals = mask & 0x0Fu;
    dailyGoalsDirty = false;
}

void Scene::triggerDailyFireworks() {
    dailyGoalBannerUntil = time + 4.8f;
    emitSound(SoundEvent::Discovery);
    for (int i = 0; i < 8; ++i) {
        spawnBigBubble(34.0f + i * 36.0f, 188.0f - (i % 3) * 18.0f, 5.8f + float(i % 2) * 1.4f, uint8_t(i % 3));
    }
    for (int i = 0; i < 6; ++i) {
        spawnHeart(52.0f + i * 43.0f, 92.0f + (i % 2) * 24.0f);
    }
    for (int i = 0; i < 10; ++i) {
        const float angle = float(i) * 0.6283f;
        spawnPetal(160.0f + cosf(angle) * 26.0f, 108.0f + sinf(angle) * 16.0f,
                   cosf(angle) * 16.0f, sinf(angle) * 12.0f - 10.0f, uint8_t(i & 1));
    }
    spawnShockWave(96.0f, 106.0f, 44.0f, 0.85f, 1);
    spawnShockWave(160.0f, 88.0f, 54.0f, 0.95f, 1);
    spawnShockWave(224.0f, 106.0f, 44.0f, 0.85f, 1);
    dropFairyTreat(160.0f, 46.0f); // Celebratory Rainbow Fairy Treat reward!
    for (int i = 0; i < activeFishCount; ++i) {
        addAffection(fish[i].species, 4);
        if (fish[i].activity == FishActivity::Swim) {
            fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 2.8f);
            setFishMood(fish[i], FishMood::Heart, 2.4f);
        }
    }
}

void Scene::completeDailyGoal(uint8_t bit) {
    const uint8_t cleanBit = bit & 0x07u;
    if (!cleanBit) return;
    if (calDate.valid()) {
        const uint32_t dc = calDate.code();
        if (dailyGoalDateCode != dc) {
            dailyGoalDateCode = dc;
            dailyGoals = 0;
        }
    }
    if ((dailyGoals & cleanBit) == cleanBit) return;
    dailyGoals |= cleanBit;
    dailyGoalsDirty = true;
    if ((dailyGoals & 0x07u) == 0x07u && !(dailyGoals & DailyFireworkDone)) {
        dailyGoals |= DailyFireworkDone;
        triggerDailyFireworks();
    }
}

bool Scene::isLateNightAwake() const {
    return clockMin >= 0 && (clockMin >= 23 * 60 || clockMin < 5 * 60) && !quiet;
}

void Scene::triggerDailyGreeting() {
    const HolidayKind hol = currentHoliday();
    if (hol == HolidayKind::Christmas) {
        greetingSlot = 7;
    } else if (hol == HolidayKind::NewYear || hol == HolidayKind::SpringFestival) {
        greetingSlot = 8;
    } else if (offlineDaysGap >= 2 && !reunionGreeted) {
        greetingSlot = 4; // Warm welcome back after 2+ days away (shown once per reunion)!
        reunionGreeted = true;
    } else if (liveWeather == WeatherKind::Snow || (hasRealTemp() && realTempC <= 0)) {
        greetingSlot = 5; // Cozy cold/snow care greeting
    } else if (liveWeather == WeatherKind::Rain) {
        greetingSlot = 6; // Cozy rainy day greeting
    } else {
        if (clockMin < 0) return;
        const int hour = (clockMin / 60) % 24;
        if (hour >= 5 && hour < 11) greetingSlot = 0;       // Morning
        else if (hour >= 11 && hour < 17) greetingSlot = 1; // Noon/Afternoon
        else if (hour >= 17 && hour < 21) greetingSlot = 2; // Evening/Sunset
        else greetingSlot = 3;                              // Late Night
    }
    greetingUntil = time + 4.2f;
}

void Scene::setLiveWeather(int8_t tempC, WeatherKind kind) {
    realTempC = (tempC >= -60 && tempC <= 65) ? tempC : InvalidTempC;
    liveWeather = kind;
    // Mirror real outdoor rain gently when daytime & tank is idle!
    if (kind == WeatherKind::Rain && !quiet && wonder.type == WonderType::None) {
        spawnWonder(WonderType::RainRainbow);
    }
}

void Scene::showSyncBanner(SyncBanner b) {
    syncBanner = b;
    syncBannerUntil = (b == SyncBanner::None) ? 0.0f : (time + 3.8f);
}

void Scene::applyEcoPreset(EcoPreset preset) {
    if (preset == EcoPreset::Custom) {
        ecoPreset = EcoPreset::Custom;
        return;
    }
    cavePeekUntil = 0.0f;
    cavePeekFishIdx = -1;
    static constexpr uint8_t rosters[4][6] = {
        {3, 1, 17, 18, 6, 8},   // Reef: Clownfish, Blue Tang, Sea Turtle, Boxfish, Congo Puffer, Angelfish
        {19, 0, 2, 16, 4, 15},  // SakuraKoi: Koi, Goldfish, Betta, Coral Octopus, Gourami, Sakura Axolotl
        {7, 9, 16, 14, 20, 21}, // AuroraIce: Neon Tetra, Discus, Coral Octopus, Starlight Jelly, Beluga, Leafy Seadragon
        {0, 3, 19, 13, 10, 18}, // AmberCafe: Goldfish, Clownfish, Tancho Koi, Coral Puffer, Seahorse, Boxfish
    };
    static constexpr uint8_t fallbacks[4][3] = {
        {12, 11, 10},
        {5, 13, 18},
        {1, 17, 8},
        {2, 5, 17},
    };
    const uint8_t idx = preset == EcoPreset::AmberCafe ? 3u : (static_cast<uint8_t>(preset) % 3u);
    setTheme(static_cast<TankTheme>(idx));
    setAmbientMode(idx == 0 ? AmbientMode::OceanFlow
                 : idx == 2 ? AmbientMode::RainNight : AmbientMode::MusicBox);
    // Gently preserve up to 3 pinned residents or 3-star crowned friends so switching presets NEVER breaks emotional bonds!
    uint8_t chosen[6]{};
    bool keptExisting[6]{};
    int count = 0;
    const auto addUnique = [&](uint8_t sp, bool existing) {
        if (count >= 6 || sp >= TotalSpeciesCount || !isUnlocked(sp)) return;
        for (int k = 0; k < count; ++k) if (chosen[k] == sp) return;
        chosen[count] = sp;
        keptExisting[count] = existing;
        ++count;
    };
    int protectedKept = 0;
    for (int i = 0; i < activeFishCount && protectedKept < 3; ++i) {
        if (isPinned(fish[i].species) || affectionStars(fish[i].species) >= 3) {
            addUnique(fish[i].species, true);
            ++protectedKept;
        }
    }
    for (int i = 0; i < 6; ++i) addUnique(rosters[idx][i], isInTank(rosters[idx][i]));
    for (int i = 0; i < 3 && count < 6; ++i) addUnique(fallbacks[idx][i], isInTank(fallbacks[idx][i]));
    for (uint8_t sp = 0; sp < TotalSpeciesCount && count < 6; ++sp) addUnique(sp, isInTank(sp));

    // Wave goodbye gracefully to up to 3 departing fish that aren't in the new lineup!
    int waved = 0;
    for (int i = 0; i < activeFishCount && waved < 3; ++i) {
        bool stays = false;
        for (int k = 0; k < count; ++k) if (chosen[k] == fish[i].species) { stays = true; break; }
        if (!stays && fish[i].activity == FishActivity::Swim) {
            spawnLeavingFish(fish[i], FishMood::Note);
            ++waved;
        }
    }

    activeFishCount = static_cast<uint8_t>(count);
    for (int i = 0; i < count; ++i) {
        auto &f = fish[i];
        f.species = chosen[i];
        f.activity = FishActivity::Swim;
        f.grassPatch = -1;
        f.hiding = false;
        f.puff = f.puffHold = f.puffBlastAt = 0.0f;
        f.puffLevel = 0;
        f.hunger = 0.35f;
        f.starveTimer = 0.0f;
        f.fullUntil = 0.0f;
        const bool fromLeft = (i % 2) == 0;
        f.x = clampf(48.0f + i * 44.0f, 26.0f, float(W - 26));
        f.y = clampf(float(species[f.species].preferredDepth), 54.0f, 172.0f);
        f.vx = fromLeft ? 20.0f : -20.0f;
        f.facing = fromLeft ? 1.0f : -1.0f;
        f.edgeOffset = keptExisting[i] ? 0.0f : (fromLeft ? -34.0f : 34.0f);
        f.reactionUntil = time + 2.0f;
        f.gaitPhase = float(i) * 0.93f;
        f.breathePhase = float(i) * 1.37f;
        f.finDrag = f.cStartTimer = f.napPose = 0.0f;
        f.glassPeekUntil = f.sipUntil = 0.0f;
        f.tapStreak = f.lastTouchZone = 0;
        f.rollAngle = f.giggleUntil = f.petBlissUntil = f.camoUntil = f.crownGlintUntil = f.tailLookBackAt = 0.0f;
        static constexpr float presetZ[N] = {0.24f, 0.56f, 0.82f, 0.30f, 0.66f, 0.88f, 0.44f, 0.74f};
        f.z = f.zTarget = presetZ[i % N];
        f.nextZChange = 3.2f + float(i) * 0.9f;
    }
    for (auto &pellet : food) pellet.owner = -1;
    nightShiftOutSpecies = nightShiftInSpecies = -1;
    ecoPreset = preset; // Restore clean preset label after setTheme/setAmbientMode!
    customRoster = true;
    collectionDirty = true;
    emitSound(SoundEvent::ChimeBell);
}

void Scene::cycleEcoPreset() {
    const EcoPreset next = ecoPreset == EcoPreset::Reef ? EcoPreset::SakuraKoi
                         : ecoPreset == EcoPreset::SakuraKoi ? EcoPreset::AuroraIce
                         : ecoPreset == EcoPreset::AuroraIce ? EcoPreset::AmberCafe
                         : EcoPreset::Reef;
    applyEcoPreset(next);
}

void Scene::resetDefaultLayout() {
    applySceneryLayout(252, 44, 203, 103, 293, 148.0f, 76.0f, 114.0f);
    chestX = 294.0f; chestY = 222.0f; chestDragged = chestSettling = false; chestFallVelocity = 0.0f;
    airStoneX = AirStoneDefaultX; airStoneY = AirStoneDefaultY; airStoneDragged = airStoneSettling = false; airStoneFallVelocity = 0.0f;
    triggerGardenEelRelocate();
    layoutDirty = true;
    emitSound(SoundEvent::TapWater);
}

void Scene::randomizeTank() {
    // 1. Switch to a DIFFERENT aquarium theme & randomly pick an active soundscape (strictly respecting manual mute!).
    const uint8_t curTheme = static_cast<uint8_t>(tankTheme);
    const uint8_t nextTheme = (curTheme + 1u + (random() % (TankThemeCount - 1u))) % TankThemeCount;
    setTheme(static_cast<TankTheme>(nextTheme));
    const uint8_t nextAmb = 1u + (random() % 3u); // OceanFlow / RainNight / MusicBox
    ambMode = static_cast<AmbientMode>(nextAmb);

    // 2. Build a fresh 6-fish lineup from UNLOCKED species, strictly protecting all pinned (★ 常驻) residents!
    uint8_t chosen[6]{};
    bool keptExisting[6]{};
    int count = 0;
    const auto addUnique = [&](uint8_t sp, bool existing) {
        if (count >= 6 || sp >= TotalSpeciesCount || !isUnlocked(sp)) return;
        for (int k = 0; k < count; ++k) if (chosen[k] == sp) return;
        chosen[count] = sp;
        keptExisting[count] = existing;
        ++count;
    };
    for (int i = 0; i < activeFishCount && count < 6; ++i) {
        if (isPinned(fish[i].species)) addUnique(fish[i].species, true);
    }
    // Prefer fresh unlocked species NOT currently in the tank, shuffled randomly!
    uint8_t freshPool[TotalSpeciesCount]{};
    int freshN = 0;
    uint8_t curPool[TotalSpeciesCount]{};
    int curN = 0;
    for (uint8_t sp = 0; sp < TotalSpeciesCount; ++sp) {
        if (!isUnlocked(sp)) continue;
        bool already = false;
        for (int k = 0; k < count; ++k) if (chosen[k] == sp) { already = true; break; }
        if (already) continue;
        if (isInTank(sp)) curPool[curN++] = sp;
        else freshPool[freshN++] = sp;
    }
    const auto shuffle = [&](uint8_t *arr, int n) {
        for (int i = n - 1; i > 0; --i) {
            const int j = int(random() % uint32_t(i + 1));
            std::swap(arr[i], arr[j]);
        }
    };
    shuffle(freshPool, freshN);
    shuffle(curPool, curN);
    // Ensure at least 1 puffer in the tank for playful puffing/explosion if room remains!
    bool hasPuffer = false;
    for (int k = 0; k < count; ++k) if (isPuffer(chosen[k])) { hasPuffer = true; break; }
    if (!hasPuffer && count < 6) {
        for (int i = 0; i < freshN; ++i) {
            if (isPuffer(freshPool[i])) { addUnique(freshPool[i], false); hasPuffer = true; break; }
        }
        if (!hasPuffer) {
            for (int i = 0; i < curN; ++i) {
                if (isPuffer(curPool[i])) { addUnique(curPool[i], true); hasPuffer = true; break; }
            }
        }
    }
    for (int i = 0; i < freshN && count < 6; ++i) addUnique(freshPool[i], false);
    for (int i = 0; i < curN && count < 6; ++i) addUnique(curPool[i], true);

    // Wave goodbye gracefully to departing residents!
    int waved = 0;
    for (int i = 0; i < activeFishCount && waved < 3; ++i) {
        bool stays = false;
        for (int k = 0; k < count; ++k) if (chosen[k] == fish[i].species) { stays = true; break; }
        if (!stays && fish[i].activity == FishActivity::Swim) {
            spawnLeavingFish(fish[i], FishMood::Note);
            ++waved;
        }
    }
    activeFishCount = static_cast<uint8_t>(count);
    for (int i = 0; i < count; ++i) {
        auto &f = fish[i];
        f.species = chosen[i];
        f.activity = FishActivity::Swim;
        f.grassPatch = -1;
        f.hiding = false;
        f.puff = f.puffHold = f.puffBlastAt = 0.0f;
        f.puffLevel = 0;
        f.hunger = 0.34f;
        f.starveTimer = 0.0f;
        f.fullUntil = 0.0f;
        const bool fromLeft = (i % 2) == 0;
        if (!keptExisting[i]) {
            f.x = clampf(44.0f + i * 45.0f, 26.0f, float(W - 26));
            f.y = clampf(float(species[f.species].preferredDepth), 54.0f, 172.0f);
            f.vx = fromLeft ? 24.0f : -24.0f;
            f.facing = fromLeft ? 1.0f : -1.0f;
            f.edgeOffset = fromLeft ? -36.0f : 36.0f;
            f.gaitPhase = float(i) * 0.93f;
            f.breathePhase = float(i) * 1.37f;
            f.finDrag = f.cStartTimer = f.napPose = 0.0f;
            f.glassPeekUntil = f.sipUntil = 0.0f;
            f.tapStreak = f.lastTouchZone = 0;
            f.rollAngle = f.giggleUntil = f.petBlissUntil = f.camoUntil = f.crownGlintUntil = f.tailLookBackAt = 0.0f;
            static constexpr float randZ[N] = {0.22f, 0.55f, 0.84f, 0.30f, 0.64f, 0.88f, 0.42f, 0.75f};
            f.z = f.zTarget = randZ[i % N];
            f.nextZChange = 3.0f + float(i) * 0.8f;
        }
        f.reactionUntil = time + 2.4f;
    }
    for (auto &pellet : food) pellet.owner = -1;
    nightShiftOutSpecies = nightShiftInSpecies = -1;

    // 3. Randomize balanced, non-overlapping seabed scenery layout!
    const bool caveLeft = (random() & 1) == 0;
    const bool swapFg = (random() & 1) == 0;
    int newCave = 252, g0 = 44, g1 = 203, wp0 = 103, wp1 = 293;
    float newClam = 148.0f, newAnem = 76.0f, newCharm = 114.0f;
    if (caveLeft) {
        newCave = 56 + int(random() % 28);
        g0 = 248 + int(random() % 26);
        g1 = 122 + int(random() % 26);
        wp0 = 26 + int(random() % 22);
        wp1 = 208 + int(random() % 30);
        newClam = swapFg ? (136.0f + float(random() % 22)) : (188.0f + float(random() % 26));
        newAnem = swapFg ? (206.0f + float(random() % 24)) : (112.0f + float(random() % 20));
        newCharm = 256.0f + float(random() % 28);
    } else {
        newCave = 236 + int(random() % 28);
        g0 = 36 + int(random() % 28);
        g1 = 186 + int(random() % 26);
        wp0 = 86 + int(random() % 28);
        wp1 = 274 + int(random() % 22);
        newClam = swapFg ? (92.0f + float(random() % 22)) : (138.0f + float(random() % 24));
        newAnem = swapFg ? (148.0f + float(random() % 24)) : (70.0f + float(random() % 22));
        newCharm = 104.0f + float(random() % 28);
    }
    applySceneryLayout(newCave, g0, g1, wp0, wp1, newClam, newAnem, newCharm);
    chestX = (newCave < 160) ? (274.0f + float(random() % 24)) : (26.0f + float(random() % 20));
    chestY = 222.0f; chestDragged = chestSettling = false; chestFallVelocity = 0.0f;
    triggerGardenEelRelocate();
    for (int k = 0; k < 5; ++k) {
        spawnBigBubble(46.0f + k * 56.0f, 184.0f - (k % 2) * 16.0f, 5.8f, uint8_t(k % 3));
    }
    randomBannerUntil = time + 3.6f;
    ecoPreset = EcoPreset::Custom;
    customRoster = true;
    collectionDirty = true;
    layoutDirty = true;
    emitSound(SoundEvent::Discovery);
}

bool Scene::snowActive() const {
    return liveWeather == WeatherKind::Snow ||
           (hasRealTemp() && realTempC <= 0) ||
           (calDate.valid() && calDate.month == 12);
}

bool Scene::lanternActive() const {
    return calDate.valid() && (calDate.month == 1 || calDate.month == 2);
}
static bool inside(float x, float y) {
    return isfinite(x) && isfinite(y) && x >= 0 && x < W && y >= 0 && y < H;
}

bool Scene::addPellet(float x, float y, float drift, float sink, bool starlight, bool fairy) {
    for (auto &pellet : food) {
        if (pellet.active) continue;
        // Match the fishes' reachable water volume; never put food under the sand.
        const float depth = clampf(y, 24, 175);
        pellet = {clampf(x, 18, 302), depth, true, -1, drift, sink, time, -1.0f, starlight || fairy, 0.0f, fairy};
        return true;
    }
    return false;
}

bool Scene::dropFairyTreat(float x, float y) {
    if (!inside(x, y)) return false;
    return addPellet(x, y, 0.0f, 8.6f, true, true);
}

void Scene::splash(float x, float y) {
    rippleX = x;
    rippleY = y;
    rippleTime = .45f;
    int wakeRank = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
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

void Scene::emitSoundAt(SoundEvent ev, float x) {
    if (ev == SoundEvent::None) return;
    const uint8_t next = (soundHead + 1) % SoundEventCapacity;
    if (next == soundTail) soundTail = (soundTail + 1) % SoundEventCapacity;
    soundQueue[soundHead] = ev;
    const float pan = clampf((x - float(W) * 0.5f) / (float(W) * 0.5f), -1.0f, 1.0f);
    soundPanQueue[soundHead] = static_cast<int8_t>(pan * 100.0f);
    soundHead = next;
}

void Scene::emitSound(SoundEvent ev) {
    emitSoundAt(ev, float(W) * 0.5f);
}

SoundEvent Scene::popSoundEvent() {
    SoundEvent ev = SoundEvent::None;
    float pan = 0.0f;
    popSoundEventEx(ev, pan);
    return ev;
}

bool Scene::popSoundEventEx(SoundEvent &outEv, float &outPan) {
    if (soundHead == soundTail) {
        outEv = SoundEvent::None;
        outPan = 0.0f;
        return false;
    }
    outEv = soundQueue[soundTail];
    outPan = float(soundPanQueue[soundTail]) * 0.01f;
    soundTail = (soundTail + 1) % SoundEventCapacity;
    return true;
}

void Scene::spawnHeart(float x, float y) {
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
    *heart = {clampf(x + offset * 3.0f, 14, W - 15),
              clampf(y - int(heartSequence % 2) * 3, 24, H - 24), 0.0f, true};
    ++heartSequence;
}

void Scene::spawnBigBubble(float x, float y, float radius, uint8_t hue, int8_t note) {
    BigBubble *slot = nullptr;
    for (auto &b : bigBubbles) {
        if (!b.active) { slot = &b; break; }
    }
    if (!slot) {
        slot = &bigBubbles[0];
        for (auto &b : bigBubbles) {
            if (b.y < slot->y) slot = &b;
        }
    }
    *slot = {clampf(x, 16, W - 16), clampf(y, 44, 212), clampf(radius, 5.5f, 8.0f),
             note >= 0 ? 12.5f : (16.0f + (random() % 8)), 0.0f, float(random() % 628) * 0.01f,
             uint8_t(hue % 3), note, 0, false, 0.0f, true};
}

void Scene::spawnPopBurst(float x, float y, uint8_t hue) {
    PopBurst *slot = nullptr;
    for (auto &b : popBursts) {
        if (!b.active) { slot = &b; break; }
    }
    if (!slot) {
        slot = &popBursts[0];
        for (auto &b : popBursts) {
            if (b.age > slot->age) slot = &b;
        }
    }
    *slot = {x, y, 0.0f, uint8_t(hue % 3), true};
}

void Scene::spawnTrailDot(float x, float y, float vx, float vy, uint8_t size) {
    TrailDot *slot = nullptr;
    for (auto &d : trail) {
        if (!d.active) { slot = &d; break; }
    }
    if (!slot) {
        slot = &trail[0];
        for (auto &d : trail) {
            if (d.age > slot->age) slot = &d;
        }
    }
    *slot = {x, y, vx, vy, 0.0f, size, true};
}

unsigned Scene::activeBigBubbles() const {
    unsigned count = 0;
    for (const auto &b : bigBubbles) count += b.active;
    return count;
}

bool Scene::isUnlocked(unsigned id) const {
    if (id >= TotalSpeciesCount) return false;
    const int hSlot = hiddenSlotForSpecies(id);
    if (hSlot < 0) return true;
    return (unlockedHidden & (1u << hSlot)) != 0;
}

bool Scene::isInTank(unsigned id) const {
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].species == id) return true;
    }
    return false;
}

uint8_t Scene::affectionStars(unsigned id) const {
    if (id >= TotalSpeciesCount) return 0;
    const uint8_t score = affection[id];
    if (score >= 75) return 3;
    if (score >= 40) return 2;
    if (score >= 15) return 1;
    return 0;
}

void Scene::addAffection(unsigned id, uint8_t amount) {
    if (id >= TotalSpeciesCount || !amount) return;
    const unsigned next = std::min(100u, unsigned(affection[id]) + amount);
    if (next != affection[id]) {
        affection[id] = static_cast<uint8_t>(next);
        collectionDirty = true;
        checkMilestoneBadges();
    }
}

void Scene::decayAffection(unsigned id, uint8_t amount, uint8_t floorScore) {
    if (id >= TotalSpeciesCount || !amount || affection[id] <= floorScore) return;
    const uint8_t next = affection[id] > floorScore + amount
        ? static_cast<uint8_t>(affection[id] - amount) : floorScore;
    if (next != affection[id]) {
        affection[id] = next;
        collectionDirty = true;
    }
}

unsigned Scene::activeLeavingFish() const {
    unsigned c = 0;
    for (const auto &lf : leaving) c += lf.active;
    return c;
}

void Scene::spawnLeavingFish(const Fish &f, FishMood farewellMood) {
    LeavingFish *slot = &leaving[0];
    for (auto &lf : leaving) {
        if (!lf.active) { slot = &lf; break; }
        if (lf.age > slot->age) slot = &lf;
    }
    const float dir = f.x < float(W) * 0.5f ? -1.0f : 1.0f;
    *slot = {true, f.species, f.x, f.y, dir * 42.0f, -5.0f, f.phase, 0.0f, farewellMood};
    spawnBigBubble(clampf(f.x, 18.0f, float(W - 18)), clampf(f.y - 6.0f, 36.0f, 190.0f), 5.4f, uint8_t(f.species % 3));
}

int Scene::pickReplaceSlot(unsigned incomingSpecies, bool isAuto) const {
    int puffers = 0;
    for (int i = 0; i < activeFishCount; ++i) puffers += isPuffer(fish[i].species);
    int best = -1;
    uint16_t bestScore = 0xffff;
    // Pass 1: strictly protect pinned residents, 2-3 star beloved friends & unlocked hidden friends!
    for (int i = 0; i < activeFishCount; ++i) {
        const uint8_t cur = fish[i].species;
        if (isPuffer(cur) && puffers <= 1 && !isPuffer(incomingSpecies)) continue;
        if (isPinned(cur)) continue;
        if (hiddenSlotForSpecies(cur) >= 0) continue;
        if (affectionStars(cur) >= 2) continue;
        const uint16_t score = uint16_t(affection[cur]) * 4u + uint16_t((i + activeFishCount - (replaceCursor % activeFishCount)) % activeFishCount);
        if (score < bestScore) { bestScore = score; best = i; }
    }
    if (best >= 0 || isAuto) return best;
    // Pass 2 (manual invite/adopt only): if all residents are protected, retire unpinned lowest-affection non-hidden first.
    for (int i = 0; i < activeFishCount; ++i) {
        const uint8_t cur = fish[i].species;
        if (isPuffer(cur) && puffers <= 1 && !isPuffer(incomingSpecies)) continue;
        const uint16_t pinPenalty = isPinned(cur) ? 1000u : 0u;
        const uint16_t hiddenPenalty = hiddenSlotForSpecies(cur) >= 0 ? 500u : 0u;
        const uint16_t score = pinPenalty + hiddenPenalty + uint16_t(affection[cur]) * 4u;
        if (score < bestScore) { bestScore = score; best = i; }
    }
    return best >= 0 ? best : int(replaceCursor % activeFishCount);
}

int Scene::pickEcoAttractedGuest() {
    uint16_t weights[TotalSpeciesCount]{};
    uint32_t totalW = 0;
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        if (!isUnlocked(sp) || isInTank(sp)) continue;
        uint16_t w = 10;
        // Environment & interaction eco-attraction preferences!
        if (anemoneTaps > 0 && (sp == 3 || sp == 13)) w += uint16_t(14u * std::min<uint32_t>(4, anemoneTaps));
        if (clamOpens > 0 && (sp == 4 || sp == 16 || sp == 14)) w += uint16_t(12u * std::min<uint32_t>(4, clamOpens));
        if (meals >= 3 && (sp == 0 || sp == 19 || sp == 17)) w += uint16_t(10u * std::min<uint32_t>(4, meals / 2));
        if (tankTheme == TankTheme::Sakura && (sp == 19 || sp == 0 || sp == 2 || sp == 16 || sp == 15)) w += 26;
        else if (tankTheme == TankTheme::Aurora && (sp == 7 || sp == 9 || sp == 14 || sp == 20 || sp == 21)) w += 26;
        else if (tankTheme == TankTheme::Sunlit && (sp == 1 || sp == 3 || sp == 18 || sp == 17 || sp == 10)) w += 16;
        weights[sp] = w;
        totalW += w;
    }
    if (!totalW) return -1;
    uint32_t roll = random() % totalW;
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        if (!weights[sp]) continue;
        if (roll < weights[sp]) return int(sp);
        roll -= weights[sp];
    }
    return -1;
}

bool Scene::spawnDropInGuest(int forcedSpecies) {
    if (dropIn.active) return false;
    int chosen = forcedSpecies;
    if (chosen >= 0) {
        if (chosen >= TotalSpeciesCount || !isUnlocked(unsigned(chosen)) || isInTank(unsigned(chosen))) return false;
    } else {
        chosen = pickEcoAttractedGuest();
        if (chosen < 0) return false;
    }
    const bool fromLeft = (random() & 1) == 0;
    const float y = clampf(float(species[chosen].preferredDepth) + float(int(random() % 21) - 10), 54.0f, 168.0f);
    dropIn = {
        true, false, static_cast<uint8_t>(chosen),
        fromLeft ? -16.0f : float(W + 16), y,
        fromLeft ? 28.0f : -28.0f, 0.0f, 0.0f, 0.0f, 22.0f,
        fromLeft ? 1.0f : -1.0f,
        fromLeft ? int8_t(1) : int8_t(-1),
        FishMood::Question, time + 2.4f
    };
    nextGuestIn = 180.0f + float(random() % 120); // ~3-5 minutes natural drop-in cadence
    for (int i = 0; i < 3; ++i) {
        spawnTrailDot(fromLeft ? 8.0f + i * 4.0f : float(W - 8 - i * 4), y + (i - 1) * 3.0f,
                      dropIn.dir * 12.0f, -12.0f, 2);
    }
    return true;
}

bool Scene::tapDropInGuest(float x, float y) {
    if (!dropIn.active || !inside(x, y)) return false;
    const float dx = (x - dropIn.x) / 30.0f;
    const float dy = (y - dropIn.y) / 26.0f;
    if (dx * dx + dy * dy > 1.0f) return false;
    const uint8_t sp = dropIn.species;
    const float gx = clampf(dropIn.x, 22.0f, float(W - 22));
    const float gy = clampf(dropIn.y, 44.0f, 184.0f);
    const float gvx = dropIn.vx;
    dropIn.active = false;
    int slot = -1;
    if (activeFishCount < N) {
        slot = activeFishCount++;
    } else {
        slot = pickReplaceSlot(sp, false);
        if (slot >= 0) spawnLeavingFish(fish[slot], FishMood::Note);
    }
    if (slot < 0) return false;
    replaceCursor = static_cast<uint8_t>((slot + 1) % activeFishCount);
    auto &f = fish[slot];
    f.species = sp;
    f.activity = FishActivity::Swim;
    f.grassPatch = -1;
    f.hiding = false;
    f.puff = f.puffHold = f.puffBlastAt = 0.0f;
    f.puffLevel = 0;
    f.hunger = 0.30f;
    f.x = gx;
    f.y = gy;
    f.vx = fabsf(gvx) > 6.0f ? gvx : 18.0f;
    f.facing = f.vx >= 0 ? 1.0f : -1.0f;
    f.vy = -14.0f;
    f.edgeOffset = 0.0f;
    f.reactionUntil = time + 2.8f;
    f.nextRest = time + 28.0f;
    f.quirk = FishQuirk::None;
    setFishMood(f, FishMood::Heart, 2.6f);
    addAffection(sp, 10);
    nightShiftOutSpecies = nightShiftInSpecies = -1;
    ecoPreset = EcoPreset::Custom;
    customRoster = true;
    collectionDirty = true;
    for (auto &pellet : food) pellet.owner = -1;
    spawnHeart(gx, gy - 12.0f);
    spawnHeart(gx + 10.0f, gy - 18.0f);
    spawnPopBurst(gx, gy, uint8_t(sp % 3));
    rippleX = gx; rippleY = gy; rippleTime = 0.48f;
    emitSound(SoundEvent::Discovery);
    return true;
}

void Scene::performDayNightShift(bool enteringNight) {
    if (enteringNight) {
        // Night falls: invite 1 unlocked nocturnal/luminous fish (Jellyfish/Octopus/Sea Angel) to take night shift!
        constexpr uint8_t nocturnal[3] = {14, 16, 21};
        int incoming = -1;
        for (uint8_t sp : nocturnal) {
            if (isUnlocked(sp) && !isInTank(sp)) { incoming = int(sp); break; }
        }
        if (incoming < 0) return;
        const int slot = pickReplaceSlot(unsigned(incoming), true);
        if (slot < 0) return; // All residents are beloved 2-3 star friends -> never auto-replace!
        const uint8_t outgoing = fish[slot].species;
        spawnLeavingFish(fish[slot], FishMood::Sleep);
        const bool fromLeft = (random() & 1) == 0;
        auto &f = fish[slot];
        f.species = static_cast<uint8_t>(incoming);
        f.activity = FishActivity::Swim;
        f.grassPatch = -1;
        f.hiding = false;
        f.puff = f.puffHold = f.puffBlastAt = 0.0f;
        f.puffLevel = 0;
        f.x = fromLeft ? 18.0f : 302.0f;
        f.y = clampf(float(species[incoming].preferredDepth), 54.0f, 168.0f);
        f.edgeOffset = fromLeft ? -34.0f : 34.0f;
        f.vx = fromLeft ? 30.0f : -30.0f;
        f.facing = fromLeft ? 1.0f : -1.0f;
        f.vy = 0.0f;
        f.reactionUntil = time + 2.2f;
        f.nextRest = time + 45.0f;
        setFishMood(f, FishMood::Note, 2.0f);
        nightShiftOutSpecies = static_cast<int8_t>(outgoing);
        nightShiftInSpecies = static_cast<int8_t>(incoming);
        for (auto &pellet : food) pellet.owner = -1;
    } else if (nightShiftOutSpecies >= 0 && nightShiftInSpecies >= 0) {
        // Morning returns: gently welcome the rested daytime fish back unless user bonded with night buddy to 2+ stars!
        const uint8_t inSp = static_cast<uint8_t>(nightShiftInSpecies);
        const uint8_t outSp = static_cast<uint8_t>(nightShiftOutSpecies);
        nightShiftOutSpecies = nightShiftInSpecies = -1;
        if (isInTank(outSp) || affectionStars(inSp) >= 2 || isPinned(inSp)) return;
        int slot = -1;
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].species == inSp) { slot = i; break; }
        }
        if (slot < 0) return;
        spawnLeavingFish(fish[slot], FishMood::Note);
        const bool fromLeft = (random() & 1) == 0;
        auto &f = fish[slot];
        f.species = outSp;
        f.activity = FishActivity::Swim;
        f.grassPatch = -1;
        f.hiding = false;
        f.puff = f.puffHold = f.puffBlastAt = 0.0f;
        f.puffLevel = 0;
        f.x = fromLeft ? 18.0f : 302.0f;
        f.y = clampf(float(species[outSp].preferredDepth), 54.0f, 168.0f);
        f.edgeOffset = fromLeft ? -34.0f : 34.0f;
        f.vx = fromLeft ? 32.0f : -32.0f;
        f.facing = fromLeft ? 1.0f : -1.0f;
        f.vy = -6.0f;
        f.reactionUntil = time + 2.2f;
        f.nextRest = time + 28.0f;
        setFishMood(f, FishMood::Note, 2.0f);
        for (auto &pellet : food) pellet.owner = -1;
    }
}

bool Scene::inviteSpecies(unsigned id) {
    if (id >= TotalSpeciesCount || !isUnlocked(id) || isInTank(id)) return false;
    int slot = -1;
    if (activeFishCount < N) {
        // Room available -> add directly without replacing any current fish!
        slot = activeFishCount++;
    } else {
        slot = pickReplaceSlot(id, false);
        if (slot >= 0) spawnLeavingFish(fish[slot], FishMood::Note);
        replaceCursor = static_cast<uint8_t>((slot + 1) % activeFishCount);
    }
    const bool fromLeft = (random() & 1) == 0;
    auto &f = fish[slot];
    f.species = static_cast<uint8_t>(id);
    f.activity = FishActivity::Swim;
    f.grassPatch = -1;
    f.hiding = false;
    f.puff = f.puffHold = f.puffBlastAt = 0;
    f.puffLevel = 0;
    f.hunger = 0.35f;
    f.x = fromLeft ? 18.0f : 302.0f;
    f.y = clampf(float(species[id].preferredDepth), 56.0f, 168.0f);
    f.edgeOffset = fromLeft ? -34.0f : 34.0f;
    f.vx = fromLeft ? 34.0f : -34.0f;
    f.facing = fromLeft ? 1.0f : -1.0f;
    f.vy = -8.0f;
    f.reactionUntil = time + 2.4f;
    f.nextRest = time + 24.0f;
    f.quirk = FishQuirk::None;
    setFishMood(f, FishMood::Note, 2.0f);
    for (int b = 0; b < 3; ++b) {
        spawnTrailDot(fromLeft ? 10.0f + b * 4.0f : float(W - 10 - b * 4), f.y + (b - 1) * 3.0f,
                      fromLeft ? 12.0f : -12.0f, -14.0f, 3);
    }
    nightShiftOutSpecies = nightShiftInSpecies = -1;
    ecoPreset = EcoPreset::Custom;
    customRoster = true;
    collectionDirty = true;
    for (auto &pellet : food) pellet.owner = -1;
    emitSound(SoundEvent::FishHappy);
    return true;
}

bool Scene::removeSpecies(unsigned id) {
    if (activeFishCount <= MinFishCount) return false;
    int found = -1;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].species == id) { found = i; break; }
    }
    if (found < 0) return false;
    cavePeekUntil = 0.0f;
    cavePeekFishIdx = -1;
    spawnLeavingFish(fish[found], FishMood::Note);
    for (int i = found; i + 1 < activeFishCount; ++i) {
        fish[i] = fish[i + 1];
    }
    --activeFishCount;
    if (id < TotalSpeciesCount && (pinnedSpeciesMask & (1u << id))) {
        pinnedSpeciesMask &= ~(1u << id);
        pinnedDirty = true;
    }
    // Reset pellet ownership cleanly so indices never go stale.
    for (auto &pellet : food) pellet.owner = -1;
    nightShiftOutSpecies = nightShiftInSpecies = -1;
    ecoPreset = EcoPreset::Custom;
    customRoster = true;
    collectionDirty = true;
    emitSound(SoundEvent::TapWater);
    return true;
}

bool Scene::toggleSpeciesInTank(unsigned id) {
    if (isInTank(id)) return removeSpecies(id);
    return inviteSpecies(id);
}

void Scene::unlockHidden(unsigned hiddenIndex) {
    if (hiddenIndex >= HiddenSpeciesCount) return;
    const uint8_t bit = static_cast<uint8_t>(1u << hiddenIndex);
    const unsigned sp = speciesForHiddenSlot(hiddenIndex);
    const bool firstTime = !(unlockedHidden & bit);
    unlockedHidden |= bit;
    addAffection(sp, firstTime ? 25 : 6);
    discoverySpecies = static_cast<uint8_t>(sp);
    discoveryUntil = time + 3.8f;
    collectionDirty = true;
    emitSound(SoundEvent::Discovery);
}

bool Scene::spawnVisitor(unsigned hiddenIndex) {
    if (hiddenIndex >= HiddenSpeciesCount || visitor.active) return false;
    const uint8_t sp = speciesForHiddenSlot(hiddenIndex);
    if (isInTank(sp)) return false;
    const bool fromLeft = (random() & 1) == 0;
    const float vy = hiddenIndex == 0 ? 78.0f : hiddenIndex == 1 ? 148.0f
                   : hiddenIndex == 2 ? 96.0f : 84.0f;
    visitor = {
        true, sp,
        fromLeft ? 22.0f : float(W - 22),
        vy,
        fromLeft ? 16.0f : -16.0f,
        0.0f, 18.0f, 0.25f
    };
    visitorCooldown = time + 45.0f;
    spawnPopBurst(visitor.x, visitor.y, uint8_t(hiddenIndex % 3));
    return true;
}

bool Scene::tapVisitor(float x, float y) {
    if (!visitor.active || !inside(x, y)) return false;
    const float dx = (x - visitor.x) / 28.0f;
    const float dy = (y - visitor.y) / 26.0f;
    if (dx * dx + dy * dy > 1.0f) return false;
    const int hSlot = hiddenSlotForSpecies(visitor.species);
    if (hSlot < 0) return false;
    unlockHidden(unsigned(hSlot));
    rippleX = visitor.x;
    rippleY = visitor.y;
    rippleTime = .50f;
    for (int i = 0; i < 3; ++i) {
        spawnPopBurst(visitor.x + (i - 1) * 14.0f, visitor.y + (i % 2 ? -8.0f : 6.0f), uint8_t(i));
        MealHeart *heart = &hearts[heartSequence % MealHeartCapacity];
        *heart = {clampf(visitor.x + (i - 1) * 10.0f, 16, W - 16),
                  std::max(36.0f, visitor.y - 14.0f - i * 4.0f), 0.0f, true};
        ++heartSequence;
    }
    visitor.ttl = std::min(visitor.ttl, 6.0f);
    visitor.vx = copysignf(22.0f, visitor.vx == 0 ? 1.0f : visitor.vx);
    return true;
}

bool Scene::feed(float x, float y) {
    if (!inside(x, y) || !addPellet(x, y, 0, 13)) return false;
    idleAttentionTimer = 0.0f;
    begAttentionIdx = -1;
    maybeTriggerDailyFortune(x, y);
    completeDailyGoal(DailyFeed);
    splash(x, y);
    emitSoundAt(SoundEvent::TapWater, x);
    startleDeepSchool(x);
    return true;
}

bool Scene::popBubble(float x, float y, float extraRadius) {
    if (!inside(x, y)) return false;
    int selected = -1;
    float bestDist2 = 1e9f;
    for (int i = 0; i < BigBubbleCapacity; ++i) {
        const auto &b = bigBubbles[i];
        if (!b.active) continue;
        const float dx = x - b.x, dy = y - b.y;
        const float reach = b.r + extraRadius;
        const float d2 = dx * dx + dy * dy;
        if (d2 <= reach * reach && d2 < bestDist2) {
            selected = i;
            bestDist2 = d2;
        }
    }
    if (selected < 0) return false;
    auto &b = bigBubbles[selected];
    const int8_t note = b.note;
    b.active = false;
    spawnPopBurst(b.x, b.y, b.hue);
    ++bubblesPopped;
    if (quiet || daylight < 0.35f) ++nightBubblePops;
    if (!quiet && wonder.type == WonderType::None) {
        if (++dayPopStreak >= 3) {
            dayPopStreak = 0;
            nextWonderIn = std::min(nextWonderIn, 2.5f);
        }
    }
    if (note >= 0 && note < 8) {
        emitSound(static_cast<SoundEvent>(static_cast<uint8_t>(SoundEvent::MusicNote0) + note));
        if (time <= musicSessionUntil && ++musicNotesHit == 6) {
            // Musical bubble box reward: golden double-affection starlight pellet + festive hearts!
            musicDoneUntil = time + 4.0f;
            addPellet(b.x, std::max(44.0f, b.y - 6.0f), 0.0f, 9.5f, true);
            spawnHeart(b.x - 8.0f, b.y - 12.0f);
            spawnHeart(b.x + 8.0f, b.y - 16.0f);
        }
    } else {
        // Pentatonic Harp Bubble-Pop Combo: rapid pops climb Do -> Re -> Mi -> So -> 5-Combo Rainbow Finale!
        if (time <= bubbleComboUntil) bubbleCombo = std::min<uint8_t>(5, bubbleCombo + 1);
        else bubbleCombo = 1;
        bubbleComboUntil = time + 3.2f;
        if (bubbleCombo == 1) {
            emitSoundAt(SoundEvent::BubblePop, b.x);
        } else if (bubbleCombo == 2) {
            emitSoundAt(SoundEvent::MusicNote1, b.x); // Re (D5)
        } else if (bubbleCombo == 3) {
            emitSoundAt(SoundEvent::MusicNote2, b.x); // Mi (E5)
        } else if (bubbleCombo == 4) {
            emitSoundAt(SoundEvent::MusicNote3, b.x); // So (G5)
        } else {
            // 5-Combo Rainbow Finale: shimmering rainbow multi-ring ripple + joyful cheering fish!
            bubbleCombo = 0;
            bubbleComboUntil = 0.0f;
            emitSoundAt(SoundEvent::BubbleComboMax, b.x);
            spawnShockWave(b.x, b.y, 64.0f, 0.96f, 3);
            spawnPopBurst(clampf(b.x - 14.0f, 16.0f, float(W - 16)), clampf(b.y - 8.0f, 36.0f, 190.0f), 1);
            spawnPopBurst(clampf(b.x + 14.0f, 16.0f, float(W - 16)), clampf(b.y + 6.0f, 36.0f, 190.0f), 2);
            for (int k = 0; k < 6; ++k) {
                const float ang = float(k) * 1.0472f;
                spawnPetal(b.x, b.y, cosf(ang) * 18.0f, sinf(ang) * 14.0f - 8.0f, uint8_t(k & 1));
            }
            spawnHeart(clampf(b.x - 9.0f, 18.0f, float(W - 18)), std::max(36.0f, b.y - 12.0f));
            spawnHeart(clampf(b.x + 9.0f, 18.0f, float(W - 18)), std::max(36.0f, b.y - 16.0f));
            for (int i = 0; i < activeFishCount; ++i) {
                if (fish[i].activity != FishActivity::Swim) continue;
                fish[i].vy -= 18.0f;
                fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 2.4f);
                setFishMood(fish[i], (i & 1) ? FishMood::Heart : FishMood::Note, 2.0f);
                addAffection(fish[i].species, 3);
            }
            completeDailyGoal(DailyPlay);
        }
    }
    rippleX = b.x;
    rippleY = b.y;
    rippleTime = .36f;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        const float dx = b.x - f.x, dy = b.y - f.y;
        const float d2 = dx * dx + dy * dy;
        if (d2 < 62 * 62) {
            f.phase += 2.6f;
            if (fabsf(dx) > 6) f.vx += copysignf(12.0f, dx);
            // Timid Golden Puffer gets startled into a cute puff if a big bubble pops right beside it!
            if (f.species == 12 && d2 < 44.0f * 44.0f && f.puff < 0.2f) {
                f.puffLevel = 1;
                f.puff = 0.25f;
                f.puffHold = 1.65f;
                setFishMood(f, FishMood::Surprised, 1.3f);
            }
        }
    }
    return true;
}

bool Scene::tapClam(float x, float y) {
    if (!inside(x, y)) return false;
    if (fabsf(x - clamX) > 24.0f || y < clamY - 38.0f || y > clamY + 8.0f) return false;
    clamOpenUntil = time + ClamOpenDuration;
    clamBounce = 1.0f;
    clamBubbleTimer = 0.55f;
    ++clamOpens;
    completeDailyGoal(DailyFocusOrClam);
    if (clamOpens >= 3) unlockCharm(1); // 粉嫩扇贝 seabed charm unlocked!
    if ((quiet || daylight < 0.35f) && wonder.type == WonderType::None && time >= mermaidCooldown) {
        if (++nightClamStreak >= 2) {
            nightClamStreak = 0;
            spawnWonder(WonderType::Mermaid);
        }
    }
    bool lucky = false;
    if ((calDate.valid() && lastPearlDateCode != calDate.code()) || (!calDate.valid() && !dailyPearlClaimed)) {
        dailyPearlClaimed = true;
        if (calDate.valid()) { lastPearlDateCode = calDate.code(); lastPearlDirty = true; }
        luckyPearlFortune = uint8_t((calDate.valid() ? (calDate.day + calDate.month) : random()) & 3);
        luckyPearlBannerUntil = time + 4.8f;
        luckyPearlOrbAge = 0.0f;
        lucky = true;
        spawnPopBurst(clamX, clamY - 22.0f, 0);
        for (int i = 0; i < activeFishCount; ++i) {
            addAffection(fish[i].species, 4);
            if (fish[i].activity == FishActivity::Swim) {
                setFishMood(fish[i], FishMood::Heart, 2.0f);
                if (i % 2 == 0) spawnHeart(fish[i].x, fish[i].y - 12.0f);
            }
        }
    }
    emitSoundAt(lucky ? SoundEvent::LuckyPearl : SoundEvent::ClamOpen, clamX);
    rippleX = clamX;
    rippleY = clamY - 16.0f;
    rippleTime = .45f;
    for (int i = 0; i < 3; ++i) {
        spawnBigBubble(clamX + (i - 1) * 10.0f, clamY - 22.0f - i * 8.0f,
                       6.0f + (i == 1 ? 1.5f : 0.0f), uint8_t(clamOpens + i));
    }
    // v10.0: Roll out a tactile gravity-rolling iridescent pearl marble onto the sandbed!
    spawnRollingPearl(clamX);
    return true;
}

bool Scene::tapCrab(float x, float y) {
    if (!inside(x, y)) return false;
    if (fabsf(x - crabX) > 22.0f || y < crabY - 24.0f || y > crabY + 6.0f) return false;
    crabShyUntil = time + CrabShyDuration;
    crabWaveUntil = time + CrabShyDuration + 1.5f;
    crabHop = 1.0f;
    ++crabTaps;
    completeDailyGoal(DailyPlay);
    emitSoundAt(SoundEvent::CrabShy, crabX);
    rippleX = crabX;
    rippleY = crabY - 10.0f;
    rippleTime = .42f;
    for (int i = 0; i < 3; ++i) {
        spawnTrailDot(crabX + (i - 1) * 6.0f, crabY - 14.0f - i * 3.0f,
                      (i - 1) * 8.0f, -14.0f - i * 4.0f, 3);
    }
    spawnSandPuff(crabX - 6.0f, 230.0f, -10.0f, -15.0f);
    spawnSandPuff(crabX + 6.0f, 230.0f, 10.0f, -13.0f);
    return true;
}

bool Scene::inflatePuffer(float x, float y) {
    if (!inside(x, y)) return false;
    int selected = -1;
    float closest = 1.0f;
    for (int i = 0; i < activeFishCount; ++i) {
        const auto &f = fish[i];
        if (!isPuffer(f.species) || f.activity == FishActivity::Hidden ||
            f.activity == FishActivity::HiddenGrass || f.activity == FishActivity::PeekGrass) continue;
        const bool atCave = inCave(f.activity) && f.x > caveX - 30 && fabsf(f.y - caveY) < 14;
        const float visualScale = atCave ? clampf((caveX - f.x) / 25, .24f, 1) : 1;
        const float radiusScale = 1.0f + 0.78f * f.puff;
        const float dx = (x - f.x) / (19.0f * visualScale * radiusScale);
        const float dy = (y - f.y) / (17.0f * visualScale * radiusScale);
        const float distance = dx * dx + dy * dy;
        if (distance <= closest) { selected = i; closest = distance; }
    }
    if (selected < 0) return false;

    auto &puffer = fish[selected];
    const float dir = puffer.vx >= 0 ? 1.0f : -1.0f;
    if (puffer.puffBlastAt > time) {
        // 3rd tap while already mega-inflated -> instant BOOM detonation!
        triggerPufferBlast(selected);
    } else if (puffer.puff > 0.35f && puffer.puffLevel < 2) {
        // 2nd tap while puffed -> MEGA-INFLATION balloon charge (2.3x!) then shockwave BOOM!
        puffer.puffLevel = 2;
        puffer.puff = std::max(puffer.puff, 1.05f);
        puffer.puffHold = 0.56f;
        puffer.puffBlastAt = time + 0.42f;
        puffer.fedUntil = std::max(puffer.fedUntil, time + 3.0f);
        puffer.reactionUntil = time + 2.2f;
        puffer.vx = -dir * 14.0f;
        puffer.vy = -6.0f;
        setFishMood(puffer, FishMood::Surprised, 0.55f);
        for (int i = 0; i < 4; ++i) {
            spawnTrailDot(puffer.x + dir * (12 + i * 3), puffer.y + (i - 1.5f) * 4.0f,
                          dir * (16 + i * 4), -6.0f - i * 3.0f, 3);
        }
        emitSound(SoundEvent::PufferPuff);
    } else {
        // 1st tap -> big chubby round puffer (1.88x!)
        puffer.puffLevel = 1;
        puffer.puff = std::max(puffer.puff, .14f);
        puffer.puffHold = (puffer.species == 13) ? 2.45f : 1.95f;
        puffer.puffBlastAt = 0.0f;
        puffer.fedUntil = std::max(puffer.fedUntil, time + 2.8f);
        puffer.reactionUntil = time + 1.8f;
        setFishMood(puffer, FishMood::Surprised, 1.25f);
        emitSound(SoundEvent::PufferPuff);
    }
    addAffection(puffer.species, 3);
    rippleX = puffer.x;
    rippleY = puffer.y;
    rippleTime = .48f;
    return true;
}

bool Scene::interactFish(float x, float y) {
    if (!inside(x, y)) return false;
    // Playfully poking a fish peeking out of the seagrass makes it blush & hop out!
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::PeekGrass || f.grassPatch < 0) continue;
        const int patchX = grassX[f.grassPatch];
        const float px = f.peekFront ? float(patchX + (f.grassSlot ? 6 : -5))
                                     : (f.x + Grass[f.grassPatch].exitDirection * 7.0f);
        const float py = f.peekFront ? (grassY[f.grassPatch] - 11.0f) : (f.y - 6.0f);
        const float dx = x - px, dy = y - py;
        if (dx * dx + dy * dy <= 22.0f * 22.0f) {
            f.activity = FishActivity::LeaveGrass;
            f.reactionUntil = time + 2.2f;
            setFishMood(f, FishMood::Heart, 1.8f);
            spawnHeart(px, py - 12.0f);
            addAffection(f.species, 3);
            rippleX = px;
            rippleY = py;
            rippleTime = 0.45f;
            completeDailyGoal(DailyPlay);
            emitSound(SoundEvent::FishHappy);
            return true;
        }
    }
    int selected = -1;
    float closest = 1.25f;
    float bestZ = -1.0f;
    for (int i = 0; i < activeFishCount; ++i) {
        const auto &f = fish[i];
        if (f.activity == FishActivity::Hidden || f.activity == FishActivity::HiddenGrass ||
            f.activity == FishActivity::PeekGrass) continue;
        const auto &sprite = fish_sprites::sprites[f.species];
        const bool atCave = inCave(f.activity) && f.x > caveX - 30 && fabsf(f.y - caveY) < 14;
        const float dScale = f.activity == FishActivity::Swim ? fishDepthScale(f.z) : 1.0f;
        const float scale = (atCave ? clampf((caveX - f.x) / 25, .24f, 1) : dScale)
                          * (isPuffer(f.species) ? 1.0f + 0.78f * f.puff : 1.0f);
        const float rx = f.x + (f.activity == FishActivity::Swim ? (0.5f - f.z) * parallaxX * 15.5f : 0.0f);
        const float ry = f.y + (f.activity == FishActivity::Swim ? (0.5f - f.z) * parallaxY * 6.0f : 0.0f);
        const float height = sprite.displayHeight * scale;
        const float width = sprite.width * height / sprite.height;
        const float dx = (x - rx) / std::max(8.0f, width * .58f);
        const float dy = (y - ry) / std::max(8.0f, height * .58f);
        const float distance = dx * dx + dy * dy;
        // Prefer the front-most (highest z) fish when overlapping under your fingertip!
        if (distance < 1.25f && (selected < 0 || f.z > bestZ + 0.14f || (fabsf(f.z - bestZ) <= 0.14f && distance < closest))) {
            selected = i;
            closest = distance;
            bestZ = f.z;
        }
    }
    if (selected < 0) return false;
    auto &f = fish[selected];
    if (fishNicknameForSpecies(f.species)) {
        namePopupFishIdx = int8_t(selected);
        namePopupUntil = time + 2.8f;
    }
    completeDailyGoal(DailyPlay);
    if (isPuffer(f.species)) return inflatePuffer(x, y);
    const bool doubleTap = (time - f.lastTapAt) <= 1.35f;
    if (time - f.lastTapAt <= 1.55f) f.tapStreak = static_cast<uint8_t>(std::min<unsigned>(f.tapStreak + 1u, 6u));
    else f.tapStreak = 1;
    f.lastTapAt = time;
    f.reactionUntil = time + 2.6f;
    const float selScale = f.activity == FishActivity::Swim ? fishDepthScale(f.z) : 1.0f;
    const float selRx = f.x + (f.activity == FishActivity::Swim ? (0.5f - f.z) * parallaxX * 11.0f : 0.0f);
    const float selRy = f.y + (f.activity == FishActivity::Swim ? (0.5f - f.z) * parallaxY * 4.5f : 0.0f);
    rippleX = selRx;
    rippleY = selRy;
    rippleTime = .48f;
    const float dir = f.vx >= 0 ? 1.0f : -1.0f;
    const float faceDir = f.facing >= 0.0f ? 1.0f : -1.0f;
    const auto &selSprite = fish_sprites::sprites[f.species];
    const float selH = float(selSprite.displayHeight) * selScale;
    const float selW = float(selSprite.width) * selH / float(selSprite.height);
    const float hw = std::max(8.0f, selW * 0.50f);
    const float hh = std::max(6.0f, selH * 0.50f);
    const float lx = (x - selRx) * faceDir;
    const float ly = y - selRy;
    TouchZone zone = TouchZone::Body;
    if (lx >= hw * 0.16f && ly <= hh * 0.36f) zone = TouchZone::Head;
    else if (lx > -hw * 0.30f && lx < hw * 0.30f && ly >= hh * 0.14f) zone = TouchZone::Belly;
    else if (lx <= -hw * 0.24f) zone = TouchZone::Tail;
    f.lastTouchZone = static_cast<uint8_t>(zone);
    lastFishZone = f.lastTouchZone;
    const uint8_t stars = affectionStars(f.species);
    if (stars >= 3) f.crownGlintUntil = time + 1.65f;

    // 3-Tap Rapid Combo Easter Egg: haughty/shy species pout "Hmph!" (Octopus goes translucent camo!),
    // while playful species break into an excited 360° underwater somersault!
    if (f.tapStreak >= 3) {
        f.tapStreak = 0;
        const bool haughty = (f.species == 2 || f.species == 4 || f.species == 8 || f.species == 11 || f.species == 16);
        if (haughty) {
            f.quirk = FishQuirk::SulkyPout;
            f.quirkUntil = time + 2.4f;
            f.vx = (f.x >= x ? 26.0f : -26.0f);
            f.vy = -8.0f;
            f.glassPeekUntil = 0.0f;
            setFishMood(f, FishMood::Grumpy, 2.2f);
            if (f.species == 16) {
                f.camoUntil = time + 2.6f;
                spawnInkPuff(f.x, f.y);
                emitSound(SoundEvent::OctopusInk);
            } else {
                spawnTrailDot(f.x - faceDir * 8.0f, f.y - 6.0f, -faceDir * 10.0f, -14.0f, 2);
                emitSound(SoundEvent::HuffPout);
            }
            addAffection(f.species, 2);
            return true;
        }
        triggerFishLoopRoll(selected);
        addAffection(f.species, 4);
        emitSound(SoundEvent::FlipWhoosh);
        return true;
    }

    // Body-Zone Tactile Reactions: Head Pet / Belly Tickle / Tail Boop!
    if (zone == TouchZone::Head) {
        f.quirk = FishQuirk::HeadPet;
        f.quirkUntil = time + (stars >= 2 ? 1.95f : 1.50f);
        f.quirkAnchorX = clampf(x, 28.0f, float(W - 28));
        f.quirkAnchorY = clampf(y + 4.0f, 44.0f, 184.0f);
        f.petBlissUntil = time + (stars >= 2 ? 2.15f : 1.65f);
        f.vx *= 0.25f;
        f.vy = -5.0f;
        f.scareUntil = 0.0f;
        setFishMood(f, FishMood::Heart, 1.85f);
        spawnHeart(f.x, f.y - 12.0f);
        spawnTrailDot(f.x + faceDir * 6.0f, f.y - 7.0f, faceDir * 3.0f, -14.0f, 2);
        if (stars >= 3) {
            f.glassPeekUntil = std::max(f.glassPeekUntil, time + 2.5f);
            f.quirkAnchorX = clampf(f.x, 82.0f, 238.0f);
            f.quirkAnchorY = clampf(f.y, 76.0f, 152.0f);
        }
        ++pets;
        addAffection(f.species, 4);
        emitSound(SoundEvent::PetPurr);
        return true;
    }
    if (zone == TouchZone::Belly) {
        f.quirk = FishQuirk::BellyTickle;
        f.quirkUntil = time + 1.45f;
        f.giggleUntil = time + 1.45f;
        f.petBlissUntil = std::max(f.petBlissUntil, time + 1.45f);
        f.vx *= 0.30f;
        f.vy = -12.0f;
        f.scareUntil = 0.0f;
        setFishMood(f, FishMood::Note, 1.65f);
        spawnTrailDot(f.x + faceDir * 9.0f, f.y - 3.0f, faceDir * 8.0f, -18.0f, 3);
        spawnTrailDot(f.x + faceDir * 13.0f, f.y - 8.0f, faceDir * 5.0f, -22.0f, 2);
        spawnPopBurst(f.x, f.y + 4.0f, 0);
        ++pets;
        addAffection(f.species, 4);
        emitSound(SoundEvent::GiggleBubbles);
        return true;
    }
    if (zone == TouchZone::Tail) {
        f.quirk = FishQuirk::TailBoop;
        f.quirkUntil = time + 1.65f;
        f.tailLookBackAt = time + 0.42f;
        f.vx = faceDir * (stars >= 3 ? 38.0f : 56.0f);
        f.vy = -9.0f;
        f.cStartTimer = 0.14f;
        f.cStartDir = faceDir;
        f.scareUntil = time + 0.42f;
        f.glassPeekUntil = 0.0f;
        setFishMood(f, FishMood::Surprised, 0.44f);
        for (int k = 0; k < 3; ++k) {
            spawnTrailDot(f.x - faceDir * (10.0f + k * 3.0f), f.y + float(k - 1) * 3.0f,
                          -faceDir * (14.0f + k * 4.0f), -12.0f - k * 3.0f, k == 0 ? 3 : 2);
        }
        addAffection(f.species, 3);
        emitSound(SoundEvent::TangZip);
        return true;
    }

    SoundEvent sfx = SoundEvent::FishHappy;
    if (f.species == 0) {
        // Goldfish: cheerful barrel-hop spin + golden sparkles + happy heart!
        f.quirk = FishQuirk::GoldfishSpin;
        f.quirkUntil = time + 1.5f;
        f.vy = -30.0f;
        setFishMood(f, FishMood::Heart, 1.5f);
        spawnTrailDot(f.x + dir * 6, f.y - 6, dir * 6.0f, -16.0f, 3);
        spawnTrailDot(f.x + dir * 9, f.y - 11, dir * 4.0f, -20.0f, 2);
        spawnPopBurst(f.x, f.y - 6.0f, 0);
    } else if (f.species == 1) {
        // Blue Tang: turbo bubble-stream zip dash (double-tap reverses into playful loop)!
        f.quirk = FishQuirk::None;
        f.quirkUntil = 0.0f;
        f.vx = (doubleTap ? -dir : dir) * 76.0f;
        f.vy = -10.0f;
        setFishMood(f, FishMood::Note, 1.4f);
        for (int i = 0; i < 5; ++i)
            spawnTrailDot(f.x - dir * (8 + i * 4), f.y + (i - 2) * 2.5f, -dir * 14.0f, -9.0f, i < 2 ? 3 : 2);
        sfx = SoundEvent::TangZip;
    } else if (f.species == 2) {
        // Betta: dramatic proud fin-flare freeze, glaring majestically!
        f.quirk = FishQuirk::TerritorialFlare;
        f.quirkUntil = time + 2.0f;
        f.vx *= 0.15f;
        f.vy = -8.0f;
        setFishMood(f, FishMood::Surprised, 1.3f);
    } else if (f.species == 3) {
        // Clownfish: dashes excitedly to cuddle the coral-pink sea anemone & blows hearts!
        f.quirk = FishQuirk::ClownAnemone;
        f.quirkUntil = time + 3.0f;
        f.vx = (anemoneX >= f.x ? 38.0f : -38.0f);
        f.vy = -12.0f;
        spawnHeart(f.x, f.y - 12.0f);
        setFishMood(f, FishMood::Heart, 1.8f);
        spawnTrailDot(f.x + dir * 6, f.y - 6, dir * 6.0f, -16.0f, 3);
    } else if (f.species == 4) {
        // Pearl Gourami: gentle explorer pauses and blows two luminous pearl bubbles!
        f.quirk = FishQuirk::GouramiExplore;
        f.quirkUntil = time + 1.8f;
        f.vx *= 0.35f;
        f.vy = -12.0f;
        setFishMood(f, FishMood::Question, 1.6f);
        spawnBigBubble(f.x + dir * 10.0f, f.y - 4.0f, 5.4f, 1);
        spawnTrailDot(f.x + dir * 14.0f, f.y - 9.0f, dir * 5.0f, -18.0f, 3);
    } else if (f.species == 5) {
        // Guppy: playful S-curve fan-tail waltz dance scattering sparkles!
        f.quirk = FishQuirk::GuppyWaltz;
        f.quirkUntil = time + 2.2f;
        f.vy = -16.0f;
        setFishMood(f, FishMood::Note, 1.8f);
        spawnPopBurst(f.x, f.y - 4.0f, 2);
        for (int i = 0; i < 3; ++i)
            spawnTrailDot(f.x - dir * (6 + i * 4), f.y + (i - 1) * 4.0f, -dir * 8.0f, -14.0f, 2);
    } else if (f.species == 7) {
        // Neon Tetra: electric cyan-red strobe shimmer rallying nearby schooling peers into synchronized turn!
        f.quirk = FishQuirk::NeonFlash;
        f.quirkUntil = time + 2.2f;
        f.vx = dir * 52.0f;
        setFishMood(f, FishMood::Note, 1.4f);
        spawnPopBurst(f.x, f.y, 1);
        for (int j = 0; j < activeFishCount; ++j) {
            if (j == selected || fish[j].activity != FishActivity::Swim) continue;
            if (species[fish[j].species].schooling < 0.35f) continue;
            const float dx = fish[j].x - f.x, dy = fish[j].y - f.y;
            if (dx * dx + dy * dy < 76.0f * 76.0f) {
                fish[j].vx = dir * 44.0f;
                fish[j].reactionUntil = std::max(fish[j].reactionUntil, time + 1.4f);
            }
        }
    } else if (f.species == 8) {
        // Angelfish: graceful tall-fin vertical glide with shimmering veil!
        f.vy = -22.0f;
        f.vx *= 0.55f;
        setFishMood(f, FishMood::Note, 1.5f);
        spawnTrailDot(f.x, f.y - 12.0f, 0.0f, -18.0f, 2);
    } else if (f.species == 9) {
        // Discus: serene schooling leader rallies friendly fish & calms startled buddies!
        f.quirk = FishQuirk::DiscusParade;
        f.quirkUntil = time + 3.6f;
        f.vx = dir * 24.0f;
        rallyX = clampf(f.x + dir * 48.0f, 44.0f, float(W - 44));
        rallyY = f.y;
        rallyUntil = time + 3.6f;
        setFishMood(f, FishMood::Heart, 1.6f);
        spawnShockWave(f.x, f.y, 38.0f, 0.72f, 1);
        for (int j = 0; j < activeFishCount; ++j) {
            if (j != selected && fish[j].scareUntil > time) {
                fish[j].scareUntil = 0.0f;
                setFishMood(fish[j], FishMood::Heart, 1.2f);
            }
        }
    } else if (f.species == 10) {
        // Seahorse: wakes from grass-cling nap & performs curly spiral bob-dance (double-tap -> 6-bubble spiral tower!)
        f.quirk = FishQuirk::None;
        f.quirkUntil = 0.0f;
        f.vy = -28.0f;
        setFishMood(f, FishMood::Note, 1.8f);
        const int count = doubleTap ? 6 : 4;
        for (int i = 0; i < count; ++i)
            spawnTrailDot(f.x + sinf(i * 1.4f) * 6.0f, f.y - 8.0f - i * 4.0f, 0, -18.0f - i * 3.0f, i < 2 ? 3 : 2);
    } else if (f.species == 11) {
        // Lionfish: majestic coral-reef spine flare + slow proud reverse pose nudging nearby fish!
        f.quirk = FishQuirk::TerritorialFlare;
        f.quirkUntil = time + 2.2f;
        f.vx = -dir * 14.0f;
        f.vy = -6.0f;
        for (int j = 0; j < activeFishCount; ++j) {
            if (j == selected || fish[j].activity != FishActivity::Swim) continue;
            const float dx = fish[j].x - f.x, dy = fish[j].y - f.y;
            if (dx * dx + dy * dy < 58.0f * 58.0f) {
                fish[j].vx += (dx >= 0 ? 22.0f : -22.0f);
            }
        }
    } else if (f.species == 14) {
        // Starlight Jellyfish: glowing pastel lantern pulse wave lighting up the water!
        f.quirk = FishQuirk::JellyPulse;
        f.quirkUntil = time + 2.0f;
        f.vy = -24.0f;
        spawnShockWave(f.x, f.y, 58.0f, 0.92f, 2);
        spawnPopBurst(f.x, f.y - 8.0f, 0);
        setFishMood(f, FishMood::Note, 1.6f);
    } else if (f.species == 15) {
        // Sakura Axolotl: blushes shyly, flutters gills, scatters drifting pink sakura petals!
        f.quirk = FishQuirk::AxolotlStroll;
        f.quirkUntil = time + 2.2f;
        f.vy = -14.0f;
        setFishMood(f, FishMood::Heart, 1.9f);
        spawnHeart(f.x, f.y - 12.0f);
        for (int i = 0; i < 4; ++i)
            spawnPetal(f.x + (i - 1.5f) * 7.0f, f.y - 6.0f, (i - 1.5f) * 9.0f, -12.0f - (i % 2) * 5.0f, 0);
    } else if (f.species == 16) {
        // Dumbo Octopus: puffs dreamy pastel galaxy ink ring & scoots back (double-tap blushes shyly)!
        spawnInkPuff(f.x, f.y);
        if (doubleTap) {
            f.vx *= 0.25f;
            f.vy = -10.0f;
            setFishMood(f, FishMood::Heart, 1.8f);
            spawnHeart(f.x, f.y - 12.0f);
        } else {
            f.vx = -dir * 48.0f;
            f.vy = -14.0f;
            setFishMood(f, FishMood::Surprised, 1.2f);
        }
        addAffection(f.species, 3);
        emitSound(SoundEvent::OctopusInk);
        return true;
    } else if (f.species == 17) {
        // Baby Sea Turtle: 1st tap shyly tucks into shell wobbling then blows rainbow bubbles; 2nd tap Ocean Current Surf!
        if (doubleTap) {
            f.quirk = FishQuirk::None;
            f.quirkUntil = 0.0f;
            f.vx = dir * 56.0f;
            f.vy = -16.0f;
            setFishMood(f, FishMood::Note, 1.8f);
            for (int i = 0; i < 5; ++i)
                spawnTrailDot(f.x - dir * (10 + i * 5), f.y + (i % 2 ? -3.0f : 3.0f), -dir * 16.0f, -10.0f, 3);
        } else {
            f.quirk = FishQuirk::TurtleTuck;
            f.quirkUntil = time + 0.65f;
            f.vx *= 0.15f;
            f.vy = -6.0f;
            setFishMood(f, FishMood::Surprised, 0.7f);
        }
        for (int i = 0; i < 3; ++i)
            spawnBigBubble(f.x + dir * (10 + i * 5), f.y - 4 - i * 4, 5.8f, uint8_t(i));
    } else if (f.species == 18) {
        // Yellow Boxfish: puckers lips & fires 3 rapid staccato mini bubbles!
        f.quirk = FishQuirk::BoxfishHover;
        f.quirkUntil = time + 1.2f;
        f.vx *= 0.25f;
        f.vy = -10.0f;
        setFishMood(f, FishMood::Note, 1.4f);
        for (int i = 0; i < 3; ++i)
            spawnTrailDot(f.x + dir * (11 + i * 7), f.y - 2 - i * 3, dir * (16.0f + i * 4.0f), -14.0f - i * 3.0f, 3);
        sfx = SoundEvent::BoxfishBubbles;
    } else if (f.species == 19) {
        // Tancho Koi: Lucky Koi Zen double golden ripples + petals + cheers nearby buddies (+2 affection)!
        f.quirk = FishQuirk::KoiZen;
        f.quirkUntil = time + 2.4f;
        f.vx = dir * 24.0f;
        spawnShockWave(f.x, f.y, 54.0f, 0.95f, 1);
        spawnShockWave(f.x, f.y, 32.0f, 0.68f, 1);
        for (int i = 0; i < 3; ++i)
            spawnPetal(f.x + (i - 1) * 9.0f, f.y - 4.0f, (i - 1) * 7.0f, -10.0f, 1);
        for (int j = 0; j < activeFishCount; ++j) {
            if (j == selected || fish[j].activity != FishActivity::Swim) continue;
            const float dx = fish[j].x - f.x, dy = fish[j].y - f.y;
            if (dx * dx + dy * dy < 84.0f * 84.0f) {
                addAffection(fish[j].species, 2);
                setFishMood(fish[j], FishMood::Note, 1.4f);
            }
        }
        setFishMood(f, FishMood::Note, 1.6f);
    } else if (f.species == 20) {
        // Smiling Beluga: blows signature expanding Aquarium Bubble Ring (twin ring on double-tap!)
        f.vy = -24.0f;
        spawnBubbleRing(f.x + dir * 18.0f, f.y - 6.0f, dir * 10.0f);
        if (doubleTap) spawnBubbleRing(f.x + dir * 26.0f, f.y - 16.0f, dir * 13.0f);
        spawnPopBurst(f.x + dir * 10.0f, f.y - 6.0f, 1);
        setFishMood(f, FishMood::Note, 1.8f);
        sfx = SoundEvent::BelugaRing;
    } else if (f.species == 21) {
        // Ice Sea Angel: graceful heart/figure-8 wing flutter scattering icy crystal stars & glowing heart!
        f.quirk = FishQuirk::AngelHeart;
        f.quirkUntil = time + 2.2f;
        f.quirkAnchorX = f.x;
        f.quirkAnchorY = std::max(58.0f, f.y - 8.0f);
        f.vy = -22.0f;
        spawnHeart(f.x, f.y - 12.0f);
        for (int i = 0; i < 4; ++i)
            spawnPetal(f.x + (i - 1.5f) * 8.0f, f.y - 5.0f, (i - 1.5f) * 10.0f, -11.0f, 2);
        setFishMood(f, FishMood::Heart, 1.8f);
    }
    if (species[f.species].schooling >= .45f) {
        rallyX = f.x;
        rallyY = f.y;
        rallyUntil = time + 3.0f;
    }
    // Snappy C-Start coil-and-launch recoil on playful tap + Affection-Tier Attitude!
    // 0-star newcomers shyly dodge away with '?'; 3-star crowned besties stay cozy and glide closer!
    if (stars == 0 && f.species != 14 && f.quirk != FishQuirk::TurtleTuck && f.quirk != FishQuirk::TerritorialFlare) {
        const float dodge = (f.x >= x) ? 1.0f : -1.0f;
        f.vx = dodge * std::max(fabsf(f.vx), 34.0f);
        if (f.mood == FishMood::None) setFishMood(f, FishMood::Question, 1.2f);
    } else if (stars >= 3 && f.quirk == FishQuirk::None && f.species != 14) {
        f.glassPeekUntil = std::max(f.glassPeekUntil, time + 2.2f);
        f.quirkAnchorX = clampf(f.x, 78.0f, 242.0f);
        f.quirkAnchorY = clampf(f.y, 72.0f, 152.0f);
    }
    if (stars < 3 && f.species != 14 && f.quirk != FishQuirk::TurtleTuck && f.quirk != FishQuirk::TerritorialFlare) {
        f.cStartTimer = 0.14f;
        f.cStartDir = f.vx >= 0.0f ? 1.0f : -1.0f;
        f.glassPeekUntil = 0.0f;
        int spooked = 0;
        for (int j = 0; j < activeFishCount && spooked < 2; ++j) {
            if (j == selected || fish[j].activity != FishActivity::Swim) continue;
            if (species[fish[j].species].schooling < 0.35f) continue;
            const float sdx = fish[j].x - f.x, sdy = fish[j].y - f.y;
            if (sdx * sdx + sdy * sdy < 56.0f * 56.0f) {
                fish[j].cStartTimer = 0.11f;
                fish[j].cStartDir = f.cStartDir;
                fish[j].vx += f.cStartDir * 16.0f;
                ++spooked;
            }
        }
    }
    addAffection(f.species, 3);
    emitSound(sfx);
    return true;
}

bool Scene::tapMermaid(float x, float y) {
    if (wonder.type != WonderType::Mermaid || wonder.stage >= 2 || !inside(x, y)) return false;
    const float dx = (x - wonder.x) / 38.0f;
    const float dy = (y - wonder.y) / 34.0f;
    if (dx * dx + dy * dy > 1.0f) return false;
    wonder.stage = 2; // happy blush & kiss hearts -> graceful swim away
    wonder.stageTime = 0.0f;
    ++mermaidGreets;
    unlockCharm(3); // 小漂流瓶 charm unlocked by greeting the mermaid!
    rippleX = wonder.x;
    rippleY = wonder.y;
    rippleTime = .52f;
    emitSound(SoundEvent::MermaidChime);
    for (int i = 0; i < 3; ++i) {
        spawnHeart(wonder.x + wonder.dir * (10.0f + i * 7.0f), wonder.y - 10.0f - i * 5.0f);
        spawnPopBurst(wonder.x + (i - 1) * 14.0f, wonder.y - 6.0f + (i % 2) * 10.0f, uint8_t(i));
        spawnBigBubble(wonder.x + wonder.dir * (12.0f + i * 6.0f), wonder.y - 4.0f, 6.2f, uint8_t(i));
    }
    return true;
}

bool Scene::tapBottle(float x, float y) {
    if (wonder.type != WonderType::Bottle || !inside(x, y)) return false;
    const float dx = x - wonder.x, dy = y - wonder.y;
    if (dx * dx + dy * dy > 26.0f * 26.0f) return false;
    const float bx = wonder.x, by = wonder.y;
    wonder.type = WonderType::None;
    nextWonderIn = 120.0f + float(random() % 110);
    ++bottlesOpened;
    checkMilestoneBadges();
    // Every opened drift bottle unlocks its souvenir charm (and 2nd+ bottle unlocks the mini bottle too!).
    unlockCharm(uint8_t(bottlesOpened % 3));
    if (bottlesOpened >= 2) unlockCharm(3);
    rippleX = bx;
    rippleY = by;
    rippleTime = .52f;
    emitSound(SoundEvent::BottleOpen);
    spawnPopBurst(bx, by - 6.0f, 0);
    spawnPopBurst(bx - 12.0f, by + 2.0f, 2);
    spawnPopBurst(bx + 12.0f, by + 2.0f, 1);
    // Floating surprise charm rises gently from the uncorked bottle!
    charm = {true, uint8_t(bottlesOpened % 3), bx, by - 8.0f, 0.0f};
    // Scatter 3 golden starlight double-affection pellets + 1 special Rainbow Fairy Treat!
    constexpr float offsets[4] = {-24.0f, -8.0f, 9.0f, 25.0f};
    for (int i = 0; i < 4; ++i) {
        addPellet(bx + offsets[i] * 0.6f, std::max(36.0f, by - 8.0f),
                  offsets[i] * 0.55f, 8.5f + i * 0.9f, true, i == 1);
    }
    // If the user wrote custom whisper note(s) from Phone Studio, unroll the next parchment note card!
    if (customBottleNoteCount() > 0) {
        for (int tries = 0; tries < MaxBottleNotes; ++tries) {
            const int idx = int((bottleNoteReadCursor + tries) % MaxBottleNotes);
            if (bottleNotes[idx].active) {
                bottleNoteReadCursor = uint8_t((idx + 1) % MaxBottleNotes);
                showBottleNoteCard(idx, 6.8f);
                break;
            }
        }
    }
    splash(bx, by);
    return true;
}

bool Scene::tapSubmarine(float x, float y) {
    if (wonder.type != WonderType::Submarine || wonder.stage != 0) return false;
    const float dx = x - wonder.x, dy = y - wonder.y;
    if (dx * dx + dy * dy > 36.0f * 36.0f) return false;
    // Playful interactive retro submarine: 2-flash Morse headlamp signal + porthole heart + speed burst + 2 starlight pellets!
    wonder.stage = 1;
    wonder.stageTime = 0.0f;
    wonder.vx = wonder.dir * 32.0f;
    rippleX = wonder.x;
    rippleY = wonder.y;
    rippleTime = 0.45f;
    spawnHeart(wonder.x + wonder.dir * 4.0f, wonder.y - 16.0f);
    spawnPopBurst(wonder.x + wonder.dir * 20.0f, wonder.y - 3.0f, 0);
    for (int i = 0; i < 4; ++i) {
        spawnTrailDot(wonder.x - wonder.dir * (20.0f + i * 5.0f), wonder.y + 4.0f + (i % 2) * 3.0f,
                      -wonder.dir * 16.0f, -13.0f - i * 2.0f, 3);
    }
    addPellet(clampf(wonder.x - 10.0f, 24.0f, float(W - 24)), clampf(wonder.y + 12.0f, 38.0f, 156.0f), -6.0f, 8.8f, true);
    addPellet(clampf(wonder.x + 10.0f, 24.0f, float(W - 24)), clampf(wonder.y + 14.0f, 38.0f, 156.0f),  6.0f, 9.6f, true);
    emitSound(SoundEvent::WonderSub);
    emitSound(SoundEvent::FishHappy);
    return true;
}

bool Scene::spawnSandTreasure(float atX) {
    float tx = atX;
    if (tx < 36.0f || tx > float(W - 36)) {
        // Pick an open sandy clearing away from cave & clam so the buried glint is easy to spot & brush!
        for (int tries = 0; tries < 8; ++tries) {
            const float cand = 68.0f + float(random() % 184);
            if (fabsf(cand - float(caveX)) > 36.0f && fabsf(cand - clamX) > 22.0f && fabsf(cand - anemoneX) > 22.0f) {
                tx = cand;
                break;
            }
        }
        if (tx < 36.0f || tx > float(W - 36)) tx = 118.0f;
    }
    treasure = {true, false, clampf(tx, 38.0f, float(W - 38)), 225.0f, 0.0f, uint8_t(random() % 3)};
    return true;
}

bool Scene::brushSandTreasure(float x, float y) {
    if (!treasure.active || treasure.revealed) return false;
    const float dx = x - treasure.x, dy = y - treasure.y;
    if (dx * dx + dy * dy > 28.0f * 28.0f) return false;
    treasure.revealed = true;
    treasure.age = 0.0f;
    treasureBannerUntil = time + 3.2f;
    rippleX = treasure.x;
    rippleY = treasure.y - 6.0f;
    rippleTime = 0.45f;
    spawnPopBurst(treasure.x, treasure.y - 8.0f, treasure.kind);
    spawnBigBubble(treasure.x - 6.0f, treasure.y - 12.0f, 5.8f, 0);
    spawnBigBubble(treasure.x + 7.0f, treasure.y - 16.0f, 6.4f, 1);
    for (int i = 0; i < 4; ++i) {
        spawnTrailDot(treasure.x + float(i - 1.5f) * 5.0f, treasure.y - 6.0f,
                      float(i - 1.5f) * 9.0f, -15.0f - (i & 1) * 4.0f, 2);
    }
    // Sand crab excitedly hops & waves claws toward the newly unearthed treasure!
    if (time >= crabShyUntil && !crabDragged && !crabSettling) {
        crabDir = (treasure.x >= crabX) ? 1.0f : -1.0f;
        crabHop = 0.92f;
        crabWaveUntil = std::max(crabWaveUntil, time + 3.2f);
        crabPause = 0.0f;
    }
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity == FishActivity::Swim) {
            addAffection(fish[i].species, 4);
            fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 1.6f);
        }
    }
    emitSound(SoundEvent::LuckyPearl);
    dropFairyTreat(clampf(treasure.x, 36.0f, float(W - 36)), 54.0f); // Bonus Rainbow Fairy Treat surprise!
    completeDailyGoal(DailyPlay);
    return true;
}

bool Scene::spawnWonder(WonderType type) {
    if (type == WonderType::None) return false;
    if (type == WonderType::Lanternfish) return spawnLanternfish();
    wonder = {};
    wonder.type = type;
    wonder.dir = (random() & 1) ? 1 : -1;
    wonder.elapsed = 0.0f;
    wonder.stage = 0;
    wonder.stageTime = 0.0f;
    wonder.auxTimer = 0.0f;
    wonder.cuePlayed = false;
    lastWonder = type;
    ++wondersSeen;
    const unsigned wIdx = static_cast<unsigned>(type) - 1;
    if (wIdx < WonderKindCount) {
        if (wonderCounts[wIdx] < 99) ++wonderCounts[wIdx];
        wonderDirty = true;
        checkMilestoneBadges();
    }
    if (type == WonderType::Whale || type == WonderType::Manta) unlockCharm(0); // 幸运海星
    else if (type == WonderType::RainRainbow) unlockCharm(2);                    // 四叶海草
    switch (type) {
        case WonderType::Whale:
            // Colossal 376x160px Leviathan scale (wider than the 320px glass!): slow epic underwater-tunnel crossing!
            wonder.x = wonder.dir > 0 ? -196.0f : float(W + 196);
            wonder.baseY = 104.0f + float(random() % 18);
            wonder.y = wonder.baseY;
            wonder.vx = wonder.dir * 13.0f;
            wonder.duration = 58.0f;
            break;
        case WonderType::Manta:
            // Giant Manta Squadron (151x84 lead manta + 2 trailing deep-sea escort mantas in graceful V-formation!)
            wonder.x = wonder.dir > 0 ? -105.0f : float(W + 105);
            wonder.baseY = 82.0f + float(random() % 28);
            wonder.y = wonder.baseY;
            wonder.vx = wonder.dir * 16.0f;
            wonder.duration = 36.0f;
            break;
        case WonderType::Submarine:
            wonder.x = wonder.dir > 0 ? -40.0f : float(W + 40);
            wonder.baseY = 86.0f + float(random() % 34);
            wonder.y = wonder.baseY;
            wonder.vx = wonder.dir * 20.0f;
            wonder.duration = 24.0f;
            break;
        case WonderType::Mermaid:
            // Approaches gracefully from one side and peeks curiously near the glass!
            wonder.x = wonder.dir > 0 ? -38.0f : float(W + 38);
            wonder.baseY = 114.0f + float(random() % 20);
            wonder.y = wonder.baseY;
            wonder.vx = wonder.dir * 38.0f;
            wonder.duration = 16.0f;
            mermaidCooldown = time + 75.0f;
            // Lead-in starlight bubbles announce her arrival!
            for (int i = 0; i < 3; ++i) {
                spawnBigBubble(wonder.dir > 0 ? 18.0f + i * 8.0f : float(W - 18 - i * 8),
                               wonder.baseY + 20.0f - i * 7.0f, 5.8f, uint8_t(i));
            }
            break;
        case WonderType::MoonJellies:
            wonder.x = float(W / 2);
            wonder.baseY = 120.0f;
            wonder.y = 120.0f;
            wonder.duration = 26.0f;
            break;
        case WonderType::Bottle:
            wonder.x = 76.0f + float(random() % 168);
            wonder.baseY = wonder.x; // reuse baseY as horizontal sway anchor!
            wonder.y = 26.0f;
            wonder.vx = 0.0f;
            wonder.duration = 26.0f;
            break;
        case WonderType::RainRainbow:
            wonder.duration = 38.0f; // 0..24s gentle rain, 24..38s warm sunbeam + underwater rainbow!
            nextRainIn = 1500.0f + float(random() % 600); // ~25-35 min until next natural shower
            break;
        case WonderType::BlueTears:
            // Nighttime bioluminescent ice-cyan wave (~26s): glowing surf + fish/finger starlight wake trails!
            wonder.x = float(W / 2);
            wonder.baseY = 34.0f;
            wonder.y = 34.0f;
            wonder.duration = 26.0f;
            for (int i = 0; i < 10; ++i) {
                spawnBioGlow(22.0f + i * 30.0f, 32.0f + float((i % 3) * 6),
                             float(int(random() % 11) - 5), 4.0f + float(i % 3) * 2.0f);
            }
            emitSound(SoundEvent::BlueTears);
            break;
        default:
            wonder.type = WonderType::None;
            return false;
    }
    return true;
}

float Scene::liveRainAmbientLevel() const {
    return (liveWeather == WeatherKind::Rain) ? 0.56f : 0.0f;
}

float Scene::rainAudioLevel() const {
    float lvl = liveRainAmbientLevel();
    if (wonder.type == WonderType::RainRainbow && wonder.stage == 0) {
        const float t = wonder.elapsed;
        float wLvl = 1.0f;
        if (t < 2.0f) wLvl = clampf(t * 0.5f, 0.0f, 1.0f);
        else if (t > 21.5f) wLvl = clampf((24.0f - t) / 2.5f, 0.0f, 1.0f);
        if (wLvl > lvl) lvl = wLvl;
    }
    return lvl;
}

float Scene::whaleAudioPresence() const {
    if (wonder.type != WonderType::Whale) return 0.0f;
    const float dist = fabsf(wonder.x - float(W) * 0.5f);
    return clampf(1.0f - (dist - 140.0f) / 140.0f, 0.0f, 1.0f);
}

bool Scene::rainbowActive() const {
    return wonder.type == WonderType::RainRainbow && wonder.stage == 1;
}

bool Scene::spawnLanternfish() {
    const bool fromLeft = (random() & 1) == 0;
    lantern.active = true;
    lantern.x = fromLeft ? -26.0f : float(W + 26);
    lantern.y = 118.0f + float(random() % 42);
    lantern.vx = fromLeft ? 13.5f : -13.5f;
    lantern.phase = 0.0f;
    lantern.bulbColor = uint8_t(random() % 3);
    lantern.pulseUntil = time + 1.1f;
    lantern.stayUntil = time + 24.0f;
    lantern.nextIn = 54.0f + float(random() % 34);
    ++wondersSeen;
    if (wonderCounts[8] < 99) ++wonderCounts[8];
    wonderDirty = true;
    checkMilestoneBadges();
    emitSound(SoundEvent::MusicNote3);
    return true;
}

bool Scene::tapLanternfish(float x, float y) {
    if (!lantern.active || !inside(x, y)) return false;
    const float dir = lantern.vx >= 0.0f ? 1.0f : -1.0f;
    const float bx = lantern.x + dir * 20.0f;
    const float by = lantern.y - 4.0f;
    const float dBody = (x - lantern.x) * (x - lantern.x) + (y - lantern.y) * (y - lantern.y);
    const float dBulb = (x - bx) * (x - bx) + (y - by) * (y - by);
    if (dBody > 24.0f * 24.0f && dBulb > 20.0f * 20.0f) return false;
    lantern.bulbColor = uint8_t((lantern.bulbColor + 1) % 3);
    lantern.pulseUntil = time + 1.4f;
    lantern.stayUntil = std::max(lantern.stayUntil, time + 10.0f);
    emitSound(SoundEvent::MusicNote5);
    spawnShockWave(bx, by, 44.0f, 0.72f, lantern.bulbColor == 1 ? 2 : (lantern.bulbColor == 0 ? 1 : 0));
    spawnPopBurst(bx, by, lantern.bulbColor);
    for (int i = 0; i < 3; ++i) {
        spawnTrailDot(bx + (i - 1) * 5.0f, by - 4.0f, (i - 1) * 8.0f, -15.0f, 2);
    }
    completeDailyGoal(DailyPlay);
    return true;
}

bool Scene::tapChest(float x, float y) {
    if (!inside(x, y)) return false;
    if (fabsf(x - chestX) > 22.0f || y < chestY - 26.0f || y > chestY + 14.0f) return false;
    chestOpenUntil = time + 5.8f;
    chestBannerUntil = time + 3.2f;
    emitSound(SoundEvent::BottleOpen);
    emitSound(SoundEvent::LuckyPearl);
    rippleX = chestX;
    rippleY = chestY - 12.0f;
    rippleTime = 0.50f;
    spawnShockWave(chestX, chestY - 10.0f, 40.0f, 0.72f, 1);
    spawnPopBurst(chestX, chestY - 14.0f, 0);
    for (int i = 0; i < 4; ++i) {
        spawnBigBubble(chestX + (i - 1.5f) * 6.5f, chestY - 16.0f - i * 6.0f, 5.2f + (i & 1) * 1.3f, uint8_t(i % 3));
    }
    for (int i = 0; i < 5; ++i) {
        spawnTrailDot(chestX + (i - 2) * 5.0f, chestY - 12.0f, (i - 2) * 7.0f, -20.0f - i * 3.0f, 3);
    }
    for (int i = 0; i < activeFishCount; ++i) {
        addAffection(fish[i].species, 2);
        if (fish[i].activity == FishActivity::Swim && fabsf(fish[i].x - chestX) < 96.0f) {
            setFishMood(fish[i], FishMood::Note, 1.8f);
        }
    }
    hermit.danceUntil = std::max(hermit.danceUntil, time + 2.0f);
    completeDailyGoal(DailyFocusOrClam);
    return true;
}

bool Scene::chestAtTouch(float x, float y) const {
    return inside(x, y) && fabsf(x - chestX) <= 20.0f && y >= chestY - 26.0f && y <= chestY + 12.0f;
}

bool Scene::beginChestDrag(int touchX, int touchY) {
    if (!chestAtTouch(float(touchX), float(touchY))) return false;
    chestDragged = true;
    chestSettling = false;
    chestFallVelocity = 0.0f;
    chestDragOffsetX = int(chestX) - touchX;
    chestDragOffsetY = int(chestY) - touchY;
    return true;
}

void Scene::dragChestTo(int touchX, int touchY) {
    if (!chestDragged) return;
    chestX = clampf(float(touchX + chestDragOffsetX), 24.0f, float(W - 24));
    chestY = clampf(float(touchY + chestDragOffsetY), 76.0f, 228.0f);
}

void Scene::endChestDrag() {
    if (!chestDragged) return;
    chestDragged = false;
    chestSettling = true;
    chestFallVelocity = 0.0f;
    layoutDirty = true;
}

void Scene::setChestPositionX(float x) {
    chestX = clampf(x, 24.0f, float(W - 24));
    chestY = 222.0f;
    chestDragged = chestSettling = false;
    chestFallVelocity = 0.0f;
}

// v6.0 Seabed Air Stone Bubbler (draggable + 3-mode soft/rich/off!)
bool Scene::airStoneAtTouch(float x, float y) const {
    return inside(x, y) && fabsf(x - airStoneX) <= 18.0f && y >= airStoneY - 18.0f && y <= airStoneY + 10.0f;
}

void Scene::setAirStoneMode(uint8_t mode) {
    airStoneMode = mode <= 2 ? mode : 1;
    if (airStoneMode == 0) {
        for (auto &b : airBubbles) b.active = false;
    }
}

void Scene::cycleAirStoneMode() {
    airStoneMode = (airStoneMode + 1u) % 3u;
    airBannerUntil = time + 2.6f;
    if (airStoneMode == 0) {
        emitSound(SoundEvent::TapWater);
    } else {
        emitSound(airStoneMode == 2 ? SoundEvent::BoxfishBubbles : SoundEvent::BubblePop);
        for (int k = 0; k < (airStoneMode == 2 ? 5 : 3); ++k) {
            spawnTrailDot(airStoneX + (k - 2) * 3.0f, airStoneY - 8.0f, (k - 2) * 5.0f, -22.0f - k * 3.0f, 2);
        }
    }
    rippleX = airStoneX;
    rippleY = airStoneY - 6.0f;
    rippleTime = 0.36f;
    completeDailyGoal(DailyPlay);
    layoutDirty = true;
}

bool Scene::tapAirStone(float x, float y) {
    if (!airStoneAtTouch(x, y)) return false;
    cycleAirStoneMode();
    return true;
}

bool Scene::beginAirStoneDrag(int touchX, int touchY) {
    if (!airStoneAtTouch(float(touchX), float(touchY))) return false;
    airStoneDragged = true;
    airStoneSettling = false;
    airStoneFallVelocity = 0.0f;
    airStoneDragOffsetX = int(airStoneX) - touchX;
    airStoneDragOffsetY = int(airStoneY) - touchY;
    return true;
}

void Scene::dragAirStoneTo(int touchX, int touchY) {
    if (!airStoneDragged) return;
    airStoneX = clampf(float(touchX + airStoneDragOffsetX), 26.0f, float(W - 26));
    airStoneY = clampf(float(touchY + airStoneDragOffsetY), 84.0f, 234.0f);
}

void Scene::endAirStoneDrag() {
    if (!airStoneDragged) return;
    airStoneDragged = false;
    airStoneSettling = true;
    airStoneFallVelocity = 0.0f;
    layoutDirty = true;
}

void Scene::setAirStonePositionX(float x) {
    airStoneX = clampf(x, 26.0f, float(W - 26));
    airStoneY = AirStoneDefaultY;
    airStoneDragged = airStoneSettling = false;
    airStoneFallVelocity = 0.0f;
}

// v6.0 Hidden Pentatonic Underwater Wind-Chime Play (5 notes within 6.5s -> Mini Fish Concert!)
void Scene::playWindChimeAt(float x, float y) {
    const int noteIdx = std::max(0, std::min(4, int((x * 5.0f) / float(W))));
    emitSound(static_cast<SoundEvent>(static_cast<int>(SoundEvent::MusicNote0) + noteIdx));
    if (time <= chimeWindowUntil) {
        ++chimeStreak;
    } else {
        chimeStreak = 1;
    }
    chimeWindowUntil = time + 6.5f;
    spawnTrailDot(x, std::max(32.0f, y - 8.0f), 0.0f, -14.0f, 3);
    if (chimeStreak >= 5) {
        chimeStreak = 0;
        chimeWindowUntil = -1.0f;
        chimeConcertUntil = time + 4.2f;
        emitSound(SoundEvent::ChimeConcert);
        // Invite up to 4 swimming fish into a delighted listening semicircle around the chime!
        int invited = 0;
        for (int i = 0; i < activeFishCount && invited < 4; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim) continue;
            const float dx = x - f.x;
            f.vx = dx >= 0.0f ? 26.0f : -26.0f;
            f.reactionUntil = std::max(f.reactionUntil, time + 2.6f);
            setFishMood(f, (invited & 1) ? FishMood::Heart : FishMood::Note, 2.8f);
            addAffection(f.species, 3);
            spawnHeart(f.x, f.y - 12.0f);
            ++invited;
        }
        completeDailyGoal(DailyPlay);
    }
}

// v6.0 Gentle Bedside Sunrise Wake-Up Alarm!
void Scene::setAlarm(bool enabled, uint8_t hour, uint8_t minute) {
    alarmEnabled = enabled;
    alarmHour = hour % 24;
    alarmMinute = minute % 60;
    if (!alarmEnabled) {
        alarmRinging = false;
        sunriseGlow = 0.0f;
        alarmRingElapsed = 0.0f;
    }
    alarmDismissMin = -1;
}

void Scene::cycleAlarmPreset() {
    static constexpr uint8_t presetH[6] = {6, 7, 7, 8, 8, 9};
    static constexpr uint8_t presetM[6] = {30, 0, 30, 0, 30, 0};
    if (!alarmEnabled) {
        setAlarm(true, presetH[0], presetM[0]);
    } else {
        int cur = -1;
        for (int i = 0; i < 6; ++i) {
            if (alarmHour == presetH[i] && alarmMinute == presetM[i]) { cur = i; break; }
        }
        if (cur >= 0 && cur < 5) {
            setAlarm(true, presetH[cur + 1], presetM[cur + 1]);
        } else {
            setAlarm(false, 7, 30);
        }
    }
    emitSound(alarmEnabled ? SoundEvent::ChimeBell : SoundEvent::TapWater);
}

bool Scene::dismissAlarm() {
    if (!alarmRinging && sunriseGlow <= 0.02f) return false;
    const bool wasRinging = alarmRinging;
    alarmRinging = false;
    sunriseGlow = 0.0f;
    alarmRingElapsed = 0.0f;
    alarmDismissDay = calDate.valid() ? calDate.code() : 1u;
    alarmDismissMin = int16_t(alarmMinutesOfDay());
    if (wasRinging) {
        alarmWakeBannerUntil = time + 4.5f;
        emitSound(SoundEvent::ChimeBell);
        for (int i = 0; i < activeFishCount && i < 3; ++i) {
            if (fish[i].activity == FishActivity::Swim) {
                setFishMood(fish[i], FishMood::Heart, 2.4f);
                spawnHeart(fish[i].x, fish[i].y - 12.0f);
            }
        }
    }
    return true;
}

void Scene::triggerAlarmNow() {
    alarmRinging = true;
    sunriseGlow = 1.0f;
    alarmRingElapsed = 0.0f;
    alarmChimeNext = 0.0f;
    // Gently wake sleeping fish out of the cave to greet the morning!
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity == FishActivity::Hidden || fish[i].activity == FishActivity::HiddenGrass) {
            fish[i].wakeTime = std::min(fish[i].wakeTime, time + 0.4f + float(i) * 0.35f);
        }
    }
}

// v7.0 Wall-Crawling Golden Mystery Snail, Origami Paper Boat, 3 Desk Clock Watchfaces & Fish Life Rhythms!
bool Scene::snailAtTouch(float x, float y) const {
    return inside(x, y) && fabsf(x - snail.x) <= 18.0f && fabsf(y - snail.y) <= 18.0f;
}

bool Scene::tapSnail(float x, float y) {
    if (!snailAtTouch(x, y)) return false;
    snail.tuckedUntil = time + 3.6f;
    if (snail.surface != 1) {
        // Shyly loses grip on the glass wall and tumbles gently down onto the sandy floor!
        snail.falling = true;
        snail.vy = 10.0f;
    }
    rippleX = snail.x;
    rippleY = snail.y;
    rippleTime = 0.36f;
    spawnTrailDot(snail.x, snail.y - 6.0f, snail.surface == 0 ? 12.0f : (snail.surface == 2 ? -12.0f : 0.0f), -16.0f, 2);
    spawnTrailDot(snail.x + 3.0f, snail.y - 10.0f, 0.0f, -20.0f, 1);
    emitSound(SoundEvent::BubblePop);
    completeDailyGoal(DailyPlay);
    return true;
}

void Scene::summonSnailToWall(uint8_t wall) {
    snail.falling = false;
    snail.tuckedUntil = -1.0f;
    if (wall == 0) {
        snail.surface = 0;
        snail.x = 11.0f;
        snail.y = 148.0f;
        snail.dir = -1;
    } else if (wall == 2) {
        snail.surface = 2;
        snail.x = float(W - 11);
        snail.y = 148.0f;
        snail.dir = 1;
    } else {
        snail.surface = 1;
        snail.x = 120.0f;
        snail.y = 231.0f;
        snail.dir = 1;
    }
}

bool Scene::spawnPaperBoat() {
    boat.active = true;
    v7Rng = v7Rng * 1664525u + 1013904223u;
    const bool fromLeft = ((v7Rng >> 16) & 1u) == 0u;
    boat.x = fromLeft ? 28.0f : float(W - 28);
    boat.vx = fromLeft ? 9.5f : -9.5f;
    boat.phase = 0.0f;
    boat.rock = 0.6f;
    boat.elapsed = 0.0f;
    boat.duration = 42.0f;
    boat.hopY = 0.0f;
    boat.hopVy = 0.0f;
    boat.waveCharge = 0.0f;
    boat.lastTiltSign = 0;
    boat.bannerUntil = time + 3.2f;
    boat.nextBoatIn = 380.0f + float((v7Rng >> 20) % 200u);
    emitSoundAt(SoundEvent::TapWater, boat.x);
    return true;
}

bool Scene::triggerBoatWaveHop() {
    if (!boat.active) return false;
    boat.hopVy = 76.0f;
    boat.hopY = std::max(boat.hopY, 1.5f);
    boat.rock = 1.0f;
    boat.waveCharge = 0.0f;
    rippleX = boat.x;
    rippleY = 38.0f;
    rippleTime = 0.56f;
    emitSoundAt(SoundEvent::BubblePop, boat.x);
    spawnPopBurst(boat.x, 36.0f, 2);
    spawnTrailDot(boat.x - 9.0f, 40.0f, -14.0f, -12.0f, 2);
    spawnTrailDot(boat.x + 9.0f, 40.0f, 14.0f, -12.0f, 2);
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity == FishActivity::Swim && fabsf(f.x - boat.x) < 120.0f) {
            f.reactionUntil = std::max(f.reactionUntil, time + 1.8f);
            setFishMood(f, FishMood::Note, 1.8f);
        }
    }
    return true;
}

bool Scene::spawnRollingPearl(float x) {
    v10Rng = v10Rng * 1664525u + 1013904223u;
    const float sx = x >= 0.0f ? clampf(x, 26.0f, float(W - 26)) : clampf(clamX, 26.0f, float(W - 26));
    const float dir = (fabsf(tiltX) > 0.08f) ? (tiltX >= 0.0f ? 1.0f : -1.0f)
                                             : (((v10Rng >> 16) & 1u) ? 1.0f : -1.0f);
    pearl.active = true;
    pearl.x = sx;
    pearl.y = 214.0f;
    pearl.vx = dir * 34.0f;
    pearl.vy = -56.0f;
    pearl.age = 0.0f;
    pearl.ttl = 14.0f;
    pearl.rot = 0.0f;
    pearl.boopCd = 0.5f;
    if (!luckyPearlBannerActive()) pearlBannerUntil = time + 3.2f;
    return true;
}

bool Scene::tapRollingPearl(float x, float y) {
    if (!pearl.active || !inside(x, y)) return false;
    const float dx = x - pearl.x, dy = y - pearl.y;
    if (dx * dx + dy * dy > 18.0f * 18.0f) return false;
    pearl.vy = -78.0f;
    pearl.vx = clampf(pearl.vx + (x < pearl.x ? 32.0f : -32.0f), -95.0f, 95.0f);
    pearl.ttl = std::min(22.0f, pearl.age + 10.0f);
    ++pearlBounces;
    emitSoundAt(SoundEvent::MusicNote2, pearl.x);
    spawnPopBurst(pearl.x, pearl.y - 6.0f, 0);
    spawnTrailDot(pearl.x, pearl.y - 6.0f, 0.0f, -18.0f, 2);
    return true;
}

void Scene::spawnBioSand(float x, float y, float r) {
    if (!(quiet || daylight < 0.38f) || y < 186.0f) return;
    BioSand *slot = nullptr;
    for (auto &b : bioSand) {
        if (!b.active) { slot = &b; break; }
    }
    if (!slot) {
        slot = &bioSand[0];
        for (auto &b : bioSand) {
            if (b.age > slot->age) slot = &b;
        }
    }
    *slot = {true, clampf(x, 12.0f, float(W - 12)), clampf(y, 206.0f, 236.0f), 0.0f, r};
}

unsigned Scene::activeBioSandCount() const {
    unsigned n = 0;
    for (const auto &b : bioSand) if (b.active) ++n;
    return n;
}

bool Scene::spawnDragonfly() {
    v10Rng = v10Rng * 1664525u + 1013904223u;
    const bool fromLeft = ((v10Rng >> 17) & 1u) == 0u;
    dfly.active = true;
    dfly.dir = fromLeft ? 1 : -1;
    dfly.kissed = false;
    dfly.x = fromLeft ? -16.0f : float(W + 16);
    dfly.y = 35.0f;
    dfly.vx = float(dfly.dir) * 44.0f;
    dfly.age = 0.0f;
    dfly.wingPhase = 0.0f;
    dfly.kissX = 96.0f + float((v10Rng >> 20) % 128u);
    dfly.nextIn = 38.0f + float((v10Rng >> 12) % 28u);
    return true;
}

uint8_t Scene::favoriteSpecies() const {
    uint8_t bestSp = activeFishCount > 0 ? fish[0].species : 0;
    int bestScore = -1;
    for (int i = 0; i < activeFishCount; ++i) {
        const uint8_t sp = fish[i].species;
        const int aff = sp < TotalSpeciesCount ? int(affection[sp]) : 0;
        const int score = aff * 2 + (isPinned(sp) ? 1 : 0);
        if (score > bestScore) {
            bestScore = score;
            bestSp = sp;
        }
    }
    return bestSp;
}

bool Scene::greetOwnerOnWake() {
    if (activeFishCount == 0) return false;
    const uint8_t favSp = favoriteSpecies();
    int favIdx = -1;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].species == favSp) { favIdx = i; break; }
    }
    if (favIdx < 0) favIdx = 0;
    auto &f = fish[favIdx];
    if (f.activity != FishActivity::Swim) {
        // Pick the highest-affection swimming fish if favorite is tucked deeply asleep in cave
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].activity == FishActivity::Swim) { favIdx = i; break; }
        }
    }
    auto &g = fish[favIdx];
    g.zTarget = 0.96f;
    g.glassPeekUntil = std::max(g.glassPeekUntil, time + 4.2f);
    g.reactionUntil = std::max(g.reactionUntil, time + 3.2f);
    g.napPose = 0.0f;
    g.vx = clampf((160.0f - g.x) * 0.9f, -34.0f, 34.0f);
    setFishMood(g, FishMood::Heart, 3.2f);
    spawnHeart(g.x, g.y - 12.0f);
    favGreetBannerUntil = time + 3.6f;
    emitSoundAt(SoundEvent::FishHappy, g.x);
    return true;
}

void Scene::triggerInstantSnap() {
    photoShutterAt = -1.0f;
    photoFrameAge = 0.0f;
    ++photoCalls;
    completeDailyGoal(DailyPlay);
    emitSound(SoundEvent::ShutterClick);
    snapSavedBannerUntil = time + 3.6f;
}

bool Scene::spawnGlassDewdrop(float x, float y) {
    GlassDewdrop *slot = nullptr;
    for (auto &d : dewdrops) {
        if (!d.active) { slot = &d; break; }
    }
    if (!slot) {
        slot = &dewdrops[0];
        for (auto &d : dewdrops) if (d.age > slot->age) slot = &d;
    }
    v11Rng = v11Rng * 1664525u + 1013904223u;
    const float sx = x >= 0.0f ? clampf(x, 28.0f, float(W - 28)) : (34.0f + float((v11Rng >> 16) % 252u));
    const float sy = clampf(y, 34.0f, 110.0f);
    *slot = {true, sx, sy, 0.0f, 8.5f + float((v11Rng >> 12) % 5u), 0.35f, 0.0f};
    slot->r = 2.8f + float((v11Rng >> 8) % 3u) * 0.45f;
    return true;
}

bool Scene::tapGlassDewdrop(float x, float y) {
    if (!inside(x, y)) return false;
    for (auto &d : dewdrops) {
        if (!d.active) continue;
        const float dx = x - d.x, dy = y - d.y;
        if (dx * dx + dy * dy <= 16.0f * 16.0f) {
            d.active = false;
            emitSoundAt(SoundEvent::TapWater, d.x);
            spawnTrailDot(d.x - 4.0f, d.y, -10.0f, -8.0f, 2);
            spawnTrailDot(d.x + 4.0f, d.y + 2.0f, 10.0f, -6.0f, 2);
            spawnTrailDot(d.x, d.y - 3.0f, 0.0f, -14.0f, 1);
            return true;
        }
    }
    return false;
}

unsigned Scene::activeGlassDewdrops() const {
    unsigned n = 0;
    for (const auto &d : dewdrops) if (d.active) ++n;
    return n;
}

bool Scene::popBubbleRing(float x, float y) {
    if (!inside(x, y)) return false;
    for (auto &br : bubbleRings) {
        if (!br.active) continue;
        const float dx = x - br.x, dy = y - br.y;
        const float reach = br.r + 14.0f;
        if (dx * dx + dy * dy <= reach * reach) {
            br.active = false;
            ++bubblesPopped;
            spawnPopBurst(br.x, br.y, 1);
            emitSoundAt(SoundEvent::MusicNote2, br.x);
            return true;
        }
    }
    return false;
}

bool Scene::paperBoatAtTouch(float x, float y) const {
    return boat.active && inside(x, y) && fabsf(x - boat.x) <= 22.0f && y >= 22.0f && y <= 58.0f;
}

bool Scene::tapPaperBoat(float x, float y) {
    if (!paperBoatAtTouch(x, y)) return false;
    boat.rock = 1.0f;
    boat.vx = clampf(boat.vx + (x < boat.x ? 16.0f : -16.0f), -26.0f, 26.0f);
    boat.duration = std::max(boat.duration, boat.elapsed + 18.0f);
    rippleX = boat.x;
    rippleY = 36.0f;
    rippleTime = 0.52f;
    spawnTrailDot(boat.x - 8.0f, 40.0f, -12.0f, 12.0f, 2);
    spawnTrailDot(boat.x + 8.0f, 40.0f, 12.0f, 10.0f, 2);
    spawnPopBurst(boat.x, 34.0f, 1);
    emitSound(SoundEvent::BubblePop);
    // Nearby swimming fish swim up happily to boop the paper boat hull!
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        if (fabsf(f.x - boat.x) < 110.0f) {
            f.reactionUntil = std::max(f.reactionUntil, time + 1.8f);
            setFishMood(f, FishMood::Note, 1.8f);
        }
    }
    completeDailyGoal(DailyPlay);
    return true;
}

void Scene::cycleBigClockStyle() {
    clockStyle = static_cast<BigClockStyle>((static_cast<uint8_t>(clockStyle) + 1u) % 4u);
    emitSound(SoundEvent::TapWater);
}

void Scene::triggerClockFlipAnim(int fromMinutes) {
    flipFromMin = (fromMinutes >= 0 && fromMinutes < 1440)
        ? fromMinutes
        : (clockMin > 0 ? (clockMin - 1) : 1439);
    flipAnimAge = 0.0f;
}

void Scene::triggerDistantThunder() {
    stormFlashAge = 0.0f;
    stormThunderAt = time + 0.62f;
}

void Scene::onUsbPowerChanged(bool nowUsb, uint16_t estBatteryMinutes) {
    usbBannerPlugged = nowUsb;
    usbBannerEstMin = estBatteryMinutes;
    usbBannerUntil = time + (nowUsb ? 3.8f : 4.4f);
    if (nowUsb) {
        emitSound(SoundEvent::MusicNote3);
        spawnShockWave(160.0f, 196.0f, 72.0f, 0.85f, 2);
        for (int k = 0; k < 4; ++k) {
            spawnBigBubble(58.0f + float(k) * 68.0f, 212.0f - float(k % 2) * 14.0f, 5.4f, uint8_t(k % 3));
        }
        for (int k = 0; k < 10; ++k) {
            spawnTrailDot(34.0f + float(k) * 28.0f, 224.0f, 0.0f, -26.0f - float(k % 3) * 8.0f, (k & 1) ? 3 : 2);
        }
    } else {
        emitSound(SoundEvent::TapWater);
    }
}

bool Scene::bestFriendsPair(int &idxA, int &idxB) const {
    idxA = idxB = -1;
    uint8_t bestA = 44, bestB = 44;
    for (int i = 0; i < activeFishCount; ++i) {
        const uint8_t sp = fish[i].species;
        const uint8_t aff = sp < TotalSpeciesCount ? affection[sp] : 0;
        if (aff > bestA) {
            bestB = bestA; idxB = idxA;
            bestA = aff; idxA = i;
        } else if (aff > bestB) {
            bestB = aff; idxB = i;
        }
    }
    return idxA >= 0 && idxB >= 0;
}

bool Scene::isMiddaySunbatheHour() const {
    return !quiet && daylight > 0.65f && (clockMin < 0 || (clockMin >= 690 && clockMin <= 870));
}

// v8.0 Zero-UI Hidden Micro-Game: Underwater Hide-and-Seek (long-press stone cave ~0.55s!)
bool Scene::startHideSeekGame() {
    if (hideSeek.active || activeFishCount == 0) return false;
    stopLaserToy();
    stopBreathingGuide();
    hideSeek = {};
    // Collect up to 4 active fish to scatter into 4 iconic hiding spots:
    // Spot 0: Stone Cave, Spot 1: Left Seagrass, Spot 2: Right Seagrass, Spot 3: Coral Anemone!
    int8_t pool[N]{};
    uint8_t poolCnt = 0;
    for (int i = 0; i < activeFishCount && poolCnt < 4; ++i) {
        if (fish[i].activity == FishActivity::Swim) pool[poolCnt++] = int8_t(i);
    }
    if (poolCnt < 2) {
        for (int i = 0; i < activeFishCount && poolCnt < 4; ++i) {
            bool dup = false;
            for (uint8_t k = 0; k < poolCnt; ++k) if (pool[k] == i) dup = true;
            if (!dup) pool[poolCnt++] = int8_t(i);
        }
    }
    if (poolCnt == 0) return false;
    hideSeek.active = true;
    hideSeek.totalCount = poolCnt;
    hideSeek.foundCount = 0;
    hideSeek.endAt = time + 18.0f;
    hideSeek.bannerKind = 0;
    hideSeek.bannerUntil = time + 3.2f;
    hideSeek.nextClueBubble = time + 0.6f;
    const float spotX[4] = {float(caveX), float(grassX[0]), float(grassX[1]), anemoneX};
    const float spotY[4] = {206.0f, float(grassY[0]) + 4.0f, float(grassY[1]) + 22.0f, anemoneY - 8.0f};
    for (uint8_t s = 0; s < poolCnt; ++s) {
        hideSeek.fishIdx[s] = pool[s];
        hideSeek.spotFound[s] = false;
        auto &f = fish[pool[s]];
        f.activity = (s == 1 || s == 2) ? FishActivity::HiddenGrass : FishActivity::Hidden;
        f.hiding = true;
        f.grassPatch = (s == 1) ? 0 : (s == 2) ? 1 : -2;
        f.grassSlot = 0;
        f.wakeTime = time + 24.0f;
        f.x = spotX[s];
        f.y = spotY[s];
        f.quirk = FishQuirk::None;
        spawnTrailDot(spotX[s], spotY[s] - 10.0f, (s & 1) ? -8.0f : 8.0f, -18.0f, 2);
        spawnTrailDot(spotX[s] + 4.0f, spotY[s] - 14.0f, 0.0f, -22.0f, 1);
    }
    emitSound(SoundEvent::ChimeBell);
    rippleX = float(caveX);
    rippleY = 200.0f;
    rippleTime = 0.55f;
    return true;
}

bool Scene::tapHideSeekSpot(float x, float y) {
    if (!hideSeek.active || !inside(x, y)) return false;
    const float spotX[4] = {float(caveX), float(grassX[0]), float(grassX[1]), anemoneX};
    const float spotY[4] = {200.0f, float(grassY[0]) + 4.0f, float(grassY[1]) + 22.0f, anemoneY - 10.0f};
    const int ix = int(x + 0.5f), iy = int(y + 0.5f);
    int bestS = -1;
    float bestD2 = 1e9f;
    for (uint8_t s = 0; s < hideSeek.totalCount; ++s) {
        if (hideSeek.spotFound[s]) continue;
        const float dx = x - spotX[s], dy = y - spotY[s];
        const float d2 = dx * dx + dy * dy;
        const bool hitProp = (s == 0 && caveAtTouch(ix, iy)) ||
                             (s == 1 && grassAtTouch(ix, iy) == 0) ||
                             (s == 2 && grassAtTouch(ix, iy) == 1) ||
                             (s == 3 && anemoneAtTouch(ix, iy));
        if ((d2 <= 36.0f * 36.0f || hitProp) && d2 < bestD2) {
            bestD2 = d2;
            bestS = int(s);
        }
    }
    if (bestS >= 0) {
        const uint8_t s = uint8_t(bestS);
        hideSeek.spotFound[s] = true;
        ++hideSeek.foundCount;
        const int idx = hideSeek.fishIdx[s];
        if (idx >= 0 && idx < activeFishCount) {
            auto &f = fish[idx];
            f.activity = FishActivity::Swim;
            f.hiding = false;
            f.grassPatch = -1;
            f.x = clampf(spotX[s], 28.0f, float(W - 28));
            f.y = clampf(spotY[s] - 18.0f, 48.0f, 178.0f);
            f.vx = (s & 1) ? 32.0f : -32.0f;
            f.vy = -24.0f;
            f.quirk = FishQuirk::LoopRoll;
            f.quirkUntil = time + 1.15f;
            f.rollAngle = 0.0f;
            f.quirkMidFired = false;
            f.reactionUntil = time + 2.2f;
            f.nextRest = time + 25.0f;
            setFishMood(f, FishMood::Heart, 2.4f);
            addAffection(f.species, 5);
            spawnHeart(f.x, f.y - 12.0f);
        }
        spawnPopBurst(spotX[s], spotY[s] - 10.0f, s % 3);
        rippleX = spotX[s];
        rippleY = spotY[s] - 8.0f;
        rippleTime = 0.45f;
        if (hideSeek.foundCount >= hideSeek.totalCount) {
            hideSeek.active = false;
            hideSeek.bannerKind = 2;
            hideSeek.bannerUntil = time + 4.4f;
            emitSound(SoundEvent::ChimeConcert);
            triggerDailyFireworks();
            dropFairyTreat(160.0f, 44.0f);
            completeDailyGoal(DailyPlay);
        } else {
            hideSeek.bannerKind = 1;
            hideSeek.bannerUntil = time + 1.9f;
            emitSound(SoundEvent::FishHappy);
        }
        return true;
    }
    return false;
}

// v9.0 Horizontal Ocean Current Wave, Hourly Fish Parade & Daily First-Meal Fortune Slip!
void Scene::triggerCurrentWave(int8_t dir, float y) {
    currentWaveDir = dir >= 0 ? 1 : -1;
    currentWaveY = clampf(y, 52.0f, 178.0f);
    currentWaveTimer = 2.8f;
    currentWaveBannerUntil = time + 2.4f;
    sloshVelocity = clampf(sloshVelocity + float(currentWaveDir) * 32.0f, -55.0f, 55.0f);
    emitSound(SoundEvent::Shake);
    completeDailyGoal(DailyPlay);
    for (int k = 0; k < 5; ++k) {
        const float sx = currentWaveDir > 0 ? (26.0f + float(k) * 34.0f) : (float(W - 26) - float(k) * 34.0f);
        const float sy = clampf(currentWaveY + float((k % 3) - 1) * 18.0f, 44.0f, 186.0f);
        spawnTrailDot(sx, sy, float(currentWaveDir) * 36.0f, -8.0f, (k & 1) ? 3 : 2);
    }
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        f.vx = clampf(f.vx + float(currentWaveDir) * 34.0f, -72.0f, 72.0f);
        f.reactionUntil = std::max(f.reactionUntil, time + 1.5f);
        setFishMood(f, FishMood::Note, 1.8f);
    }
}

bool Scene::triggerHourlyParade(int hour) {
    if (activeFishCount == 0 || hideSeek.active) return false;
    (void)hour;
    paradeTimer = 7.2f;
    paradeBannerUntil = time + 3.8f;
    paradeNextBubble = time + 0.1f;
    emitSound(SoundEvent::ChimeBell);
    uint8_t rank = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        f.quirk = FishQuirk::ParadeSwim;
        f.quirkUntil = time + 7.2f;
        f.buddyIndex = int8_t(rank++);
        f.reactionUntil = std::max(f.reactionUntil, time + 2.0f);
        setFishMood(f, FishMood::Note, 2.4f);
        spawnTrailDot(f.x, f.y - 10.0f, 0.0f, -15.0f, 3);
        if ((i % 2) == 0) spawnBigBubble(f.x, f.y - 12.0f, 5.6f, uint8_t(i % 3));
    }
    return rank > 0;
}

void Scene::maybeTriggerDailyFortune(float x, float y) {
    if (!calDate.valid()) return;
    const uint32_t code = calDate.code();
    if ((dailyGoals & DailyFeed) != 0 || fortuneDateCode == code) return;
    fortuneDateCode = code;
    fortuneIdx = static_cast<uint8_t>((calDate.year * 7u + calDate.month * 31u + calDate.day * 13u) % 8u);
    fortuneBannerUntil = time + 4.8f;
    emitSound(SoundEvent::LuckyPearl);
    spawnBigBubble(clampf(x, 36.0f, float(W - 36)), clampf(y + 6.0f, 44.0f, 165.0f), 6.2f, 2);
    spawnHeart(clampf(x, 36.0f, float(W - 36)), clampf(y - 6.0f, 36.0f, 150.0f));
}

uint8_t Scene::speciesMoodCode(unsigned sp) const {
    if (sp >= TotalSpeciesCount) return 0;
    int bA = -1, bB = -1;
    const bool hasBesties = bestFriendsPair(bA, bB);
    for (int i = 0; i < activeFishCount; ++i) {
        const auto &f = fish[i];
        if (f.species != sp) continue;
        if (f.activity == FishActivity::Hidden || f.activity == FishActivity::HiddenGrass ||
            f.activity == FishActivity::PeekGrass) return 5; // Hiding in grass/cave!
        if (time < f.glassPeekUntil || time < f.petBlissUntil) return 6; // Peeking at you / being petted!
        if (f.quirk == FishQuirk::BubbleElevator || f.quirk == FishQuirk::ParadeSwim) return 7; // Parade / Bubble ride!
        if (f.napPose > 0.35f) return 2; // Sleepy nap!
        if (f.quirk == FishQuirk::Sunbathe) return 4; // Sunbathing!
        if (f.quirk == FishQuirk::BestieSwim || (hasBesties && (i == bA || i == bB))) return 3; // Best friends!
        if (f.hunger >= 0.70f) return 1; // Hungry
        return 0; // Happy & full
    }
    return 0;
}

void Scene::startleDeepSchool(float fromX) {
    if (school.turnCd > 0.0f) return;
    school.dir = (school.cx >= fromX) ? 1 : -1;
    school.boost = 1.0f;
    school.turnCd = 0.85f;
}

void Scene::spawnSandPuff(float x, float y, float vx, float vy) {
    SandPuff *slot = nullptr;
    for (auto &sp : sandPuffs) {
        if (!sp.active) { slot = &sp; break; }
    }
    if (!slot) {
        slot = &sandPuffs[0];
        for (auto &sp : sandPuffs) if (sp.age > slot->age) slot = &sp;
    }
    v13Rng = v13Rng * 1664525u + 1013904223u;
    const float rr = 2.6f + float((v13Rng >> 16) % 3u) * 0.7f;
    *slot = {true, clampf(x, 12.0f, float(W - 12)), clampf(y, 206.0f, 236.0f), vx, vy, rr, 0.0f};
}

unsigned Scene::activeSandPuffs() const {
    unsigned n = 0;
    for (const auto &sp : sandPuffs) if (sp.active) ++n;
    return n;
}

bool Scene::tapHermit(float x, float y) {
    if (!inside(x, y)) return false;
    if (fabsf(x - hermit.x) > 18.0f || y < hermit.y - 20.0f || y > hermit.y + 8.0f) return false;
    hermit.hideUntil = time + 3.6f;
    hermit.inspectUntil = -1.0f;
    emitSound(SoundEvent::CrabShy);
    rippleX = hermit.x;
    rippleY = hermit.y - 8.0f;
    rippleTime = 0.38f;
    spawnTrailDot(hermit.x - 4.0f, hermit.y - 10.0f, -6.0f, -14.0f, 2);
    spawnTrailDot(hermit.x + 4.0f, hermit.y - 10.0f, 6.0f, -16.0f, 2);
    completeDailyGoal(DailyPlay);
    return true;
}

bool Scene::spawnSpareHermitShell(float atX) {
    hermit.spareActive = true;
    hermit.spareStyle = uint8_t((hermit.shellStyle + 1 + (random() & 1)) % 3);
    if (atX >= 54.0f && atX <= 122.0f) {
        hermit.spareX = atX;
    } else {
        float cand = (hermit.x < 88.0f) ? (104.0f + float(random() % 18)) : (56.0f + float(random() % 20));
        hermit.spareX = clampf(cand, 54.0f, 122.0f);
    }
    hermit.spareY = 231.0f;
    hermit.nextSpareIn = 48.0f + float(random() % 32);
    return true;
}

bool Scene::spawnShootingStar() {
    star.active = true;
    star.wished = false;
    star.age = 0.0f;
    star.duration = 2.6f;
    const bool goRight = (random() & 1) == 0;
    star.startX = goRight ? (34.0f + float(random() % 56)) : (230.0f + float(random() % 54));
    star.startY = 14.0f + float(random() % 14);
    star.vx = goRight ? 76.0f : -76.0f;
    star.vy = 14.5f;
    star.nextIn = 34.0f + float(random() % 28);
    return true;
}

bool Scene::wishOnShootingStar(float x, float y) {
    if (!shootingStarActive() || !inside(x, y)) return false;
    star.wished = true;
    star.active = false;
    starWishBannerUntil = time + 4.2f;
    emitSound(SoundEvent::MermaidChime);
    spawnShockWave(x, clampf(y, 44.0f, 180.0f), 64.0f, 0.95f, 1);
    spawnPopBurst(x, clampf(y, 44.0f, 180.0f), 2);
    dropFairyTreat(clampf(x, 36.0f, float(W - 36)), clampf(y, 44.0f, 128.0f));
    for (int i = 0; i < activeFishCount; ++i) {
        addAffection(fish[i].species, 5);
        if (fish[i].activity == FishActivity::Swim) {
            setFishMood(fish[i], FishMood::Heart, 2.2f);
            if (i % 2 == 0) spawnHeart(fish[i].x, fish[i].y - 12.0f);
        }
    }
    ++starWishes;
    badgesDirty = true;
    checkMilestoneBadges();
    completeDailyGoal(DailyPlay);
    return true;
}

uint8_t Scene::currentSeason() const {
    if (!calDate.valid()) return 255;
    const uint8_t m = calDate.month;
    if (m >= 3 && m <= 5) return 0; // Spring
    if (m >= 6 && m <= 8) return 1; // Summer
    if (m >= 9 && m <= 11) return 2; // Autumn
    return 3; // Winter (12, 1, 2)
}

void Scene::setSpeciesHat(unsigned sp, uint8_t style) {
    if (sp >= TotalSpeciesCount) return;
    const uint8_t next = style < HatStyleCount ? style : 0;
    if (speciesHats[sp] != next) {
        speciesHats[sp] = next;
        hatsDirty = true;
    }
}

uint8_t Scene::cycleSpeciesHat(unsigned sp) {
    if (sp >= TotalSpeciesCount) return 0;
    const uint8_t next = uint8_t((speciesHats[sp] + 1) % HatStyleCount);
    speciesHats[sp] = next;
    hatsDirty = true;
    emitSound(SoundEvent::MusicNote4);
    return next;
}

void Scene::restoreSpeciesHats(const uint8_t *hats, unsigned count) {
    if (!hats) return;
    const unsigned n = std::min<unsigned>(count, TotalSpeciesCount);
    for (unsigned i = 0; i < n; ++i) {
        speciesHats[i] = hats[i] < HatStyleCount ? hats[i] : 0;
    }
    hatsDirty = false;
}

void Scene::startLaserToy(float x, float y) {
    stopBreathingGuide();
    laserX = clampf(x, 28.0f, float(W - 28));
    laserY = clampf(y, 44.0f, 192.0f);
    laserVx = (random() & 1) ? 94.0f : -94.0f;
    laserVy = (random() & 1) ? 62.0f : -62.0f;
    laserUntil = time + 15.0f;
    laserZigIn = 0.85f;
    laserBumpCd = 0.0f;
    for (int i = 0; i < 4; ++i) { laserTrailX[i] = laserX; laserTrailY[i] = laserY; }
    emitSound(SoundEvent::GlassTap);
    completeDailyGoal(DailyPlay);
}

void Scene::moveLaserToy(float x, float y) {
    if (!laserActive()) return;
    laserX = clampf(x, 26.0f, float(W - 26));
    laserY = clampf(y, 42.0f, 194.0f);
    laserUntil = std::max(laserUntil, time + 5.0f);
    laserZigIn = 0.65f;
}

void Scene::startBreathingGuide(float durationSec) {
    stopLaserToy();
    breathStart = time;
    breathUntil = time + std::max(19.0f, durationSec);
    lastBreathPhase = 255;
    emitSound(SoundEvent::MusicNote1);
}

uint8_t Scene::breathingPhase() const {
    if (!breathingActive()) return 0;
    const float cyc = fmodf(std::max(0.0f, time - breathStart), 19.0f);
    if (cyc < 4.0f) return 0;      // 4s Inhale
    if (cyc < 11.0f) return 1;     // 7s Hold
    return 2;                      // 8s Exhale
}

float Scene::breathingPhaseProgress() const {
    if (!breathingActive()) return 0.0f;
    const float cyc = fmodf(std::max(0.0f, time - breathStart), 19.0f);
    if (cyc < 4.0f) return clampf(cyc / 4.0f, 0.0f, 1.0f);
    if (cyc < 11.0f) return clampf((cyc - 4.0f) / 7.0f, 0.0f, 1.0f);
    return clampf((cyc - 11.0f) / 8.0f, 0.0f, 1.0f);
}

float Scene::breathingPhaseRemaining() const {
    if (!breathingActive()) return 0.0f;
    const float cyc = fmodf(std::max(0.0f, time - breathStart), 19.0f);
    if (cyc < 4.0f) return 4.0f - cyc;
    if (cyc < 11.0f) return 11.0f - cyc;
    return 19.0f - cyc;
}

bool Scene::setCustomBottleNote(unsigned slot, uint8_t w, uint8_t h, const uint8_t *bits, const char *ascii) {
    if (slot >= MaxBottleNotes) return false;
    auto &n = bottleNotes[slot];
    n = CustomBottleNote{};
    const bool hasBits = bits != nullptr && w > 0 && w <= BottleNoteW && h > 0 && h <= BottleNoteH;
    const bool hasAscii = ascii != nullptr && ascii[0] != '\0';
    if (!hasBits && !hasAscii) return false;
    n.active = true;
    if (hasBits) {
        n.width = w;
        n.height = h;
        const size_t stride = (size_t(w) + 7u) / 8u;
        const size_t bytes = std::min<size_t>(stride * size_t(h), BottleNoteBytes);
        std::memcpy(n.bits, bits, bytes);
    }
    if (hasAscii) {
        std::strncpy(n.asciiFallback, ascii, sizeof(n.asciiFallback) - 1);
        n.asciiFallback[sizeof(n.asciiFallback) - 1] = '\0';
    }
    bottleNotesDirty = true;
    return true;
}

bool Scene::appendCustomBottleNote(uint8_t w, uint8_t h, const uint8_t *bits, const char *ascii) {
    unsigned target = nextBottleNoteSlot % MaxBottleNotes;
    for (unsigned i = 0; i < MaxBottleNotes; ++i) {
        if (!bottleNotes[i].active) { target = i; break; }
    }
    if (!setCustomBottleNote(target, w, h, bits, ascii)) return false;
    nextBottleNoteSlot = uint8_t((target + 1) % MaxBottleNotes);
    return true;
}

void Scene::clearCustomBottleNotes() {
    for (auto &n : bottleNotes) n = CustomBottleNote{};
    nextBottleNoteSlot = 0;
    bottleNoteReadCursor = 0;
    activeBottleNoteIdx = -1;
    bottleNoteCardUntil = -1.0f;
    bottleNotesDirty = true;
}

unsigned Scene::customBottleNoteCount() const {
    unsigned count = 0;
    for (const auto &n : bottleNotes) if (n.active) ++count;
    return count;
}

void Scene::showBottleNoteCard(int slot, float durationSec) {
    if (slot < 0 || slot >= MaxBottleNotes || !bottleNotes[slot].active) return;
    activeBottleNoteIdx = int8_t(slot);
    bottleNoteCardUntil = time + std::max(1.0f, durationSec);
}

bool Scene::setFishNickname(uint8_t species, uint8_t w, uint8_t h, const uint8_t *bits, const char *ascii) {
    if (species >= TotalSpeciesCount) return false;
    const bool hasBits = bits != nullptr && w > 0 && w <= FishNameW && h > 0 && h <= FishNameH;
    const bool hasAscii = ascii != nullptr && ascii[0] != '\0';
    if (!hasBits && !hasAscii) return false;
    int target = -1;
    for (int i = 0; i < MaxCustomFishNames; ++i) {
        if (fishNames[i].active && fishNames[i].species == species) { target = i; break; }
    }
    if (target < 0) {
        for (int i = 0; i < MaxCustomFishNames; ++i) {
            if (!fishNames[i].active) { target = i; break; }
        }
    }
    if (target < 0) {
        target = int(nextFishNameSlot % MaxCustomFishNames);
        nextFishNameSlot = uint8_t((target + 1) % MaxCustomFishNames);
    }
    auto &n = fishNames[target];
    n = CustomFishName{};
    n.active = true;
    n.species = species;
    if (hasBits) {
        n.width = w;
        n.height = h;
        const size_t stride = (size_t(w) + 7u) / 8u;
        const size_t bytes = std::min<size_t>(stride * size_t(h), FishNameBytes);
        std::memcpy(n.bits, bits, bytes);
    }
    if (hasAscii) {
        std::strncpy(n.asciiFallback, ascii, sizeof(n.asciiFallback) - 1);
        n.asciiFallback[sizeof(n.asciiFallback) - 1] = '\0';
    }
    nicknamesDirty = true;
    return true;
}

void Scene::clearFishNicknames() {
    for (auto &n : fishNames) n = CustomFishName{};
    nextFishNameSlot = 0;
    namePopupFishIdx = -1;
    namePopupUntil = -1.0f;
    nicknamesDirty = true;
}

unsigned Scene::customFishNameCount() const {
    unsigned count = 0;
    for (const auto &n : fishNames) if (n.active) ++count;
    return count;
}

const Scene::CustomFishName *Scene::fishNicknameForSpecies(unsigned species) const {
    if (species >= TotalSpeciesCount) return nullptr;
    for (const auto &n : fishNames) {
        if (n.active && n.species == species) return &n;
    }
    return nullptr;
}

void Scene::restoreMilestoneBadges(uint8_t mask, uint16_t wishes) {
    milestoneBadges = mask & ((1u << MilestoneBadgeCount) - 1u);
    starWishes = wishes;
    badgesDirty = false;
}

void Scene::checkMilestoneBadges() {
    uint8_t earned = 0;
    if (companionDays >= 7) earned |= (1u << 0);        // 七日陪伴
    if (meals >= 100) earned |= (1u << 1);              // 百次投喂
    unsigned threeStarCount = 0;
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        if (affectionStars(sp) >= 3) ++threeStarCount;
    }
    if (threeStarCount >= 3) earned |= (1u << 2);       // 满星家族
    unsigned seenWonders = 0;
    for (int i = 0; i < WonderKindCount; ++i) {
        if (wonderCounts[i] > 0) ++seenWonders;
    }
    if (seenWonders >= 6) earned |= (1u << 3);          // 奇遇收集家
    if (focusSessions >= 5) earned |= (1u << 4);        // 专注达人
    if (starWishes >= 1 || bottlesOpened >= 3) earned |= (1u << 5); // 星愿捕手
    const uint8_t newlyUnlocked = earned & uint8_t(~milestoneBadges);
    if (newlyUnlocked != 0) {
        milestoneBadges |= newlyUnlocked;
        badgesDirty = true;
        badgeBannerUntil = time + 4.8f;
        emitSound(SoundEvent::BubbleComboMax);
        for (int k = 0; k < 5; ++k) {
            spawnBigBubble(48.0f + k * 56.0f, 186.0f - (k % 2) * 16.0f, 6.2f, uint8_t(k % 3));
        }
    }
}

bool Scene::interact(float x, float y) {
    if (!inside(x, y)) return false;
    idleAttentionTimer = 0.0f;
    begAttentionIdx = -1;
    if (tapHydratePrompt(x, y)) return true;
    if (hideSeek.active && tapHideSeekSpot(x, y)) return true;
    if (breathingActive()) {
        stopBreathingGuide();
        return true;
    }
    if (laserActive()) {
        moveLaserToy(x, y);
        return true;
    }
    if (shootingStarActive() && wishOnShootingStar(x, y)) return true;
    if (tapLanternfish(x, y)) return true;
    if (tapMermaid(x, y)) return true;
    if (tapBottle(x, y)) return true;
    if (tapSubmarine(x, y)) return true;
    if (brushSandTreasure(x, y)) return true;
    if (tapVisitor(x, y)) return true;
    if (tapDropInGuest(x, y)) return true;
    if (tapGlassDewdrop(x, y)) return true;
    if (popBubbleRing(x, y)) return true;
    if (popBubble(x, y)) return true;
    if (tapChest(x, y)) return true;
    if (tapPaperBoat(x, y)) return true;
    if (tapSnail(x, y)) return true;
    if (tapRollingPearl(x, y)) return true;
    if (tapHermit(x, y)) return true;
    if (tapCrab(x, y)) return true;
    if (tapGardenEels(x, y)) return true;
    if (tapAnemone(x, y)) return true;
    if (tapClam(x, y)) return true;
    if (tapCharm(x, y)) return true;
    return interactFish(x, y);
}

bool Scene::petFishAt(float x, float y) {
    bool petted = false;
    const bool gentleStroke = (stirVx * stirVx + stirVy * stirVy) < 115.0f * 115.0f;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        const float dx = x - f.x, dy = y - f.y;
        if (dx * dx + dy * dy > 24.0f * 24.0f) continue;
        if (gentleStroke) {
            // Smooth continuous petting keeps fish leaning warmly into finger with '^ ^' eyes & rosy blush!
            f.petBlissUntil = std::max(f.petBlissUntil, time + 1.35f);
            f.scareUntil = 0.0f;
        }
        if (time < f.petCooldown) continue;
        f.petCooldown = time + 1.05f;
        f.reactionUntil = std::max(f.reactionUntil, time + 2.1f);
        if (gentleStroke) {
            f.vx *= 0.42f;
            f.vy = clampf((y - f.y) * 0.6f - 4.0f, -12.0f, 8.0f);
            setFishMood(f, FishMood::Heart, 1.5f);
            spawnHeart(f.x, f.y - 12.0f);
        } else {
            f.vy -= 14.0f;
        }
        if (affectionStars(f.species) >= 3) f.crownGlintUntil = time + 1.5f;
        ++pets;
        addAffection(f.species, 4);
        spawnTrailDot(f.x - 4, f.y - 10, -8.0f, -18.0f, 3);
        spawnTrailDot(f.x + 5, f.y - 12, 8.0f, -20.0f, 2);
        emitSound(gentleStroke ? SoundEvent::PetPurr : SoundEvent::FishHappy);
        completeDailyGoal(DailyPlay);
        petted = true;
    }
    return petted;
}

bool Scene::triggerVortex(float cx, float cy, int dir) {
    if (!inside(cx, cy)) return false;
    vortexCx = clampf(cx, 54.0f, float(W - 54));
    vortexCy = clampf(cy, 64.0f, 166.0f);
    vortexDir = dir >= 0 ? 1.0f : -1.0f;
    vortexTimer = 5.2f;
    vortexStrength = std::max(vortexStrength, 0.35f);
    vortexRewarded = false;
    rippleX = vortexCx;
    rippleY = vortexCy;
    rippleTime = 0.50f;
    for (int k = 0; k < 4; ++k) {
        const float ang = float(k) * 1.5708f;
        spawnTrailDot(vortexCx + cosf(ang) * 20.0f, vortexCy + sinf(ang) * 13.0f,
                      -sinf(ang) * 14.0f * vortexDir, cosf(ang) * 9.0f * vortexDir, 2);
    }
    completeDailyGoal(DailyPlay);
    emitSound(SoundEvent::VortexSwirl);
    return true;
}

void Scene::stirWater(float x, float y) {
    if (!inside(x, y)) return;
    if (laserActive()) {
        moveLaserToy(x, y);
        return;
    }
    idleAttentionTimer = 0.0f;
    begAttentionIdx = -1;
    if (!stirring) {
        stirring = true;
        stirX = lastTrailX = stirCenterX = x;
        stirY = lastTrailY = stirCenterY = y;
        swipeStartX = x;
        swipeStartY = y;
        swipeStartAt = time;
        swipeMaxDevY = 0.0f;
        swipeFired = false;
        stirVx = stirVy = 0;
        stirAngleAccum = stirPathLen = 0.0f;
        stirHasAngle = false;
        stirEnergy = 0.65f;
        spawnTrailDot(x, y, 0, -10.0f, 3);
    } else {
        const float dx = x - stirX, dy = y - stirY;
        stirVx = clampf(stirVx * 0.55f + dx * 6.5f, -120.0f, 120.0f);
        stirVy = clampf(stirVy * 0.55f + dy * 6.5f, -120.0f, 120.0f);
        stirX = x;
        stirY = y;
        stirEnergy = 1.0f;
        swipeMaxDevY = std::max(swipeMaxDevY, fabsf(y - swipeStartY));
        // Detect crisp horizontal finger swipe across water -> summon sweeping Ocean Current Wave!
        if (!swipeFired && !vortexActive() && fabsf(stirAngleAccum) < 1.6f && (time - swipeStartAt) <= 0.60f) {
            const float sdx = x - swipeStartX;
            if (fabsf(sdx) >= 48.0f && swipeMaxDevY <= 26.0f) {
                swipeFired = true;
                triggerCurrentWave(sdx >= 0.0f ? 1 : -1, (y + swipeStartY) * 0.5f);
            }
        }
        // Detect smooth clockwise or counter-clockwise finger circle -> summon swirling water vortex!
        const float stepD = hypotf(dx, dy);
        if (stepD >= 2.0f) {
            stirCenterX += (x - stirCenterX) * 0.14f;
            stirCenterY += (y - stirCenterY) * 0.14f;
            const float rad = hypotf(x - stirCenterX, y - stirCenterY);
            if (rad >= 8.0f && rad <= 78.0f) {
                const float ang = atan2f(y - stirCenterY, x - stirCenterX);
                if (stirHasAngle) {
                    float da = ang - stirLastAngle;
                    if (da > 3.1415926f) da -= 6.2831853f;
                    else if (da < -3.1415926f) da += 6.2831853f;
                    if (fabsf(da) < 1.85f) {
                        stirAngleAccum += da;
                        stirPathLen += stepD;
                    }
                }
                stirLastAngle = ang;
                stirHasAngle = true;
            }
            if (fabsf(stirAngleAccum) >= 4.0f && stirPathLen >= 68.0f) {
                const int dir = stirAngleAccum >= 0.0f ? 1 : -1;
                if (!vortexActive()) {
                    triggerVortex(stirCenterX, stirCenterY, dir);
                } else {
                    vortexCx += (clampf(stirCenterX, 54.0f, float(W - 54)) - vortexCx) * 0.35f;
                    vortexCy += (clampf(stirCenterY, 64.0f, 166.0f) - vortexCy) * 0.35f;
                    vortexDir = float(dir);
                    vortexTimer = std::max(vortexTimer, 4.6f);
                }
                stirAngleAccum *= 0.2f;
                stirPathLen = 0.0f;
            }
        }
        const float tdx = x - lastTrailX, tdy = y - lastTrailY;
        if (tdx * tdx + tdy * tdy >= 28.0f) {
            spawnTrailDot(x, y, stirVx * 0.14f, stirVy * 0.14f - 8.0f, (random() & 1) ? 3 : 2);
            if (blueTearsActive()) {
                spawnBioGlow(x, y, stirVx * 0.16f, stirVy * 0.14f - 4.0f);
                spawnBioGlow(x + float(int(random() % 9) - 4), y + float(int(random() % 9) - 4),
                             stirVx * 0.08f, -6.0f);
            }
            if (starlightWandActive() && (random() % 3) == 0) {
                spawnPetal(x, y, stirVx * 0.08f, -8.0f - float(random() % 6), 1);
            }
            lastTrailX = x;
            lastTrailY = y;
        }
    }
    // Gentle sideways finger nudge launches a big bubble into Keepy-Uppy play-ball mode instead of popping it!
    const bool gentleSideNudge = fabsf(stirVx) > fabsf(stirVy) * 1.15f && fabsf(stirVx) >= 12.0f && fabsf(stirVx) <= 85.0f;
    if (!(gentleSideNudge && nudgeBubble(x, y, stirVx, stirVy))) {
        popBubble(x, y, 13.0f);
    }
    wipeMist(x, y);
    tapGlassDewdrop(x, y);
    popBubbleRing(x, y);
    brushSandTreasure(x, y);
    if (y >= 188.0f && (quiet || daylight < 0.38f)) {
        spawnBioSand(x, y, 7.5f);
    }
    if (y >= 198.0f) {
        // v13.0 Tactile seabed sand puffs kicked up gently by fingertip!
        const int puffCnt = (sandTreasureBuried() && fabsf(x - treasure.x) < 38.0f) ? 3 : 2;
        for (int k = 0; k < puffCnt; ++k) {
            v13Rng = v13Rng * 1664525u + 1013904223u;
            const float ox = float(int((v13Rng >> 16) % 11u) - 5);
            const float svx = clampf(stirVx * 0.14f + ox * 1.4f, -24.0f, 24.0f);
            spawnSandPuff(x + ox, clampf(y + 4.0f, 214.0f, 234.0f), svx, -12.0f - float(k) * 4.0f);
        }
    }
    bool eelSpooked = false;
    for (const auto &e : eels) {
        const float edx = x - e.x, edy = y - (e.y - 10.0f);
        if (edx * edx + edy * edy < 52.0f * 52.0f) { eelSpooked = true; break; }
    }
    if (eelSpooked) {
        for (int ei = 0; ei < GardenEelCount; ++ei) {
            eels[ei].hideUntil = std::max(eels[ei].hideUntil, time + 2.3f + ei * 0.25f);
        }
    }
    if (wonder.type == WonderType::Mermaid && wonder.stage < 2) {
        const float mdx = x - wonder.x, mdy = y - wonder.y;
        if (mdx * mdx + mdy * mdy < 46.0f * 46.0f) tapMermaid(wonder.x, wonder.y);
    }
    petFishAt(x, y);
}

void Scene::endStir() {
    stirring = false;
    stirHoldTime = 0.0f;
    stirAngleAccum = stirPathLen = 0.0f;
    stirHasAngle = false;
    lastTrailX = lastTrailY = -999;
}

bool Scene::allSwimmingFishFull() const {
    bool anySwimming = false;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity != FishActivity::Swim) continue;
        anySwimming = true;
        if (time >= fish[i].fullUntil) return false;
    }
    return anySwimming;
}

unsigned Scene::scatterFood(float x, float y, unsigned count) {
    if (!inside(x, y) || count == 0) return 0;
    const unsigned want = std::min(count, 5u);
    // Drop right where the finger pinches across the entire width without stacking against glass!
    const float span = want == 2 ? 13.0f : (want == 3 ? 17.0f : 38.0f);
    const float center = clampf(x, 18.0f + span, float(W) - 18.0f - span);
    const float depth = clampf(y, 31.0f, 162.0f);
    static constexpr float off5[5] = {0, -20, 20, -38, 38};
    static constexpr float stg5[5] = {0, -7, 8, 15, -4};
    static constexpr float off3[3] = {0, -15, 15};
    static constexpr float stg3[3] = {0, -6, 6};
    const float jitter = float(int(random() % 11) - 5);
    unsigned added = 0;
    for (unsigned i = 0; i < want; ++i) {
        const float ox = want == 2 ? ((i == 0 ? -10.0f : 10.0f) + jitter * 0.6f)
                       : want == 3 ? (off3[i] + jitter * 0.4f) : off5[i];
        const float oy = want == 2 ? (i == 0 ? -4.0f : 5.0f)
                       : want == 3 ? stg3[i] : stg5[i];
        const float px = clampf(center + ox, 18.0f, float(W - 18));
        const float py = clampf(depth + oy, 30.0f, 178.0f);
        if (!addPellet(px, py, ox * .34f, 9.5f + i * 1.2f)) break;
        ++added;
    }
    if (added) {
        maybeTriggerDailyFortune(center, depth);
        completeDailyGoal(DailyFeed);
        splash(center, depth);
        emitSound(want <= 2 ? SoundEvent::TapWater : SoundEvent::ScatterFood);
    }
    return added;
}
void Scene::setDaylight(float value) {
    if (isfinite(value)) daylightTarget = clampf(value, 0, 1);
}

void Scene::applyClockMinutes(int minutes, bool initialSync) {
    const int prevClock = clockMin;
    clockMin = (minutes >= 0 && minutes < 1440) ? minutes : -1;
    if (clockMin < 0) {
        warmGlowTarget = 0.0f;
        daylightTarget = 1.0f;
        return;
    }
    if (!initialSync && prevClock >= 0 && prevClock != clockMin) {
        triggerClockFlipAnim(prevClock);
    }
    syncOfflineDigestion();
    // Gentle daytime hourly chime easter egg: soft underwater bell + cheerful fish bubbles!
    const int curHour = (clockMin / 60) % 24;
    const int curMin = clockMin % 60;
    if (initialSync || lastChimeHour < 0) {
        lastChimeHour = int8_t(curHour);
    } else if (curHour != lastChimeHour) {
        lastChimeHour = int8_t(curHour);
        if (hourlyChimeEnabled && curMin <= 1 && !quiet && curHour >= 8 && curHour <= 22 && !hideSeek.active) {
            triggerHourlyParade(curHour);
        }
    }
    const auto sky = skyForClock(clockMin);
    if (!autoDayNight) {
        // Pure manual mode: never auto-toggle quiet; still show lovely dawn/sunset glow when in daytime!
        daylightTarget = quiet ? 0.0f : (sky.naturalNight ? 1.0f : sky.daylight);
        warmGlowTarget = quiet ? 0.0f : (sky.naturalNight ? 0.0f : sky.warmGlow);
        lastNaturalNight = sky.naturalNight;
        return;
    }
    if (initialSync) {
        lastNaturalNight = sky.naturalNight;
        if (!curtainActive && quiet != sky.naturalNight) {
            setQuiet(sky.naturalNight, true);
        }
    } else if (curtainActive) {
        // "Pulling the curtain": stay locked in user's manual choice until natural time
        // catches up to match OR crosses into the next natural phase!
        if (sky.naturalNight == quiet) {
            curtainActive = false;
        } else if (sky.naturalNight != lastNaturalNight && !sky.naturalNight) {
            // Crossed natural sunrise (06:00) -> gently reopen curtain for the new morning!
            curtainActive = false;
            setQuiet(false);
        }
        lastNaturalNight = sky.naturalNight;
    } else {
        lastNaturalNight = sky.naturalNight;
        if (quiet != sky.naturalNight) {
            setQuiet(sky.naturalNight);
        }
    }
    // Night-time manual "daytime lamp" uses clear sunny blue sky (warmGlow=0, daylight=1)!
    if (curtainActive && !quiet && sky.naturalNight) {
        daylightTarget = 1.0f;
        warmGlowTarget = 0.0f;
    } else if (quiet) {
        daylightTarget = 0.0f;
        warmGlowTarget = 0.0f;
    } else {
        daylightTarget = sky.daylight;
        warmGlowTarget = sky.warmGlow;
    }
}

void Scene::setAutoDayNight(bool enabled) {
    autoDayNight = enabled;
    curtainActive = false;
    if (clockMin >= 0) applyClockMinutes(clockMin, false);
}

void Scene::toggleManualDayNight() {
    const bool nextQuiet = !quiet;
    setQuiet(nextQuiet);
    if (autoDayNight && clockMin >= 0) {
        const auto sky = skyForClock(clockMin);
        curtainActive = (nextQuiet != sky.naturalNight);
        if (!nextQuiet && sky.naturalNight) {
            daylightTarget = 1.0f;
            warmGlowTarget = 0.0f;
        } else if (!nextQuiet) {
            daylightTarget = sky.daylight;
            warmGlowTarget = sky.warmGlow;
        }
    } else {
        curtainActive = false;
        if (!nextQuiet) {
            daylightTarget = 1.0f;
            warmGlowTarget = 0.0f;
        }
    }
}

void Scene::setAutoSleepMinutes(uint8_t mins) {
    autoSleepMin = (mins == 5 || mins == 15 || mins == 30) ? mins : 0;
}

void Scene::cycleAutoSleep() {
    if (autoSleepMin == 0) autoSleepMin = 5;
    else if (autoSleepMin == 5) autoSleepMin = 15;
    else if (autoSleepMin == 15) autoSleepMin = 30;
    else autoSleepMin = 0;
}
void Scene::setQuiet(bool enabled, bool immediate) {
    if (quiet != enabled && enabled) {
        // Switching Day -> Night: start at cozy night brightness (18%) and auto-silence unless user later unmutes.
        if (!immediate) {
            nightBrightness = float(NightDefaultBrightness);
            muted = true;
            performDayNightShift(true);
        }
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim) continue;
            f.nextRest = std::min(f.nextRest, time + .8f + i * .65f);
            if (!immediate) {
                setFishMood(f, FishMood::Note, 1.8f + float(i) * 0.25f);
            }
        }
    }
    if (quiet && !enabled) {
        // Switching Night -> Day: start at DayMinBrightness (30%).
        // Manual mute has HIGHEST priority: NEVER auto-unmute if the user manually muted!
        if (!immediate) {
            dayBrightness = float(DayMinBrightness);
            muted = manualMuted;
            if (!muted && volumePercent == 0) volumePercent = savedVolume >= 10 ? savedVolume : DefaultVolume;
            performDayNightShift(false);
        }
        unsigned wakeRank = 0;
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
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

void Scene::setMuted(bool enabled) {
    manualMuted = enabled;
    muted = enabled;
    if (!muted && volumePercent == 0) {
        volumePercent = savedVolume >= 10 ? savedVolume : DefaultVolume;
    }
}

void Scene::toggleMute() {
    if (muted || volumePercent == 0) {
        manualMuted = false;
        muted = false;
        volumePercent = savedVolume >= 10 ? savedVolume : DefaultVolume;
    } else {
        if (volumePercent >= 10) savedVolume = volumePercent;
        manualMuted = true;
        muted = true;
    }
}

void Scene::setVolume(uint8_t percent) {
    const uint8_t clamped = percent > 100 ? 100 : percent;
    if (clamped == 0) {
        if (!muted && volumePercent >= 10) savedVolume = volumePercent;
        volumePercent = 0;
        manualMuted = true;
        muted = true;
    } else {
        volumePercent = clamped;
        savedVolume = clamped >= 10 ? clamped : 10;
        manualMuted = false;
        muted = false;
    }
}

void Scene::restoreSavedVolume(uint8_t percent) {
    const uint8_t clamped = percent > 100 ? 100 : percent;
    savedVolume = clamped >= 10 ? clamped : DefaultVolume;
    volumePercent = clamped > 0 ? clamped : savedVolume;
}

void Scene::setModeBrightness(uint8_t dayVal, uint8_t nightVal) {
    dayBrightness = clampf(float(dayVal), float(DayMinBrightness), float(DayMaxBrightness));
    nightBrightness = clampf(float(nightVal), float(NightMinBrightness), float(NightMaxBrightness));
}

void Scene::setBrightnessNormalized(float norm) {
    if (!isfinite(norm)) return;
    const float t = clampf(norm, 0.0f, 1.0f);
    if (quiet) {
        nightBrightness = float(NightMinBrightness) + t * float(NightMaxBrightness - NightMinBrightness);
    } else {
        dayBrightness = float(DayMinBrightness) + t * float(DayMaxBrightness - DayMinBrightness);
    }
}

void Scene::adjustBrightness(float deltaPercent) {
    if (!isfinite(deltaPercent)) return;
    if (quiet) {
        nightBrightness = clampf(nightBrightness + deltaPercent,
                                 float(NightMinBrightness), float(NightMaxBrightness));
    } else {
        dayBrightness = clampf(dayBrightness + deltaPercent,
                               float(DayMinBrightness), float(DayMaxBrightness));
    }
    brightnessOsdUntil = time + 1.45f;
}

void Scene::cycleBrightnessStep() {
    if (quiet) {
        if (nightBrightness < 14.0f) nightBrightness = float(NightDefaultBrightness);
        else if (nightBrightness < 26.0f) nightBrightness = float(NightMaxBrightness);
        else nightBrightness = float(NightMinBrightness);
    } else {
        if (dayBrightness < 45.0f) dayBrightness = 55.0f;
        else if (dayBrightness < 78.0f) dayBrightness = 88.0f;
        else dayBrightness = float(DayMinBrightness);
    }
}

float Scene::brightnessOsdAlpha() const {
    const float rem = brightnessOsdUntil - time;
    if (rem <= 0.0f) return 0.0f;
    return clampf(rem / 0.35f, 0.0f, 1.0f);
}

float Scene::brightnessNormalized() const {
    if (quiet) {
        return clampf((nightBrightness - float(NightMinBrightness))
                    / float(NightMaxBrightness - NightMinBrightness), 0.0f, 1.0f);
    }
    return clampf((dayBrightness - float(DayMinBrightness))
                / float(DayMaxBrightness - DayMinBrightness), 0.0f, 1.0f);
}

uint8_t Scene::brightness() const {
    float val = dayBrightness + (nightBrightness - dayBrightness) * quietBlend;
    // Bedside Big-Clock night mode softly dims to a warm restful sleep-lamp level!
    if (pureViewMode == PureViewMode::BigClock && quietBlend > 0.35f) {
        val *= (1.0f - 0.24f * clampf((quietBlend - 0.35f) / 0.65f, 0.0f, 1.0f));
    }
    // Smart pure-battery eco power-saver (< 30%): gently cap peak backlight to stretch unplugged runtime!
    if (batteryEcoActive) {
        const float ecoCap = quietBlend > 0.4f ? 20.0f : 52.0f;
        if (val > ecoCap) val = ecoCap;
    }
    return static_cast<uint8_t>(clampf(val, float(NightMinBrightness), float(DayMaxBrightness)) + 0.5f);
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
        draggedGrass >= 0 || caveDragged || clamDragged || anemoneDragged || crabDragged || charmDragged) return false;
    draggedWaterPlant = plant;
    waterPlantDragOffsetX = waterPlantX[plant] - touchX;
    waterPlantDragOffsetY = int(waterPlantY[plant] + .5f) - touchY;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].quirk == FishQuirk::SeahorseCling) {
            fish[i].quirk = FishQuirk::None;
            fish[i].quirkUntil = 0.0f;
            fish[i].vy = -24.0f;
            setFishMood(fish[i], FishMood::Surprised, 1.1f);
        }
    }
    return true;
}

void Scene::dragWaterPlantTo(int touchX, int touchY) {
    if (draggedWaterPlant < 0) return;
    waterPlantX[draggedWaterPlant] = std::max(24, std::min(W - 24, touchX + waterPlantDragOffsetX));
    waterPlantY[draggedWaterPlant] = std::max(72.0f, std::min(float(H - 22),
        float(touchY + waterPlantDragOffsetY)));
}

void Scene::applySceneryLayout(int newCaveX, int g0, int g1, int wp0, int wp1,
                               float newClamX, float newAnemoneX, float newCharmX) {
    caveX = std::max(48, std::min(W - 48, newCaveX));
    caveExitX = caveX - CaveExitOffset;
    grassX[0] = std::max(30, std::min(W - 30, g0));
    grassX[1] = std::max(30, std::min(W - 30, g1));
    waterPlantX[0] = std::max(22, std::min(W - 22, wp0));
    waterPlantX[1] = std::max(22, std::min(W - 22, wp1));
    clamX = clampf(newClamX, 28.0f, float(W - 28));
    anemoneX = clampf(newAnemoneX, 24.0f, float(W - 24));
    charmX = clampf(newCharmX, 22.0f, float(W - 22));
}

unsigned Scene::nextInTankSpecies(unsigned currentPage) const {
    if (activeFishCount == 0) return 0;
    const unsigned start = currentPage < TotalSpeciesCount ? (currentPage + 1) % TotalSpeciesCount : 0u;
    for (unsigned step = 0; step < TotalSpeciesCount; ++step) {
        const unsigned cand = (start + step) % TotalSpeciesCount;
        if (isInTank(cand)) return cand;
    }
    return fish[0].species;
}

void Scene::endWaterPlantDrag() {
    const int released = draggedWaterPlant;
    draggedWaterPlant = -1;
    waterPlantDragOffsetX = waterPlantDragOffsetY = 0;
    if (released >= 0) {
        layoutDirty = true;
        if (fabsf(waterPlantY[released] - WaterPlants[released].rootY) > 0.5f) {
            waterPlantSettling[released] = true;
            waterPlantFallVelocity[released] = 0;
        }
    }
}

bool Scene::beginCaveDrag(int touchX, int touchY) {
    if (caveDragged || caveSettling || clamDragged || anemoneDragged || crabDragged || charmDragged ||
        draggedGrass >= 0 || draggedWaterPlant >= 0 || !caveAtTouch(touchX, touchY)) return false;
    caveDragged = true;
    cavePeekUntil = 0.0f;
    cavePeekFishIdx = -1;
    caveDragOffsetX = caveX - touchX;
    caveDragOffsetY = caveY - touchY;
    // Evacuate every cave resident from the old entrance before it moves.
    // Keep the exit point fixed in world space so fish don't chase a moving den.
    caveExitX = caveX - CaveExitOffset;
    caveExitY = caveY - 4;
    int stagger = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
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
    layoutDirty = true;
    if (caveY != CaveDefaultY) {
        caveSettling = true;
        caveFallVelocity = 0;
    }
}

bool Scene::beginGrassDrag(int patch, int touchX, int touchY) {
    if (patch < 0 || patch >= GrassCount || draggedGrass >= 0 || grassSettling[patch] ||
        caveDragged || clamDragged || anemoneDragged || crabDragged || charmDragged || draggedWaterPlant >= 0) return false;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &resident = fish[i];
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
    if (releasedGrass >= 0) {
        layoutDirty = true;
        if (fabsf(grassY[releasedGrass] - Grass[releasedGrass].restY) > .5f) {
            grassSettling[releasedGrass] = true;
            grassFallVelocity[releasedGrass] = 0;
        }
    }
}

bool Scene::beginClamDrag(int touchX, int touchY) {
    if (clamDragged || clamSettling || caveDragged || anemoneDragged || crabDragged || charmDragged ||
        draggedGrass >= 0 || draggedWaterPlant >= 0 || !clamAtTouch(float(touchX), float(touchY))) return false;
    clamDragged = true;
    clamDragOffsetX = int(clamX + 0.5f) - touchX;
    clamDragOffsetY = int(clamY + 0.5f) - touchY;
    return true;
}

void Scene::dragClamTo(int touchX, int touchY) {
    if (!clamDragged) return;
    clamX = clampf(float(touchX + clamDragOffsetX), 28.0f, float(W - 28));
    clamY = clampf(float(touchY + clamDragOffsetY), 70.0f, float(H - 16));
}

void Scene::endClamDrag() {
    if (!clamDragged) return;
    clamDragged = false;
    clamDragOffsetX = clamDragOffsetY = 0;
    layoutDirty = true;
    if (fabsf(clamY - ClamDefaultY) > 0.5f) {
        clamSettling = true;
        clamFallVelocity = 0.0f;
    }
}

bool Scene::beginAnemoneDrag(int touchX, int touchY) {
    if (anemoneDragged || anemoneSettling || caveDragged || clamDragged || crabDragged || charmDragged ||
        draggedGrass >= 0 || draggedWaterPlant >= 0 || !anemoneAtTouch(float(touchX), float(touchY))) return false;
    anemoneDragged = true;
    anemoneDragOffsetX = int(anemoneX + 0.5f) - touchX;
    anemoneDragOffsetY = int(anemoneY + 0.5f) - touchY;
    return true;
}

void Scene::dragAnemoneTo(int touchX, int touchY) {
    if (!anemoneDragged) return;
    anemoneX = clampf(float(touchX + anemoneDragOffsetX), 24.0f, float(W - 24));
    anemoneY = clampf(float(touchY + anemoneDragOffsetY), 72.0f, float(H - 18));
}

void Scene::endAnemoneDrag() {
    if (!anemoneDragged) return;
    anemoneDragged = false;
    anemoneDragOffsetX = anemoneDragOffsetY = 0;
    layoutDirty = true;
    if (fabsf(anemoneY - AnemoneDefaultY) > 0.5f) {
        anemoneSettling = true;
        anemoneFallVelocity = 0.0f;
    }
}

bool Scene::beginCrabDrag(int touchX, int touchY) {
    if (crabDragged || crabSettling || caveDragged || clamDragged || anemoneDragged || charmDragged ||
        draggedGrass >= 0 || draggedWaterPlant >= 0 || !crabAtTouch(float(touchX), float(touchY))) return false;
    crabDragged = true;
    crabShyUntil = 0.0f;
    crabWaveUntil = time + 0.8f;
    crabDragOffsetX = int(crabX + 0.5f) - touchX;
    crabDragOffsetY = int(crabY + 0.5f) - touchY;
    return true;
}

void Scene::dragCrabTo(int touchX, int touchY) {
    if (!crabDragged) return;
    crabX = clampf(float(touchX + crabDragOffsetX), 28.0f, float(W - 28));
    crabY = clampf(float(touchY + crabDragOffsetY), 76.0f, float(CrabBottomY));
    crabWaveUntil = time + 0.5f;
}

void Scene::endCrabDrag() {
    if (!crabDragged) return;
    crabDragged = false;
    crabDragOffsetX = crabDragOffsetY = 0;
    crabHomeX = clampf(crabX, 64.0f, float(W - 64));
    crabWaveUntil = time + 1.0f;
    if (fabsf(crabY - float(CrabBottomY)) > 0.5f) {
        crabSettling = true;
        crabFallVelocity = 0.0f;
    }
}

bool Scene::beginCharmDrag(int touchX, int touchY) {
    if (charmDragged || charmSettling || caveDragged || clamDragged || anemoneDragged || crabDragged ||
        draggedGrass >= 0 || draggedWaterPlant >= 0 || !charmAtTouch(float(touchX), float(touchY))) return false;
    charmDragged = true;
    charmDragOffsetX = int(charmX + 0.5f) - touchX;
    charmDragOffsetY = int(charmY + 0.5f) - touchY;
    return true;
}

void Scene::dragCharmTo(int touchX, int touchY) {
    if (!charmDragged) return;
    charmX = clampf(float(touchX + charmDragOffsetX), 22.0f, float(W - 22));
    charmY = clampf(float(touchY + charmDragOffsetY), 68.0f, float(H - 14));
}

void Scene::endCharmDrag() {
    if (!charmDragged) return;
    charmDragged = false;
    charmDragOffsetX = charmDragOffsetY = 0;
    layoutDirty = true;
    if (fabsf(charmY - CharmDefaultY) > 0.5f) {
        charmSettling = true;
        charmFallVelocity = 0.0f;
    }
}

void Scene::shake() {
    // A shake must remain visible in quiet/night mode as well as daytime.
    disturbance = 1.0f;
    emitSound(SoundEvent::Shake);
    // Startle the peeking mermaid if she is visiting!
    hermit.hideUntil = std::max(hermit.hideUntil, time + 3.4f);
    hermit.inspectUntil = -1.0f;
    if (wonder.type == WonderType::Mermaid && wonder.stage < 2) {
        wonder.stage = 3; // scared -> swift dive back into deep night!
        wonder.stageTime = 0.0f;
        for (int i = 0; i < 3; ++i) {
            spawnTrailDot(wonder.x + (i - 1) * 7.0f, wonder.y - 6.0f, (i - 1) * 14.0f, -18.0f, 3);
        }
    }
    const float impulse = 105;
    sloshVelocity = sloshVelocity > 0 ? -impulse : impulse;
    startleDeepSchool(160.0f);
    for (int k = 0; k < 6; ++k) {
        spawnSandPuff(38.0f + float(k) * 48.0f, 229.0f, (k & 1 ? 10.0f : -10.0f), -16.0f - float(k % 3) * 4.0f);
    }
    bool occupied[GrassCount]{};
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity == FishActivity::Swim) {
            f.scareUntil = time + 1.7f;
            if (f.quirk == FishQuirk::SeahorseCling) { f.quirk = FishQuirk::None; f.quirkUntil = 0.0f; }
            // Timid Golden Puffer immediately puffs up into a surprised ball on shake!
            if (f.species == 12 && f.puff < 0.25f) {
                f.puffLevel = 1;
                f.puff = 0.25f;
                f.puffHold = 2.1f;
                setFishMood(f, FishMood::Surprised, 1.6f);
            }
        }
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
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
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
    for (int i = 0; i < activeFishCount; ++i) reserved += inCave(fish[i].activity);
    if (reserved >= CaveCapacity) return;

    // One fish close to the shelter takes cover; the rest remain visible and scatter.
    Fish *nearest = nullptr;
    float best = 115 * 115;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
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
    for (int i = 0; i < activeFishCount; ++i) evacuatingCave |= fish[i].activity == FishActivity::LeaveCave;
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
            emitSound(SoundEvent::SandDrop);
            spawnTrailDot(float(caveX - 18), float(caveY + 18), -10.0f, -12.0f, 3);
            spawnTrailDot(float(caveX + 18), float(caveY + 18), 10.0f, -12.0f, 2);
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
            emitSound(SoundEvent::SandDrop);
            spawnTrailDot(float(waterPlantX[plant]), float(waterPlantY[plant] - 4), 0.0f, -12.0f, 2);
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
            emitSound(SoundEvent::SandDrop);
            spawnTrailDot(float(grassX[patch] - 10), float(grassY[patch] + 10), -8.0f, -12.0f, 2);
            spawnTrailDot(float(grassX[patch] + 10), float(grassY[patch] + 10), 8.0f, -12.0f, 2);
        }
    }
    // Water-resistance settling for lifted Pearl Clam, Sea Anemone, Sand Crab, and Seabed Charm!
    auto settleProp = [&](bool &settling, float &px, float &py, float &vel, float targetY, float accel, float drag) {
        if (!settling) return;
        const float acc = py < targetY ? accel : -120.0f;
        vel += (acc - vel * drag) * dt;
        py += vel * dt;
        const bool crossed = (py <= targetY && vel < 0.0f) || (py >= targetY && vel > 0.0f);
        if (crossed || fabsf(py - targetY) < 0.5f) {
            py = targetY;
            vel = 0.0f;
            settling = false;
            emitSound(SoundEvent::SandDrop);
            spawnTrailDot(px - 8.0f, py - 4.0f, -8.0f, -12.0f, 2);
            spawnTrailDot(px + 8.0f, py - 4.0f, 8.0f, -12.0f, 2);
        }
    };
    settleProp(clamSettling, clamX, clamY, clamFallVelocity, ClamDefaultY, 175.0f, 3.2f);
    settleProp(anemoneSettling, anemoneX, anemoneY, anemoneFallVelocity, AnemoneDefaultY, 170.0f, 3.3f);
    settleProp(crabSettling, crabX, crabY, crabFallVelocity, float(CrabBottomY), 150.0f, 3.4f);
    settleProp(charmSettling, charmX, charmY, charmFallVelocity, CharmDefaultY, 165.0f, 3.2f);
    // Strict invariant: NEVER show a cave-peeking head unless that exact fish is still Hidden inside the cave!
    if (time < cavePeekUntil) {
        const bool validPeek = !caveDragged && !caveSettling &&
                               cavePeekFishIdx >= 0 && cavePeekFishIdx < activeFishCount &&
                               fish[cavePeekFishIdx].activity == FishActivity::Hidden &&
                               fish[cavePeekFishIdx].species == cavePeekSpecies;
        if (!validPeek) {
            cavePeekUntil = 0.0f;
            cavePeekFishIdx = -1;
        }
    } else if (cavePeekFishIdx >= 0) {
        cavePeekFishIdx = -1;
    }
    const float quietTarget = quiet ? 1.0f : 0.0f;
    quietBlend += (quietTarget - quietBlend) * std::min(1.0f, dt * 2.6f);
    if (fabsf(quietTarget - quietBlend) < .002f) quietBlend = quietTarget;
    ambientTime += dt * (1 - .62f * quietBlend);
    const float light = daylightTarget * (1 - .82f * quietBlend);
    daylight += (light - daylight) * dt * 1.6f;
    warmGlow += (warmGlowTarget - warmGlow) * dt * 1.5f;
    if (fabsf(warmGlowTarget - warmGlow) < .002f) warmGlow = warmGlowTarget;
    disturbance = std::max(0.0f, disturbance - dt * .88f);
    const float windBoost = liveWeather == WeatherKind::Windy ? 1.85f : 1.0f;
    waterWavePhase += dt * (2.6f * windBoost + disturbance * 4.5f);
    // Real gravity-driven damped water-surface tilt & wave slosh (no camera motion).
    const float targetSlosh = clampf(38.0f * tiltX, -22.0f, 22.0f);
    sloshVelocity += (38.0f * (targetSlosh - slosh) - 5.2f * sloshVelocity) * dt;
    slosh += sloshVelocity * dt;
    // Smooth IMU 3D Parallax Window offset (strictly 0 at rest so flat touch & pixels remain untouched!).
    const float targetPx = clampf(tiltX * 1.15f, -1.0f, 1.0f);
    const float targetPy = clampf(tiltY * 1.05f, -1.0f, 1.0f);
    parallaxX += (targetPx - parallaxX) * std::min(1.0f, dt * 6.0f);
    parallaxY += (targetPy - parallaxY) * std::min(1.0f, dt * 6.0f);
    if (fabsf(tiltX) < 0.001f && fabsf(parallaxX) < 0.002f) parallaxX = 0.0f;
    if (fabsf(tiltY) < 0.001f && fabsf(parallaxY) < 0.002f) parallaxY = 0.0f;
    if (luckyPearlOrbAge >= 0.0f) {
        luckyPearlOrbAge += dt;
        if (luckyPearlOrbAge >= 2.2f) luckyPearlOrbAge = -1.0f;
    }
    // Polaroid Group-Photo Shutter & soft frame fade-out after double-tap photo rally!
    if (photoShutterAt > 0.0f && time >= photoShutterAt) {
        photoShutterAt = -1.0f;
        photoFrameAge = 0.0f;
        emitSound(SoundEvent::ShutterClick);
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].activity != FishActivity::Swim) continue;
            fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 1.8f);
            setFishMood(fish[i], (i & 1) ? FishMood::Note : FishMood::Heart, 1.6f);
        }
    }
    if (photoFrameAge >= 0.0f) {
        photoFrameAge += dt;
        if (photoFrameAge >= 1.55f) photoFrameAge = -1.0f;
    }
    // Interactive Seabed Memorial Charm animation clock (Starfish cartwheel roll / Scallop chime / Clover / Bottle sticker!)
    if (charmAnimAge >= 0.0f) {
        charmAnimAge += dt;
        if (charmAnimKind == 1 && charmAnimAge <= 0.80f && !charmDragged && !charmSettling) {
            charmX = clampf(charmX + float(charmRollDir) * 26.0f * dt, 30.0f, float(W - 30));
            if (fmodf(charmAnimAge * 8.0f, 1.0f) < dt * 8.0f) {
                spawnTrailDot(charmX, charmY, -float(charmRollDir) * 6.0f, -8.0f, 1);
            }
        }
        const float maxDur = (charmAnimKind == 4) ? 1.65f : 1.10f;
        if (charmAnimAge >= maxDur) {
            charmAnimAge = -1.0f;
            charmAnimKind = 0;
        }
    }
    rippleTime = std::max(0.0f, rippleTime - dt);
    clamBounce = std::max(0.0f, clamBounce - dt * 2.8f);
    crabHop = std::max(0.0f, crabHop - dt * 2.6f);
    caveKnockBounce = std::max(0.0f, caveKnockBounce - dt * 3.4f);
    anemoneBounce = std::max(0.0f, anemoneBounce - dt * 2.8f);
    stirEnergy = std::max(0.0f, stirEnergy - dt * (stirring ? 0.35f : 2.8f));
    if (stirring) {
        stirHoldTime += dt;
    } else {
        stirHoldTime = 0.0f;
        stirVx *= std::max(0.0f, 1.0f - dt * 5.0f);
        stirVy *= std::max(0.0f, 1.0f - dt * 5.0f);
    }
    // Gentle swirling Finger-Circle Water Vortex lifecycle & bubble-burst finish!
    if (vortexTimer > 0.0f) {
        vortexTimer = std::max(0.0f, vortexTimer - dt);
        vortexAngle += dt * 4.4f * vortexDir;
        if (vortexAngle > 6.2831853f) vortexAngle -= 6.2831853f;
        else if (vortexAngle < -6.2831853f) vortexAngle += 6.2831853f;
        const float goalStr = vortexTimer > 0.9f ? 1.0f : clampf(vortexTimer / 0.9f, 0.0f, 1.0f);
        vortexStrength += (goalStr - vortexStrength) * clampf(dt * 4.5f, 0.0f, 1.0f);
        if (vortexTimer <= 0.0f) {
            vortexStrength = 0.0f;
            // Dissolve gently into a cluster of crystal rising bubbles & sparkles!
            for (int k = 0; k < 4; ++k) {
                const float ang = float(k) * 1.5708f + 0.4f;
                spawnBigBubble(clampf(vortexCx + cosf(ang) * 16.0f, 20.0f, float(W - 20)),
                               clampf(vortexCy + sinf(ang) * 10.0f, 44.0f, 184.0f),
                               5.2f + float(k % 2) * 1.2f, uint8_t(k % 3));
            }
            for (int k = 0; k < 6; ++k) {
                const float ang = float(k) * 1.0472f;
                spawnTrailDot(vortexCx + cosf(ang) * 12.0f, vortexCy + sinf(ang) * 8.0f,
                              cosf(ang) * 12.0f, -12.0f + sinf(ang) * 6.0f, 2);
            }
        }
    } else {
        vortexStrength = std::max(0.0f, vortexStrength - dt * 3.0f);
    }
    // Giant pearl clam gently emits big iridescent play bubbles while open.
    if (time < clamOpenUntil) {
        clamBubbleTimer -= dt;
        if (clamBubbleTimer <= 0.0f) {
            clamBubbleTimer = 0.85f;
            const float jitter = float(int(random() % 17) - 8);
            spawnBigBubble(clamX + jitter, clamY - 22.0f,
                           6.0f + float(random() % 3) * 0.7f, uint8_t(random() % 3));
        }
    } else if (!quiet && ambientTime >= nextAmbientBigBubble) {
        nextAmbientBigBubble = ambientTime + 8.5f;
        spawnBigBubble(clampf(clamX + sinf(ambientTime) * 28.0f, 22.0f, float(W - 22)), clamY - 14.0f,
                       6.2f, uint8_t(int(ambientTime) % 3));
    }
    for (auto &b : bigBubbles) {
        if (!b.active) continue;
        b.phase += dt * 3.2f;
        if (b.keepyBall) {
            // Bouncy Keepy-Uppy toy bubble ball: drifts with water drag, rebounds off tank walls & lets fish nose-boop!
            b.x += (b.vx + tiltX * 24.0f) * dt;
            if (b.x < 16.0f) { b.x = 16.0f; b.vx = fabsf(b.vx) * 0.8f; }
            else if (b.x > float(W - 16)) { b.x = float(W - 16); b.vx = -fabsf(b.vx) * 0.8f; }
            b.vx *= std::max(0.0f, 1.0f - dt * 1.05f);
            b.vy = clampf(b.vy + 14.0f * dt, -38.0f, 15.0f);
            b.y += b.vy * dt;
            if (b.y > 186.0f) { b.y = 186.0f; b.vy = -18.0f; }
            if (b.y <= 34.0f) { b.y = 34.0f; b.vy = 10.0f; }
            // Check playful fish nose-boop!
            if (time >= b.bounceCooldown) {
                for (int fi = 0; fi < activeFishCount; ++fi) {
                    auto &f = fish[fi];
                    if (f.activity != FishActivity::Swim || f.puffHold > 0.0f) continue;
                    const float dx = b.x - f.x, dy = b.y - f.y;
                    const float hitR = b.r + 13.0f;
                    if (dx * dx + dy * dy <= hitR * hitR) {
                        b.bounceCooldown = time + 0.50f;
                        b.vy = -34.0f;
                        b.vx = clampf(b.vx * 0.35f + (dx >= 0.0f ? 26.0f : -26.0f), -52.0f, 52.0f);
                        b.hue = uint8_t((b.hue + 1) % 3);
                        ++b.keepyHits;
                        f.reactionUntil = std::max(f.reactionUntil, time + 1.5f);
                        f.vy = 10.0f;
                        setFishMood(f, FishMood::Note, 1.6f);
                        spawnPopBurst(b.x, b.y, b.hue);
                        if (b.keepyHits >= 3) {
                            // 3rd fish nose-boop: Heart-Star Rainbow Firework celebration!
                            b.active = false;
                            emitSound(SoundEvent::BubbleComboMax);
                            spawnShockWave(b.x, b.y, 58.0f, 0.90f, 3);
                            spawnHeart(clampf(b.x - 8.0f, 18.0f, float(W - 18)), std::max(38.0f, b.y - 12.0f));
                            spawnHeart(clampf(b.x + 8.0f, 18.0f, float(W - 18)), std::max(38.0f, b.y - 16.0f));
                            for (int k = 0; k < 5; ++k) {
                                const float ang = float(k) * 1.2566f;
                                spawnPetal(b.x, b.y, cosf(ang) * 16.0f, sinf(ang) * 12.0f - 8.0f, uint8_t(k & 1));
                            }
                            for (int pj = 0; pj < activeFishCount; ++pj) {
                                if (fish[pj].activity != FishActivity::Swim) continue;
                                const float pdx = fish[pj].x - b.x, pdy = fish[pj].y - b.y;
                                if (pdx * pdx + pdy * pdy < 96.0f * 96.0f) {
                                    addAffection(fish[pj].species, 4);
                                    setFishMood(fish[pj], FishMood::Heart, 1.8f);
                                }
                            }
                            completeDailyGoal(DailyPlay);
                        } else {
                            emitSound(b.keepyHits == 1 ? SoundEvent::KeepyBoop : SoundEvent::MusicNote2);
                        }
                        break;
                    }
                }
            }
            continue;
        }
        b.x = clampf(b.x + (sinf(b.phase) * 9.0f + tiltX * 28.0f + sloshVelocity * 0.08f) * dt, 14, W - 14);
        b.y -= b.vy * dt * (1.0f - 0.45f * quietBlend) * clampf(1.0f - tiltY * 0.25f, 0.72f, 1.32f);
        // Dissolve cleanly below the top surface band so top-row motion checks stay clean.
        if (b.y <= 32.0f) b.active = false;
    }
    for (auto &burst : popBursts) {
        if (!burst.active) continue;
        burst.age += dt;
        if (burst.age >= PopBurstLifetime) burst.active = false;
    }
    for (auto &dot : trail) {
        if (!dot.active) continue;
        dot.age += dt;
        dot.x += (dot.vx + tiltX * 22.0f) * dt;
        dot.y += (dot.vy - 10.0f + tiltY * 6.0f) * dt;
        dot.vx *= std::max(0.0f, 1.0f - dt * 2.5f);
        if (dot.age >= TrailLifetime) dot.active = false;
    }
    // Periodic Sand Treasure Hunt: spawns a subtly glinting buried starfish/conch/sea-glass in open sand!
    if (!treasure.active) {
        if (!quiet) {
            nextTreasureIn -= dt;
            if (nextTreasureIn <= 0.0f) {
                spawnSandTreasure();
                nextTreasureIn = 95.0f + float(random() % 55);
            }
        }
    } else {
        treasure.age += dt;
        if (treasure.revealed && treasure.age >= 4.8f) {
            treasure.active = false;
            treasure.revealed = false;
            nextTreasureIn = 95.0f + float(random() % 55);
        } else if (!treasure.revealed && treasure.age >= 120.0f) {
            treasure.active = false;
            nextTreasureIn = 75.0f;
        }
    }
    for (int wp = 0; wp < GrassCount; ++wp) {
        plantNourish[wp] = std::max(0.0f, plantNourish[wp] - dt * 0.65f);
        grassFishBrush[wp] *= std::max(0.0f, 1.0f - dt * 3.6f);
        waterPlantFishBrush[wp] *= std::max(0.0f, 1.0f - dt * 3.2f);
    }
    anemoneFishBrush *= std::max(0.0f, 1.0f - dt * 4.0f);
    for (auto &mr : miniRipples) {
        if (!mr.active) continue;
        mr.age += dt;
        if (mr.age >= 0.85f) mr.active = false;
    }
    for (auto &bg : bioGlows) {
        if (!bg.active) continue;
        bg.age += dt;
        bg.x = clampf(bg.x + (bg.vx + tiltX * 20.0f) * dt, 4.0f, float(W - 4));
        bg.y = clampf(bg.y + (bg.vy + sinf(time * 3.0f + bg.x * 0.1f) * 3.0f) * dt, 24.0f, 206.0f);
        bg.vx *= std::max(0.0f, 1.0f - dt * 2.2f);
        bg.vy *= std::max(0.0f, 1.0f - dt * 1.8f);
        if (bg.age >= 1.35f) bg.active = false;
    }
    // Periodic curious Glass Peeker: a friendly fish gently approaches the front glass (1.09x zoom) to look right at you!
    // --- Stage 2 Living Micro-Ecosystem Updates (Lanternfish, Sunken Chest Bubble Surfing, Hermit Crab, Shooting Star) ---
    // 1. Night-Exclusive Glowing Lanternfish visitor
    const bool isNightNow = quiet || daylight < 0.35f;
    if (lantern.active) {
        lantern.phase += dt * 3.8f;
        lantern.x += lantern.vx * dt;
        lantern.y = clampf(lantern.y + sinf(lantern.phase * 0.65f) * 6.0f * dt, 78.0f, 174.0f);
        if (time < lantern.stayUntil) {
            if (lantern.x < 34.0f && lantern.vx < 0.0f) lantern.vx = -lantern.vx;
            else if (lantern.x > W - 34.0f && lantern.vx > 0.0f) lantern.vx = -lantern.vx;
        } else {
            if (lantern.x < -38.0f || lantern.x > W + 38.0f) lantern.active = false;
        }
    } else if (isNightNow) {
        lantern.nextIn -= dt;
        if (lantern.nextIn <= 0.0f) {
            spawnLanternfish();
        }
    }
    // 2. Sunken Treasure Chest gravity settle + rising oxygen bubble stream + joyful fish bubble surfing!
    if (chestSettling) {
        chestFallVelocity = clampf(chestFallVelocity + 280.0f * dt, -140.0f, 220.0f);
        chestY += chestFallVelocity * dt;
        if (chestY >= 222.0f) {
            chestY = 222.0f;
            chestSettling = false;
            chestFallVelocity = 0.0f;
            emitSound(SoundEvent::SandDrop);
            spawnTrailDot(chestX - 8.0f, chestY + 2.0f, -12.0f, -10.0f, 2);
            spawnTrailDot(chestX + 8.0f, chestY + 2.0f, 12.0f, -10.0f, 2);
        }
    }
    chestBubbleCd -= dt;
    if (chestBubbleCd <= 0.0f && !chestDragged) {
        const bool open = time < chestOpenUntil;
        chestBubbleCd = open ? 0.24f : (quiet ? 0.85f : 0.46f);
        spawnTrailDot(chestX + sinf(time * 3.2f) * 2.5f, chestY - (open ? 14.0f : 11.0f),
                      sinf(time * 2.1f) * 3.0f, open ? -26.0f : -19.0f, open ? 3 : 2);
    }
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        if (fabsf(f.x - chestX) < 17.0f && f.y > 54.0f && f.y < 206.0f && f.puffHold <= 0.0f) {
            f.vy = clampf(f.vy - (time < chestOpenUntil ? 48.0f : 30.0f) * dt, -34.0f, 24.0f);
            if (!quiet && f.quirk == FishQuirk::None && (random() % 110) == 0) {
                f.quirk = FishQuirk::LoopRoll;
                f.quirkUntil = time + 1.25f;
                f.rollAngle = 0.0f;
                f.quirkMidFired = false;
                setFishMood(f, FishMood::Note, 1.8f);
                emitSound(SoundEvent::FlipWhoosh);
            }
        }
    }
    // 2.5. Seabed Air Stone Bubbler settling, effervescent micro-bubble curtain & playful fish lift!
    if (airStoneSettling) {
        airStoneFallVelocity += 165.0f * dt;
        airStoneY += airStoneFallVelocity * dt;
        if (airStoneY >= AirStoneDefaultY) {
            airStoneY = AirStoneDefaultY;
            airStoneSettling = false;
            airStoneFallVelocity = 0.0f;
            emitSound(SoundEvent::SandDrop);
            spawnTrailDot(airStoneX - 7.0f, airStoneY + 1.0f, -10.0f, -9.0f, 2);
            spawnTrailDot(airStoneX + 7.0f, airStoneY + 1.0f, 10.0f, -9.0f, 2);
        }
    }
    auto nextAirRand = [&]() -> uint32_t {
        airRng = airRng * 1664525u + 1013904223u;
        return airRng >> 16;
    };
    if (airStoneMode > 0 && !airStoneDragged) {
        const float rate = (airStoneMode == 2) ? (quiet ? 7.5f : 13.5f) : (quiet ? 3.5f : 6.2f);
        airEmitAccum += dt * rate;
        while (airEmitAccum >= 1.0f) {
            airEmitAccum -= 1.0f;
            for (auto &b : airBubbles) {
                if (b.active) continue;
                b.active = true;
                const float spread = airStoneMode == 2 ? 9.0f : 6.5f;
                b.x = airStoneX + (float(nextAirRand() % 100u) / 50.0f - 1.0f) * spread;
                b.y = airStoneY - 8.0f;
                b.vx = (float(nextAirRand() % 100u) / 50.0f - 1.0f) * 4.5f;
                b.vy = -(airStoneMode == 2 ? 32.0f : 23.0f) - float(nextAirRand() % 12u);
                b.r = (airStoneMode == 2 && (nextAirRand() % 4u == 0)) ? 3.0f : 2.0f;
                break;
            }
        }
    }
    for (auto &b : airBubbles) {
        if (!b.active) continue;
        b.x += (b.vx + tiltX * 26.0f + fastSin(time * 4.2f + b.y * 0.08f) * 6.0f) * dt;
        b.y += b.vy * dt;
        if (b.y < 24.0f || b.x < 4.0f || b.x > float(W - 4)) b.active = false;
    }
    if (airStoneMode > 0 && !airStoneDragged) {
        const float liftA = airStoneMode == 2 ? 42.0f : 22.0f;
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim || f.puffHold > 0.0f) continue;
            if (fabsf(f.x - airStoneX) < 15.0f && f.y > 46.0f && f.y < airStoneY - 6.0f) {
                f.vy = clampf(f.vy - liftA * dt, -32.0f, 22.0f);
                if (airStoneMode == 2 && !quiet && f.quirk == FishQuirk::None && (nextAirRand() % 130u) == 0) {
                    f.quirk = FishQuirk::LoopRoll;
                    f.quirkUntil = time + 1.15f;
                    f.rollAngle = 0.0f;
                    f.quirkMidFired = false;
                    setFishMood(f, FishMood::Note, 1.8f);
                    emitSound(SoundEvent::FlipWhoosh);
                }
            }
        }
    }
    // 2.6. Gentle Bedside Sunrise Wake-Up Alarm scheduler & escalating dawn glow!
    if (alarmEnabled && clockMin >= 0) {
        const uint32_t todayCode = calDate.valid() ? calDate.code() : 1u;
        const int targetMin = alarmMinutesOfDay();
        const bool dismissedToday = (alarmDismissDay == todayCode && alarmDismissMin == targetMin);
        const int minsUntil = (targetMin - clockMin + 1440) % 1440;
        if (dismissedToday) {
            sunriseGlow = std::max(0.0f, sunriseGlow - dt * 0.6f);
        } else if (minsUntil == 0) {
            if (!alarmRinging) triggerAlarmNow();
        } else if (minsUntil >= 1 && minsUntil <= 3) {
            // Smooth 3-minute pre-sunrise golden dawn glow before alarm rings!
            const float targetGlow = clampf(float(4 - minsUntil) * 0.28f, 0.22f, 0.86f);
            sunriseGlow += (targetGlow - sunriseGlow) * std::min(1.0f, dt * 1.2f);
            for (int i = 0; i < activeFishCount; ++i) {
                if (fish[i].activity == FishActivity::Hidden) {
                    fish[i].wakeTime = std::min(fish[i].wakeTime, time + 1.5f + float(i) * 0.6f);
                }
            }
        } else if (!alarmRinging) {
            sunriseGlow = std::max(0.0f, sunriseGlow - dt * 0.5f);
        }
    }
    if (alarmRinging) {
        alarmRingElapsed += dt;
        sunriseGlow = 1.0f;
        if (alarmRingElapsed >= 120.0f) {
            dismissAlarm(); // Auto-silence safely after 2 min if nobody is home
        } else if (alarmRingElapsed >= alarmChimeNext) {
            emitSound(SoundEvent::SunriseAlarm);
            alarmChimeNext = alarmRingElapsed + 3.4f;
        }
    }
    // 2.7. Wall-Crawling Golden Mystery Snail (eats glass mist & shyly tucks/drops when tapped!)
    {
        auto nextV7 = [&]() -> uint32_t {
            v7Rng = v7Rng * 1664525u + 1013904223u;
            return v7Rng >> 16;
        };
        snail.wavePhase += dt * 3.8f;
        if (snail.falling) {
            snail.vy += 120.0f * dt;
            snail.y += snail.vy * dt;
            snail.x = clampf(snail.x + (snail.surface == 0 ? 14.0f : -14.0f) * dt, 16.0f, float(W - 16));
            if (snail.y >= 231.0f) {
                snail.y = 231.0f;
                snail.vy = 0.0f;
                snail.falling = false;
                snail.surface = 1;
                snail.dir = (snail.x < float(W / 2)) ? 1 : -1;
                emitSound(SoundEvent::SandDrop);
                spawnTrailDot(snail.x - 4.0f, 232.0f, -8.0f, -8.0f, 1);
                spawnTrailDot(snail.x + 4.0f, 232.0f, 8.0f, -8.0f, 1);
            }
        } else if (time >= snail.tuckedUntil && time >= snailFishMeetUntil) {
            const float spd = quiet ? 4.2f : 7.4f;
            if (snail.surface == 0) {
                // Crawling along Left Glass Wall (x=11, y=54..228)
                snail.x = 11.0f;
                snail.y += float(snail.dir) * spd * dt;
                if (snail.y <= 54.0f) {
                    snail.y = 54.0f;
                    snail.dir = 1;
                } else if (snail.y >= 228.0f) {
                    snail.y = 231.0f;
                    snail.surface = 1;
                    snail.dir = 1;
                }
            } else if (snail.surface == 2) {
                // Crawling along Right Glass Wall (x=309, y=54..228)
                snail.x = float(W - 11);
                snail.y -= float(snail.dir) * spd * dt;
                if (snail.y <= 54.0f) {
                    snail.y = 54.0f;
                    snail.dir = -1;
                } else if (snail.y >= 228.0f) {
                    snail.y = 231.0f;
                    snail.surface = 1;
                    snail.dir = -1;
                }
            } else {
                // Crawling across sandy floor (y=231, x=14..306) -> climbs left or right glass wall!
                snail.y = 231.0f;
                snail.x += float(snail.dir) * (spd * 1.1f) * dt;
                if (snail.x <= 13.0f) {
                    snail.x = 11.0f;
                    snail.y = 224.0f;
                    snail.surface = 0;
                    snail.dir = -1;
                } else if (snail.x >= float(W - 13)) {
                    snail.x = float(W - 11);
                    snail.y = 224.0f;
                    snail.surface = 2;
                    snail.dir = 1;
                }
            }
            // Golden snail genuinely munches nearby glass mist, leaving a crystal-clear trail!
            for (auto &mp : mist) {
                if (mp.density <= 0.01f) continue;
                const float dx = snail.x - mp.x, dy = snail.y - mp.y;
                if (dx * dx + dy * dy <= 44.0f * 44.0f) {
                    const float eat = std::min(mp.density, dt * 0.28f);
                    mp.density -= eat;
                    snail.mistCleaned += eat;
                    if (snail.mistCleaned >= 0.42f) {
                        snail.mistCleaned = 0.0f;
                        snail.cleanBannerUntil = time + 3.2f;
                        emitSound(SoundEvent::FishHappy);
                        spawnHeart(snail.x + (snail.surface == 0 ? 10.0f : -10.0f), snail.y - 6.0f);
                    }
                }
            }
        }
        // 2.8. Floating Origami Paper Boat riding real gravity waterline!
        if (!boat.active) {
            if (!quiet) {
                const float rate = (liveWeather == WeatherKind::Rain || liveWeather == WeatherKind::Windy ||
                                    wonder.type == WonderType::RainRainbow) ? 4.5f : 1.0f;
                boat.nextBoatIn -= dt * rate;
                if (boat.nextBoatIn <= 0.0f) spawnPaperBoat();
            }
        } else {
            boat.elapsed += dt;
            boat.phase += dt * (liveWeather == WeatherKind::Windy ? 4.4f : 3.1f);
            boat.rock = std::max(0.0f, boat.rock - dt * 1.4f);
            // Surf smoothly along the tilted gravity waterline (brisker breeze on Windy days!)
            const float windPush = (liveWeather == WeatherKind::Windy) ? (8.5f + 5.5f * fastSin(time * 1.1f)) : 0.0f;
            boat.vx = clampf(boat.vx + (tiltX * 42.0f + windPush) * dt, -34.0f, 34.0f);
            boat.vx *= (1.0f - std::min(0.4f, dt * 0.35f));
            if (fabsf(boat.vx) < 3.5f && fabsf(tiltX) < 0.08f) {
                boat.vx += (boat.vx >= 0.0f ? 2.5f : -2.5f) * dt;
            }
            boat.x += boat.vx * dt;
            // v10.0 Paper Boat Wave-Hop: rapid rocking / board slosh charges up an adorable arc leap over the crest!
            const int8_t curTiltSign = (tiltX > 0.14f) ? 1 : (tiltX < -0.14f ? -1 : 0);
            if (curTiltSign != 0 && boat.lastTiltSign != 0 && curTiltSign != boat.lastTiltSign) {
                boat.waveCharge += 0.56f;
            }
            if (curTiltSign != 0) boat.lastTiltSign = curTiltSign;
            if (fabsf(sloshVelocity) > 20.0f) {
                boat.waveCharge += fabsf(sloshVelocity) * 0.016f * dt;
            } else {
                boat.waveCharge = std::max(0.0f, boat.waveCharge - dt * 0.25f);
            }
            if (boat.waveCharge >= 1.0f && boat.hopY <= 0.1f) {
                triggerBoatWaveHop();
            }
            if (boat.hopY > 0.0f || boat.hopVy > 0.0f) {
                boat.hopY += boat.hopVy * dt;
                boat.hopVy -= 155.0f * dt;
                if (boat.hopY <= 0.0f) {
                    if (boat.hopVy < -24.0f) {
                        rippleX = boat.x;
                        rippleY = 38.0f;
                        rippleTime = 0.42f;
                        spawnTrailDot(boat.x - 6.0f, 40.0f, -10.0f, -10.0f, 2);
                        spawnTrailDot(boat.x + 6.0f, 40.0f, 10.0f, -10.0f, 2);
                    }
                    boat.hopY = 0.0f;
                    boat.hopVy = 0.0f;
                }
            }
            if (boat.elapsed < boat.duration - 6.0f) {
                if (boat.x < 28.0f) { boat.x = 28.0f; boat.vx = fabsf(boat.vx) * 0.8f + 4.0f; }
                if (boat.x > float(W - 28)) { boat.x = float(W - 28); boat.vx = -fabsf(boat.vx) * 0.8f - 4.0f; }
            } else if (boat.x < -24.0f || boat.x > float(W + 24) || boat.elapsed >= boat.duration) {
                boat.active = false;
                boat.nextBoatIn = 380.0f + float(nextV7() % 220u);
            }
        }
        // 2.9. Living Fish Rhythms: Midday Sunbathe & High-Affection Tank Best Friends!
        sunbatheCooldown = std::max(0.0f, sunbatheCooldown - dt);
        if (sunbatheCooldown <= 0.0f && isMiddaySunbatheHour()) {
            sunbatheCooldown = 26.0f + float(nextV7() % 18u);
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity == FishActivity::Swim && f.quirk == FishQuirk::None && f.hunger < 0.65f) {
                    f.quirk = FishQuirk::Sunbathe;
                    f.quirkUntil = time + 4.8f;
                    f.quirkAnchorX = (i & 1) ? 162.0f : 78.0f;
                    f.quirkAnchorY = 76.0f + float(nextV7() % 28u);
                    setFishMood(f, FishMood::Note, 2.2f);
                    break;
                }
            }
        }
        bestieCooldown = std::max(0.0f, bestieCooldown - dt);
        if (bestieCooldown <= 0.0f && !quiet) {
            int bA = -1, bB = -1;
            if (bestFriendsPair(bA, bB) && fish[bA].activity == FishActivity::Swim && fish[bB].activity == FishActivity::Swim &&
                fish[bA].quirk == FishQuirk::None && fish[bB].quirk == FishQuirk::None) {
                bestieCooldown = 34.0f + float(nextV7() % 22u);
                fish[bA].quirk = FishQuirk::BestieSwim;
                fish[bB].quirk = FishQuirk::BestieSwim;
                fish[bA].buddyIndex = int8_t(bB);
                fish[bB].buddyIndex = int8_t(bA);
                fish[bA].quirkUntil = time + 4.2f;
                fish[bB].quirkUntil = time + 4.2f;
                setFishMood(fish[bA], FishMood::Heart, 2.4f);
                setFishMood(fish[bB], FishMood::Heart, 2.4f);
                spawnHeart((fish[bA].x + fish[bB].x) * 0.5f, std::min(fish[bA].y, fish[bB].y) - 14.0f);
                bestieBannerUntil = time + 3.0f;
            } else {
                bestieCooldown = 14.0f;
            }
        }
        // 2.10. Underwater Hide-and-Seek live timer & clue bubbles + Cold-weather fish warm breath puffs!
        if (hideSeek.active) {
            const float spotX[4] = {float(caveX), float(grassX[0]), float(grassX[1]), anemoneX};
            const float spotY[4] = {196.0f, float(grassY[0]) + 4.0f, float(grassY[1]) + 22.0f, anemoneY - 12.0f};
            if (time >= hideSeek.nextClueBubble) {
                hideSeek.nextClueBubble = time + 0.95f;
                for (uint8_t s = 0; s < hideSeek.totalCount; ++s) {
                    if (!hideSeek.spotFound[s]) {
                        spawnTrailDot(spotX[s] + float(int(nextV7() % 11u) - 5), spotY[s] - 4.0f, 0.0f, -18.0f, 2);
                    }
                }
            }
            if (time >= hideSeek.endAt) {
                hideSeek.active = false;
                hideSeek.bannerKind = 3;
                hideSeek.bannerUntil = time + 3.2f;
                emitSound(SoundEvent::BubblePop);
                for (uint8_t s = 0; s < hideSeek.totalCount; ++s) {
                    if (hideSeek.spotFound[s]) continue;
                    const int idx = hideSeek.fishIdx[s];
                    if (idx >= 0 && idx < activeFishCount) {
                        auto &f = fish[idx];
                        f.activity = FishActivity::Swim;
                        f.hiding = false;
                        f.grassPatch = -1;
                        f.x = clampf(spotX[s], 28.0f, float(W - 28));
                        f.y = clampf(spotY[s] - 16.0f, 48.0f, 178.0f);
                        f.vy = -18.0f;
                        f.nextRest = time + 20.0f;
                        setFishMood(f, FishMood::Note, 2.0f);
                    }
                }
            }
        }
        if (isColdWeatherActive() && !quiet) {
            coldBreathTimer -= dt;
            if (coldBreathTimer <= 0.0f) {
                coldBreathTimer = 2.2f + float(nextV7() % 14u) * 0.12f;
                const int pick = int(nextV7() % std::max<uint32_t>(1u, uint32_t(activeFishCount)));
                const auto &cf = fish[pick];
                if (cf.activity == FishActivity::Swim) {
                    const float mDir = cf.facing >= 0.0f ? 1.0f : -1.0f;
                    spawnTrailDot(clampf(cf.x + mDir * 12.0f, 8.0f, float(W - 8)), cf.y - 2.0f, mDir * 7.0f, -15.0f, 2);
                    spawnTrailDot(clampf(cf.x + mDir * 15.0f, 8.0f, float(W - 8)), cf.y - 5.0f, mDir * 5.0f, -19.0f, 1);
                }
            }
        }
        // 2.11. v9.0 Horizontal Ocean Current Wave, Hourly Parade ribbon bubbles & Cross-Species Living Theater!
        if (currentWaveTimer > 0.0f) {
            currentWaveTimer = std::max(0.0f, currentWaveTimer - dt);
            const float waveEnv = fastSin(clampf(currentWaveTimer / 2.8f, 0.0f, 1.0f) * 3.1415926f);
            const float push = float(currentWaveDir) * waveEnv;
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim) continue;
                f.vx = clampf(f.vx + push * 68.0f * dt, -76.0f, 76.0f);
            }
            if (boat.active) {
                boat.vx = clampf(boat.vx + push * 36.0f * dt, -30.0f, 30.0f);
                boat.rock = std::max(boat.rock, 0.45f * waveEnv);
            }
            for (int fi = 0; fi < MAX_FOOD; ++fi) {
                if (food[fi].active && food[fi].settledAt < 0.0f) {
                    food[fi].x = clampf(food[fi].x + push * 38.0f * dt, 10.0f, float(W - 10));
                }
            }
            for (int pIdx = 0; pIdx < GrassCount; ++pIdx) {
                grassFishBrush[pIdx] = clampf(grassFishBrush[pIdx] + push * 16.0f * dt, -8.0f, 8.0f);
            }
        }
        if (paradeTimer > 0.0f) {
            paradeTimer = std::max(0.0f, paradeTimer - dt);
            if (time >= paradeNextBubble) {
                paradeNextBubble = time + 0.55f;
                const float bx = 42.0f + float(nextV7() % uint32_t(W - 84));
                spawnBigBubble(bx, 48.0f + float(nextV7() % 24u), 4.8f, uint8_t(nextV7() % 3u));
            }
        }
        // (a) Crab x Hermit Crab seabed greeting or comic mutual startle!
        crabHermitCooldown = std::max(0.0f, crabHermitCooldown - dt);
        if (crabHermitCooldown <= 0.0f && !crabDragged && !crabSettling && !hermitHiding() &&
            time >= hermit.danceUntil && fabsf(crabX - hermit.x) <= 26.0f) {
            crabHermitCooldown = 16.0f;
            crabHermitMeetUntil = time + 1.8f;
            emitSound(SoundEvent::CrabShy);
            if ((nextV7() % 10u) < 6u) {
                crabPause = 1.4f;
                crabWaveUntil = time + 1.6f;
                crabHop = 0.55f;
                hermit.danceUntil = time + 1.6f;
                const float mx = (crabX + hermit.x) * 0.5f;
                spawnHeart(mx, 214.0f);
                spawnTrailDot(mx, 218.0f, 0.0f, -18.0f, 2);
            } else {
                crabDir = (crabX >= hermit.x) ? 1.0f : -1.0f;
                crabPause = 0.0f;
                crabHop = 0.45f;
                hermit.hideUntil = time + 1.3f;
                spawnPopBurst(crabX, 222.0f, 0);
                spawnPopBurst(hermit.x, 222.0f, 1);
            }
        }
        // (b) Playful fish nose-booping the floating Origami Paper Boat hull!
        boatBoopCooldown = std::max(0.0f, boatBoopCooldown - dt);
        if (boat.active && !quiet && boatBoopCooldown <= 0.0f) {
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim) continue;
                if (fabsf(f.x - boat.x) <= 22.0f && f.y <= 66.0f) {
                    boatBoopCooldown = 6.5f;
                    ++boatBoops;
                    boat.rock = 1.0f;
                    boat.vx = clampf(boat.vx + (f.vx >= 0.0f ? 10.0f : -10.0f), -28.0f, 28.0f);
                    f.vy = 24.0f;
                    f.reactionUntil = std::max(f.reactionUntil, time + 1.8f);
                    setFishMood(f, FishMood::Note, 2.0f);
                    addAffection(f.species, 2);
                    rippleX = boat.x;
                    rippleY = 44.0f;
                    rippleTime = 0.48f;
                    emitSound(SoundEvent::BubblePop);
                    spawnTrailDot(boat.x - 6.0f, 44.0f, -10.0f, -12.0f, 2);
                    spawnTrailDot(boat.x + 6.0f, 44.0f, 10.0f, -14.0f, 3);
                    spawnHeart(boat.x, 38.0f);
                    break;
                }
            }
        }
        // (c) Air Stone Bubble Elevator: curious fish catch an updraft ride up the shimmering oxygen curtain!
        elevatorCooldown = std::max(0.0f, elevatorCooldown - dt);
        if (airStoneMode > 0 && !airStoneDragged && !airStoneSettling && elevatorCooldown <= 0.0f && !quiet) {
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None) continue;
                if (fabsf(f.x - airStoneX) <= 20.0f && f.y >= 126.0f && f.y <= 204.0f) {
                    elevatorCooldown = 14.0f;
                    f.quirk = FishQuirk::BubbleElevator;
                    f.quirkUntil = time + 2.5f;
                    f.quirkAnchorX = airStoneX;
                    f.quirkMidFired = false;
                    setFishMood(f, FishMood::Note, 2.4f);
                    break;
                }
            }
        }
        // (d) Wall-Crawling Golden Snail x Glass-Peeking Fish curious greeting!
        snailFishCooldown = std::max(0.0f, snailFishCooldown - dt);
        if ((snail.surface == 0 || snail.surface == 2) && !snailTucked() && !snail.falling && snailFishCooldown <= 0.0f) {
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim) continue;
                const float sdx = f.x - snail.x, sdy = f.y - snail.y;
                if (sdx * sdx + sdy * sdy <= 40.0f * 40.0f) {
                    snailFishCooldown = 15.0f;
                    snailFishMeetUntil = time + 2.0f;
                    f.glassPeekUntil = std::max(f.glassPeekUntil, time + 2.0f);
                    setFishMood(f, FishMood::Question, 1.0f);
                    addAffection(f.species, 2);
                    spawnHeart((f.x + snail.x) * 0.5f, std::min(f.y, snail.y) - 10.0f);
                    break;
                }
            }
        }
        // 2.12. v10.0 Gravity-Rolling Pearl Marble + Night Bio-Sand Footprints + Golden-Hour Dragonfly!
        if (pearl.active) {
            pearl.age += dt;
            pearl.boopCd = std::max(0.0f, pearl.boopCd - dt);
            pearl.vx = clampf(pearl.vx + tiltX * 145.0f * dt, -110.0f, 110.0f);
            pearl.vx *= (1.0f - std::min(0.35f, dt * 0.52f));
            pearl.x += pearl.vx * dt;
            pearl.rot += pearl.vx * dt * 0.18f;
            if (pearl.y < 229.0f || pearl.vy < 0.0f) {
                pearl.y += pearl.vy * dt;
                pearl.vy += 260.0f * dt;
                if (pearl.y >= 229.0f) {
                    pearl.y = 229.0f;
                    if (pearl.vy > 36.0f) {
                        pearl.vy = -pearl.vy * 0.36f;
                        emitSoundAt(SoundEvent::MusicNote1, pearl.x);
                    } else {
                        pearl.vy = 0.0f;
                    }
                }
            }
            auto bouncePearl = [&](float newVx, float noteIdx) {
                pearl.vx = newVx;
                pearl.vy = std::min(pearl.vy, -34.0f);
                ++pearlBounces;
                const SoundEvent ev = noteIdx < 1.0f ? SoundEvent::MusicNote1
                                    : (noteIdx < 2.0f ? SoundEvent::MusicNote2 : SoundEvent::MusicNote3);
                emitSoundAt(ev, pearl.x);
                spawnTrailDot(pearl.x, pearl.y - 4.0f, -newVx * 0.14f, -16.0f, 2);
            };
            if (pearl.x < 18.0f) {
                pearl.x = 18.0f;
                bouncePearl(std::max(28.0f, fabsf(pearl.vx) * 0.86f), 0.0f);
            } else if (pearl.x > float(W - 18)) {
                pearl.x = float(W - 18);
                bouncePearl(-std::max(28.0f, fabsf(pearl.vx) * 0.86f), 2.0f);
            }
            if (pearl.y >= 216.0f) {
                const float obsX[4] = {float(caveX), anemoneX, chestX, airStoneX};
                const float obsR[4] = {24.0f, 17.0f, 16.0f, 13.0f};
                for (int oi = 0; oi < 4; ++oi) {
                    const float dx = pearl.x - obsX[oi];
                    if (fabsf(dx) < obsR[oi] && ((dx < 0.0f && pearl.vx > 0.0f) || (dx >= 0.0f && pearl.vx < 0.0f))) {
                        const float pushDir = dx >= 0.0f ? 1.0f : -1.0f;
                        pearl.x = clampf(obsX[oi] + pushDir * (obsR[oi] + 1.0f), 18.0f, float(W - 18));
                        bouncePearl(pushDir * std::max(28.0f, fabsf(pearl.vx) * 0.88f), float(oi % 3));
                        break;
                    }
                }
            }
            // Curious low-swimming fish happily nose-boop the rolling pearl!
            if (pearl.boopCd <= 0.0f) {
                for (int i = 0; i < activeFishCount; ++i) {
                    auto &f = fish[i];
                    if (f.activity != FishActivity::Swim) continue;
                    if (f.y >= 165.0f && fabsf(f.x - pearl.x) <= 26.0f) {
                        pearl.boopCd = 1.6f;
                        pearl.vx = clampf((f.vx >= 0.0f ? 52.0f : -52.0f), -96.0f, 96.0f);
                        pearl.vy = -44.0f;
                        f.reactionUntil = std::max(f.reactionUntil, time + 1.6f);
                        setFishMood(f, FishMood::Heart, 1.8f);
                        addAffection(f.species, 2);
                        spawnHeart(pearl.x, pearl.y - 10.0f);
                        emitSoundAt(SoundEvent::KeepyBoop, pearl.x);
                        break;
                    }
                }
            }
            if (pearl.age >= pearl.ttl) {
                pearl.active = false;
                for (int k = 0; k < 4; ++k) {
                    spawnBigBubble(pearl.x + float(k - 1) * 6.0f, pearl.y - 6.0f - float(k) * 4.0f, 4.8f, uint8_t(k % 3));
                }
                emitSoundAt(SoundEvent::BubblePop, pearl.x);
            }
        }
        // Night-only bioluminescent sand footprints & gentle ripples!
        for (auto &bs : bioSand) {
            if (!bs.active) continue;
            bs.age += dt;
            if (bs.age >= 1.55f) bs.active = false;
        }
        if (isNightNow) {
            bioSandStepCd -= dt;
            if (bioSandStepCd <= 0.0f) {
                bioSandStepCd = 0.28f;
                if (!crabDragged && crabPause <= 0.0f && time >= crabShyUntil) spawnBioSand(crabX, 232.0f, 5.5f);
                if (time >= hermit.hideUntil && time >= hermit.danceUntil) spawnBioSand(hermit.x, 232.0f, 4.8f);
                if (pearl.active && pearl.y >= 224.0f) spawnBioSand(pearl.x, 231.0f, 6.0f);
                for (int i = 0; i < activeFishCount; ++i) {
                    if (fish[i].activity == FishActivity::Swim && fish[i].y >= 178.0f) {
                        spawnBioSand(fish[i].x, 224.0f, 6.2f);
                        break;
                    }
                }
            }
        }
        // Golden-hour water-skimming pastel Dragonfly!
        if (!dfly.active) {
            if (warmGlow > 0.16f && !quiet) {
                dfly.nextIn -= dt;
                if (dfly.nextIn <= 0.0f) spawnDragonfly();
            }
        } else {
            dfly.age += dt;
            dfly.wingPhase += dt * 44.0f;
            dfly.x += dfly.vx * dt;
            const float distKiss = fabsf(dfly.x - dfly.kissX);
            const float dip = distKiss < 46.0f ? (1.0f - distKiss / 46.0f) * 9.0f : 0.0f;
            dfly.y = 35.0f + dip + fastSin(dfly.age * 7.2f) * 1.8f;
            if (!dfly.kissed && distKiss <= 7.0f) {
                dfly.kissed = true;
                spawnMiniRipple(dfly.x, 44.0f);
                rippleX = dfly.x;
                rippleY = 44.0f;
                rippleTime = 0.45f;
                emitSoundAt(SoundEvent::TapWater, dfly.x);
                for (int i = 0; i < activeFishCount; ++i) {
                    auto &f = fish[i];
                    if (f.activity == FishActivity::Swim && fabsf(f.x - dfly.x) < 88.0f && f.y < 145.0f) {
                        setFishMood(f, FishMood::Question, 1.8f);
                        f.reactionUntil = std::max(f.reactionUntil, time + 1.4f);
                    }
                }
            }
            if ((dfly.dir > 0 && dfly.x > float(W + 22)) || (dfly.dir < 0 && dfly.x < -22.0f) || dfly.age > 11.0f) {
                dfly.active = false;
            }
        }
        // 2.13. v11.0 Front-Glass Gravity Sliding Dewdrops & Cozy 3★ Bubble-Ring + Octopus/Seahorse Theater 2.0!
        // + v12.0 Split-Flap Roll Timer, Windy Gust Leaves & Rain Distant Sky-Flash / Soft Underwater Thunder!
        if (flipAnimAge >= 0.0f) {
            flipAnimAge += dt;
            if (flipAnimAge >= 0.38f) flipAnimAge = -1.0f;
        }
        if (stormFlashAge >= 0.0f) {
            stormFlashAge += dt;
            if (stormFlashAge >= 0.48f) stormFlashAge = -1.0f;
        }
        if (stormThunderAt > 0.0f && time >= stormThunderAt) {
            stormThunderAt = -1.0f;
            emitSound(SoundEvent::DistantThunder);
        }
        const bool rainyNow = (liveWeather == WeatherKind::Rain || wonder.type == WonderType::RainRainbow);
        if (rainyNow) {
            nextStormFlashIn -= dt;
            if (nextStormFlashIn <= 0.0f) {
                v12Rng = v12Rng * 1664525u + 1013904223u;
                nextStormFlashIn = 28.0f + float((v12Rng >> 16) % 20u);
                triggerDistantThunder();
            }
        }
        if (liveWeather == WeatherKind::Windy) {
            nextWindLeafIn -= dt;
            if (nextWindLeafIn <= 0.0f) {
                v12Rng = v12Rng * 1664525u + 1013904223u;
                nextWindLeafIn = 1.6f + float((v12Rng >> 16) % 24u) * 0.1f;
                const float ly = 28.0f + float((v12Rng >> 10) % 44u);
                spawnPetal(8.0f, ly, 26.0f + float((v12Rng >> 6) % 14u), 5.0f + float((v12Rng >> 2) % 5u), 0);
            }
        }
        if (rainyNow && activeGlassDewdrops() < 2u) {
            nextDewdropIn -= dt;
            if (nextDewdropIn <= 0.0f) {
                v11Rng = v11Rng * 1664525u + 1013904223u;
                nextDewdropIn = 9.0f + float((v11Rng >> 16) % 10u);
                spawnGlassDewdrop(-1.0f, 36.0f);
            }
        }
        for (auto &d : dewdrops) {
            if (!d.active) continue;
            d.age += dt;
            if (d.pause > 0.0f) {
                d.pause -= dt;
                d.vx *= 0.85f;
                d.x = clampf(d.x + tiltX * 6.0f * dt, 16.0f, float(W - 16));
            } else {
                // Organic surface-tension slide driven by real board tilt!
                d.vx = clampf(d.vx + tiltX * 28.0f * dt, -26.0f, 26.0f);
                d.vx *= (1.0f - std::min(0.4f, dt * 1.4f));
                d.x = clampf(d.x + d.vx * dt, 14.0f, float(W - 14));
                const float gDown = std::max(0.35f, 1.0f + tiltY * 0.65f);
                d.y += d.vy * gDown * dt;
                v11Rng = v11Rng * 1664525u + 1013904223u;
                if (((v11Rng >> 18) % 140u) == 0u) d.pause = 0.45f + float((v11Rng >> 12) % 4u) * 0.15f;
            }
            if (d.y >= 224.0f || d.age >= 24.0f) d.active = false;
        }
        // Cozy 3★ relaxed fish blowing rising hollow Bubble Rings + Coral Octopus cave-nap camo + Seahorse petal sway!
        bubbleRingBreathCd -= dt;
        if (bubbleRingBreathCd <= 0.0f && !quiet) {
            v11Rng = v11Rng * 1664525u + 1013904223u;
            bubbleRingBreathCd = 19.0f + float((v11Rng >> 16) % 11u);
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim || f.hunger >= 0.65f) continue;
                if (affectionStars(f.species) >= 3) {
                    const float dir = f.facing >= 0.0f ? 1.0f : -1.0f;
                    spawnBubbleRing(f.x + dir * 12.0f, f.y - 2.0f, dir * 10.0f);
                    setFishMood(f, FishMood::Note, 1.8f);
                    emitSoundAt(SoundEvent::BelugaRing, f.x);
                    break;
                }
            }
        }
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim) continue;
            if (f.species == 16 && (time < f.fullUntil || quiet) && fabsf(f.x - float(caveX)) < 58.0f) {
                // Coral Octopus gently blends pastel pink-coral near the cave arch while snoozing!
                f.camoUntil = std::max(f.camoUntil, time + 1.4f);
                if (f.mood == FishMood::None) setFishMood(f, FishMood::Sleep, 1.8f);
            } else if (f.species == 10 && f.mood == FishMood::None) {
                for (const auto &pt : petals) {
                    if (!pt.active) continue;
                    const float pdx = pt.x - f.x, pdy = pt.y - f.y;
                    if (pdx * pdx + pdy * pdy < 34.0f * 34.0f) {
                        f.phase += dt * 3.0f;
                        setFishMood(f, FishMood::Note, 1.4f);
                        break;
                    }
                }
            }
        }
        // 2.14. v13.0 Distant Deep-Sea Silver Minnow School & Tactile Sand Puffs!
        school.phase += dt * (2.6f + school.boost * 3.4f);
        school.boost = std::max(0.0f, school.boost - dt * 0.85f);
        school.turnCd = std::max(0.0f, school.turnCd - dt);
        const float schoolSpd = (quiet ? 6.5f : 10.5f) + school.boost * 24.0f;
        school.vx = float(school.dir) * schoolSpd;
        school.cx += school.vx * dt;
        school.cy = 84.0f + fastSin(school.phase * 0.28f) * 18.0f;
        if (school.cx < 34.0f) { school.cx = 34.0f; school.dir = 1; }
        else if (school.cx > float(W - 34)) { school.cx = float(W - 34); school.dir = -1; }
        for (auto &sp : sandPuffs) {
            if (!sp.active) continue;
            sp.age += dt;
            sp.x = clampf(sp.x + (sp.vx + sloshVelocity * 0.04f) * dt, 8.0f, float(W - 8));
            sp.y = clampf(sp.y + sp.vy * dt, 186.0f, 236.0f);
            sp.vx *= (1.0f - std::min(0.45f, dt * 1.6f));
            sp.vy += 15.0f * dt;
            if (sp.age >= 1.35f) sp.active = false;
        }
    }
    // 3. Shy Shell-Swapping Mini Hermit Crab patrolling left-center sand (x=58..136)
    if (!hermit.spareActive && !quiet && time >= hermit.hideUntil) {
        hermit.nextSpareIn -= dt;
        if (hermit.nextSpareIn <= 0.0f) spawnSpareHermitShell();
    }
    if (time < hermit.hideUntil) {
        // Safely tucked inside shell!
    } else if (hermit.spareActive) {
        const float dx = hermit.spareX - hermit.x;
        if (fabsf(dx) > 9.0f) {
            hermit.facing = dx >= 0.0f ? 1.0f : -1.0f;
            hermit.x = clampf(hermit.x + hermit.facing * 17.0f * dt, 52.0f, 124.0f);
            hermit.inspectUntil = -1.0f;
        } else {
            if (hermit.inspectUntil < 0.0f) {
                hermit.inspectUntil = time + 1.65f;
            } else if (time >= hermit.inspectUntil) {
                // Swap into the shiny new spiral shell!
                hermit.shellStyle = hermit.spareStyle;
                hermit.spareActive = false;
                hermit.inspectUntil = -1.0f;
                hermit.danceUntil = time + 2.8f;
                hermitBannerUntil = time + 3.2f;
                emitSound(SoundEvent::MusicNote3);
                spawnPopBurst(hermit.x, hermit.y - 10.0f, hermit.shellStyle);
                spawnHeart(hermit.x, hermit.y - 16.0f);
            }
        }
    } else {
        const float spd = (time < hermit.danceUntil) ? 0.0f : (quiet ? 3.2f : 6.8f);
        hermit.x += hermit.vx * (spd / 7.2f) * dt;
        if (hermit.x < 52.0f) { hermit.x = 52.0f; hermit.vx = fabsf(hermit.vx); }
        else if (hermit.x > 124.0f) { hermit.x = 124.0f; hermit.vx = -fabsf(hermit.vx); }
        hermit.facing = hermit.vx >= 0.0f ? 1.0f : -1.0f;
    }
    // 4. Midnight Shooting Star reflection
    if (star.active) {
        star.age += dt;
        if (star.age >= star.duration) star.active = false;
    } else if (isNightNow) {
        star.nextIn -= dt;
        if (star.nextIn <= 0.0f) spawnShootingStar();
    }
    // 5. Underwater Laser Dot Toy bounce, zig-zag & comic fish chase collision!
    if (laserActive()) {
        for (int k = 3; k > 0; --k) { laserTrailX[k] = laserTrailX[k - 1]; laserTrailY[k] = laserTrailY[k - 1]; }
        laserTrailX[0] = laserX; laserTrailY[0] = laserY;
        laserZigIn -= dt;
        laserBumpCd = std::max(0.0f, laserBumpCd - dt);
        if (laserZigIn <= 0.0f) {
            laserZigIn = 0.75f + float(random() % 7) * 0.14f;
            const float ang = float(random() % 628) * 0.01f;
            laserVx = cosf(ang) * 98.0f;
            laserVy = sinf(ang) * 72.0f;
        }
        laserX += laserVx * dt;
        laserY += laserVy * dt;
        if (laserX < 26.0f) { laserX = 26.0f; laserVx = fabsf(laserVx); }
        else if (laserX > W - 26.0f) { laserX = float(W - 26); laserVx = -fabsf(laserVx); }
        if (laserY < 42.0f) { laserY = 42.0f; laserVy = fabsf(laserVy); }
        else if (laserY > 192.0f) { laserY = 192.0f; laserVy = -fabsf(laserVy); }
        if (laserBumpCd <= 0.0f) {
            for (int a = 0; a < activeFishCount; ++a) {
                if (fish[a].activity != FishActivity::Swim) continue;
                const float adx = fish[a].x - laserX, ady = fish[a].y - laserY;
                if (adx * adx + ady * ady > 28.0f * 28.0f) continue;
                for (int b = a + 1; b < activeFishCount; ++b) {
                    if (fish[b].activity != FishActivity::Swim) continue;
                    const float dx = fish[b].x - fish[a].x, dy = fish[b].y - fish[a].y;
                    if (dx * dx + dy * dy < 17.0f * 17.0f) {
                        laserBumpCd = 1.15f;
                        fish[a].vx = dx >= 0.0f ? -36.0f : 36.0f;
                        fish[b].vx = dx >= 0.0f ? 36.0f : -36.0f;
                        fish[a].dizzyUntil = std::max(fish[a].dizzyUntil, time + 1.35f);
                        fish[b].dizzyUntil = std::max(fish[b].dizzyUntil, time + 1.35f);
                        setFishMood(fish[a], FishMood::Dizzy, 1.35f);
                        setFishMood(fish[b], FishMood::Dizzy, 1.35f);
                        emitSound(SoundEvent::KeepyBoop);
                        spawnPopBurst((fish[a].x + fish[b].x) * 0.5f, (fish[a].y + fish[b].y) * 0.5f, 1);
                        break;
                    }
                }
                if (laserBumpCd > 0.0f) break;
            }
        }
    }
    // 6. 4-7-8 Underwater Breathing Guide harmonic phase cues & soothing bubble release!
    if (breathingActive()) {
        const uint8_t ph = breathingPhase();
        if (ph != lastBreathPhase) {
            lastBreathPhase = ph;
            emitSound(ph == 0 ? SoundEvent::MusicNote1 : ph == 1 ? SoundEvent::MusicNote3 : SoundEvent::MusicNote5);
        }
        if (ph == 2 && (random() % 18) == 0) {
            const float ang = float(random() % 628) * 0.01f;
            spawnTrailDot(160.0f + cosf(ang) * 26.0f, 118.0f + sinf(ang) * 20.0f, cosf(ang) * 4.0f, -14.0f, 2);
        }
    }

    // 7. MusicBox Rhythm Micro-Theater: lively fish gently bounce & hum musical notes on the music-box beat!
    if (ambMode == AmbientMode::MusicBox && !muted && !quiet) {
        const float prevBeat = floorf(musicBeatClock);
        musicBeatClock += dt * 1.65f;
        if (floorf(musicBeatClock) > prevBeat && activeFishCount > 0) {
            const int beatIdx = int(musicBeatClock) % activeFishCount;
            auto &df = fish[beatIdx];
            if (df.activity == FishActivity::Swim && df.puffHold <= 0.0f && df.quirk == FishQuirk::None) {
                df.vy = clampf(df.vy - 9.5f, -24.0f, 18.0f);
                df.phase += 0.35f;
                if ((int(musicBeatClock) % 4) == 0 && df.mood == FishMood::None) {
                    setFishMood(df, FishMood::Note, 1.35f);
                }
            }
        }
    }
    if (!quiet && !stirring && wonder.type == WonderType::None && time >= photoRallyUntil) {
        nextGlassPeekIn -= dt;
        if (nextGlassPeekIn <= 0.0f) {
            nextGlassPeekIn = 38.0f + float(random() % 24);
            bool anyFood = false;
            for (const auto &pel : food) if (pel.active) { anyFood = true; break; }
            if (!anyFood) triggerGlassPeek();
        }
    }
    if (crabEatenStreak > 0 && time >= crabStreakResetAt) crabEatenStreak = 0;
    const bool tankAllFull = allSwimmingFishFull();
    // Cute shy baby sand crab scuttling along the foreground sand bed (+ steep-tilt Water Slide + leftover pellet scavenging!).
    crabTargetFood = -1;
    if (crabDragged || crabSettling) {
        // Wiggle legs & wave claws excitedly while lifted or fluttering down to the sand!
        crabWalk += dt * 4.2f;
    } else if (time >= crabShyUntil) {
        if (fabsf(tiltX) > 0.22f) {
            const bool steepSlide = fabsf(tiltX) > 0.42f;
            crabDir = tiltX > 0 ? 1.0f : -1.0f;
            crabPause = 0.0f;
            crabX = clampf(crabX + tiltX * (steepSlide ? 86.0f : 48.0f) * dt, 44.0f, float(W - 44));
            crabWalk += dt * (steepSlide ? 3.8f : 2.2f);
            if (steepSlide && crabHop <= 0.1f) {
                crabHop = 0.72f;
                crabWaveUntil = std::max(crabWaveUntil, time + 0.90f);
                spawnTrailDot(crabX - crabDir * 8.0f, crabY - 8.0f, -crabDir * 10.0f, -14.0f, 2);
            }
        } else {
            // Check if any food pellet settled on the sandy floor for our little crab to gobble up
            // (until the crab itself gets happily stuffed after 4 treats!).
            int bestFood = -1;
            float bestDist = tankAllFull ? 240.0f : 155.0f;
            if (time >= crabFullUntil) {
                for (int fi = 0; fi < MAX_FOOD; ++fi) {
                    if (!food[fi].active || food[fi].settledAt < 0.0f) continue;
                    if (food[fi].x < 28.0f || food[fi].x > float(W - 28)) continue;
                    const float d = fabsf(food[fi].x - crabX);
                    if (d < bestDist) { bestDist = d; bestFood = fi; }
                }
            }
            if (bestFood >= 0) {
                crabTargetFood = int8_t(bestFood);
                crabPause = 0.0f;
                const float dx = food[bestFood].x - crabX;
                crabDir = dx >= 0.0f ? 1.0f : -1.0f;
                const float crabSpeed = tankAllFull ? 54.0f : 42.0f;
                crabX = clampf(crabX + crabDir * crabSpeed * dt, 34.0f, float(W - 34));
                crabWalk += dt * (tankAllFull ? 3.8f : 3.0f);
                crabWaveUntil = std::max(crabWaveUntil, time + 0.25f);
                if (fabsf(food[bestFood].x - crabX) <= 13.0f) {
                    food[bestFood].active = false;
                    crabTargetFood = -1;
                    ++crabEatenStreak;
                    crabStreakResetAt = time + 22.0f;
                    crabHop = crabEatenStreak >= 2 ? 1.0f : 0.92f;
                    crabWaveUntil = time + (crabEatenStreak >= 2 ? 2.4f : 1.7f);
                    crabPause = tankAllFull ? 0.38f : 0.72f;
                    ++meals;
                    spawnHeart(crabX, crabY - 22.0f);
                    if (crabEatenStreak >= 2) {
                        // Celebratory double-claw dance & extra heart when sweeping 2+ leftovers!
                        spawnHeart(crabX + crabDir * 7.0f, crabY - 28.0f);
                        spawnPopBurst(crabX, crabY - 16.0f, 0);
                    }
                    if (crabEatenStreak >= 4) {
                        // Happy stuffed crab takes a 25s rest so extra pellets gently sink into the sand!
                        crabFullUntil = time + 25.0f;
                        crabEatenStreak = 0;
                        for (int cb = 0; cb < 3; ++cb) {
                            spawnTrailDot(crabX + float(cb - 1) * 4.0f, crabY - 15.0f - cb * 3.0f,
                                          float(cb - 1) * 3.0f, -18.0f, 3 - (cb & 1));
                        }
                    } else {
                        spawnTrailDot(crabX - 5.0f, crabY - 14.0f, -6.0f, -16.0f, 2);
                        spawnTrailDot(crabX + 5.0f, crabY - 14.0f, 6.0f, -16.0f, 2);
                    }
                    emitSound(SoundEvent::FeedEat);
                }
            } else if (crabPause > 0.0f) {
                crabPause = std::max(0.0f, crabPause - dt);
            } else {
                const float speed = (13.0f - 5.0f * quietBlend);
                const float minPatrol = std::max(44.0f, crabHomeX - 46.0f);
                const float maxPatrol = std::min(float(W - 44), crabHomeX + 46.0f);
                crabX += crabDir * speed * dt;
                crabWalk += dt * (1.0f - 0.4f * quietBlend);
                if (crabX <= minPatrol) { crabX = minPatrol; crabDir = 1.0f; crabPause = 1.8f; }
                else if (crabX >= maxPatrol) { crabX = maxPatrol; crabDir = -1.0f; crabPause = 1.8f; }
                else if (fmodf(ambientTime, 7.0f) < dt) { crabPause = 1.3f; }
            }
        }
    }
    // Peeking seabed garden eels: burrow underground & pop up in new sandy spots periodically,
    // never dragged like solid props!
    if (!quiet && time >= nextEelRelocateAt) {
        bool anyBusy = false;
        for (const auto &e : eels) anyBusy |= (time < e.hideUntil || e.pendingRelocate);
        if (!anyBusy) triggerGardenEelRelocate();
    }
    if (eelPeekabooCooldown > 0.0f) eelPeekabooCooldown = std::max(0.0f, eelPeekabooCooldown - dt);
    for (int ei = 0; ei < GardenEelCount; ++ei) {
        auto &e = eels[ei];
        const float prevRetract = e.retract;
        if (disturbance > 0.12f) e.hideUntil = std::max(e.hideUntil, time + 3.4f);
        const float targetRetract = (time < e.hideUntil || e.pendingRelocate) ? 1.0f : 0.0f;
        const float speed = targetRetract > e.retract ? 10.5f : 2.0f;
        e.retract += (targetRetract - e.retract) * std::min(1.0f, dt * speed);
        // Garden Eel Peekaboo Comedy!
        // A: Popping back up right beside a passing fish gives it a comical C-Start mini-jump!
        if (eelPeekabooCooldown <= 0.0f && prevRetract >= 0.45f && e.retract < 0.45f && !quiet) {
            for (int fi = 0; fi < activeFishCount; ++fi) {
                auto &f = fish[fi];
                if (f.activity != FishActivity::Swim || f.puffHold > 0.0f) continue;
                const float dx = f.x - e.x, dy = f.y - (e.y - e.maxH);
                if (dx * dx + dy * dy < 36.0f * 36.0f) {
                    f.scareUntil = time + 0.75f;
                    f.cStartTimer = 0.14f;
                    f.cStartDir = dx >= 0.0f ? 1.0f : -1.0f;
                    f.vx = f.cStartDir * 44.0f;
                    f.vy = -34.0f;
                    setFishMood(f, FishMood::Surprised, 1.15f);
                    eelPeekabooCooldown = 14.0f;
                    break;
                }
            }
        } else if (eelPeekabooCooldown <= 0.0f && e.retract < 0.20f && time >= e.hideUntil && !quiet) {
            // B: Curious low-swimming fish approaches extended eel -> eel ducks down, fish stares at empty burrow '?'!
            for (int fi = 0; fi < activeFishCount; ++fi) {
                auto &f = fish[fi];
                if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None) continue;
                const float dx = f.x - e.x, dy = f.y - (e.y - e.maxH);
                if (dx * dx + dy * dy < 24.0f * 24.0f) {
                    e.hideUntil = time + 2.2f;
                    f.vx *= 0.15f;
                    f.quirk = FishQuirk::DoryPause;
                    f.quirkUntil = time + 1.15f;
                    setFishMood(f, FishMood::Question, 1.3f);
                    eelPeekabooCooldown = 16.0f;
                    break;
                }
            }
        }
        // Once completely tucked underground, tunnel invisibly to the fresh sandy spot & emerge!
        if (e.pendingRelocate && e.retract >= 0.94f) {
            e.x = e.targetX;
            e.pendingRelocate = false;
            e.hideUntil = std::min(e.hideUntil, time + 0.45f + ei * 0.18f);
            spawnTrailDot(e.x, e.y - 2.0f, float(ei - 1) * 3.0f, -10.0f, 2);
        }
        e.phase += dt * (2.4f - 0.9f * quietBlend);
        // Cautious left-right glance while peeking back out after hiding, else track finger/fish!
        float targetLook = sinf(ambientTime * 0.42f + ei * 2.15f) >= 0.0f ? 0.85f : -0.85f;
        if (time >= e.hideUntil && e.retract > 0.10f) {
            targetLook = sinf(time * 5.2f + ei * 1.4f);
        } else if (stirring && hypotf(stirX - e.x, stirY - e.y) < 135.0f) {
            targetLook = clampf((stirX - e.x) / 34.0f, -1.0f, 1.0f);
        } else {
            float bestD2 = 105.0f * 105.0f;
            for (int fi = 0; fi < activeFishCount; ++fi) {
                if (fish[fi].activity != FishActivity::Swim) continue;
                const float dx = fish[fi].x - e.x, dy = fish[fi].y - (e.y - e.maxH);
                const float d2 = dx * dx + dy * dy;
                if (d2 < bestD2) {
                    bestD2 = d2;
                    targetLook = clampf(dx / 32.0f, -1.0f, 1.0f);
                }
            }
        }
        e.look += (targetLook - e.look) * std::min(1.0f, dt * 4.6f);
        // Shy Garden Eels secretly stretch out and peck any settled leftover pellet beside their burrows!
        if (e.retract < 0.25f && time >= e.hideUntil && time >= e.nibbleUntil) {
            for (int fi = 0; fi < MAX_FOOD; ++fi) {
                auto &pel = food[fi];
                if (!pel.active || pel.settledAt < 0.0f) continue;
                const float pdx = pel.x - e.x;
                if (fabsf(pdx) < 26.0f && time - pel.settledAt >= 0.45f) {
                    pel.active = false;
                    e.nibbleDir = pdx >= 0.0f ? 1.0f : -1.0f;
                    e.nibbleUntil = time + 0.95f;
                    e.look = e.nibbleDir;
                    ++meals;
                    spawnHeart(e.x + e.nibbleDir * 4.0f, e.y - e.maxH - 8.0f);
                    spawnTrailDot(e.x + e.nibbleDir * 5.0f, e.y - e.maxH - 2.0f, e.nibbleDir * 4.0f, -14.0f, 2);
                    emitSound(SoundEvent::FeedEat);
                    break;
                }
            }
        }
    }
    // Dumbo Octopus pastel galaxy ink puffs!
    for (auto &puff : inkPuffs) {
        if (!puff.active) continue;
        puff.age += dt;
        puff.y -= 5.0f * dt;
        if (puff.age >= 1.85f) puff.active = false;
    }
    // Expanding shockwaves (Puffer mega-blast, Koi Zen golden ripples, Starlight Jelly lantern glow)!
    for (auto &w : shockWaves) {
        if (!w.active) continue;
        w.age += dt;
        if (w.age >= w.duration) w.active = false;
    }
    // Beluga's signature expanding Aquarium Bubble Rings!
    for (auto &ring : bubbleRings) {
        if (!ring.active) continue;
        ring.age += dt;
        ring.x = clampf(ring.x + (ring.vx + tiltX * 24.0f) * dt, 22.0f, float(W - 22));
        ring.vx *= std::max(0.0f, 1.0f - dt * 1.1f);
        ring.y -= 13.5f * dt;
        ring.r = std::min(19.0f, 7.0f + ring.age * 4.2f);
        if (ring.age >= 3.8f || ring.y < 30.0f) ring.active = false;
    }
    // Floating sakura / koi petals & icy crystal sparks (coupled to real board gravity tilt!).
    for (auto &pt : petals) {
        if (!pt.active) continue;
        pt.age += dt;
        pt.x += (pt.vx + sinf(time * 3.0f + pt.age * 4.5f) * 8.0f + tiltX * 32.0f) * dt;
        pt.y += (pt.vy + tiltY * 14.0f) * dt;
        pt.vy += 4.5f * dt;
        if (pt.age >= 2.2f || pt.y < 24.0f || pt.y > 212.0f) pt.active = false;
    }
    // Gentle corner glass mist condensation (~16-20 min calm daytime cadence if enabled).
    if (glassMistEnabled && !quiet && wonder.type == WonderType::None && !glassMistActive()) {
        nextMistIn -= dt;
        if (nextMistIn <= 0.0f) {
            spawnGlassMist();
        }
    }
    if (tankTheme == TankTheme::Aurora && !isUnlocked(21)) auroraVisitTimer += dt;
    // Hidden Mystery Visitor triggers & graceful cameo drift (4 hidden friends!).
    if (!visitor.active && time >= visitorCooldown) {
        const bool jellyReady = !(unlockedHidden & 1) && (clamOpens >= 2 || bubblesPopped >= 4 || (quiet && ambientTime >= 15.0f));
        const bool axoReady = !(unlockedHidden & 2) && (meals >= 5 || pets >= 4 || crabTaps >= 3);
        const bool belugaReady = !(unlockedHidden & 4) && (focusSessions >= 1 || photoCalls >= 3 || meals >= 18);
        const bool angelReady = !(unlockedHidden & 8) && ((tankTheme == TankTheme::Aurora && auroraVisitTimer >= 12.0f) || nightBubblePops >= 2);
        if (jellyReady) spawnVisitor(0);
        else if (axoReady) spawnVisitor(1);
        else if (belugaReady) spawnVisitor(2);
        else if (angelReady) spawnVisitor(3);
    }
    if (visitor.active) {
        visitor.phase += dt * 3.1f;
        visitor.ttl -= dt;
        const int hSlot = hiddenSlotForSpecies(visitor.species);
        const bool highFloat = hSlot == 0 || hSlot == 3;
        visitor.x += visitor.vx * dt;
        const float baseY = hSlot == 0 ? 82.0f : hSlot == 1 ? 148.0f : hSlot == 2 ? 98.0f : 86.0f;
        visitor.y = baseY + sinf(visitor.phase * (highFloat ? 1.3f : 0.9f)) * (highFloat ? 14.0f : 9.0f);
        if (visitor.x < 30.0f && visitor.vx < 0 && visitor.ttl > 3.0f) visitor.vx = -visitor.vx;
        if (visitor.x > W - 30.0f && visitor.vx > 0 && visitor.ttl > 3.0f) visitor.vx = -visitor.vx;
        visitor.sparkleTimer -= dt;
        if (visitor.sparkleTimer <= 0.0f) {
            visitor.sparkleTimer = 0.35f;
            spawnTrailDot(visitor.x - copysignf(8.0f, visitor.vx), visitor.y + 4.0f, 0.0f, -8.0f, 2);
        }
        if (visitor.ttl <= 0.0f || visitor.x < -28.0f || visitor.x > W + 28.0f) {
            visitor.active = false;
            visitorCooldown = time + 25.0f;
        }
    }
    // Graceful farewell swim-out for departing fish!
    for (auto &lf : leaving) {
        if (!lf.active) continue;
        lf.age += dt;
        lf.phase += dt * 4.2f;
        lf.x += lf.vx * dt;
        lf.y = clampf(lf.y + sinf(lf.phase * 0.9f) * 8.0f * dt, 38.0f, 188.0f);
        if (fmodf(lf.age, 0.35f) < dt) {
            spawnTrailDot(lf.x - copysignf(9.0f, lf.vx), lf.y, -copysignf(6.0f, lf.vx), -12.0f, 2);
        }
        if (lf.x < -30.0f || lf.x > float(W + 30) || lf.age > 9.0f) lf.active = false;
    }
    // Natural eco-attracted Drop-In Wild Guest (~3-5 min cadence when tank is calm)!
    if (!dropIn.active && !visitor.active && !quiet && wonder.type == WonderType::None) {
        nextGuestIn -= dt;
        if (nextGuestIn <= 0.0f) {
            if (!spawnDropInGuest()) nextGuestIn = 180.0f;
        }
    }
    if (dropIn.active) {
        dropIn.elapsed += dt;
        dropIn.phase += dt * 3.4f;
        if (dropIn.mood != FishMood::None && time >= dropIn.moodUntil) dropIn.mood = FishMood::None;
        if (!dropIn.leaving && dropIn.elapsed >= dropIn.visitDuration) {
            dropIn.leaving = true;
            dropIn.dir = dropIn.x < float(W) * 0.5f ? int8_t(-1) : int8_t(1);
            dropIn.mood = FishMood::Note;
            dropIn.moodUntil = time + 3.0f;
            spawnBigBubble(clampf(dropIn.x, 18.0f, float(W - 18)), clampf(dropIn.y - 6.0f, 36.0f, 186.0f), 5.2f, 1);
        }
        if (dropIn.leaving) {
            const float targetVx = dropIn.dir * 42.0f;
            dropIn.vx += (targetVx - dropIn.vx) * std::min(1.0f, dt * 2.5f);
            dropIn.x += dropIn.vx * dt;
            dropIn.y = clampf(dropIn.y + sinf(dropIn.phase) * 9.0f * dt, 42.0f, 182.0f);
            if (dropIn.x < -30.0f || dropIn.x > float(W + 30)) dropIn.active = false;
        } else {
            // Curious drop-in guest glides in, nibbles floating & seabed leftovers if fed, and says hi to residents!
            Food *guestFood = nullptr;
            float bestFood = 148.0f * 148.0f;
            for (auto &pel : food) {
                if (!pel.active) continue;
                const float fdx = pel.x - dropIn.x, fdy = pel.y - dropIn.y;
                const float d2 = fdx * fdx + fdy * fdy;
                if (d2 < bestFood) { bestFood = d2; guestFood = &pel; }
            }
            float desiredVx = dropIn.dir * 20.0f;
            float targetY = float(species[dropIn.species].preferredDepth) + sinf(dropIn.phase * 0.5f) * 14.0f;
            if (guestFood) {
                const float fdx = guestFood->x - dropIn.x, fdy = guestFood->y - dropIn.y;
                desiredVx = clampf(fdx * 2.6f, -38.0f, 38.0f);
                targetY = guestFood->y;
                if (fdx * fdx + fdy * fdy < 196.0f) {
                    guestFood->active = false;
                    ++meals;
                    addAffection(dropIn.species, 8);
                    spawnHeart(dropIn.x, dropIn.y - 12.0f);
                    dropIn.mood = FishMood::Heart;
                    dropIn.moodUntil = time + 2.0f;
                    emitSound(SoundEvent::FeedEat);
                }
            } else if (dropIn.x < 42.0f && dropIn.elapsed > 1.8f) {
                dropIn.dir = 1;
            } else if (dropIn.x > float(W - 42) && dropIn.elapsed > 1.8f) {
                dropIn.dir = -1;
            }
            dropIn.vx += (desiredVx - dropIn.vx) * std::min(1.0f, dt * 2.2f);
            dropIn.vy += (clampf((targetY - dropIn.y) * 1.1f, -26.0f, 26.0f) - dropIn.vy) * std::min(1.0f, dt * 2.5f);
            dropIn.x += dropIn.vx * dt;
            dropIn.y = clampf(dropIn.y + dropIn.vy * dt, 40.0f, 184.0f);
        }
        if (fabsf(dropIn.vx) > 1.2f) {
            const float gDir = dropIn.vx >= 0.0f ? 1.0f : -1.0f;
            if (dropIn.facing < gDir) dropIn.facing = std::min(gDir, dropIn.facing + dt * 12.5f);
            else if (dropIn.facing > gDir) dropIn.facing = std::max(gDir, dropIn.facing - dt * 12.5f);
        }
    }
    if (charm.active) {
        charm.age += dt;
        charm.y -= 14.0f * dt;
        if (charm.age >= 2.8f) charm.active = false;
    }
    // Aquarium Pomodoro focus timer countdown & festive pearl/bubble celebration on completion!
    if (pomoRemaining > 0.0f) {
        pomoRemaining -= dt;
        if (pomoRemaining <= 0.0f) {
            pomoRemaining = 0.0f;
            pomoTotal = 0.0f;
            if (pomoIsShort) {
                pomoIsShort = false;
                activePomoMinutes = 0;
                shortDoneUntil = time + 4.8f;
                emitSound(SoundEvent::ChimeBell);
                for (int i = 0; i < 5; ++i) {
                    spawnBigBubble(52.0f + i * 54.0f, 186.0f - (i % 2) * 14.0f, 6.0f, uint8_t(i % 3));
                }
            } else {
                const uint8_t doneMins = activePomoMinutes > 0 ? activePomoMinutes : 25u;
                pomoDoneUntil = time + 5.5f;
                ++focusSessions;
                totalFocusMinutes += doneMins;
                activePomoMinutes = 0;
                if (calDate.valid()) {
                    const uint32_t dc = calDate.code();
                    if (todayFocusDate != dc) { todayFocusDate = dc; todayFocusCount = 0; }
                }
                if (todayFocusCount < 99) ++todayFocusCount;
                statsDirty = true;
                completeDailyGoal(DailyFocusOrClam);
                checkMilestoneBadges();
                // Open Giant Pearl Clam celebrating the finished Focus Pearl!
                clamOpenUntil = std::max(clamOpenUntil, time + 12.0f);
                clamBounce = 1.0f;
                emitSound(SoundEvent::PomodoroDone);
                for (int i = 0; i < 6; ++i) {
                    spawnBigBubble(46.0f + i * 44.0f, 190.0f - (i % 2) * 18.0f, 6.4f, uint8_t(i % 3));
                }
                for (int i = 0; i < activeFishCount; ++i) {
                    auto &f = fish[i];
                    if (f.activity == FishActivity::Swim) {
                        f.reactionUntil = std::max(f.reactionUntil, time + 2.4f);
                        addAffection(f.species, 5);
                        spawnHeart(f.x, f.y - 14.0f);
                    }
                }
                // v10.0 Focus >= 15m Grand Reward: Rainbow Fairy Treat + 4s Full-Tank Fireworks + Drift Bottle!
                if (doneMins >= 15u) {
                    dropFairyTreat(160.0f, 44.0f);
                    for (int k = 0; k < 10; ++k) {
                        const float ang = float(k) * 0.6283f;
                        spawnPetal(160.0f + cosf(ang) * 28.0f, 102.0f + sinf(ang) * 16.0f,
                                   cosf(ang) * 18.0f, sinf(ang) * 12.0f - 10.0f, uint8_t(k & 1));
                    }
                    spawnShockWave(92.0f, 102.0f, 46.0f, 0.90f, 1);
                    spawnShockWave(160.0f, 84.0f, 56.0f, 1.00f, 1);
                    spawnShockWave(228.0f, 102.0f, 46.0f, 0.90f, 1);
                    focusRewardBannerUntil = time + 5.2f;
                    if (wonder.type == WonderType::None) spawnWonder(WonderType::Bottle);
                    // v13.0 Auto-queue a gentle 5-minute Sea-Break countdown to complete the Pomodoro cycle!
                    pomoBreakTotal = 300.0f;
                    pomoBreakRemaining = 300.0f;
                }
            }
        }
    } else if (pomoBreakRemaining > 0.0f) {
        pomoBreakRemaining -= dt;
        if (pomoBreakRemaining <= 0.0f) {
            pomoBreakRemaining = 0.0f;
            pomoBreakTotal = 0.0f;
            breakDoneUntil = time + 4.8f;
            emitSound(SoundEvent::ChimeBell);
            for (int i = 0; i < 5; ++i) {
                spawnBigBubble(52.0f + float(i) * 54.0f, 186.0f - float(i % 2) * 14.0f, 5.8f, uint8_t(i % 3));
            }
        }
    }
    stepWonder(dt);
    stepSocialTheater(dt);
    stepBabies(dt);
    for (auto &heart : hearts) {
        if (!heart.active) continue;
        heart.age += dt;
        if (heart.age >= HeartLifetime) heart.active = false;
    }
    const float bottomHold = tankAllFull ? 10.0f : 6.0f;
    const float maxFoodLife = tankAllFull ? 22.0f : 14.0f;
    for (auto &pellet : food) {
        if (!pellet.active) continue;
        const bool expiredBottom = (pellet.settledAt >= 0.0f && time - pellet.settledAt >= bottomHold);
        if (expiredBottom || time - pellet.readyAt >= maxFoodLife) {
            // Natural eco-dissolve into sand: 2 gentle rising micro-bubbles + nourish nearest water plant!
            spawnTrailDot(pellet.x - 2.0f, pellet.y - 2.0f, -3.0f, -13.0f, 2);
            spawnTrailDot(pellet.x + 2.0f, pellet.y - 3.0f, 3.0f, -16.0f, 1);
            int nearestWp = 0;
            if (fabsf(pellet.x - float(waterPlantX[1])) < fabsf(pellet.x - float(waterPlantX[0]))) nearestWp = 1;
            plantNourish[nearestWp] = 1.0f;
            spawnBigBubble(clampf(float(waterPlantX[nearestWp]) + float(int(random() % 11) - 5), 20.0f, float(W - 20)),
                           clampf(waterPlantY[nearestWp] - 28.0f, 60.0f, 186.0f), 4.6f, 1);
            pellet.active = false;
            continue;
        }
        if (pellet.settledAt >= 0) {
            // Steep board tilt gently rolls settled pellets downhill along the sandy bed!
            if (fabsf(tiltX) > 0.30f) {
                pellet.x = clampf(pellet.x + tiltX * 26.0f * dt, 18.0f, 302.0f);
            }
            continue;
        }
        float swirlPushX = 0.0f, swirlPushY = 0.0f;
        if (stirEnergy > 0.1f) {
            const float sdx = pellet.x - stirX, sdy = pellet.y - stirY;
            if (sdx * sdx + sdy * sdy < 48.0f * 48.0f) {
                swirlPushX = stirVx * 0.42f * stirEnergy;
                swirlPushY = stirVy * 0.28f * stirEnergy;
            }
        }
        pellet.x = clampf(pellet.x + (tiltX * 44 + sloshVelocity * .10f + pellet.drift + swirlPushX) * dt, 18, 302);
        pellet.drift *= 1 - dt * .9f;
        const float nextY = pellet.y + dt * (pellet.sink + tiltY * 15 + swirlPushY);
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
        if (pellet.owner >= 0 && pellet.owner < activeFishCount &&
            fish[pellet.owner].activity == FishActivity::Swim &&
            time >= fish[pellet.owner].fedUntil &&
            time >= fish[pellet.owner].fullUntil && !targets[pellet.owner]) {
            targets[pellet.owner] = &pellet;
        } else {
            pellet.owner = -1;
        }
    }
    for (auto &pellet : food) {
        if (!pellet.active || pellet.owner >= 0) continue;
        float best = 90000;
        for (int i = 0; i < activeFishCount; ++i) {
            const auto &f = fish[i];
            if (targets[i] || f.activity != FishActivity::Swim ||
                time < f.fedUntil || time < f.fullUntil) continue;
            const float dx = pellet.x - f.x, dy = pellet.y - f.y;
            const auto &profile = species[f.species];
            if (dx * dx + dy * dy > 30 * 30 &&
                time - pellet.readyAt < profile.hesitation * (1 - .65f * f.hunger)) continue;
            const float politePenalty = f.hunger < 0.22f ? 9000.0f : 0.0f;
            const float distance = dx * dx + dy * dy - f.hunger * 2200 + politePenalty;
            if (distance < best) { best = distance; pellet.owner = i; }
        }
        if (pellet.owner >= 0) targets[pellet.owner] = &pellet;
    }

    float avoidX[N]{}, avoidY[N]{};
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity != FishActivity::Swim) continue;
        for (int j = i + 1; j < activeFishCount; ++j) {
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
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].grassPatch >= 0) grassOccupied[fish[i].grassPatch][fish[i].grassSlot] = true;
    }
    int reserved = 0;
    for (int i = 0; i < activeFishCount; ++i) reserved += inCave(fish[i].activity);
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        // Smooth edge slide-in animation (visibly glides from off-screen while keeping logical x in [18, 302]!).
        if (fabsf(f.edgeOffset) > 0.1f) {
            const float stepOff = 30.0f * dt;
            if (fabsf(f.edgeOffset) <= stepOff) f.edgeOffset = 0.0f;
            else f.edgeOffset -= copysignf(stepOff, f.edgeOffset);
        }
        // Mega-balloon charge finishes -> comical shockwave BOOM blast!
        if (f.puffBlastAt > 0.0f && time >= f.puffBlastAt) {
            triggerPufferBlast(i);
        }
        if (f.puffHold > 0) {
            f.puffHold = std::max(0.0f, f.puffHold - dt);
            const float puffTarget = f.puffLevel >= 2 ? 1.50f : 1.0f;
            f.puff += (puffTarget - f.puff) * std::min(1.0f, dt * 9.5f);
        } else if (f.puff > 0) {
            f.puff = std::max(0.0f, f.puff - dt * (f.puffLevel >= 2 ? 1.25f : .72f));
            if (f.puff <= 0.01f) f.puffLevel = 0;
        }
        if (f.mood != FishMood::None && time >= f.moodUntil) f.mood = FishMood::None;
        if (f.quirk != FishQuirk::None && time >= f.quirkUntil) {
            // When Dory-pause finishes, Blue Tang abruptly snaps into a playful U-turn!
            if (f.quirk == FishQuirk::DoryPause) {
                f.vx = (f.vx >= 0 ? -48.0f : 48.0f);
                f.vy = -8.0f;
            } else if (f.quirk == FishQuirk::LoopRoll) {
                f.rollAngle = 0.0f;
                f.vx = (f.facing >= 0.0f ? 26.0f : -26.0f);
                f.vy = 0.0f;
            } else if (f.quirk == FishQuirk::TailChase) {
                f.rollAngle = 0.0f;
                f.vx = (f.facing >= 0.0f ? 12.0f : -12.0f);
                f.vy = 0.0f;
                setFishMood(f, (random() & 1) ? FishMood::Dizzy : FishMood::Question, 1.35f);
            } else if (f.quirk == FishQuirk::BellyFloat) {
                f.rollAngle = 0.0f;
                f.vx = (f.facing >= 0.0f ? 18.0f : -18.0f);
                f.vy = 0.0f;
            } else if (f.quirk == FishQuirk::Squabble) {
                // Both fish huff and whip-tail apart at the end of a territorial face-off!
                const float away = (f.buddyIndex >= 0 && f.buddyIndex < activeFishCount && f.x < fish[f.buddyIndex].x) ? -1.0f : 1.0f;
                f.vx = away * 36.0f;
                f.turnWhip = away * 0.9f;
            }
            f.tailLookBackAt = 0.0f;
            f.quirkMidFired = false;
            f.quirk = FishQuirk::None;
        }
        auto prefersVisibleNightNap = [](uint8_t sp) {
            // Signature nighttime sleepers stay visibly tucked in their unique spots (seagrass stem, sand bed,
            // anemone, mushroom curl, glowing drift) instead of vanishing invisibly inside the cave/grass!
            return sp == 3 || sp == 10 || sp == 12 || sp == 13 || sp == 14 || sp == 16 || sp == 17 || sp == 21;
        };
        int grassCountNow = 0;
        for (int g = 0; g < activeFishCount; ++g) grassCountNow += (fish[g].grassPatch >= 0);
        const bool wantDayPeek = !quiet && f.activity == FishActivity::Swim && time >= f.nextRest &&
                                 !foodAvailable && grassCountNow == 0 && species[f.species].startle >= 0.72f &&
                                 (random() % 3 == 0);
        if (((quiet && !prefersVisibleNightNap(f.species)) || wantDayPeek) && f.activity == FishActivity::Swim &&
            time >= f.nextRest && !foodAvailable) {
            int bestPatch = -1, bestSlot = 0;
            const float caveDistance = hypotf(f.x - caveX, f.y - caveY);
            float closest = (!wantDayPeek && !caveDragged && !caveSettling && reserved < CaveCapacity)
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
                    if (swimTo(f, bedX, bedY, f.hiding ? 83 : 42, dt)) {
                        f.activity = FishActivity::HiddenGrass;
                        // Startled or playful daytime fish tuck in briefly, then peek out adorably!
                        f.wakeTime = f.hiding ? time + 3.2f + (random() % 24) * .10f
                                   : quiet ? time + 54.0f + float(random() % 23)
                                           : time + 1.8f + (random() % 14) * .12f;
                    }
                    break;
                }
                case FishActivity::HiddenGrass:
                    if (time >= f.wakeTime && disturbance < .08f) {
                        f.activity = FishActivity::PeekGrass;
                        // Randomly choose classic front-facing eyes peering straight out through leaves OR side-profile peek!
                        f.peekFront = ((random() >> 8) & 1) != 0;
                        f.wakeTime = time + 2.8f + (random() % 18) * .15f;
                    }
                    break;
                case FishActivity::PeekGrass: {
                    const float peekX = f.peekFront ? float(patchX + (f.grassSlot ? 6 : -5))
                                                    : float(patchX + patch.exitDirection * 14);
                    if (swimTo(f, peekX, patchY, 42, dt) && time >= f.wakeTime) {
                        f.activity = FishActivity::LeaveGrass;
                    }
                    break;
                }
                case FishActivity::LeaveGrass:
                    f.phase += 4 * dt;
                    if (swimTo(f, exitX, patchY - 9, 35, dt)) {
                        f.activity = FishActivity::Swim;
                        f.hiding = false;
                        f.grassPatch = -1;
                        f.nextRest = std::max(f.nextRest, time + (quiet ? 6u + random() % 7 : 6u));
                    }
                    break;
                default: break;
            }
            continue;
        }
        if (f.activity == FishActivity::Swim && !caveDragged && !caveSettling &&
            reserved < CaveCapacity && time >= f.nextRest && !foodAvailable &&
            !(quiet && prefersVisibleNightNap(f.species))) {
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
        const auto &profile = species[f.species];
        if (f.chompPulse > 0.0f) f.chompPulse = std::max(0.0f, f.chompPulse - dt);
        if (f.cStartTimer > 0.0f) {
            const float prevC = f.cStartTimer;
            f.cStartTimer = std::max(0.0f, f.cStartTimer - dt);
            if (prevC > 0.07f && f.cStartTimer <= 0.07f) {
                // Midpoint C-Start snap: energetic caudal whip + twin wake bubbles!
                f.turnWhip = f.cStartDir * 0.85f;
                f.swimEffort = std::max(f.swimEffort, 0.84f);
                spawnTrailDot(f.x - f.cStartDir * 12.0f, f.y - 1.0f, -f.cStartDir * 10.0f, -9.0f, 2);
                spawnTrailDot(f.x - f.cStartDir * 15.0f, f.y + 2.0f, -f.cStartDir * 7.0f, -12.0f, 1);
            }
        }
        f.gaitPhase += dt * (1.0f - 0.30f * quietBlend);
        f.breathePhase += dt * (2.15f - 0.45f * quietBlend);
        if (fabsf(f.turnWhip) > 0.005f) {
            const float decay = dt * 3.0f;
            if (fabsf(f.turnWhip) <= decay) f.turnWhip = 0.0f;
            else f.turnWhip -= copysignf(decay, f.turnWhip);
        }
        // Playful fast-snackable metabolism tuned per species (~28-43 min full -> visibly hungry).
        f.hunger = clampf(f.hunger + dt * 0.00034f * profile.digestRate, 0, 1);
        // Gentle crown-protection grace: prolonged extreme hunger (>=0.94) for 10 min -> -2 affection (floor 20 = 1 star).
        if (f.hunger >= 0.94f && !foodAvailable) {
            f.starveTimer += dt;
            if (f.starveTimer >= 600.0f) {
                f.starveTimer = 0.0f;
                const uint8_t prevStars = affectionStars(f.species);
                decayAffection(f.species, 2, 20);
                if (prevStars >= 3 && affectionStars(f.species) < 3) {
                    setFishMood(f, FishMood::Question, 2.8f);
                    spawnTrailDot(f.x, f.y - 10.0f, 0.0f, -12.0f, 2);
                }
            }
        } else if (f.hunger < 0.80f) {
            f.starveTimer = std::max(0.0f, f.starveTimer - dt * 2.0f);
        }
        const uint8_t stars = affectionStars(f.species);
        float targetY = profile.preferredDepth + 13 * sinf(time * .16f + i) + tiltY * 42;
        Food *target = targets[i];
        float cruise = (14 + i) * profile.speed * (1 - .36f * quietBlend)
                     * (1 - .38f * f.puff);
        if (time < f.fullUntil) cruise *= 0.68f; // Happy stuffed food-coma leisurely glide!
        if (time < f.chewUntil && !target) cruise *= 0.66f; // Briefly slow to savor each yummy bite!
        if (snowActive() && (f.species == 20 || f.species == 21)) cruise *= 1.12f; // Winter lovers thrive in snow/frost!
        // 5 Species-Authentic Biological Gaits (Burst-and-Coast, Jet-Pulse, Flipper-Stroke, Hover-Brake, S-Wave)!
        float bioCruise = cruise;
        float gaitEffortBoost = 0.0f;
        float gaitPitchBias = 0.0f;
        const bool burstCoastSpecies = (f.species == 0 || f.species == 1 || f.species == 3 ||
                                        f.species == 5 || f.species == 7 || f.species == 12);
        const bool hoverSpecies = (f.species == 6 || f.species == 10 || f.species == 13 || f.species == 18);
        if (f.species == 17) {
            // Sea Turtle: power-stroke downbeat surges forward & lifts nose, followed by serene glide!
            const float sRaw = std::max(0.0f, sinf(f.phase * 0.65f));
            const float stroke = sRaw * sqrtf(sRaw);
            bioCruise = cruise * (0.50f + 0.96f * stroke);
            gaitEffortBoost = 0.34f * stroke;
            gaitPitchBias = -0.055f * stroke;
        } else if (f.species == 14) {
            // Starlight Jellyfish: contraction jet surges upward/forward -> wide umbrella parachute float!
            const float jc = fmodf(f.phase * 0.22f, 1.0f);
            const float jet = jc < 0.30f ? sinf((jc / 0.30f) * 3.1415926f) : 0.0f;
            bioCruise = cruise * (0.36f + 1.26f * jet);
            targetY += (jc < 0.30f ? (-28.0f * (0.4f + 0.6f * jet)) : 15.0f);
            gaitEffortBoost = 0.42f * jet;
        } else if (f.species == 16) {
            // Coral Baby Octopus: cute mantle-squeeze jet pulse -> floaty curled-tentacle drift!
            const float oc = fmodf(f.phase * 0.25f, 1.0f);
            const float jet = oc < 0.32f ? sinf((oc / 0.32f) * 3.1415926f) : 0.0f;
            bioCruise = cruise * (0.48f + 1.08f * jet);
            targetY += (oc < 0.32f ? (-13.0f * jet) : 9.0f);
            gaitEffortBoost = 0.38f * jet;
        } else if (f.species == 20) {
            // Smiling Beluga: graceful dolphin sinusoidal arc + tail fluke surge!
            const float surge = std::max(0.0f, sinf(f.phase * 0.55f));
            bioCruise = cruise * (0.76f + 0.42f * surge);
            targetY += sinf(f.phase * 0.55f) * 14.0f;
            gaitEffortBoost = 0.22f * surge;
        } else if (f.species == 21) {
            // Ice Leafy Seadragon: serene kelp-drift hover-glide!
            const float driftWave = 0.5f + 0.5f * sinf(f.phase * 0.48f);
            bioCruise = cruise * (0.74f + 0.38f * driftWave);
            targetY += sinf(f.phase * 0.52f) * 9.0f;
            gaitEffortBoost = 0.14f * driftWave;
        } else if (burstCoastSpecies && !target && !stirring && f.quirk == FishQuirk::None) {
            // Burst-and-Coast: rapid 2-3 tail kicks -> relaxed gliding coast!
            const float gCyc = fmodf(f.gaitPhase * 0.56f, 1.0f);
            if (gCyc < 0.36f) {
                const float kick = sinf((gCyc / 0.36f) * 3.1415926f);
                bioCruise = cruise * (0.72f + 0.58f * kick);
                gaitEffortBoost = 0.38f * kick;
            } else {
                bioCruise = cruise * 0.66f;
                gaitEffortBoost = -0.10f;
            }
        } else if (hoverSpecies && !target && !stirring && f.quirk == FishQuirk::None) {
            // Hover & Micro-Brake: calm helicopter pauses & tiny backing adjustments (Boxfish/Seahorse)!
            const float hCyc = fmodf(f.gaitPhase * 0.34f, 1.0f);
            if (hCyc > 0.72f) {
                bioCruise = cruise * ((f.species == 18 || f.species == 10) && hCyc > 0.86f ? -0.18f : 0.24f);
                gaitEffortBoost = -0.14f;
            }
        }
        float desired = f.vx > 0 ? bioCruise : -bioCruise;
        float eatPitchBias = 0.0f;
        bool openMouthAim = false;
        if (disturbance > .05f) {
            const float calmScale = stars >= 2 ? 0.58f : 1.0f;
            desired += (f.x < W / 2 ? -1 : 1) * disturbance * (47 + 70 * profile.startle) * calmScale;
            targetY += (i % 2 ? -1 : 1) * disturbance * 60 * calmScale;
        } else if (time < rallyUntil && profile.schooling >= .45f) {
            desired = clampf((rallyX - f.x) * 1.1f, -35, 35);
            targetY = rallyY;
        } else if (target) {
            // Stage 1 Eating: aim the fish's REAL calibrated mouth straight at the pellet!
            const auto &spr = fish_sprites::sprites[f.species];
            const float visW = float(spr.width) * float(spr.displayHeight) / float(spr.height);
            const float faceDir = f.facing >= 0.0f ? 1.0f : -1.0f;
            const float mouthOffX = (profile.mouthU - 0.5f) * visW * faceDir;
            const float mouthOffY = (profile.mouthV - 0.5f) * float(spr.displayHeight);
            const float dx = target->x - f.x, dy = target->y - f.y;
            const float mdx = target->x - (f.x + mouthOffX);
            const float mdy = target->y - (f.y + mouthOffY);
            const float mdist = hypotf(mdx, mdy);
            // Goldfish is the most enthusiastic foodie in the tank!
            const float foodCap = f.species == 0 ? 50.0f : 42.0f;
            desired = clampf(dx * (f.species == 0 ? 3.5f : 3.0f), -foodCap, foodCap);
            targetY = target->y - mouthOffY * 0.65f;
            // Anticipatory mouth-opening & eager nose tilt as mouth closes within 36px of pellet!
            if (mdist < 36.0f && fabsf(f.facing) > 0.35f) {
                openMouthAim = true;
                const float goalOpen = clampf((34.0f - mdist) / 22.0f, 0.0f, 1.0f);
                f.eatOpen += (goalOpen - f.eatOpen) * clampf(dt * 14.0f, 0.0f, 1.0f);
                eatPitchBias = clampf(mdy / std::max(14.0f, fabsf(mdx)) * 0.24f, -0.24f, 0.24f);
            }
            // Bite when calibrated mouth reaches pellet (or forgiving center fallback).
            if (mdx * mdx + mdy * mdy < 115.0f || dx * dx + dy * dy < 169.0f) {
                const bool isStar = target->starlight;
                const bool isFairy = target->fairy;
                const float eatenX = target->x, eatenY = target->y;
                target->active = false;
                f.fedUntil = time + .78f;
                f.chewUntil = time + .86f;
                f.chompPulse = 0.28f;
                f.eatOpen = 0.0f;
                ++meals;
                // Feeding Rivalry Drama: nearby hungry rival whose pellet was just snatched reacts with cute 'o o' / '?' & tail-whip!
                // Exception: Tank Best Friends happily share meals with warm double hearts instead of startling each other!
                int bfA = -1, bfB = -1;
                const bool haveBesties = bestFriendsPair(bfA, bfB);
                for (int rj = 0; rj < activeFishCount; ++rj) {
                    if (rj == i || fish[rj].activity != FishActivity::Swim) continue;
                    auto &rival = fish[rj];
                    if (rival.hunger <= 0.28f || time < rival.fullUntil || time < rival.fedUntil) continue;
                    const float rdx = eatenX - rival.x, rdy = eatenY - rival.y;
                    if (rdx * rdx + rdy * rdy < 62.0f * 62.0f && rdx * rival.vx > -4.0f) {
                        const bool isBestie = haveBesties && ((i == bfA && rj == bfB) || (i == bfB && rj == bfA));
                        if (isBestie) {
                            setFishMood(rival, FishMood::Heart, 1.4f);
                            spawnHeart(rival.x, rival.y - 14.0f);
                        } else {
                            // v11.0 Feeding Frenzy Race: winner cheers with victory twirl & ♪ (+1 aff), runner-up brakes with '?'!
                            ++foodRaces;
                            f.reactionUntil = std::max(f.reactionUntil, time + 1.4f);
                            setFishMood(f, FishMood::Note, 1.5f);
                            addAffection(f.species, 1);
                            emitSoundAt(SoundEvent::FishHappy, f.x);
                            rival.scareUntil = std::max(rival.scareUntil, time + 0.48f);
                            setFishMood(rival, FishMood::Question, 1.6f);
                            const float rDir = rival.facing >= 0.0f ? 1.0f : -1.0f;
                            rival.turnWhip = -rDir * 0.85f;
                            rival.cStartTimer = 0.12f;
                            rival.cStartDir = -rDir;
                            rival.vx *= 0.22f;
                        }
                        break;
                    }
                }
                spawnHeart(f.x, f.y - 14.0f);
                // Stage 2 Chomp Impact: crisp golden crumb sparkles + bite micro-bubbles right at mouth!
                const float biteDir = f.facing >= 0.0f ? 1.0f : -1.0f;
                const float biteX = clampf(f.x + mouthOffX, 10.0f, float(W - 10));
                const float biteY = clampf(f.y + mouthOffY, 30.0f, float(H - 10));
                spawnTrailDot(biteX + biteDir * 2.0f, biteY - 1.0f, biteDir * 9.0f, -14.0f, 2);
                spawnTrailDot(biteX + biteDir * 4.0f, biteY - 4.0f, biteDir * 5.0f, -18.0f, 1);
                spawnTrailDot(biteX, biteY + 1.0f, -biteDir * 7.0f, -6.0f, 0);
                spawnTrailDot(biteX + biteDir * 3.0f, biteY + 2.0f, biteDir * 8.0f, -4.0f, 0);
                if (f.species == 0 && (random() % 3 == 0)) {
                    // Goldfish satisfied little bubble burp!
                    spawnTrailDot(biteX, biteY - 3.0f, biteDir * 5.0f, -17.0f, 3);
                    spawnTrailDot(biteX + biteDir * 4.0f, biteY - 8.0f, biteDir * 4.0f, -20.0f, 2);
                    setFishMood(f, FishMood::Note, 1.4f);
                }
                if (isFairy) {
                    // Rainbow Fairy Treat: instant joyful 360° LoopRoll + 3 rainbow hearts + petals + full energy!
                    spawnHeart(f.x - 10.0f, f.y - 18.0f);
                    spawnHeart(f.x + 10.0f, f.y - 22.0f);
                    spawnShockWave(biteX, biteY, 46.0f, 0.85f, 3);
                    for (int k = 0; k < 6; ++k) {
                        const float ang = float(k) * 1.0472f;
                        spawnPetal(biteX, biteY, cosf(ang) * 18.0f, sinf(ang) * 13.0f - 8.0f, uint8_t(k % 3));
                    }
                    f.hunger = 0.0f;
                    f.reactionUntil = std::max(f.reactionUntil, time + 2.8f);
                    addAffection(f.species, 15);
                    if (!isPuffer(f.species) && f.puffHold <= 0.0f) {
                        triggerFishTrick(FishQuirk::LoopRoll, i);
                    }
                    emitSound(SoundEvent::BubbleComboMax);
                } else if (isStar) {
                    // Golden starlight pellets from drift bottles grant double affection & festive double hearts!
                    spawnHeart(f.x + 8.0f, f.y - 20.0f);
                    spawnPopBurst(biteX, biteY - 4.0f, 0);
                    f.reactionUntil = std::max(f.reactionUntil, time + 2.2f);
                }
                const float prevHunger = f.hunger;
                const bool wasNearlyFull = prevHunger <= 0.14f;
                const float fillAmt = profile.pelletFill * (isStar ? 1.55f : 1.0f);
                f.hunger = clampf(f.hunger - fillAmt, 0, 1);
                f.starveTimer = 0.0f;
                if (calDate.valid()) {
                    const uint32_t todayCode = calDate.code();
                    if (lastFedDateCode != todayCode) {
                        lastFedDateCode = todayCode;
                        lastFedDirty = true;
                    }
                }
                if (wasNearlyFull) {
                    // Happy stuffed burp & leisurely 25s food-coma nap (yields pellets to hungrier tankmates)!
                    f.fullUntil = time + 25.0f;
                    f.nextRest = std::min(f.nextRest, time + 3.0f);
                    setFishMood(f, FishMood::Note, 2.2f);
                    for (int bb = 0; bb < 3; ++bb) {
                        spawnTrailDot(biteX + biteDir * float(bb * 3), biteY - 2.0f - bb * 3.0f,
                                      biteDir * 3.0f, -18.0f - bb * 2.0f, 3 - (bb & 1));
                    }
                }
                // Tiered fair affection: hungry rescue (+8/+16 & extra heart), normal (+5/+12), full snack (+1/+6).
                if (prevHunger >= 0.65f) {
                    spawnHeart(f.x - 6.0f, f.y - 19.0f);
                    addAffection(f.species, isStar ? 16 : 8);
                } else if (prevHunger >= 0.22f) {
                    addAffection(f.species, isStar ? 12 : 5);
                } else {
                    addAffection(f.species, isStar ? 6 : 1);
                }
                // 3-star crowned besties occasionally gift a shimmering starlight play bubble after a meal!
                if (affectionStars(f.species) >= 3 && time >= crownGiftCooldown && (random() % 4) == 0) {
                    crownGiftCooldown = time + 45.0f;
                    spawnBigBubble(clampf(f.x, 22.0f, float(W - 22)), clampf(f.y - 8.0f, 44.0f, 186.0f), 7.4f, 0);
                    spawnPopBurst(f.x, f.y - 8.0f, 0);
                }
                emitSound(SoundEvent::FeedEat);
            }
        } else if (stirring && f.puffHold <= 0.0f &&
                   (starlightWandActive() ||
                    (fabsf(stirX - f.x) < (stars >= 2 ? 150.0f : 115.0f) &&
                     fabsf(stirY - f.y) < (stars >= 2 ? 110.0f : 90.0f)))) {
            // Curious fish playfully follow the user's fingertip — when Starlight Wand blooms (>=1.2s),
            // ALL swimming fish form an adorable trailing parade circling around the wand!
            const float orbit = starlightWandActive() ? float(i) * 0.95f + time * 1.4f : 0.0f;
            const float wx = starlightWandActive() ? clampf(stirX + cosf(orbit) * 28.0f, 22.0f, float(W - 22)) : stirX;
            const float wy = starlightWandActive() ? clampf(stirY + sinf(orbit) * 18.0f, 40.0f, 186.0f) : stirY;
            const float dx = wx - f.x, dy = wy - f.y;
            const float dist = hypotf(dx, dy);
            if (dist > 14.0f) {
                desired = clampf(dx * (starlightWandActive() ? 1.75f : 1.45f), -44.0f, 44.0f);
                targetY = clampf(wy + (i % 3 - 1) * 7.0f, 38.0f, 190.0f);
            } else {
                desired = f.vx * 0.55f;
                targetY = f.y;
            }
        } else if (profile.schooling > 0 || f.species == 3) {
            // Enhanced Mini Schooling: nearby peers align velocity & softly sync burst-and-coast gait phase!
            float groupX = 0, groupY = 0, groupV = 0, groupGait = 0;
            unsigned peers = 0;
            for (int j = 0; j < activeFishCount; ++j) {
                const auto &other = fish[j];
                if (&other == &f || other.activity != FishActivity::Swim) continue;
                const bool compat = (other.species == f.species) ||
                                    (species[other.species].schooling >= .35f && profile.schooling >= .35f);
                if (!compat || fabsf(other.x - f.x) > 105.0f || fabsf(other.y - f.y) > 74.0f) continue;
                groupX += other.x;
                groupY += other.y;
                groupV += other.vx;
                groupGait += other.gaitPhase;
                ++peers;
            }
            if (peers) {
                const float w = std::max(0.45f, profile.schooling);
                desired += w * (clampf((groupX / peers - f.x) * .15f, -14, 14)
                    + clampf((groupV / peers - desired) * .42f, -11, 11));
                targetY += w * clampf((groupY / peers - targetY) * .62f, -24, 24);
                // Softly synchronize burst-and-coast rhythm when swimming side-by-side!
                const float avgGait = groupGait / float(peers);
                f.gaitPhase += sinf((avgGait - f.gaitPhase) * 3.5f) * dt * 0.85f;
            } else if (f.species == 3) {
                targetY = clampf(166.0f + 12.0f * sinf(time * 0.45f + i), 130.0f, 186.0f);
                if (f.x < anemoneX - 48.0f) desired = cruise;
                if (f.x > anemoneX + 48.0f) desired = -cruise;
            }
        } else if (f.species == 2 || isPuffer(f.species) ||
                   f.species == 10 || f.species == 11) {
            // Distinct cozy home territories: Betta near surface, Clownfish by coral anemone,
            // Coral Puffer right by cave doorstep, Seahorse near grass, Lionfish left reef!
            float home = f.species == 2 ? 85.0f
                       : f.species == 3 ? anemoneX
                       : f.species == 13 ? float(caveX - 30)
                       : isPuffer(f.species) ? 215.0f : 58.0f;
            if (f.species == 3) targetY = clampf(166.0f + 12.0f * sinf(time * 0.45f + i), 130.0f, 186.0f);
            if (f.species == 13) targetY = clampf(float(caveY - 12), 145.0f, 184.0f);
            if (f.species == 10) {
                const int patch = fabsf(f.x - grassX[0]) < fabsf(f.x - grassX[1]) ? 0 : 1;
                home = float(grassX[patch]);
                targetY = grassY[patch] - 20.0f;
            }
            if (f.x < home - 48) desired = cruise;
            if (f.x > home + 48) desired = -cruise;
        }
        if (!openMouthAim && f.eatOpen > 0.0f) {
            f.eatOpen = std::max(0.0f, f.eatOpen - dt * 6.5f);
        }
        // Autonomous species-specific daily personality quirks (even without user taps!).
        if (!target && disturbance <= .05f && !stirring && f.puffHold <= 0.0f && time >= f.puffJetUntil) {
            if (f.quirk == FishQuirk::None && !quiet) {
                f.quirkTimer -= dt;
                if (f.quirkTimer <= 0.0f) {
                    f.quirkTimer = 7.5f + float(random() % 9);
                    const uint32_t trickRoll = random() % 100;
                    const bool bellySpec = (f.species == 0 || isPuffer(f.species) || f.species == 17);
                    const bool loopSpec = (f.species == 0 || f.species == 1 || f.species == 3 || f.species == 5 ||
                                           f.species == 17 || f.species == 19 || f.species == 20);
                    const bool chaseSpec = (f.species == 0 || f.species == 5 || f.species == 15 || f.species == 18);
                    const bool bubbleSpec = (f.species == 0 || f.species == 3 || f.species == 10 || isPuffer(f.species));
                    if (bellySpec && (time < f.fullUntil || f.hunger < 0.28f) && trickRoll < 26) {
                        triggerFishTrick(FishQuirk::BellyFloat, i);
                    } else if (trickRoll < 14) {
                        triggerFishTrick(FishQuirk::YawnStretch, i);
                    } else if (loopSpec && f.hunger < 0.58f && trickRoll >= 14 && trickRoll < 28) {
                        triggerFishTrick(FishQuirk::LoopRoll, i);
                    } else if (chaseSpec && f.hunger < 0.68f && trickRoll >= 28 && trickRoll < 42) {
                        triggerFishTrick(FishQuirk::TailChase, i);
                    } else if (bubbleSpec && f.hunger < 0.68f && trickRoll >= 42 && trickRoll < 56) {
                        triggerFishTrick(FishQuirk::ChaseOwnBubble, i);
                    } else if (f.species == 1) {
                        // Blue Tang "Dory moment" (or playful algae nibble on tall water plant tips)!
                        if (random() & 1) {
                            f.quirk = FishQuirk::DoryPause;
                            f.quirkUntil = time + 0.90f;
                            setFishMood(f, FishMood::Question, 0.95f);
                        } else {
                            f.quirk = FishQuirk::GouramiExplore;
                            f.quirkUntil = time + 2.2f;
                            const int wp = random() & 1;
                            f.quirkAnchorX = float(waterPlantX[wp]);
                            f.quirkAnchorY = clampf(waterPlantY[wp] - 58.0f, 82.0f, 150.0f);
                        }
                    } else if (f.species == 0 || f.species == 19) {
                        // Goldfish / Tancho Koi floats up to give the water surface a playful 'boop' kiss ripple!
                        f.quirk = FishQuirk::SurfaceKiss;
                        f.quirkUntil = time + 2.6f;
                    } else if (f.species == 2) {
                        // Betta glides gracefully up to the surface to blow a cute 3-bubble nest!
                        f.quirk = FishQuirk::SurfaceBreath;
                        f.quirkUntil = time + 2.4f;
                    } else if (f.species == 3 && fabsf(f.x - anemoneX) < 62.0f) {
                        // Clownfish spontaneously snuggles into the swaying coral-pink sea anemone!
                        f.quirk = FishQuirk::ClownAnemone;
                        f.quirkUntil = time + 2.6f;
                        anemoneBounce = std::max(anemoneBounce, 0.65f);
                        spawnHeart(f.x, f.y - 10.0f);
                    } else if (f.species == 4) {
                        // Pearl Gourami explores the clam/anemone OR rises for a dainty surface kiss!
                        if ((random() % 3) == 0) {
                            f.quirk = FishQuirk::SurfaceKiss;
                            f.quirkUntil = time + 2.6f;
                        } else {
                            f.quirk = FishQuirk::GouramiExplore;
                            f.quirkUntil = time + 3.0f;
                            f.quirkAnchorX = (random() & 1) ? clamX : anemoneX;
                            f.quirkAnchorY = 178.0f;
                            setFishMood(f, FishMood::Question, 1.8f);
                        }
                    } else if (f.species == 5 && f.y < 105.0f) {
                        // Sunlit Guppy twinkles in high shallow God Rays with a joyful S-waltz or surface kiss!
                        if ((random() % 3) == 0) {
                            f.quirk = FishQuirk::SurfaceKiss;
                            f.quirkUntil = time + 2.2f;
                        } else {
                            f.quirk = FishQuirk::GuppyWaltz;
                            f.quirkUntil = time + 2.0f;
                            setFishMood(f, FishMood::Note, 1.4f);
                        }
                    } else if (f.species == 7) {
                        // Neon Tetra spontaneous school shimmer!
                        f.quirk = FishQuirk::NeonFlash;
                        f.quirkUntil = time + 1.8f;
                    } else if (f.species == 10 && draggedGrass < 0 && draggedWaterPlant < 0) {
                        // Seahorse curls its tail beside a water plant or grass blade for a cozy swaying nap!
                        f.quirk = FishQuirk::SeahorseCling;
                        f.quirkUntil = time + 6.5f;
                        const int plantIdx = fabsf(f.x - waterPlantX[0]) < fabsf(f.x - waterPlantX[1]) ? 0 : 1;
                        f.quirkAnchorX = float(waterPlantX[plantIdx] + (plantIdx == 0 ? 10 : -10));
                        f.quirkAnchorY = clampf(waterPlantY[plantIdx] - 34.0f, 118.0f, 174.0f);
                        setFishMood(f, FishMood::Sleep, 5.5f);
                    } else if (f.species == 13) {
                        // Coral Puffer lazily naps by the cave doorstep!
                        setFishMood(f, FishMood::Sleep, 2.2f);
                    } else if (f.species == 15) {
                        // Sakura Axolotl pads along the sand and lets out a cute tiny yawn bubble!
                        f.quirk = FishQuirk::AxolotlStroll;
                        f.quirkUntil = time + 3.2f;
                        spawnTrailDot(f.x + (f.vx >= 0 ? 10.0f : -10.0f), f.y - 3.0f, 0.0f, -15.0f, 3);
                    } else if (f.species == 18) {
                        // Yellow Boxfish helicopter hover pause & curious left-right scout!
                        f.quirk = FishQuirk::BoxfishHover;
                        f.quirkUntil = time + 1.35f;
                        setFishMood(f, FishMood::Question, 1.1f);
                    } else if (f.species == 20 && activeBubbleRings() < 2) {
                        // Smiling Beluga playfully blows a spontaneous bubble ring!
                        const float bd = f.vx >= 0 ? 1.0f : -1.0f;
                        spawnBubbleRing(f.x + bd * 18.0f, f.y - 6.0f, bd * 9.0f);
                        setFishMood(f, FishMood::Note, 1.5f);
                    }
                }
            }
            // Active quirk motion behaviors:
            if (f.quirk == FishQuirk::DoryPause || f.quirk == FishQuirk::TurtleTuck ||
                f.quirk == FishQuirk::TerritorialFlare || f.quirk == FishQuirk::BoxfishHover) {
                // Yellow Boxfish flicks cutely left-right scouting both directions while hovering!
                if (f.quirk == FishQuirk::BoxfishHover && fmodf(time * 2.2f, 1.0f) < dt * 2.2f) f.vx = -f.vx;
                desired = f.vx * 0.10f;
                targetY = f.y;
            } else if (f.quirk == FishQuirk::SurfaceBreath) {
                targetY = 39.0f;
                desired *= 0.6f;
                if (f.y <= 46.0f) {
                    // Betta blows a cute 3-bubble floating nest right under the water surface!
                    const float bd = f.vx >= 0 ? 1.0f : -1.0f;
                    spawnMiniRipple(f.x + bd * 6.0f, 30.0f);
                    for (int nb = 0; nb < 3; ++nb) {
                        spawnTrailDot(f.x + bd * (4.0f + nb * 4.0f), 35.0f + (nb % 2) * 2.0f, 0.0f, -4.0f, 3);
                    }
                    setFishMood(f, FishMood::Note, 1.1f);
                    f.quirk = FishQuirk::None;
                    f.quirkUntil = 0.0f;
                }
            } else if (f.quirk == FishQuirk::SurfaceKiss) {
                // Playful surface kiss: floats up to waterline, opens little mouth 'boop!', ripples surface & dives back!
                targetY = 36.0f;
                desired *= 0.52f;
                if (f.y <= 52.0f) {
                    openMouthAim = true;
                    f.eatOpen = std::max(f.eatOpen, 0.58f);
                }
                if (f.y <= 41.0f) {
                    const float bd = f.facing >= 0.0f ? 1.0f : -1.0f;
                    spawnMiniRipple(f.x + bd * 8.0f, 30.0f);
                    spawnTrailDot(f.x + bd * 8.0f, 35.0f, bd * 4.0f, -12.0f, 2);
                    spawnTrailDot(f.x + bd * 11.0f, 37.0f, -bd * 3.0f, -10.0f, 1);
                    setFishMood(f, FishMood::Note, 1.4f);
                    emitSound(SoundEvent::SurfaceKiss);
                    f.vy = 18.0f;
                    f.quirk = FishQuirk::None;
                    f.quirkUntil = 0.0f;
                }
            } else if (f.quirk == FishQuirk::SeahorseCling) {
                desired = clampf((f.quirkAnchorX - f.x) * 1.8f, -16.0f, 16.0f);
                targetY = f.quirkAnchorY + sinf(time * 2.1f) * 3.0f;
            } else if (f.quirk == FishQuirk::ClownAnemone) {
                const float rem = f.quirkUntil - time;
                const float ax = rem > 1.3f ? anemoneX : clampf(anemoneX + 46.0f, 36.0f, float(W - 36));
                const float ay = rem > 1.3f ? clampf(anemoneY - 32.0f, 64.0f, 186.0f) : 148.0f;
                desired = clampf((ax - f.x) * 1.4f, -38.0f, 38.0f);
                targetY = ay;
            } else if (f.quirk == FishQuirk::GouramiExplore) {
                desired = clampf((f.quirkAnchorX - f.x) * 0.9f, -20.0f, 20.0f);
                targetY = f.quirkAnchorY;
            } else if (f.quirk == FishQuirk::AxolotlStroll) {
                targetY = 180.0f;
                desired *= 0.62f;
                // Sakura Axolotl is besties with the foreground Sand Crab -> shared heart, sakura petals & excited claw wave!
                if (fabsf(f.x - crabX) < 38.0f) {
                    crabWaveUntil = std::max(crabWaveUntil, time + 2.4f);
                    if (f.mood != FishMood::Heart) {
                        setFishMood(f, FishMood::Heart, 1.8f);
                        spawnHeart((f.x + crabX) * 0.5f, 192.0f);
                        spawnPetal(f.x, f.y - 6.0f, -6.0f, -12.0f, 0);
                        spawnPetal(crabX, 202.0f, 6.0f, -14.0f, 0);
                    }
                }
            } else if (f.quirk == FishQuirk::GuppyWaltz) {
                targetY = clampf(f.y + sinf(time * 7.0f + i) * 18.0f, 44.0f, 178.0f);
                desired = (f.vx >= 0 ? 1.0f : -1.0f) * 32.0f;
            } else if (f.quirk == FishQuirk::AngelHeart) {
                const float ang = (2.2f - (f.quirkUntil - time)) * 3.2f;
                const float hx = clampf(f.quirkAnchorX + sinf(ang) * 24.0f, 26.0f, float(W - 26));
                const float hy = clampf(f.quirkAnchorY + sinf(ang * 2.0f) * 12.0f, 44.0f, 172.0f);
                desired = clampf((hx - f.x) * 2.2f, -34.0f, 34.0f);
                targetY = hy;
            } else if (f.quirk == FishQuirk::HeadPet) {
                // Cozy head-pet bliss: slows gently, bobs softly toward finger!
                desired = clampf((f.quirkAnchorX - f.x) * 0.55f, -12.0f, 12.0f);
                targetY = clampf(f.quirkAnchorY + sinf(time * 5.2f) * 3.0f, 42.0f, 184.0f);
            } else if (f.quirk == FishQuirk::BellyTickle) {
                // Playful giggle-wiggle hovering & lightly twisting!
                desired = f.vx * 0.25f;
                targetY = clampf(f.y + sinf(time * 10.5f) * 2.5f, 42.0f, 184.0f);
            } else if (f.quirk == FishQuirk::TailBoop) {
                // Brief startled dash -> then cheeky snap U-turn to stare back with '?'!
                if (f.tailLookBackAt > 0.0f && time >= f.tailLookBackAt) {
                    const float rev = f.facing >= 0.0f ? -1.0f : 1.0f;
                    f.vx = rev * 16.0f;
                    f.vy = -4.0f;
                    f.scareUntil = 0.0f;
                    f.tailLookBackAt = 0.0f;
                    setFishMood(f, FishMood::Question, 1.35f);
                }
                desired = f.tailLookBackAt > 0.0f ? f.vx : (f.vx * 0.35f);
                targetY = f.y;
            } else if (f.quirk == FishQuirk::SulkyPout) {
                // Haughty "Hmph!" slow sulky drift facing away
                desired = (f.vx >= 0.0f ? 1.0f : -1.0f) * 10.0f;
                targetY = clampf(f.y - 3.0f, 46.0f, 182.0f);
            } else if (f.quirk == FishQuirk::LoopRoll) {
                // True 360° underwater vertical loop-de-loop with trailing sparkle bubbles!
                const float loopDur = 1.15f;
                const float pLoop = clampf((loopDur - (f.quirkUntil - time)) / loopDur, 0.0f, 1.0f);
                const float loopDir = f.facing >= 0.0f ? 1.0f : -1.0f;
                const float theta = pLoop * 6.2831853f;
                f.rollAngle = -loopDir * theta;
                const float lx = clampf(f.quirkAnchorX + sinf(theta) * 21.0f * loopDir, 22.0f, float(W - 22));
                const float ly = clampf(f.quirkAnchorY - (1.0f - cosf(theta)) * 16.0f, 38.0f, 188.0f);
                f.x = lx;
                f.y = ly;
                desired = cosf(theta) * 26.0f * loopDir;
                targetY = ly;
                if (fmodf(pLoop * 7.0f, 1.0f) < dt * 7.0f) {
                    spawnTrailDot(f.x, f.y, -cosf(theta) * 6.0f * loopDir, -10.0f, (random() & 1) ? 2 : 1);
                }
            } else if (f.quirk == FishQuirk::TailChase) {
                // Goofy tight 2-loop tail-chasing spin!
                const float dur = 1.55f;
                const float pSpin = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float spinDir = f.facing >= 0.0f ? 1.0f : -1.0f;
                const float theta = pSpin * 12.56637f; // 2 full fast circles
                f.rollAngle = -spinDir * theta;
                const float sx = clampf(f.quirkAnchorX + sinf(theta) * 9.5f * spinDir, 22.0f, float(W - 22));
                const float sy = clampf(f.quirkAnchorY - (1.0f - cosf(theta)) * 7.5f, 38.0f, 188.0f);
                f.x = sx;
                f.y = sy;
                desired = cosf(theta) * 28.0f * spinDir;
                targetY = sy;
                if (fmodf(pSpin * 9.0f, 1.0f) < dt * 9.0f) {
                    spawnTrailDot(f.x, f.y, -cosf(theta) * 5.0f * spinDir, -12.0f, 1);
                }
            } else if (f.quirk == FishQuirk::BellyFloat) {
                // Happy full-belly upside-down daydream float with rosy blush, '^ ^' eyes & cute burp bubble!
                const float dur = 2.10f;
                const float elapsed = clampf(dur - (f.quirkUntil - time), 0.0f, dur);
                const float fDir = f.facing >= 0.0f ? 1.0f : -1.0f;
                if (elapsed < 0.34f) {
                    const float t = elapsed / 0.34f;
                    f.rollAngle = fDir * 3.1415926f * (0.5f - 0.5f * cosf(t * 3.1415926f));
                } else if (elapsed < 1.72f) {
                    f.rollAngle = fDir * 3.1415926f + sinf(time * 3.6f) * 0.09f;
                    if (!f.quirkMidFired && elapsed >= 1.00f) {
                        f.quirkMidFired = true;
                        spawnTrailDot(f.x - fDir * 7.0f, f.y - 6.0f, 0.0f, -18.0f, 3);
                        spawnTrailDot(f.x - fDir * 3.0f, f.y - 9.0f, 3.0f, -21.0f, 2);
                        emitSound(SoundEvent::CuteBurp);
                    }
                } else {
                    const float t = clampf((elapsed - 1.72f) / 0.38f, 0.0f, 1.0f);
                    f.rollAngle = fDir * 3.1415926f * (0.5f + 0.5f * cosf(t * 3.1415926f));
                }
                desired = fDir * 3.5f;
                targetY = clampf(f.quirkAnchorY - 4.0f + sinf(time * 2.5f) * 3.0f, 44.0f, 174.0f);
            } else if (f.quirk == FishQuirk::YawnStretch) {
                // Cute sleepy big 'O' yawn + cat-stretch elongation + slow rising yawn bubble!
                const float dur = 0.95f;
                const float pYawn = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                openMouthAim = true;
                f.eatOpen = std::max(f.eatOpen, 0.90f * sinf(pYawn * 3.1415926f));
                if (!f.quirkMidFired && pYawn >= 0.48f) {
                    f.quirkMidFired = true;
                    const float bd = f.facing >= 0.0f ? 1.0f : -1.0f;
                    spawnTrailDot(f.x + bd * 11.0f, f.y - 2.0f, bd * 2.0f, -11.0f, 3);
                }
                desired = f.vx * 0.18f;
                targetY = f.y;
            } else if (f.quirk == FishQuirk::ChaseOwnBubble) {
                // Blows a personal bubble, spots it with starry eyes, then dashes to boop-pop it!
                const float dur = 2.25f;
                const float elapsed = clampf(dur - (f.quirkUntil - time), 0.0f, dur);
                f.quirkAnchorY -= 6.5f * dt;
                f.quirkAnchorX = clampf(f.quirkAnchorX + sinf(time * 4.5f + i) * 5.0f * dt, 22.0f, float(W - 22));
                if (elapsed < 0.25f) {
                    desired = f.vx * 0.25f;
                    targetY = f.y;
                } else {
                    const float bdx = f.quirkAnchorX - f.x, bdy = f.quirkAnchorY - f.y;
                    desired = clampf(bdx * 3.2f, -64.0f, 64.0f);
                    f.vx += (desired - f.vx) * clampf(dt * 3.2f, 0.0f, 1.0f);
                    f.vy += (clampf(bdy * 2.8f, -44.0f, 44.0f) - f.vy) * clampf(dt * 3.5f, 0.0f, 1.0f);
                    targetY = clampf(f.quirkAnchorY, 38.0f, 186.0f);
                    if (bdx * bdx + bdy * bdy < 16.5f * 16.5f || f.quirkAnchorY <= 36.0f) {
                        spawnPopBurst(f.quirkAnchorX, f.quirkAnchorY, 1);
                        setFishMood(f, FishMood::Note, 1.5f);
                        f.reactionUntil = std::max(f.reactionUntil, time + 1.2f);
                        emitSound(SoundEvent::BubblePop);
                        f.quirk = FishQuirk::None;
                        f.quirkUntil = 0.0f;
                    }
                }
            } else if (f.quirk == FishQuirk::TrainFollow && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount &&
                       fish[f.buddyIndex].activity == FishActivity::Swim) {
                // Conga-line follow-the-leader: smoothly tails 34px behind the car ahead!
                const auto &ahead = fish[f.buddyIndex];
                const float aDir = ahead.facing >= 0.0f ? 1.0f : -1.0f;
                const float tx = clampf(ahead.x - aDir * 34.0f, 22.0f, float(W - 22));
                const float ty = clampf(ahead.y + sinf(time * 3.4f + i) * 4.5f, 40.0f, 184.0f);
                desired = clampf((tx - f.x) * 2.2f + ahead.vx * 0.45f, -44.0f, 44.0f);
                targetY = ty;
            } else if (f.quirk == FishQuirk::TagRunner && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount &&
                       fish[f.buddyIndex].activity == FishActivity::Swim) {
                // Playful Tag Runner: zips away weaving S-curves!
                const auto &chaser = fish[f.buddyIndex];
                const float fleeDir = (f.x >= chaser.x) ? 1.0f : -1.0f;
                const float edgeTurn = (f.x < 46.0f) ? 1.0f : (f.x > float(W - 46) ? -1.0f : fleeDir);
                desired = edgeTurn * 46.0f;
                targetY = clampf(108.0f + sinf(time * 4.6f + i) * 44.0f, 42.0f, 178.0f);
            } else if (f.quirk == FishQuirk::TagChaser && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount &&
                       fish[f.buddyIndex].activity == FishActivity::Swim) {
                // Playful Tag Chaser: darts after runner; on touch -> sparkle pop & swap roles!
                auto &runner = fish[f.buddyIndex];
                const float dx = runner.x - f.x, dy = runner.y - f.y;
                desired = clampf(dx * 2.6f, -58.0f, 58.0f);
                targetY = clampf(runner.y, 40.0f, 184.0f);
                if (!f.quirkMidFired && dx * dx + dy * dy < 23.0f * 23.0f) {
                    f.quirkMidFired = runner.quirkMidFired = true;
                    f.quirk = FishQuirk::TagRunner;
                    runner.quirk = FishQuirk::TagChaser;
                    spawnPopBurst((f.x + runner.x) * 0.5f, (f.y + runner.y) * 0.5f, 0);
                    setFishMood(f, FishMood::Note, 1.5f);
                    setFishMood(runner, FishMood::Surprised, 0.7f);
                    emitSound(SoundEvent::FishHappy);
                }
            } else if (f.quirk == FishQuirk::Squabble && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount &&
                       fish[f.buddyIndex].activity == FishActivity::Swim) {
                // Nose-to-nose territorial stand-off with comic clash spark!
                const auto &rival = fish[f.buddyIndex];
                desired = clampf((f.quirkAnchorX - f.x) * 2.2f, -24.0f, 24.0f);
                targetY = f.quirkAnchorY;
                const float lookDir = rival.x >= f.x ? 1.0f : -1.0f;
                f.facing += (lookDir - f.facing) * clampf(dt * 10.0f, 0.0f, 1.0f);
                if (!f.quirkMidFired && fabsf(f.x - f.quirkAnchorX) < 10.0f && fabsf(rival.x - rival.quirkAnchorX) < 10.0f) {
                    f.quirkMidFired = true;
                    if (i < f.buddyIndex) {
                        spawnPopBurst((f.x + rival.x) * 0.5f, (f.y + rival.y) * 0.5f - 4.0f, 2);
                        emitSound(SoundEvent::HuffPout);
                    }
                }
            } else if (f.quirk == FishQuirk::CrabTease) {
                // Curious fish swoops down to inspect Sand Crab -> Crab snaps both claws -> startled upward hop!
                const float dx = crabX - f.x, dy = (crabY - 34.0f) - f.y;
                if (!f.quirkMidFired) {
                    desired = clampf(dx * 1.8f, -34.0f, 34.0f);
                    targetY = clampf(crabY - 34.0f, 120.0f, 186.0f);
                    if (dx * dx + dy * dy < 24.0f * 24.0f) {
                        f.quirkMidFired = true;
                        crabWaveUntil = std::max(crabWaveUntil, time + 1.9f);
                        crabHop = 0.95f;
                        f.scareUntil = time + 0.85f;
                        f.cStartTimer = 0.14f;
                        f.cStartDir = dx >= 0.0f ? -1.0f : 1.0f;
                        f.vx = f.cStartDir * 40.0f;
                        f.vy = -44.0f;
                        setFishMood(f, FishMood::Surprised, 1.2f);
                        spawnTrailDot(crabX, crabY - 18.0f, 0.0f, -18.0f, 3);
                        emitSound(SoundEvent::CrabShy);
                        f.quirkUntil = std::min(f.quirkUntil, time + 0.85f);
                    }
                } else {
                    desired = f.vx * 0.85f;
                    targetY = 90.0f;
                }
            } else if (f.quirk == FishQuirk::PlantWeave) {
                // Playful figure-S weave right through tall ribbon kelp making leaves dance!
                const float pW = clampf((2.4f - (f.quirkUntil - time)) / 2.4f, 0.0f, 1.0f);
                const float wx = clampf(f.quirkAnchorX + sinf(pW * 9.4248f) * 26.0f, 22.0f, float(W - 22));
                const float wy = clampf(f.quirkAnchorY - sinf(pW * 6.2832f) * 18.0f, 52.0f, 180.0f);
                desired = clampf((wx - f.x) * 2.5f, -44.0f, 44.0f);
                targetY = wy;
            } else if (f.quirk == FishQuirk::Sunbathe) {
                // Peaceful midday basking right inside a sunlit God Ray!
                desired = clampf((f.quirkAnchorX - f.x) * 0.85f, -12.0f, 12.0f);
                targetY = clampf(f.quirkAnchorY + fastSin(time * 1.4f + float(i)) * 4.0f, 52.0f, 126.0f);
            } else if (f.quirk == FishQuirk::BestieSwim && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount) {
                const auto &pal = fish[f.buddyIndex];
                if (pal.activity == FishActivity::Swim) {
                    const float sideOff = (i < f.buddyIndex) ? -14.0f : 14.0f;
                    desired = clampf((pal.x + sideOff - f.x) * 1.3f + pal.vx * 0.5f, -34.0f, 34.0f);
                    targetY = clampf(pal.y + (i < f.buddyIndex ? -6.0f : 6.0f), 46.0f, 176.0f);
                }
            } else if (f.quirk == FishQuirk::BubbleElevator) {
                // Joyful buoyant updraft ride inside the shimmering Air Stone oxygen curtain!
                const float wobX = f.quirkAnchorX + fastSin(time * 5.2f + float(i)) * 6.5f;
                desired = clampf((wobX - f.x) * 2.2f, -26.0f, 26.0f);
                targetY = 64.0f;
                f.vy = clampf(f.vy - 42.0f * dt, -36.0f, 12.0f);
                if (f.y <= 82.0f && !f.quirkMidFired) {
                    f.quirkMidFired = true;
                    setFishMood(f, FishMood::Heart, 1.8f);
                    spawnTrailDot(f.x - 4.0f, f.y - 6.0f, -8.0f, -16.0f, 2);
                    spawnTrailDot(f.x + 4.0f, f.y - 8.0f, 8.0f, -18.0f, 3);
                }
            } else if (f.quirk == FishQuirk::ParadeSwim) {
                // Graceful synchronized single-file elliptical Hourly Chime Parade (even spacing, zero bunching!).
                const float rank = float(std::max<int8_t>(0, f.buddyIndex));
                const float pPhase = (7.2f - paradeTimer) * 0.88f - rank * 0.72f;
                const float px = 160.0f + fastSin(pPhase) * 110.0f;
                const float py = 108.0f + fastCos(pPhase) * 34.0f;
                desired = clampf((px - f.x) * 2.5f, -48.0f, 48.0f);
                targetY = clampf(py, 50.0f, 168.0f);
            }
            // Curious fish occasionally swim up under the floating Origami Paper Boat hull!
            if (boat.active && f.quirk == FishQuirk::None && i == 0 && fabsf(f.x - boat.x) < 95.0f && !quiet) {
                desired = clampf((boat.x - f.x) * 1.4f, -30.0f, 30.0f);
                targetY = 54.0f;
            }
            // Playful Keepy-Uppy Ball Chase: Beluga, Turtle, Goldfish, Clownfish, Tang, Guppy, Koi race to nose-boop!
            if (f.quirk == FishQuirk::None &&
                (f.species == 0 || f.species == 1 || f.species == 3 || f.species == 5 ||
                 f.species == 17 || f.species == 19 || f.species == 20)) {
                for (const auto &kb : bigBubbles) {
                    if (!kb.active || !kb.keepyBall) continue;
                    const float bdx = kb.x - f.x, bdy = kb.y - f.y;
                    if (bdx * bdx + bdy * bdy < 135.0f * 135.0f) {
                        desired = clampf(bdx * 2.3f, -54.0f, 54.0f);
                        targetY = clampf(kb.y + 4.0f, 38.0f, 186.0f);
                        break;
                    }
                }
            }
            // Protective 3-star parent zooms over to herd a mischievous wandering Baby Fish back home!
            for (const auto &bf : babies) {
                if (!bf.active || !bf.wandering || bf.parentIdx != i) continue;
                desired = clampf((bf.x - f.x) * 2.2f, -48.0f, 48.0f);
                targetY = clampf(bf.y - 6.0f, 42.0f, 184.0f);
                break;
            }
            if (f.quirk != FishQuirk::LoopRoll && f.quirk != FishQuirk::TailChase &&
                f.quirk != FishQuirk::BellyFloat && fabsf(f.rollAngle) > 0.005f) {
                const float rDecay = dt * 6.5f;
                if (fabsf(f.rollAngle) <= rDecay) f.rollAngle = 0.0f;
                else f.rollAngle -= copysignf(rDecay, f.rollAngle);
            }
            // Starlight Jellyfish (14) dances gently toward rising big bubbles & pulses pastel glow!
            if (f.species == 14 && f.quirk == FishQuirk::None) {
                for (const auto &b : bigBubbles) {
                    if (!b.active) continue;
                    const float bdx = b.x - f.x, bdy = b.y - f.y;
                    if (bdx * bdx + bdy * bdy < 72.0f * 72.0f) {
                        desired = clampf(bdx * 0.8f, -18.0f, 18.0f);
                        targetY = clampf(b.y + 4.0f, 44.0f, 172.0f);
                        if (bdx * bdx + bdy * bdy < 18.0f * 18.0f && activeShockWaves() < 2) {
                            spawnShockWave(f.x, f.y, 34.0f, 0.72f, 2);
                            setFishMood(f, FishMood::Note, 1.3f);
                        }
                        break;
                    }
                }
            }
            // Dumbo Octopus (16) & Pearl Gourami (4) get extra excited when Pearl Clam opens!
            if ((f.species == 16 || f.species == 4) && time < clamOpenUntil && fabsf(f.x - clamX) < 110.0f) {
                desired = clampf((clamX - f.x) * 0.9f, -24.0f, 24.0f);
                targetY = clampf(clamY - 46.0f, 80.0f, 178.0f);
                if (f.species == 4 && fabsf(f.x - clamX) < 28.0f && f.mood != FishMood::Heart) {
                    setFishMood(f, FishMood::Heart, 1.6f);
                }
            }
            // Gentle Peacemaker Discus (9) drifts over to soothe scared or dizzy buddies!
            if (f.species == 9 && f.quirk == FishQuirk::None) {
                for (int j = 0; j < activeFishCount; ++j) {
                    if (j == i || fish[j].activity != FishActivity::Swim) continue;
                    if (fish[j].scareUntil <= time && fish[j].dizzyUntil <= time) continue;
                    const float dx = fish[j].x - f.x, dy = fish[j].y - f.y;
                    if (dx * dx + dy * dy < 66.0f * 66.0f) {
                        desired = clampf(dx * 1.0f, -22.0f, 22.0f);
                        targetY = fish[j].y;
                        if (dx * dx + dy * dy < 24.0f * 24.0f) {
                            fish[j].scareUntil = 0.0f;
                            setFishMood(fish[j], FishMood::Heart, 1.4f);
                            setFishMood(f, FishMood::Heart, 1.4f);
                            spawnShockWave(f.x, f.y, 32.0f, 0.65f, 1);
                        }
                        break;
                    }
                }
            }
            // Coral Puffer (13) grumpy mini-puff if another fish hovers right at the cave doorway!
            if (f.species == 13 && f.puff < 0.1f && fabsf(f.x - float(caveX - 24)) < 38.0f) {
                for (int j = 0; j < activeFishCount; ++j) {
                    if (j == i || fish[j].activity != FishActivity::Swim) continue;
                    const float dx = fish[j].x - float(caveX - 20), dy = fish[j].y - float(caveY - 8);
                    if (dx * dx + dy * dy < 24.0f * 24.0f) {
                        f.puffLevel = 1;
                        f.puff = 0.45f;
                        f.puffHold = 1.0f;
                        setFishMood(f, FishMood::Surprised, 1.0f);
                        break;
                    }
                }
            }
            // Playful Bubble Ring swim-through: any nearby fish darts joyfully through Beluga's ring!
            for (const auto &ring : bubbleRings) {
                if (!ring.active) continue;
                const float rdx = ring.x - f.x, rdy = ring.y - f.y;
                const float d2 = rdx * rdx + rdy * rdy;
                if (d2 < 68.0f * 68.0f && f.species != 20 && f.quirk == FishQuirk::None) {
                    desired = clampf(rdx * 1.5f, -42.0f, 42.0f);
                    targetY = ring.y;
                    if (d2 < 16.0f * 16.0f && f.mood != FishMood::Note) {
                        setFishMood(f, FishMood::Note, 1.8f);
                        f.reactionUntil = std::max(f.reactionUntil, time + 1.5f);
                        f.vx += (f.vx >= 0 ? 22.0f : -22.0f);
                        addAffection(f.species, 2);
                        spawnPopBurst(ring.x, ring.y, 1);
                    }
                    break;
                }
            }
        }
        // Gentle wonder, photo-call, glass-peek, & social behavioral nuances:
        if (!target && disturbance <= .05f && !stirring) {
            if (time < f.glassPeekUntil) {
                // Curious Glass Peeker: glides near front-center glass, hovers calmly, zooms 1.09x & sends a heart/bubble!
                desired = clampf((f.quirkAnchorX - f.x) * 0.72f, -18.0f, 18.0f);
                targetY = f.quirkAnchorY + sinf(time * 2.2f + i) * 3.5f;
                const float peekRem = f.glassPeekUntil - time;
                if (peekRem > 1.55f && peekRem <= 1.55f + dt * 1.5f) {
                    spawnHeart(f.x, f.y - 14.0f);
                    spawnTrailDot(f.x + (f.facing >= 0 ? 10.0f : -10.0f), f.y - 4.0f, 0.0f, -15.0f, 2);
                }
            } else if (breathingActive()) {
                // Meditative 4-7-8 breath harmony: fish glide serenely and rise/fall softly with your breath!
                const uint8_t ph = breathingPhase();
                const float bp = breathingPhaseProgress();
                const float breathLift = ph == 0 ? (-16.0f * bp) : ph == 1 ? -16.0f : (-16.0f * (1.0f - bp));
                desired *= 0.42f;
                targetY = clampf(targetY + breathLift, 46.0f, 184.0f);
            } else if (laserActive()) {
                // Cat-like laser-pointer frenzy chase!
                const float ldx = laserX - f.x;
                const float ldy = laserY - f.y;
                if (ldx * ldx + ldy * ldy < 180.0f * 180.0f) {
                    desired = clampf(ldx * 2.2f, -52.0f, 52.0f);
                    targetY = clampf(laserY + sinf(time * 5.0f + i) * 6.0f, 42.0f, 190.0f);
                }
            } else if (time < photoRallyUntil) {
                // Double-tap glass photo pose: all swimming fish gather in a cute curved semicircle facing you!
                const float angle = (float(i) - float(activeFishCount - 1) * 0.5f) * 0.42f;
                const float poseX = clampf(photoRallyX + sinf(angle) * 58.0f, 24.0f, float(W - 24));
                const float poseY = clampf(photoRallyY + cosf(angle) * 28.0f - 8.0f, 44.0f, 184.0f);
                desired = clampf((poseX - f.x) * 1.45f, -38.0f, 38.0f);
                targetY = poseY;
            } else if (time < snowglobeUntil) {
                // Dreamy zero-G snowglobe swirl: fish float in gentle wide arcs across the starry tank!
                const float ang = time * 1.15f + float(i) * 1.12f;
                const float goalX = clampf(160.0f + cosf(ang) * 96.0f, 30.0f, float(W - 30));
                const float goalY = clampf(118.0f + sinf(ang * 1.25f) * 48.0f, 46.0f, 180.0f);
                desired = clampf((goalX - f.x) * 0.95f, -28.0f, 28.0f);
                targetY = goalY;
            } else if (time < deskKnockUntil) {
                // Knock-on-Desk hello: fish gently drift inward toward front-center glass to greet you!
                const float ang = (float(i) - float(activeFishCount - 1) * 0.5f) * 0.52f;
                const float goalX = clampf(160.0f + sinf(ang) * 72.0f, 32.0f, float(W - 32));
                const float goalY = clampf(118.0f + cosf(ang) * 24.0f, 48.0f, 178.0f);
                desired = clampf((goalX - f.x) * 0.92f, -24.0f, 24.0f);
                targetY = goalY;
            } else if (time < f.socialUntil && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount &&
                fish[f.buddyIndex].activity == FishActivity::Swim) {
                // Buddy side-by-side swim after a friendly nose-boop!
                const auto &buddy = fish[f.buddyIndex];
                desired = clampf(buddy.vx * 0.85f + (buddy.x - f.x) * 0.45f, -26.0f, 26.0f);
                targetY = clampf(buddy.y + (i < f.buddyIndex ? -7.0f : 7.0f), 42.0f, 184.0f);
            } else if (wonder.type == WonderType::Whale && wonder.x > -135.0f && wonder.x < W + 135.0f) {
                // Foreground fish pause in gentle awe, clear the middle viewport slightly, and gaze upward at the colossal whale!
                desired *= 0.56f;
                if (fabsf(f.x - 160.0f) < 62.0f) desired += (f.x < 160.0f ? -8.5f : 8.5f);
                targetY = clampf(targetY - 10.0f, 44.0f, 185.0f);
                if (f.mood == FishMood::None && fabsf(wonder.x - 160.0f) < 120.0f && (random() % 420) == 0) {
                    setFishMood(f, (i & 1) ? FishMood::Note : FishMood::Question, 2.0f);
                }
            } else if (wonder.type == WonderType::RainRainbow && wonder.stage == 0) {
                // Curious fish drift slightly higher to watch the gentle raindrops on the surface!
                targetY = clampf(targetY - 18.0f, 42.0f, 175.0f);
            } else if (lantern.active && fabsf(f.x - lantern.x) < 105.0f && fabsf(f.y - lantern.y) < 78.0f) {
                // Night fish gather gently around the cute glowing lanternfish bulb!
                const float lDir = lantern.vx >= 0.0f ? 1.0f : -1.0f;
                const float bx = lantern.x + lDir * 22.0f;
                desired = clampf((bx - f.x) * 0.55f, -18.0f, 18.0f);
                targetY = clampf(lantern.y + (i % 2 ? -10.0f : 10.0f), 48.0f, 178.0f);
                if (f.mood == FishMood::None && (random() % 320) == 0) setFishMood(f, FishMood::Question, 1.8f);
            } else if (time < clamOpenUntil && fabsf(f.x - clamX) < 82.0f && fabsf(f.y - (clamY - 40.0f)) < 75.0f) {
                // Nearby curious fish drifts over to peek at the glowing open pearl clam!
                desired = clampf((clamX - f.x) * 0.65f, -20.0f, 20.0f);
                targetY = clampf(clamY - 44.0f, 80.0f, 182.0f);
            } else if (hydratePrompt && i == hydrateFishIdx) {
                // Beloved companion swims gently to front-center holding a cute mini water-cup reminder!
                desired = clampf((160.0f - f.x) * 1.15f, -26.0f, 26.0f);
                targetY = clampf(114.0f + sinf(time * 2.2f) * 6.0f, 76.0f, 150.0f);
            } else if (i == begAttentionIdx && time < begAttentionUntil) {
                // Neglected beloved buddy gently swims to front-center glass seeking a tap or pet!
                desired = clampf((160.0f - f.x) * 0.9f, -24.0f, 24.0f);
                targetY = clampf(104.0f + sinf(time * 2.4f) * 8.0f, 64.0f, 152.0f);
                if (fabsf(f.x - 160.0f) < 22.0f && fmodf(time, 2.4f) < dt) {
                    setFishMood(f, FishMood::Heart, 1.8f);
                    spawnTrailDot(f.x, f.y - 8.0f, 0.0f, -15.0f, 2);
                }
            } else if (glassMistActive() && (i == 0 || i == 1) && fabsf(f.x - mist[i].x) < 92.0f) {
                // Curious fish peeks gently at unwiped corner mist!
                desired = clampf((mist[i].x - f.x) * 0.55f, -18.0f, 18.0f);
                targetY = clampf(mist[i].y + 4.0f, 52.0f, 168.0f);
                if (fabsf(f.x - mist[i].x) < 26.0f && f.mood == FishMood::None) {
                    setFishMood(f, FishMood::Question, 1.8f);
                }
            } else if (f.hunger > 0.72f) {
                // Hungry fish gather near the front-center glass peering expectantly at you!
                const float begX = 126.0f + float(i % 4) * 24.0f;
                const float begY = 110.0f + float(i % 2) * 22.0f;
                desired = clampf((begX - f.x) * 0.65f, -18.0f, 18.0f);
                targetY = begY;
                if (f.hunger >= 0.76f && f.mood == FishMood::None && fmodf(time + i * 2.1f, 9.5f) < dt) {
                    setFishMood(f, FishMood::Hungry, 2.3f);
                }
            } else if (f.species == 20) {
                // Playful smiling Beluga actively drifts over to boop rising big bubbles like balloons!
                for (auto &b : bigBubbles) {
                    if (!b.active) continue;
                    const float bdx = b.x - f.x, bdy = b.y - f.y;
                    if (bdx * bdx + bdy * bdy < 92.0f * 92.0f) {
                        desired = clampf(bdx * 1.1f, -30.0f, 30.0f);
                        targetY = clampf(b.y + 6.0f, 44.0f, 182.0f);
                        if (bdx * bdx + bdy * bdy < 22.0f * 22.0f) {
                            b.y = std::max(38.0f, b.y - 12.0f);
                            f.reactionUntil = std::max(f.reactionUntil, time + 1.4f);
                        }
                        break;
                    }
                }
            }
            if (pomoRemaining > 0.0f && time >= photoRallyUntil) {
                // Calm companion pace during Pomodoro focus sessions.
                desired *= 0.82f;
            }
            // Finger-Circle Water Vortex: nearby fish joyfully align on a smooth circling carousel dance!
            if (vortexTimer > 0.25f && vortexStrength > 0.18f && f.puffHold <= 0.0f && time >= f.puffJetUntil) {
                const float vdx = f.x - vortexCx, vdy = f.y - vortexCy;
                const float vDist = hypotf(vdx, vdy);
                if (vDist < 145.0f) {
                    const float curAng = vDist > 2.0f ? atan2f(vdy, vdx) : float(i) * 1.05f;
                    const float leadAng = curAng + vortexDir * 0.58f;
                    const float orbRx = 32.0f + float(i % 3) * 14.0f;
                    const float orbRy = 20.0f + float(i % 3) * 8.0f;
                    const float tx = clampf(vortexCx + cosf(leadAng) * orbRx, 24.0f, float(W - 24));
                    const float ty = clampf(vortexCy + sinf(leadAng) * orbRy, 42.0f, 184.0f);
                    desired = clampf((tx - f.x) * 2.1f, -48.0f, 48.0f);
                    targetY = ty;
                    f.napPose = std::max(0.0f, f.napPose - dt * 5.0f);
                    if (f.mood != FishMood::Note && f.mood != FishMood::Heart) {
                        setFishMood(f, (i & 1) ? FishMood::Heart : FishMood::Note, 1.8f);
                    }
                    if (!vortexRewarded) {
                        addAffection(f.species, 2);
                    }
                }
            }
            if (vortexTimer > 0.25f && i == activeFishCount - 1) vortexRewarded = true;
            // Species-Specific Cozy Nap Poses & True Nighttime Sleeping Ecosystem!
            const bool nightSleep = (quiet || isLateNightAwake()) && !vortexActive() && !stirring;
            const bool wantNap = (time >= f.glassPeekUntil && time >= photoRallyUntil && !vortexActive() &&
                                  (time < f.fullUntil || nightSleep ||
                                   (f.mood == FishMood::Sleep && time < f.moodUntil)));
            const float napGoal = wantNap ? 1.0f : 0.0f;
            f.napPose += (napGoal - f.napPose) * clampf(dt * 1.4f, 0.0f, 1.0f);
            if (f.napPose > 0.25f && f.quirk == FishQuirk::None) {
                if (f.species == 10 && nightSleep) {
                    // Seahorse curls its prehensile tail right onto the nearest seagrass blade stem and drifts asleep!
                    const int gp = fabsf(f.x - grassX[0]) < fabsf(f.x - grassX[1]) ? 0 : 1;
                    const float stemX = clampf(float(grassX[gp]) + (gp ? -5.0f : 7.0f), 26.0f, float(W - 26));
                    desired = clampf((stemX - f.x) * 1.35f, -10.0f, 10.0f);
                    targetY = clampf(grassY[gp] - 28.0f, 128.0f, 168.0f) + sinf(f.breathePhase * 0.7f) * 1.6f;
                } else if (f.species == 17) {
                    if (nightSleep) {
                        // Baby Green Sea Turtle settles peacefully onto an open foreground sand clearing (clear of grass clumps!), half-tucked & snoozing!
                        float sandX = 116.0f;
                        float bestClear = -1.0f;
                        for (float cand : {114.0f, 128.0f, 168.0f, 98.0f}) {
                            const float clr = std::min(std::min(fabsf(cand - float(grassX[0])), fabsf(cand - float(grassX[1]))),
                                                       std::min(fabsf(cand - anemoneX) + 8.0f, fabsf(cand - clamX) + 6.0f));
                            if (clr > bestClear) { bestClear = clr; sandX = cand; }
                        }
                        const float dxSand = sandX - f.x;
                        const float settle = fabsf(dxSand) < 10.0f ? (1.0f - 0.78f * f.napPose) : 1.0f;
                        desired = clampf(dxSand * 0.75f, -15.0f, 15.0f) * settle;
                        targetY = 191.0f + sinf(f.breathePhase * 0.65f) * 1.1f;
                    } else {
                        // Daytime full food-coma: hovers dreamily above nearest seagrass clump!
                        const int gp = fabsf(f.x - grassX[0]) < fabsf(f.x - grassX[1]) ? 0 : 1;
                        desired = clampf((float(grassX[gp]) - f.x) * 0.35f, -10.0f, 10.0f);
                        targetY = clampf(grassY[gp] - 32.0f, 134.0f, 174.0f);
                    }
                } else if (isPuffer(f.species) && nightSleep && f.puff < 0.08f) {
                    // Puffers drift down close to the cozy warm sand floor, gently bobbing & breathing asleep!
                    desired *= (1.0f - 0.84f * f.napPose);
                    targetY = 186.0f + float(i % 3) * 2.5f + sinf(f.breathePhase * 0.68f) * 2.0f;
                } else if (f.species == 3 && nightSleep) {
                    // Clownfish snuggles gently down into its Coral Anemone swaying with the soft tentacles!
                    desired = clampf((anemoneX - f.x) * 0.75f, -12.0f, 12.0f);
                    targetY = clampf(anemoneY - 17.0f, 152.0f, 192.0f) + sinf(ambientTime * 1.4f) * 1.8f;
                } else if (f.species == 16) {
                    // Coral Baby Octopus settles gently in the open sandy clearing beside the clam, curling into a cozy coral mushroom!
                    const float side = (clamX > 142.0f) ? -22.0f : 24.0f;
                    const float restX = clampf(clamX + side, 94.0f, 168.0f);
                    desired = clampf((restX - f.x) * 0.45f, -11.0f, 11.0f) * (1.0f - 0.65f * f.napPose);
                    targetY = 185.0f;
                } else if (f.species == 21) {
                    // Ice Leafy Seadragon drifts gently nose-up beside a ribbon kelp leaf like camouflage!
                    const int wp = fabsf(f.x - waterPlantX[0]) < fabsf(f.x - waterPlantX[1]) ? 0 : 1;
                    desired = clampf((float(waterPlantX[wp]) - f.x) * 0.32f, -9.0f, 9.0f);
                    targetY = clampf(waterPlantY[wp] - 58.0f, 92.0f, 152.0f);
                } else if (f.species == 0 || f.species == 2 || f.species == 19) {
                    // Goldfish / Betta / Koi hovers calmly near plants gently fluttering its pectoral fins!
                    desired *= (1.0f - 0.55f * f.napPose);
                }
            }
        } else {
            f.napPose = std::max(0.0f, f.napPose - dt * 3.5f);
        }
        if (f.puffHold > 0 && f.puffLevel < 2) {
            desired = f.vx * .14f;
            targetY = f.y;
        } else if (time < f.puffJetUntil) {
            desired = f.vx;
            targetY = f.y - 6.0f;
        }
        // Rising big play bubbles gently lift and tickle passing fish!
        for (const auto &b : bigBubbles) {
            if (!b.active) continue;
            const float bdx = f.x - b.x, bdy = f.y - b.y;
            if (bdx * bdx + bdy * bdy < 20.0f * 20.0f) {
                f.vy -= 26.0f * dt;
                f.phase += 4.5f * dt;
            }
        }
        const float yield = target ? .36f : 1.0f;
        desired += tiltX * (target ? 22 : 54) + sloshVelocity * .14f
                 + clampf(avoidX[i], -21, 21) * yield;
        if (f.x < 33 && desired < 0) desired = 16 + i;
        if (f.x > 287 && desired > 0) desired = -16 - i;
        // Propulsion-coupled tail effort (burst-and-glide cadence + energetic chase/turn kicks!).
        const float accelDemand = clampf(fabsf(desired - f.vx) / 34.0f, 0.0f, 1.0f);
        const float speedNorm = clampf(fabsf(f.vx) / 40.0f, 0.0f, 1.0f);
        const float goalEffort = clampf(
            0.16f + 0.42f * accelDemand + 0.30f * speedNorm + gaitEffortBoost + (target ? 0.26f : 0.0f) +
            (f.reactionUntil > time ? 0.34f : 0.0f) + fabsf(f.turnWhip) * 0.42f - f.napPose * 0.14f,
            0.06f, 1.0f);
        f.swimEffort += (goalEffort - f.swimEffort) * clampf(dt * 5.2f, 0.0f, 1.0f);
        const float paceBoost = 0.72f + 1.16f * f.swimEffort;
        f.phase += dt * ((2.45f + i * .12f) * paceBoost * (1.0f - .34f * quietBlend) + disturbance * 8.0f);

        // Smooth velocity-lagged trailing inertia for flowing silk veils, leafy fronds & tentacles!
        const float faceSign = f.facing >= 0.0f ? 1.0f : -1.0f;
        const float dragTarget = clampf((f.vx * faceSign) / 34.0f - ((desired - f.vx) * faceSign) * 0.014f, -0.48f, 1.0f);
        f.finDrag += (dragTarget - f.finDrag) * clampf(dt * 3.6f, 0.0f, 1.0f);

        // Occasional calm water-sip mouth flicker (+ tiny micro-bubble) when hovering peacefully!
        if (!target && f.swimEffort < 0.36f && time >= f.chewUntil && time >= f.sipUntil && (random() % 420) == 0) {
            f.sipUntil = time + 0.26f;
            if ((random() % 3) == 0) {
                spawnTrailDot(f.x + faceSign * 11.0f, f.y - 1.0f, faceSign * 2.0f, -13.0f, 1);
            }
        }

        f.vx += (desired - f.vx) * clampf(dt * (1.5f + disturbance * 4), 0, 1);
        f.vy += (clampf((targetY - f.y) * .8f + clampf(avoidY[i], -28, 28) * yield, -36, 36) - f.vy) * clampf(dt * 2, 0, 1);
        f.x = clampf(f.x + f.vx * dt, 18, 302);
        f.y = clampf(f.y + f.vy * dt, 35, 195);
        // v10.0 High-speed tail wake micro-bubbles & 100-affection 3★ warm-gold stardust (v10Rng isolated!)
        if ((f.vx * f.vx + f.vy * f.vy) > 46.0f * 46.0f) {
            v10Rng = v10Rng * 1664525u + 1013904223u;
            if (((v10Rng >> 16) % 11u) == 0u) {
                spawnTrailDot(f.x - faceSign * 10.0f, f.y + 1.0f, -faceSign * 5.0f, -15.0f, 1);
            }
        }
        if (f.species < TotalSpeciesCount && affection[f.species] >= 100u) {
            v10Rng = v10Rng * 1664525u + 1013904223u;
            if (((v10Rng >> 16) % 72u) == 0u) {
                spawnPetal(f.x - faceSign * 4.0f, f.y - 2.0f, -faceSign * 3.0f, -10.0f, 1);
            }
        }

        // Smooth 3D Z-depth roaming (0.0=far behind kelp/cave, 0.5=mid, 1.0=right up against front glass)!
        if (time < f.glassPeekUntil || time < f.petBlissUntil || f.quirk == FishQuirk::HeadPet ||
            f.quirk == FishQuirk::BellyTickle) {
            f.zTarget = 0.96f;
        } else if (f.quirk == FishQuirk::PlantWeave) {
            // Threads playfully IN FRONT of and BEHIND the tall ribbon kelp in true 3D!
            f.zTarget = 0.36f + 0.30f * sinf(time * 3.8f + i);
        } else if (f.quirk == FishQuirk::ClownAnemone || f.quirk == FishQuirk::CrabTease) {
            f.zTarget = 0.85f;
        } else if (f.quirk == FishQuirk::TrainFollow && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount) {
            f.zTarget = fish[f.buddyIndex].z;
        } else if (f.quirk == FishQuirk::Squabble) {
            f.zTarget = 0.62f;
        } else if (target) {
            f.zTarget = 0.58f;
        } else {
            f.nextZChange -= dt;
            if (f.nextZChange <= 0.0f) {
                f.nextZChange = 4.5f + float(random() % 6);
                const float rawZ = 0.14f + float(random() % 79) * 0.01f; // [0.14..0.92]
                // 3-star besties slightly favor visiting closer to the front glass; shy species explore deeper!
                const float starBias = (stars >= 3 ? 0.10f : 0.0f) - (profile.startle >= 0.78f ? 0.08f : 0.0f);
                f.zTarget = clampf(rawZ + starBias, 0.10f, 0.94f);
            }
        }
        const float zRate = (time < f.glassPeekUntil || f.quirk == FishQuirk::PlantWeave || f.quirk == FishQuirk::HeadPet) ? 2.4f : 1.05f;
        f.z = clampf(f.z + (f.zTarget - f.z) * std::min(1.0f, dt * zRate), 0.0f, 1.0f);

        // Real Foliage Physics: swimming fish gently part & sway seagrass, ribbon kelp, and sea anemone as they brush past!
        if (fabsf(f.vx) > 4.0f) {
            for (int gp = 0; gp < GrassCount; ++gp) {
                if (fabsf(f.x - float(grassX[gp])) < 28.0f && f.y > grassY[gp] - 46.0f) {
                    grassFishBrush[gp] = clampf(grassFishBrush[gp] + f.vx * dt * 1.65f, -11.0f, 11.0f);
                }
                if (fabsf(f.x - float(waterPlantX[gp])) < 22.0f && f.y > waterPlantY[gp] - 96.0f) {
                    waterPlantFishBrush[gp] = clampf(waterPlantFishBrush[gp] + f.vx * dt * 1.85f, -13.0f, 13.0f);
                }
            }
            if (fabsf(f.x - anemoneX) < 24.0f && f.y > anemoneY - 38.0f) {
                anemoneFishBrush = clampf(anemoneFishBrush + f.vx * dt * 1.40f, -6.5f, 6.5f);
            }
        }

        if (time < f.fullUntil && foodAvailable) {
            // Cute full-fish refusal: gently nudges passing pellet aside with a happy burp bubble & '♪'!
            for (auto &pel : food) {
                if (!pel.active || time < pel.nudgeCooldown) continue;
                const float ndx = pel.x - f.x, ndy = pel.y - f.y;
                if (ndx * ndx + ndy * ndy < 20.0f * 20.0f) {
                    const float pushDir = ndx >= 0.0f ? 1.0f : -1.0f;
                    pel.drift += pushDir * 16.0f;
                    pel.x = clampf(pel.x + pushDir * 3.0f, 18.0f, float(W - 18));
                    pel.nudgeCooldown = time + 1.8f;
                    const float bd = f.facing >= 0.0f ? 1.0f : -1.0f;
                    spawnTrailDot(f.x + bd * 9.0f, f.y - 2.0f, bd * 4.0f, -16.0f, 2);
                    if (f.mood == FishMood::None) setFishMood(f, FishMood::Note, 1.4f);
                    break;
                }
            }
        }
        // Smooth velocity-coupled pitch tilt (points nose eagerly toward pellet on feeding approach!).
        const bool isGlide = (f.species == 17 || f.species == 20 || f.species == 21);
        const bool isHover = (f.species == 18);
        const bool isUpright = (f.species == 10 || f.species == 16);
        float goalPitch = 0.0f;
        if (!isUpright) {
            if (f.species == 14) {
                goalPitch = clampf(f.vy * 0.0045f, -0.10f, 0.10f);
            } else if (isHover) {
                goalPitch = sinf(f.phase * 0.9f) * 0.05f + eatPitchBias * 0.5f;
            } else {
                goalPitch = clampf(f.vy * (isGlide ? 0.0095f : 0.0076f) + eatPitchBias + gaitPitchBias, -0.25f, 0.25f)
                          + (isGlide ? sinf(f.phase * 0.65f) * 0.055f : 0.0f);
            }
            // Ice Leafy Seadragon tilts gracefully nose-up like drifting camouflage kelp when resting!
            if (f.species == 21 && f.napPose > 0.05f) {
                goalPitch += -0.18f * f.napPose + sinf(f.breathePhase * 0.65f) * 0.04f * f.napPose;
            } else if (f.species == 10 && f.napPose > 0.05f) {
                // Seahorse nods its tiny head gently downward while curled asleep on seagrass!
                goalPitch += 0.13f * f.napPose + sinf(f.breathePhase * 0.7f) * 0.03f * f.napPose;
            }
        }
        f.smoothPitch += (goalPitch - f.smoothPitch) * clampf(dt * 7.5f, 0.0f, 1.0f);

        // Graceful 2.5D S-curve turnaround (~0.28s) with anti-jitter hysteresis + caudal tail-whip lag!
        const bool lockFacing = (f.quirk == FishQuirk::LoopRoll || f.quirk == FishQuirk::TailChase ||
                                 f.quirk == FishQuirk::BellyFloat);
        const bool wantTurn = !lockFacing && (fabsf(f.vx) > 3.2f || (target && fabsf(target->x - f.x) > 6.0f && fabsf(f.vx) > 1.2f));
        if (wantTurn) {
            const float prevFacing = f.facing;
            const float targetFace = f.vx >= 0.0f ? 1.0f : -1.0f;
            const float stepFace = dt * 7.2f;
            if (f.facing < targetFace) f.facing = std::min(targetFace, f.facing + stepFace);
            else if (f.facing > targetFace) f.facing = std::max(targetFace, f.facing - stepFace);
            // Mid-turn crossover: inject elastic tail-whip follow-through + subtle exit tail-kick bubble!
            if ((prevFacing < 0.0f && f.facing >= 0.0f) || (prevFacing > 0.0f && f.facing <= 0.0f)) {
                f.turnWhip = targetFace;
                f.phase += 0.85f;
                f.swimEffort = std::max(f.swimEffort, 0.72f);
                if (fabsf(desired) > 18.0f && (random() % 2 == 0)) {
                    spawnTrailDot(f.x - targetFace * 11.0f, f.y + 1.0f, -targetFace * 8.0f, -10.0f, 1);
                }
            }
        } else if (fabsf(f.facing) < 0.99f && fabsf(f.facing) > 0.01f) {
            // Finish any half-completed turn cleanly instead of freezing sideways.
            const float finishDir = f.facing >= 0.0f ? 1.0f : -1.0f;
            f.facing = finishDir > 0.0f ? std::min(1.0f, f.facing + dt * 7.2f) : std::max(-1.0f, f.facing - dt * 7.2f);
        }
        // Subtle lively micro-wake bubble when sprinting eagerly (+ glowing Blue Tears starlight trail at night!).
        if (f.swimEffort > 0.80f && !quiet && (random() % 45) == 0) {
            const float tailDir = f.facing >= 0.0f ? -1.0f : 1.0f;
            spawnTrailDot(f.x + tailDir * 13.0f, f.y + float(int(random() % 5) - 2), tailDir * 5.0f, -9.0f, 1);
        }
        if (blueTearsActive() && (f.swimEffort > 0.38f || fabsf(f.turnWhip) > 0.22f || disturbance > 0.18f) && (random() % 7) == 0) {
            const float tailDir = f.facing >= 0.0f ? -1.0f : 1.0f;
            spawnBioGlow(f.x + tailDir * 12.0f, f.y + float(int(random() % 7) - 3), tailDir * 6.0f, -3.0f);
        }
    }
    // Tank-wide gentle bedtime nudge (past 23:00 with bright curtain pulled open!) + idle beg-for-pets!
    if (isLateNightAwake()) {
        lateNightYawnTimer -= dt;
        if (lateNightYawnTimer <= 0.0f) {
            lateNightYawnTimer = 8.5f + float(random() % 5);
            for (int k = 0; k < activeFishCount; ++k) {
                const int idx = (int(random()) + k) % activeFishCount;
                if (fish[idx].activity == FishActivity::Swim && fish[idx].mood == FishMood::None) {
                    setFishMood(fish[idx], FishMood::Sleep, 2.8f);
                    spawnTrailDot(fish[idx].x, fish[idx].y - 6.0f, 0.0f, -12.0f, 2);
                    break;
                }
            }
        }
    }
    if (!quiet && !foodAvailable) {
        idleAttentionTimer += dt;
        if (idleAttentionTimer >= 420.0f && begAttentionIdx < 0) {
            int bestIdx = -1;
            int bestScore = -1;
            for (int i = 0; i < activeFishCount; ++i) {
                if (fish[i].activity != FishActivity::Swim) continue;
                int sc = int(affection[fish[i].species]);
                if (fish[i].species == 0 || fish[i].species == 3 || fish[i].species == 20) sc += 25;
                if (sc > bestScore) { bestScore = sc; bestIdx = i; }
            }
            if (bestIdx >= 0) {
                begAttentionIdx = int8_t(bestIdx);
                begAttentionUntil = time + 12.0f;
                setFishMood(fish[bestIdx], FishMood::Heart, 2.2f);
            }
            idleAttentionTimer = 240.0f;
        }
        if (begAttentionIdx >= 0 && time >= begAttentionUntil) begAttentionIdx = -1;
    }
    // Gentle desk-companion hydrate / stretch reminder timer (configurable 45m / 60m in Settings).
    if (hydrateIntervalMin > 0 && !quiet) {
        if (!hydratePrompt) {
            hydrateElapsed += dt;
            if (hydrateElapsed >= float(hydrateIntervalMin) * 60.0f) {
                triggerHydrateReminder();
            }
        } else {
            hydratePromptAge += dt;
            if (hydratePromptAge >= 90.0f || hydrateFishIdx < 0 || hydrateFishIdx >= activeFishCount) {
                hydratePrompt = false;
                hydrateFishIdx = -1;
                hydrateElapsed = 0.0f;
            }
        }
    }
}
void Scene::stepWonder(float dt) {
    // Hidden night summon cue: gentle sustained water stirring invites the little mermaid!
    if ((quiet || daylight < 0.35f) && wonder.type == WonderType::None && time >= mermaidCooldown) {
        if (stirring) {
            nightStirAccum += dt;
            if (nightStirAccum >= 2.2f) {
                nightStirAccum = 0.0f;
                spawnWonder(WonderType::Mermaid);
                return;
            }
        } else {
            nightStirAccum = std::max(0.0f, nightStirAccum - dt * 0.6f);
        }
    } else {
        nightStirAccum = 0.0f;
    }

    if (wonder.type == WonderType::None) {
        const float rainPace = liveWeather == WeatherKind::Rain ? 4.0f : 1.0f;
        if (nextRainIn > 0.0f) nextRainIn = std::max(0.0f, nextRainIn - dt * rainPace);
        nextWonderIn -= dt;
        const bool isNight = quiet || daylight < 0.35f;
        if (!isNight && nextRainIn <= 0.0f) {
            spawnWonder(WonderType::RainRainbow);
            return;
        }
        if (nextWonderIn > 0.0f) return;
        WonderType picked = WonderType::None;
        for (int tries = 0; tries < 5; ++tries) {
            const uint32_t r = random() % 100;
            if (isNight) {
                if (r < 34 && time >= mermaidCooldown) picked = WonderType::Mermaid;
                else if (r < 62) picked = WonderType::MoonJellies;
                else if (r < 86) picked = WonderType::BlueTears; // Nighttime bioluminescent ocean wave!
                else picked = WonderType::Whale;
            } else {
                if (r < 30) picked = WonderType::Whale;
                else if (r < 58) picked = WonderType::Manta;
                else if (r < 86) picked = WonderType::Bottle;
                else picked = WonderType::Submarine; // extra rare cozy easter egg!
            }
            if (picked != lastWonder) break;
        }
        if (picked != WonderType::None) spawnWonder(picked);
        else nextWonderIn = 45.0f;
        return;
    }

    wonder.elapsed += dt;
    wonder.stageTime += dt;
    const auto finishWonder = [&]() {
        wonder.type = WonderType::None;
        nextWonderIn = 120.0f + float(random() % 120); // 2-4 min natural pacing
    };

    switch (wonder.type) {
        case WonderType::Whale:
            wonder.x += wonder.vx * dt;
            wonder.y = wonder.baseY + sinf(wonder.elapsed * 0.36f) * 8.5f;
            if (!wonder.cuePlayed && wonder.elapsed >= 2.2f) {
                wonder.cuePlayed = true;
                emitSound(SoundEvent::WhaleSong);
            }
            if ((wonder.dir > 0 && wonder.x > W + 210.0f) ||
                (wonder.dir < 0 && wonder.x < -210.0f) ||
                wonder.elapsed >= wonder.duration) {
                finishWonder();
            }
            break;
        case WonderType::Manta:
            wonder.x += wonder.vx * dt;
            wonder.y = wonder.baseY + sinf(wonder.elapsed * 0.82f) * 14.0f;
            if (!wonder.cuePlayed && wonder.elapsed >= 1.4f) {
                wonder.cuePlayed = true;
                emitSound(SoundEvent::WonderManta);
            }
            if ((wonder.dir > 0 && wonder.x > W + 150.0f) ||
                (wonder.dir < 0 && wonder.x < -150.0f) ||
                wonder.elapsed >= wonder.duration) {
                finishWonder();
            }
            break;
        case WonderType::Submarine:
            wonder.x += wonder.vx * dt;
            wonder.y = wonder.baseY + sinf(wonder.elapsed * (wonder.stage ? 2.2f : 1.4f)) * 4.0f;
            if (!wonder.cuePlayed && wonder.elapsed >= 1.6f) {
                wonder.cuePlayed = true;
                emitSound(SoundEvent::WonderSub);
            }
            wonder.auxTimer -= dt;
            if (wonder.auxTimer <= 0.0f) {
                wonder.auxTimer = wonder.stage ? 0.12f : 0.24f;
                const float tailX = wonder.x - wonder.dir * 23.0f;
                spawnTrailDot(tailX, wonder.y + 3.0f, -wonder.dir * (wonder.stage ? 15.0f : 9.0f), -12.0f, 3);
            }
            if ((wonder.dir > 0 && wonder.x > W + 52.0f) ||
                (wonder.dir < 0 && wonder.x < -52.0f) ||
                wonder.elapsed >= wonder.duration) {
                finishWonder();
            }
            break;
        case WonderType::Mermaid: {
            const float targetX = wonder.dir > 0 ? 78.0f : float(W - 78);
            if (wonder.stage == 0) { // Approach gracefully
                const float diff = targetX - wonder.x;
                wonder.x += clampf(diff * 1.5f, -38.0f, 38.0f) * dt;
                wonder.y = wonder.baseY + sinf(wonder.elapsed * 2.0f) * 5.0f;
                if (fabsf(diff) < 4.0f || wonder.stageTime >= 2.8f) {
                    wonder.stage = 1;
                    wonder.stageTime = 0.0f;
                }
            } else if (wonder.stage == 1) { // Curiously peeking near glass!
                wonder.y = wonder.baseY + sinf(wonder.elapsed * 1.8f) * 4.5f;
                wonder.auxTimer -= dt;
                if (wonder.auxTimer <= 0.0f) {
                    wonder.auxTimer = 0.75f;
                    spawnTrailDot(wonder.x + wonder.dir * 12.0f, wonder.y - 12.0f, 0.0f, -10.0f, 2);
                }
                if (wonder.stageTime >= 7.5f) {
                    wonder.stage = 2; // gentle farewell swim
                    wonder.stageTime = 0.0f;
                }
            } else if (wonder.stage == 2) { // Happy kiss & graceful exit
                // Briefly linger 0.75s to enjoy the blown hearts, then swim away!
                if (wonder.stageTime > 0.75f) {
                    wonder.x -= wonder.dir * 42.0f * dt;
                    wonder.y = wonder.baseY - (wonder.stageTime - 0.75f) * 7.0f + sinf(wonder.elapsed * 3.0f) * 3.5f;
                    wonder.auxTimer -= dt;
                    if (wonder.auxTimer <= 0.0f) {
                        wonder.auxTimer = 0.16f;
                        spawnTrailDot(wonder.x + wonder.dir * 16.0f, wonder.y + 4.0f, 0.0f, -9.0f, 2);
                    }
                } else {
                    wonder.y = wonder.baseY - sinf(wonder.stageTime * 4.2f) * 4.0f;
                }
                if (wonder.x < -46.0f || wonder.x > W + 46.0f || wonder.stageTime >= 4.2f) {
                    finishWonder();
                }
            } else { // stage == 3: startled by shake -> swift dive back!
                wonder.x -= wonder.dir * 96.0f * dt;
                wonder.y += 16.0f * dt;
                if (wonder.x < -46.0f || wonder.x > W + 46.0f || wonder.stageTime >= 2.0f) {
                    finishWonder();
                }
            }
            break;
        }
        case WonderType::MoonJellies:
            if (wonder.elapsed >= wonder.duration) finishWonder();
            break;
        case WonderType::BlueTears:
            wonder.auxTimer -= dt;
            if (wonder.auxTimer <= 0.0f) {
                wonder.auxTimer = 0.24f;
                const float bx = 18.0f + float(random() % (W - 36));
                spawnBioGlow(bx, 31.0f + float(random() % 8), float(int(random() % 11) - 5), 5.0f + float(random() % 7));
            }
            if (disturbance > 0.22f && (random() % 2) == 0) {
                spawnBioGlow(24.0f + float(random() % (W - 48)), 42.0f + float(random() % 120),
                             float(int(random() % 25) - 12), -6.0f);
            }
            if (wonder.elapsed >= wonder.duration) finishWonder();
            break;
        case WonderType::Bottle:
            // Drift gently down from surface, sway lazily, then float softly away if untouched.
            if (wonder.elapsed < 19.0f) {
                if (wonder.y < 152.0f) wonder.y += 14.0f * dt;
                wonder.x = clampf(wonder.baseY + sinf(wonder.elapsed * 1.45f) * 14.0f + tiltX * 22.0f, 34.0f, float(W - 34));
            } else {
                wonder.y -= 18.0f * dt;
                wonder.x += sinf(wonder.elapsed * 2.0f) * 8.0f * dt;
            }
            if (wonder.elapsed >= wonder.duration || (wonder.elapsed >= 19.0f && wonder.y < 14.0f)) {
                finishWonder();
            }
            break;
        case WonderType::RainRainbow:
            if (wonder.stage == 0 && wonder.elapsed >= 24.0f) {
                wonder.stage = 1; // Rain clears -> warm golden sunbeam & pastel underwater rainbow!
                wonder.stageTime = 0.0f;
            }
            if (wonder.elapsed >= wonder.duration) finishWonder();
            break;
        default:
            finishWonder();
            break;
    }
}

void Scene::stepSocialTheater(float dt) {
    if (socialCooldown > 0.0f) socialCooldown = std::max(0.0f, socialCooldown - dt);
    if (dramaCooldown > 0.0f) dramaCooldown = std::max(0.0f, dramaCooldown - dt);
    if (pufferBumpCooldown > 0.0f) pufferBumpCooldown = std::max(0.0f, pufferBumpCooldown - dt);
    if (disturbance > 0.1f) return;

    // 1. Two puffers accidentally bumping -> adorable mutual double-puff bounce!
    if (pufferBumpCooldown <= 0.0f) {
        for (int i = 0; i < activeFishCount && pufferBumpCooldown <= 0.0f; ++i) {
            auto &a = fish[i];
            if (a.activity != FishActivity::Swim || !isPuffer(a.species) || a.puff > 0.15f || a.puffHold > 0.0f) continue;
            for (int j = i + 1; j < activeFishCount; ++j) {
                auto &b = fish[j];
                if (b.activity != FishActivity::Swim || !isPuffer(b.species) || b.puff > 0.15f || b.puffHold > 0.0f) continue;
                const float dx = b.x - a.x, dy = b.y - a.y;
                if (dx * dx + dy * dy < 26.0f * 26.0f) {
                    const float push = dx >= 0.0f ? 1.0f : -1.0f;
                    a.puffLevel = b.puffLevel = 1;
                    a.puff = b.puff = 0.28f;
                    a.puffHold = b.puffHold = 2.4f;
                    a.scareUntil = b.scareUntil = time + 1.5f;
                    a.reactionUntil = b.reactionUntil = time + 2.2f;
                    setFishMood(a, FishMood::Surprised, 1.5f);
                    setFishMood(b, FishMood::Surprised, 1.5f);
                    a.vx = -push * 34.0f;
                    b.vx = push * 34.0f;
                    a.vy = b.vy = -9.0f;
                    spawnTrailDot((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, 0.0f, -16.0f, 3);
                    emitSound(SoundEvent::PufferPuff);
                    ++socialMoments;
                    pufferBumpCooldown = 14.0f;
                    break;
                }
            }
        }
    }

    // 2. Friendly fish nose-boop -> shared mini-heart + buddy side-by-side swim!
    if (socialCooldown <= 0.0f) {
        for (int i = 0; i < activeFishCount && socialCooldown <= 0.0f; ++i) {
            auto &a = fish[i];
            if (a.activity != FishActivity::Swim || isPuffer(a.species) || time < a.socialUntil) continue;
            for (int j = i + 1; j < activeFishCount; ++j) {
                auto &b = fish[j];
                if (b.activity != FishActivity::Swim || isPuffer(b.species) || time < b.socialUntil) continue;
                const bool bonded = affectionStars(a.species) >= 1 || affectionStars(b.species) >= 1 || time > 25.0f;
                if (!bonded) continue;
                const float dx = b.x - a.x, dy = b.y - a.y;
                if (dx * dx + dy * dy < 30.0f * 30.0f && fabsf(dy) < 16.0f) {
                    a.buddyIndex = static_cast<int8_t>(j);
                    b.buddyIndex = static_cast<int8_t>(i);
                    a.socialUntil = b.socialUntil = time + 3.4f;
                    a.reactionUntil = std::max(a.reactionUntil, time + 1.6f);
                    b.reactionUntil = std::max(b.reactionUntil, time + 1.6f);
                    spawnHeart((a.x + b.x) * 0.5f, std::min(a.y, b.y) - 10.0f);
                    addAffection(a.species, 2);
                    addAffection(b.species, 2);
                    emitSound(SoundEvent::FishHappy);
                    ++socialMoments;
                    socialCooldown = 16.0f + float(random() % 10);
                    break;
                }
            }
        }
    }

    // 3. Proud Betta / Lionfish territorial flare startles timid Golden Puffer or nudges Neon Tetra!
    if (pufferBumpCooldown <= 0.0f) {
        for (int i = 0; i < activeFishCount && pufferBumpCooldown <= 0.0f; ++i) {
            auto &proud = fish[i];
            if (proud.activity != FishActivity::Swim || (proud.species != 2 && proud.species != 11)) continue;
            for (int j = 0; j < activeFishCount; ++j) {
                if (j == i) continue;
                auto &timid = fish[j];
                if (timid.activity != FishActivity::Swim) continue;
                if (timid.species != 12 && timid.species != 7) continue;
                const float dx = timid.x - proud.x, dy = timid.y - proud.y;
                if (dx * dx + dy * dy < 38.0f * 38.0f) {
                    proud.quirk = FishQuirk::TerritorialFlare;
                    proud.quirkUntil = time + 1.6f;
                    proud.reactionUntil = std::max(proud.reactionUntil, time + 1.6f);
                    const float push = dx >= 0.0f ? 1.0f : -1.0f;
                    if (timid.species == 12 && timid.puff < 0.2f) {
                        timid.puffLevel = 1;
                        timid.puff = 0.28f;
                        timid.puffHold = 2.0f;
                        timid.vx = push * 30.0f;
                        setFishMood(timid, FishMood::Surprised, 1.5f);
                        emitSound(SoundEvent::PufferPuff);
                    } else if (timid.species == 7) {
                        timid.vx = push * 52.0f;
                        setFishMood(timid, FishMood::Surprised, 1.1f);
                    }
                    ++socialMoments;
                    pufferBumpCooldown = 12.0f;
                    break;
                }
            }
        }
    }

    // 4. Periodic Multi-Fish Comedy Theater (Conga Train / Tag Chase / Squabble / Crab Tease / Plant Weave)!
    if (dramaCooldown <= 0.0f && !quiet && !stirring && !vortexActive()) {
        bool busy = false;
        for (int i = 0; i < activeFishCount; ++i) {
            const auto q = fish[i].quirk;
            if (q == FishQuirk::TrainFollow || q == FishQuirk::TagRunner || q == FishQuirk::TagChaser ||
                q == FishQuirk::Squabble || q == FishQuirk::CrabTease) {
                busy = true;
                break;
            }
        }
        if (!busy) {
            const uint32_t roll = random() % 5;
            if (roll == 0) {
                triggerSocialDrama(0); // Conga-line train
            } else if (roll == 1) {
                triggerSocialDrama(1); // Tag chase
            } else if (roll == 2) {
                // Territorial face-off squabble when 2 proud/puffer species are in the tank
                int proudA = -1, proudB = -1;
                for (int i = 0; i < activeFishCount; ++i) {
                    if (fish[i].activity != FishActivity::Swim || fish[i].puffHold > 0.0f) continue;
                    const uint8_t sp = fish[i].species;
                    if (sp == 2 || sp == 11 || isPuffer(sp)) {
                        if (proudA < 0) proudA = i;
                        else { proudB = i; break; }
                    }
                }
                if (proudA >= 0 && proudB >= 0) {
                    auto &a = fish[proudA], &b = fish[proudB];
                    a.quirk = b.quirk = FishQuirk::Squabble;
                    a.quirkUntil = b.quirkUntil = time + 1.55f;
                    a.buddyIndex = static_cast<int8_t>(proudB);
                    b.buddyIndex = static_cast<int8_t>(proudA);
                    a.quirkMidFired = b.quirkMidFired = false;
                    const float midX = clampf((a.x + b.x) * 0.5f, 52.0f, float(W - 52));
                    const float midY = clampf((a.y + b.y) * 0.5f, 58.0f, 166.0f);
                    const bool aLeft = a.x <= b.x;
                    a.quirkAnchorX = midX + (aLeft ? -16.0f : 16.0f);
                    b.quirkAnchorX = midX + (aLeft ? 16.0f : -16.0f);
                    a.quirkAnchorY = b.quirkAnchorY = midY;
                    setFishMood(a, FishMood::Grumpy, 1.6f);
                    setFishMood(b, FishMood::Grumpy, 1.6f);
                    ++socialMoments;
                } else {
                    triggerSocialDrama(3); // Fallback: Crab Tease!
                }
            } else if (roll == 3) {
                triggerSocialDrama(3); // Crab showdown
            } else {
                triggerSocialDrama(5); // Water-plant weave
            }
            dramaCooldown = 22.0f + float(random() % 14);
        }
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

// Bit-exact SWAR RGB565 alpha blend: blends R(5b), G(6b), B(5b) simultaneously in one 32-bit multiply!
static inline uint32_t packRgb565(uint16_t c) {
    return (uint32_t(c) | (uint32_t(c) << 16)) & 0x07E0F81Fu;
}
static inline void blendPixel(uint16_t &dst, uint16_t src, unsigned alpha16) {
    if (!alpha16) return;
    if (alpha16 >= 16) { dst = src; return; }
    const uint32_t s = packRgb565(src);
    const uint32_t d = packRgb565(dst);
    const uint32_t res = ((s * alpha16 + d * (16u - alpha16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
    dst = uint16_t(res | (res >> 16));
}
static AQ_IRAM __attribute__((noinline)) void blendSpanFast(uint16_t *row, int x0, int x1, uint32_t sMulRound, unsigned inv16) {
    int x = x0;
    for (; x + 1 <= x1; x += 2) {
        const uint32_t d0 = packRgb565(row[x]);
        const uint32_t d1 = packRgb565(row[x + 1]);
        const uint32_t r0 = ((sMulRound + d0 * inv16) >> 4) & 0x07E0F81Fu;
        const uint32_t r1 = ((sMulRound + d1 * inv16) >> 4) & 0x07E0F81Fu;
        row[x] = uint16_t(r0 | (r0 >> 16));
        row[x + 1] = uint16_t(r1 | (r1 >> 16));
    }
    if (x <= x1) {
        const uint32_t d = packRgb565(row[x]);
        const uint32_t res = ((sMulRound + d * inv16) >> 4) & 0x07E0F81Fu;
        row[x] = uint16_t(res | (res >> 16));
    }
}

static AQ_IRAM void blendEllipse(uint16_t *pixels, int cx, int cy, int rx, int ry, uint16_t color, unsigned alpha16) {
    if (!alpha16 || rx <= 0 || ry <= 0) return;
    const bool opaque = alpha16 >= 16;
    const unsigned a = opaque ? 16u : alpha16;
    const unsigned inv = 16u - a;
    const uint32_t sMulRound = packRgb565(color) * a + 0x01004008u;
    const int rx2 = rx * rx, ry2 = ry * ry;
    int half = rx;
    for (int y = 0; y <= ry; ++y) {
        const int limit = rx2 * (ry2 - y * y);
        while (half > 0 && half * half * ry2 > limit) --half;
        const int x0 = std::max(0, cx - half), x1 = std::min(W - 1, cx + half);
        if (x0 > x1) continue;
        for (int s = 0; s < (y ? 2 : 1); ++s) {
            const int py = s ? cy - y : cy + y;
            if (py < 0 || py >= H) continue;
            uint16_t *row = pixels + py * W;
            if (opaque) std::fill(row + x0, row + x1 + 1, color);
            else blendSpanFast(row, x0, x1, sMulRound, inv);
        }
    }
}

static void drawBubble(uint16_t *p, int cx, int cy, int r, float night) {
    if (r < 2) return;
    const uint16_t rimTop = rgb(int(232 - 86 * night), int(252 - 64 * night), int(255 - 30 * night));
    const uint16_t rimBot = rgb(int(248 - 88 * night), int(218 - 76 * night), int(252 - 42 * night)); // subtle pastel iridescent blush
    const uint16_t fill = rgb(int(188 - 80 * night), int(242 - 70 * night), int(252 - 36 * night));
    const uint16_t shine = rgb(int(255 - 55 * night), int(255 - 44 * night), int(250 - 20 * night));
    if (r == 2) {
        // Crisp 4x4 rounded iridescent micro-bubble (avoids diamond artifacts at small radius).
        static constexpr char b4[4][5] = {
            ".rr.",
            "r*fr",
            "rfir",
            ".ii.",
        };
        for (int dy = 0; dy < 4; ++dy) {
            const int py = cy - 2 + dy;
            if (py < 0 || py >= H) continue;
            for (int dx = 0; dx < 4; ++dx) {
                const int px = cx - 2 + dx;
                if (px < 0 || px >= W) continue;
                const char c = b4[dy][dx];
                if (c == '.') continue;
                blendPixel(p[py * W + px], c == '*' ? shine : c == 'r' ? rimTop : c == 'i' ? rimBot : fill,
                           c == '*' ? 15 : c == 'r' ? 10 : c == 'i' ? 8 : 4);
            }
        }
        return;
    }
    const int r2 = r * r + r - 1;
    const int inner2 = (r - 1) * (r - 1);
    for (int dy = -r; dy <= r; ++dy) {
        const int py = cy + dy;
        if (py < 0 || py >= H) continue;
        for (int dx = -r; dx <= r; ++dx) {
            const int px = cx + dx;
            if (px < 0 || px >= W) continue;
            const int d2 = dx * dx + dy * dy;
            if (d2 > r2) continue;
            if (d2 >= inner2) {
                const bool lowerRight = (dx + dy > 0);
                blendPixel(p[py * W + px], lowerRight ? rimBot : rimTop, lowerRight ? 9 : 11);
            } else {
                blendPixel(p[py * W + px], fill, 3);
            }
        }
    }
    // Crisp curved upper-left crescent highlight + tiny lower-right iridescent bounce glint
    const int hx = cx - std::max(1, r / 2), hy = cy - std::max(1, r / 2);
    if (hx >= 0 && hx < W && hy >= 0 && hy < H) blendPixel(p[hy * W + hx], shine, 15);
    if (r >= 3 && hx + 1 < W && hy - 1 >= 0) blendPixel(p[(hy - 1) * W + hx + 1], shine, 11);
    if (r >= 4 && hx - 1 >= 0 && hy + 1 < H) blendPixel(p[(hy + 1) * W + hx - 1], shine, 10);
    if (r >= 4) {
        const int bx = cx + std::max(1, r / 2 - 1), by = cy + std::max(1, r / 2 - 1);
        if (bx >= 0 && bx < W && by >= 0 && by < H) blendPixel(p[by * W + bx], rimBot, 10);
    }
}

static AQ_IRAM void drawTrimmedPropSprite(uint16_t *p, int w, int h,
                                          const uint8_t *rowMinX, const uint8_t *rowMaxX,
                                          const uint16_t *rowOff, const uint32_t *pixels,
                                          int cx, int bottomY, const uint8_t redMap[32],
                                          const uint8_t greenMap[64], const uint8_t blueMap[32],
                                          bool flipX = false, float swayTip = 0.0f,
                                          float waveAmp = 0.0f, float waveFreq = 0.0f,
                                          float wavePhase = 0.0f) {
    if (!p || !pixels) return;
    const int top = bottomY - h;
    const int baseLeft = cx - w / 2;
    const float invH = 1.0f / float(h);
    const bool hasSway = (swayTip != 0.0f || waveAmp != 0.0f);
    for (int dy = 0; dy < h; ++dy) {
        const int sy = top + dy;
        if (sy < 0 || sy >= H) continue;
        const int rMin = rowMinX[dy], rMax = rowMaxX[dy];
        if (rMin > rMax) continue;
        int shift = 0;
        if (hasSway) {
            const float hr = 1.0f - (dy + 0.5f) * invH;
            const float bend = swayTip * hr * hr
                             + (waveAmp != 0.0f ? fastSin(wavePhase + hr * waveFreq) * hr * waveAmp : 0.0f);
            shift = int(bend >= 0 ? bend + 0.5f : bend - 0.5f);
        }
        const int rowLeft = baseLeft + shift;
        const int dStart = flipX ? (w - 1 - rMax) : rMin;
        const int dEnd = flipX ? (w - 1 - rMin) : rMax;
        const int dx0 = std::max(dStart, -rowLeft);
        const int dx1 = std::min(dEnd, W - 1 - rowLeft);
        if (dx0 > dx1) continue;
        const uint32_t *rowPixels = pixels + rowOff[dy];
        uint16_t *dstRow = p + sy * W + rowLeft;
        const int step = flipX ? -1 : 1;
        int srcIdx = flipX ? ((w - 1 - dx0) - rMin) : (dx0 - rMin);
        if (!redMap) {
            for (int dx = dx0; dx <= dx1; ++dx, srcIdx += step) {
                const uint32_t packed = rowPixels[srcIdx];
                if (packed < 0x10000u) continue;
                if (__builtin_expect((packed & 0xF0000u) == 0xF0000u, 1)) {
                    dstRow[dx] = uint16_t(packed);
                } else {
                    const unsigned alpha = (packed >> 16) & 15u;
                    const unsigned a16 = alpha + (alpha >> 3);
                    const uint32_t s = packRgb565(uint16_t(packed));
                    const uint32_t d = packRgb565(dstRow[dx]);
                    const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
                    dstRow[dx] = uint16_t(res | (res >> 16));
                }
            }
        } else {
            for (int dx = dx0; dx <= dx1; ++dx, srcIdx += step) {
                const uint32_t packed = rowPixels[srcIdx];
                if (packed < 0x10000u) continue;
                const uint16_t raw = uint16_t(packed);
                const uint16_t tinted = uint16_t((redMap[(raw >> 11) & 31u] << 11) |
                                                 (greenMap[(raw >> 5) & 63u] << 5) |
                                                 blueMap[raw & 31u]);
                if (__builtin_expect((packed & 0xF0000u) == 0xF0000u, 1)) {
                    dstRow[dx] = tinted;
                } else {
                    const unsigned alpha = (packed >> 16) & 15u;
                    const unsigned a16 = alpha + (alpha >> 3);
                    const uint32_t s = packRgb565(tinted);
                    const uint32_t d = packRgb565(dstRow[dx]);
                    const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
                    dstRow[dx] = uint16_t(res | (res >> 16));
                }
            }
        }
    }
}

static AQ_IRAM void drawPropSprite(uint16_t *p, const prop_sprites::PropSprite &sprite,
                           int cx, int bottomY, const uint8_t redMap[32],
                           const uint8_t greenMap[64], const uint8_t blueMap[32],
                           bool flipX = false, float swayTip = 0.0f,
                           float waveAmp = 0.0f, float waveFreq = 0.0f,
                           float wavePhase = 0.0f) {
    if (!p) return;
    const int w = sprite.width, h = sprite.height;
    const int top = bottomY - h;
    const int baseLeft = cx - w / 2;
    const float invH = 1.0f / float(h);
    const bool hasSway = (swayTip != 0.0f || waveAmp != 0.0f);
    for (int dy = 0; dy < h; ++dy) {
        const int sy = top + dy;
        if (sy < 0 || sy >= H) continue;
        int shift = 0;
        if (hasSway) {
            const float hr = 1.0f - (dy + 0.5f) * invH;
            const float bend = swayTip * hr * hr
                             + (waveAmp != 0.0f ? fastSin(wavePhase + hr * waveFreq) * hr * waveAmp : 0.0f);
            shift = int(bend >= 0 ? bend + 0.5f : bend - 0.5f);
        }
        const int rowLeft = baseLeft + shift;
        const int dx0 = std::max(0, -rowLeft);
        const int dx1 = std::min(w, W - rowLeft);
        if (dx0 >= dx1) continue;
        const uint32_t *rowPixels = sprite.pixels + dy * w;
        uint16_t *dstRow = p + sy * W + rowLeft;
        const int step = flipX ? -1 : 1;
        int srcX = flipX ? (w - 1 - dx0) : dx0;
        if (!redMap) {
            for (int dx = dx0; dx < dx1; ++dx, srcX += step) {
                const uint32_t packed = rowPixels[srcX];
                if (packed < 0x10000u) continue;
                if ((packed & 0xF0000u) == 0xF0000u) { dstRow[dx] = uint16_t(packed); continue; }
                const unsigned alpha = (packed >> 16) & 15u;
                const unsigned a16 = alpha + (alpha >> 3);
                const uint32_t s = packRgb565(uint16_t(packed));
                const uint32_t d = packRgb565(dstRow[dx]);
                const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
                dstRow[dx] = uint16_t(res | (res >> 16));
            }
        } else {
            for (int dx = dx0; dx < dx1; ++dx, srcX += step) {
                const uint32_t packed = rowPixels[srcX];
                if (packed < 0x10000u) continue;
                const unsigned alpha = (packed >> 16) & 15u;
                const uint16_t raw = uint16_t(packed);
                const uint16_t tinted = uint16_t((redMap[(raw >> 11) & 31u] << 11) |
                                                 (greenMap[(raw >> 5) & 63u] << 5) |
                                                 blueMap[raw & 31u]);
                if (alpha == 15u) { dstRow[dx] = tinted; continue; }
                const unsigned a16 = alpha + (alpha >> 3);
                const uint32_t s = packRgb565(tinted);
                const uint32_t d = packRgb565(dstRow[dx]);
                const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
                dstRow[dx] = uint16_t(res | (res >> 16));
            }
        }
    }
}

static void drawGlyphBitmap(uint16_t *p, int cx, int cy, const char *const *rows, int h, int w,
                            uint16_t fill, uint16_t outline, unsigned alpha16 = 16) {
    const int left = cx - w / 2, top = cy - h / 2;
    for (int r = 0; r < h; ++r) {
        const int py = top + r;
        if (py < 0 || py >= H) continue;
        for (int c = 0; c < w; ++c) {
            const int px = left + c;
            if (px < 0 || px >= W) continue;
            const char ch = rows[r][c];
            if (ch == '.') continue;
            blendPixel(p[py * W + px], ch == 'o' ? outline : fill, alpha16);
        }
    }
}

static void drawSleepZ(uint16_t *p, int cx, int cy, bool big, unsigned alpha16, float night) {
    static constexpr const char *smallZ[7] = {
        "oooooo",
        "o####o",
        "ooo##o",
        ".o##oo",
        "o##ooo",
        "o####o",
        "oooooo",
    };
    static constexpr const char *bigZ[9] = {
        "oooooooo",
        "o######o",
        "o######o",
        "oooo##oo",
        "..o##oo.",
        ".o##ooo.",
        "o######o",
        "o######o",
        "oooooooo",
    };
    const uint16_t fill = rgb(int(238 - 30 * night), int(250 - 20 * night), int(236 - 12 * night));
    const uint16_t outline = rgb(39, 47, 78);
    if (big) drawGlyphBitmap(p, cx, cy, bigZ, 9, 8, fill, outline, alpha16);
    else drawGlyphBitmap(p, cx, cy, smallZ, 7, 6, fill, outline, alpha16);
}

static void drawMusicNote(uint16_t *p, int cx, int cy, uint16_t fill, unsigned alpha16 = 15) {
    static constexpr const char *note[10] = {
        "...ooooo.",
        "...o###o.",
        "...o#ooo.",
        "...o#o...",
        "...o#o...",
        ".ooo#o...",
        "o####o...",
        "o####o...",
        ".oooo....",
        ".........",
    };
    drawGlyphBitmap(p, cx, cy, note, 10, 9, fill, rgb(39, 47, 78), alpha16);
}

static void drawExclamation(uint16_t *p, int cx, int cy) {
    static constexpr const char *mark[10] = {
        ".ooo.",
        "o###o",
        "o###o",
        "o###o",
        ".o#o.",
        ".ooo.",
        ".....",
        ".ooo.",
        "o###o",
        ".ooo.",
    };
    drawGlyphBitmap(p, cx, cy, mark, 10, 5, rgb(255, 232, 128), rgb(39, 47, 78), 16);
}

static void drawQuestionMark(uint16_t *p, int cx, int cy) {
    static constexpr const char *q[11] = {
        ".ooooo.",
        "o#####o",
        "o##o##o",
        "ooo.##o",
        "...o#o.",
        "..o#oo.",
        "..o#o..",
        "..ooo..",
        "..ooo..",
        "..o#o..",
        "..ooo..",
    };
    drawGlyphBitmap(p, cx, cy, q, 11, 7, rgb(255, 245, 206), rgb(39, 47, 78), 16);
}

static void drawHungryBubble(uint16_t *p, int cx, int cy, float night) {
    const uint16_t cream = rgb(int(255 - 55 * night), int(251 - 45 * night), int(236 - 30 * night));
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t pellet = rgb(225, 148, 72);
    blendEllipse(p, cx, cy, 6, 5, ink, 13);
    blendEllipse(p, cx, cy, 5, 4, cream, 15);
    ellipse(p, cx, cy, 2, 2, pellet);
    rect(p, cx - 1, cy - 1, 1, 1, rgb(255, 232, 178));
    blendEllipse(p, cx - 3, cy + 6, 2, 2, ink, 12);
    blendEllipse(p, cx - 3, cy + 6, 1, 1, cream, 14);
}

static void drawFishMood(uint16_t *p, int cx, int cy, FishMood mood, float time, float night) {
    if (mood == FishMood::None) return;
    cy = std::max(14, cy);
    cx = std::max(10, std::min(W - 10, cx));
    const int bob = int(sinf(time * 4.5f) * 1.4f);
    if (mood == FishMood::Question || mood == FishMood::Surprised || mood == FishMood::Note ||
        mood == FishMood::Heart || mood == FishMood::Grumpy) {
        const uint16_t puffCol = night > 0.45f ? rgb(198, 226, 246) : rgb(255, 252, 238);
        blendEllipse(p, cx, cy + bob, 6, 6, puffCol, night > 0.45f ? 5u : 7u);
    }
    switch (mood) {
        case FishMood::Question:
            drawQuestionMark(p, cx, cy + bob);
            break;
        case FishMood::Surprised:
            drawExclamation(p, cx, cy + bob);
            break;
        case FishMood::Note:
            drawMusicNote(p, cx, cy + bob, rgb(255, 164, 178), 15);
            break;
        case FishMood::Sleep: {
            const float cyc = fmodf(time * 0.75f, 1.0f);
            drawSleepZ(p, cx + int(sinf(cyc * 6.283f) * 2.5f), cy - int(cyc * 8.0f), cyc > 0.45f, 14, night);
            break;
        }
        case FishMood::Dizzy: {
            // Two orbiting cartoon golden dizzy stars above a freshly blasted puffer!
            for (int s = 0; s < 2; ++s) {
                const float a = time * 7.0f + s * 3.14159f;
                const int sx = cx + int(cosf(a) * 10.0f);
                const int sy = cy + 2 + int(sinf(a) * 3.5f);
                if (sx >= 2 && sx < W - 2 && sy >= 2 && sy < H - 2) {
                    const uint16_t gold = rgb(255, 232, 118);
                    const uint16_t rim = rgb(39, 47, 78);
                    p[sy * W + sx - 2] = p[sy * W + sx + 2] = rim;
                    p[(sy - 2) * W + sx] = p[(sy + 2) * W + sx] = rim;
                    p[sy * W + sx] = rgb(255, 252, 224);
                    p[sy * W + sx - 1] = p[sy * W + sx + 1] = gold;
                    p[(sy - 1) * W + sx] = p[(sy + 1) * W + sx] = gold;
                }
            }
            break;
        }
        case FishMood::Heart: {
            static constexpr const char *miniHeart[7] = {
                ".oo.oo.",
                "o##o##o",
                "o#####o",
                ".o###o.",
                "..o#o..",
                "...o...",
                ".......",
            };
            drawGlyphBitmap(p, cx, cy + bob, miniHeart, 7, 7, rgb(255, 134, 158), rgb(39, 47, 78), 16);
            break;
        }
        case FishMood::Hungry: {
            // Adorable tiny cream bubble with a miniature coral food bowl & golden pellet dot!
            const int by = cy + bob;
            const uint16_t ink = rgb(39, 47, 78);
            const uint16_t cream = rgb(255, 250, 236);
            const uint16_t bowl = rgb(244, 136, 112);
            const uint16_t pellet = rgb(252, 206, 94);
            ellipse(p, cx, by, 7, 6, ink);
            ellipse(p, cx, by, 6, 5, cream);
            rect(p, cx - 1, by - 3, 2, 2, pellet);
            rect(p, cx - 4, by, 9, 1, ink);
            rect(p, cx - 3, by + 1, 7, 2, bowl);
            rect(p, cx - 2, by + 3, 5, 1, ink);
            break;
        }
        case FishMood::Grumpy: {
            // Chibi comic huff mark '💢' in warm coral-red + cream highlight!
            static constexpr const char *huff[7] = {
                ".oo.oo.",
                "o#o.o#o",
                "o##o##o",
                ".o###o.",
                "o##o##o",
                "o#o.o#o",
                ".oo.oo.",
            };
            drawGlyphBitmap(p, cx, cy + bob, huff, 7, 7, rgb(248, 96, 108), rgb(39, 47, 78), 16);
            break;
        }
        default: break;
    }
}

static void drawPellet(uint16_t *p, int cx, int cy, int variant, float night,
                       bool starlight = false, float time = 0.0f, float dissolve = 0.0f,
                       bool fairy = false) {
    const float dis = clampf(dissolve, 0.0f, 1.0f);
    if (dis >= 0.99f) return;
    // Gently sink leftover pellet 0..3px into the soft sand while shrinking & fading during its final 2s!
    const int sinkY = cy + int(dis * 3.0f + 0.5f);
    const unsigned alpha16 = static_cast<unsigned>(clampf((1.0f - dis) * 16.0f + 0.5f, 2.0f, 16.0f));
    if (fairy && dis < 0.5f) {
        // Iridescent Rainbow Fairy Treat: cycling pastel halo + twinkling 4-point star sparkles!
        static constexpr uint16_t fairyPal[4] = {
            uint16_t((255>>3)<<11 | (162>>2)<<5 | (206>>3)), // sakura pink
            uint16_t((168>>3)<<11 | (248>>2)<<5 | (218>>3)), // mint aqua
            uint16_t((255>>3)<<11 | (234>>2)<<5 | (142>>3)), // butter gold
            uint16_t((198>>3)<<11 | (186>>2)<<5 | (255>>3)), // lavender
        };
        const int idx = int(time * 6.5f) & 3;
        const uint16_t fCol = fairyPal[idx];
        const uint16_t fAlt = fairyPal[(idx + 1) & 3];
        const unsigned haloA = (8 + unsigned(3.0f * (0.5f + 0.5f * sinf(time * 9.0f + cx)))) * (16 - unsigned(dis * 16)) / 16;
        blendEllipse(p, cx, sinkY, 6, 6, fCol, haloA);
        if (cx >= 4 && cx < W - 4 && sinkY >= 4 && sinkY < H - 4) {
            p[sinkY * W + cx - 4] = p[sinkY * W + cx + 4] = fAlt;
            p[(sinkY - 4) * W + cx] = p[(sinkY + 4) * W + cx] = fAlt;
            blendPixel(p[sinkY * W + cx - 3], rgb(255, 255, 245), 14);
            blendPixel(p[sinkY * W + cx + 3], rgb(255, 255, 245), 14);
            blendPixel(p[(sinkY - 3) * W + cx], rgb(255, 255, 245), 14);
            blendPixel(p[(sinkY + 3) * W + cx], rgb(255, 255, 245), 14);
        }
    } else if (starlight && dis < 0.5f) {
        const unsigned haloA = (6 + unsigned(3.0f * (0.5f + 0.5f * sinf(time * 7.0f + cx)))) * (16 - unsigned(dis * 16)) / 16;
        blendEllipse(p, cx, sinkY, 5, 5, rgb(255, 240, 156), haloA);
        if (cx >= 3 && cx < W - 3 && sinkY >= 3 && sinkY < H - 3) {
            blendPixel(p[sinkY * W + cx - 3], rgb(255, 250, 210), 11);
            blendPixel(p[sinkY * W + cx + 3], rgb(255, 250, 210), 11);
            blendPixel(p[(sinkY - 3) * W + cx], rgb(255, 250, 210), 11);
            blendPixel(p[(sinkY + 3) * W + cx], rgb(255, 250, 210), 11);
        }
    }
    const uint16_t ink = fairy ? rgb(104, 58, 128) : starlight ? rgb(124, 86, 36) : rgb(58, 46, 54);
    uint16_t fill = fairy ? rgb(255, 178, 224) : starlight ? rgb(255, 218, 86) : rgb(228, 156, 78);
    uint16_t shine = starlight ? rgb(255, 254, 232) : rgb(255, 240, 194);
    if (!starlight && variant == 1) {
        fill = rgb(246, 166, 118); // soft peach treat
        shine = rgb(255, 240, 215);
    } else if (!starlight && variant == 2) {
        fill = rgb(164, 224, 178); // soft mint treat
        shine = rgb(236, 255, 238);
    }
    const auto dim = [night, starlight](uint16_t c) {
        if (starlight) return c;
        const int r = int(((c >> 11) & 31) * (1.0f - .45f * night) + .5f);
        const int g = int(((c >> 5) & 63) * (1.0f - .38f * night) + .5f);
        const int b = int((c & 31) * (1.0f - .25f * night) + .5f);
        return uint16_t((r << 11) | (g << 5) | b);
    };
    const uint16_t dInk = dim(ink), dFill = dim(fill), dShine = dim(shine);
    if (dis >= 0.45f) {
        // Final shrinking sand-dissolve crumb (3x3 -> 1x1)!
        const int r = dis >= 0.78f ? 0 : 1;
        for (int dy = -r; dy <= r; ++dy) {
            const int py = sinkY + dy;
            if (py < 0 || py >= H) continue;
            for (int dx = -r; dx <= r; ++dx) {
                const int px = cx + dx;
                if (px < 0 || px >= W) continue;
                blendPixel(p[py * W + px], (dx == 0 && dy == 0) ? dFill : dInk, alpha16);
            }
        }
        return;
    }
    static constexpr char dot5[5][6] = {
        ".ooo.",
        "o*ffo",
        "offfo",
        "offfo",
        ".ooo.",
    };
    for (int dy = 0; dy < 5; ++dy) {
        const int py = sinkY - 2 + dy;
        if (py < 0 || py >= H) continue;
        for (int dx = 0; dx < 5; ++dx) {
            const int px = cx - 2 + dx;
            if (px < 0 || px >= W) continue;
            const char c = dot5[dy][dx];
            if (c == '.') continue;
            const uint16_t col = c == 'o' ? dInk : c == '*' ? dShine : dFill;
            if (alpha16 >= 16) p[py * W + px] = col;
            else blendPixel(p[py * W + px], col, alpha16);
        }
    }
}

static void drawWonderSprite(uint16_t *p, const wonder_sprites::WonderSprite &sprite,
                             int cx, int cy, bool flipX, unsigned opacity16,
                             uint16_t mistColor, unsigned mistBlend16,
                             float waveAmp, float waveFreq, float wavePhase,
                             const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr,
                             const uint8_t *bMap = nullptr) {
    if (!p || !opacity16) return;
    const int w = sprite.width, h = sprite.height;
    const int left = cx - w / 2, top = cy - h / 2;
    constexpr int MaxW = 160;
    static int16_t colShift[MaxW];
    const int cw = std::min(w, MaxW);
    for (int dx = 0; dx < cw; ++dx) {
        if (waveAmp != 0.0f) {
            const float u = float(dx) / float(std::max(1, w - 1));
            const float tail = flipX ? u : (1.0f - u);
            const float s = sinf(wavePhase + tail * waveFreq) * tail * waveAmp;
            colShift[dx] = int(s >= 0 ? s + 0.5f : s - 0.5f);
        } else {
            colShift[dx] = 0;
        }
    }
    const unsigned mistR = (mistColor >> 11) & 31;
    const unsigned mistG = (mistColor >> 5) & 63;
    const unsigned mistB = mistColor & 31;
    const unsigned invMist = 16 - mistBlend16;
    for (int dy = 0; dy < h; ++dy) {
        const uint32_t *row = sprite.pixels + dy * w;
        for (int dx = 0; dx < cw; ++dx) {
            const int sx = left + dx;
            const int sy = top + dy + colShift[dx];
            if (sx < 0 || sx >= W || sy < 0 || sy >= H) continue;
            const int srcX = flipX ? (w - 1 - dx) : dx;
            const uint32_t packed = row[srcX];
            const unsigned alpha = (packed >> 16) & 15;
            if (!alpha) continue;
            uint16_t col = packed & 0xffff;
            if (rMap) {
                col = uint16_t((rMap[(col >> 11) & 31] << 11) |
                               (gMap[(col >> 5) & 63] << 5) |
                               bMap[col & 31]);
            }
            if (mistBlend16) {
                const unsigned r = (((col >> 11) & 31) * invMist + mistR * mistBlend16 + 8) >> 4;
                const unsigned g = (((col >> 5) & 63) * invMist + mistG * mistBlend16 + 8) >> 4;
                const unsigned b = ((col & 31) * invMist + mistB * mistBlend16 + 8) >> 4;
                col = uint16_t((r << 11) | (g << 5) | b);
            }
            const unsigned a16 = ((alpha + (alpha >> 3)) * opacity16 + 8) >> 4;
            blendPixel(p[sy * W + sx], col, a16);
        }
    }
}

static void drawBottleCharm(uint16_t *p, int cx, int cy, uint8_t kind, unsigned alpha16, int scale = 1,
                            const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr) {
    if (!p || !alpha16) return;
    const auto &sp = kind == 0 ? v4_sprites::charm_starfish
                   : kind == 1 ? v4_sprites::charm_scallop
                   : v4_sprites::charm_clover;
    const int sc = scale <= 1 ? 1 : 2;
    const int w = int(sp.width) * sc;
    const int h = int(sp.height) * sc;
    const int left = cx - w / 2;
    const int top = cy - h / 2;
    for (int sy = 0; sy < int(sp.height); ++sy) {
        const uint32_t *srcRow = sp.pixels + sy * sp.width;
        for (int ry = 0; ry < sc; ++ry) {
            const int py = top + sy * sc + ry;
            if (py < 0 || py >= H) continue;
            uint16_t *dstRow = p + py * W;
            for (int sx = 0; sx < int(sp.width); ++sx) {
                const uint32_t packed = srcRow[sx];
                if (packed < 0x10000u) continue;
                const unsigned a4 = (packed >> 16) & 15u;
                const unsigned a16 = ((a4 + (a4 >> 3)) * alpha16 + 8u) >> 4;
                if (!a16) continue;
                uint16_t col = uint16_t(packed);
                if (rMap) {
                    col = uint16_t((rMap[(col >> 11) & 31u] << 11) |
                                   (gMap[(col >> 5) & 63u] << 5) |
                                   bMap[col & 31u]);
                }
                for (int rx = 0; rx < sc; ++rx) {
                    const int px = left + sx * sc + rx;
                    if (px >= 0 && px < W) {
                        if (a16 >= 16u) dstRow[px] = col;
                        else blendPixel(dstRow[px], col, a16);
                    }
                }
            }
        }
    }
}

static void drawMoonJellySilhouette(uint16_t *p, int cx, int cy, float phase, unsigned alpha16, bool mintHue) {
    if (!alpha16 || cy < 16 || cy > H - 20) return;
    const uint16_t glow = mintHue ? rgb(164, 246, 232) : rgb(206, 212, 255);
    const uint16_t dome = mintHue ? rgb(216, 255, 248) : rgb(236, 232, 255);
    const int pulse = int(sinf(phase) * 1.4f);
    const int rx = 6 + pulse, ry = 4 - pulse / 2;
    blendEllipse(p, cx, cy, rx + 4, ry + 4, glow, alpha16 / 3);
    // Soft semi-dome upper half of ellipse
    for (int dy = -ry; dy <= 1; ++dy) {
        const int py = cy + dy;
        if (py < 0 || py >= H) continue;
        for (int dx = -rx; dx <= rx; ++dx) {
            const int px = cx + dx;
            if (px < 0 || px >= W) continue;
            if (dx * dx * ry * ry + dy * dy * rx * rx <= rx * rx * ry * ry) {
                blendPixel(p[py * W + px], dy < -1 ? dome : glow, alpha16);
            }
        }
    }
    // 3 delicate swaying translucent tentacles below the bell!
    for (int t = -1; t <= 1; ++t) {
        const int tx0 = cx + t * 3;
        for (int k = 2; k <= 12; ++k) {
            const int sx = tx0 + int(sinf(phase + k * 0.45f + t) * 1.8f);
            const int sy = cy + k;
            if (sx >= 0 && sx < W && sy >= 0 && sy < H) {
                blendPixel(p[sy * W + sx], glow, (alpha16 * (14 - k)) / 18);
            }
        }
    }
}

static inline uint16_t applyTint(uint16_t col, const uint8_t *rMap,
                                 const uint8_t *gMap, const uint8_t *bMap) {
    if (!rMap) return col;
    return uint16_t((rMap[(col >> 11) & 31] << 11) |
                    (gMap[(col >> 5) & 63] << 5) |
                    bMap[col & 31]);
}

static inline void blendSrcPixel(uint16_t &destination, uint32_t packed,
                                 const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap) {
    const unsigned alpha = (packed >> 16) & 15;
    if (!alpha) return;
    const uint16_t source = applyTint(packed & 0xffff, rMap, gMap, bMap);
    if (alpha == 15) { destination = source; return; }
    const unsigned a16 = alpha + (alpha >> 3);
    const uint32_t s = packRgb565(source);
    const uint32_t d = packRgb565(destination);
    const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
    destination = uint16_t(res | (res >> 16));
}

static inline void blendSrcPixelMod(uint16_t &destination, uint32_t packed,
                                    const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                                    unsigned opacity16, uint16_t tintMix = 0, unsigned tintA16 = 0) {
    const unsigned alpha = (packed >> 16) & 15;
    if (!alpha || opacity16 == 0) return;
    uint16_t source = applyTint(packed & 0xffff, rMap, gMap, bMap);
    if (tintA16 > 0) {
        const uint32_t s = packRgb565(source);
        const uint32_t t = packRgb565(tintMix);
        const uint32_t m = ((t * tintA16 + s * (16u - tintA16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
        source = uint16_t(m | (m >> 16));
    }
    const unsigned a16 = ((alpha + (alpha >> 3)) * opacity16 + 8u) >> 4;
    if (a16 == 0) return;
    if (a16 >= 16) { destination = source; return; }
    const uint32_t s = packRgb565(source);
    const uint32_t d = packRgb565(destination);
    const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
    destination = uint16_t(res | (res >> 16));
}

// Fast per-scanline volumetric shading blend (keeps dark crayon ink outlines razor-sharp on dorsal highlights!).
static inline void blendSrcPixelLit(uint16_t &destination, uint32_t packed,
                                    const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                                    uint32_t mixColMul, unsigned invMix16, bool preserveDarkInk) {
    const unsigned alpha = (packed >> 16) & 15;
    if (!alpha) return;
    uint16_t source = applyTint(packed & 0xffff, rMap, gMap, bMap);
    const bool skipInk = preserveDarkInk &&
                         ((source >> 11) < 9u && ((source >> 5) & 63u) < 18u && (source & 31u) < 14u);
    if (!skipInk && invMix16 < 16u) {
        const uint32_t s = packRgb565(source);
        const uint32_t m = ((s * invMix16 + mixColMul) >> 4) & 0x07E0F81Fu;
        source = uint16_t(m | (m >> 16));
    }
    if (alpha == 15) { destination = source; return; }
    const unsigned a16 = alpha + (alpha >> 3);
    const uint32_t s = packRgb565(source);
    const uint32_t d = packRgb565(destination);
    const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
    destination = uint16_t(res | (res >> 16));
}

static void drawAnimatedManta(uint16_t *p, int cx, int cy, bool flipX,
                              unsigned opacity16, uint16_t mistCol, unsigned mistBlend16,
                              float phase, const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                              float scale = 1.0f) {
    const auto &sp = wonder_sprites::manta;
    const int srcW = sp.width, srcH = sp.height;
    const int w = std::max(8, int(float(srcW) * scale + 0.5f));
    const int h = std::max(6, int(float(srcH) * scale + 0.5f));
    const int left = cx - w / 2, top = cy - h / 2;
    const unsigned mistR = (mistCol >> 11) & 31, mistG = (mistCol >> 5) & 63, mistB = mistCol & 31;
    const unsigned invMist = 16 - mistBlend16;
    const int pad = std::max(4, int(5.0f * scale + 0.5f));
    const float invW = 1.0f / float(w), invH = 1.0f / float(h);
    const float fW = float(srcW), fH = float(srcH);
    const float ampScale = float(srcH) / 42.0f;
    for (int dy = -pad; dy < h + pad; ++dy) {
        const int sy = top + dy;
        if (sy < 26 || sy >= 208) continue;
        const float sv = (dy + 0.5f) * invH;
        const float baseSy = sv * fH;
        // Compute graceful 2D wingtip wave once per scanline (zero stack arrays!).
        float wY = 0.0f, wX = 0.0f;
        if (sv < 0.44f) {
            const float d = clampf((0.44f - sv) / 0.42f, 0.0f, 1.0f);
            wY = sinf(phase - d * 1.9f) * 5.0f * ampScale * d;
            wX = -cosf(phase - d * 1.9f) * 1.9f * ampScale * d;
        } else if (sv > 0.56f) {
            const float d = clampf((sv - 0.56f) / 0.42f, 0.0f, 1.0f);
            wY = sinf(phase - d * 1.9f + 0.35f) * 4.8f * ampScale * d;
            wX = cosf(phase - d * 1.9f + 0.35f) * 1.7f * ampScale * d;
        }
        uint16_t *dstRow = p + sy * W;
        for (int dx = -pad; dx < w + pad; ++dx) {
            const int sx = left + dx;
            if (sx < 0 || sx >= W) continue;
            const float u = (dx + 0.5f) * invW;
            const float su = flipX ? (1.0f - u) : u;
            float visY = wY, visX = wX;
            if (su < 0.36f && sv < 0.50f) {
                const float tw = clampf((0.36f - su) / 0.36f, 0.0f, 1.0f);
                visY = sinf(phase * 1.1f - tw * 3.8f) * 3.0f * ampScale * tw;
                visX = 0.0f;
            }
            const float fSrcX = su * fW - visX;
            const float fSrcY = baseSy - visY;
            if (fSrcX < 0.0f || fSrcX >= fW || fSrcY < 0.0f || fSrcY >= fH) continue;
            const uint32_t packed = sp.pixels[int(fSrcY) * srcW + int(fSrcX)];
            const unsigned alpha = (packed >> 16) & 15;
            if (!alpha) continue;
            uint16_t col = applyTint(packed & 0xffff, rMap, gMap, bMap);
            if (mistBlend16) {
                const unsigned r = (((col >> 11) & 31) * invMist + mistR * mistBlend16 + 8) >> 4;
                const unsigned g = (((col >> 5) & 63) * invMist + mistG * mistBlend16 + 8) >> 4;
                const unsigned b = ((col & 31) * invMist + mistB * mistBlend16 + 8) >> 4;
                col = uint16_t((r << 11) | (g << 5) | b);
            }
            const unsigned a16 = ((alpha + (alpha >> 3)) * opacity16 + 8) >> 4;
            blendPixel(dstRow[sx], col, a16);
        }
    }
}

static void drawAnimatedSubmarine(uint16_t *p, int cx, int cy, bool flipX,
                                  unsigned opacity16, uint16_t mistCol, unsigned mistBlend16,
                                  float elapsed, const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap) {
    const auto &sp = wonder_sprites::submarine;
    const int w = sp.width, h = sp.height;
    const int left = cx - w / 2, top = cy - h / 2;
    const unsigned mistR = (mistCol >> 11) & 31, mistG = (mistCol >> 5) & 63, mistB = mistCol & 31;
    const unsigned invMist = 16 - mistBlend16;
    const float periBob = sinf(elapsed * 2.2f) * 1.6f; // Gentle bobbing periscope!
    constexpr int pad = 2;
    const float invW = 1.0f / float(w), invH = 1.0f / float(h);
    for (int dy = -pad; dy < h + pad; ++dy) {
        const int sy = top + dy;
        if (sy < 26 || sy >= H) continue;
        const float sv = (dy + 0.5f) * invH;
        for (int dx = 0; dx < w; ++dx) {
            const int sx = left + dx;
            if (sx < 0 || sx >= W) continue;
            const float u = (dx + 0.5f) * invW;
            const float su = flipX ? (1.0f - u) : u;
            float visY = 0.0f;
            if (sv < 0.26f && su >= 0.56f && su <= 0.78f) {
                visY = periBob * clampf((0.26f - sv) / 0.14f, 0.0f, 1.0f);
            }
            const float fSrcY = sv * float(h) - visY;
            if (fSrcY < 0.0f || fSrcY >= float(h)) continue;
            const uint32_t packed = sp.pixels[int(fSrcY) * w + int(su * float(w))];
            const unsigned alpha = (packed >> 16) & 15;
            if (!alpha) continue;
            uint16_t col = applyTint(packed & 0xffff, rMap, gMap, bMap);
            if (mistBlend16) {
                const unsigned r = (((col >> 11) & 31) * invMist + mistR * mistBlend16 + 8) >> 4;
                const unsigned g = (((col >> 5) & 63) * invMist + mistG * mistBlend16 + 8) >> 4;
                const unsigned b = ((col & 31) * invMist + mistB * mistBlend16 + 8) >> 4;
                col = uint16_t((r << 11) | (g << 5) | b);
            }
            const unsigned a16 = ((alpha + (alpha >> 3)) * opacity16 + 8) >> 4;
            blendPixel(p[sy * W + sx], col, a16);
        }
    }
    // Spinning 2-blade brass rear propeller right at hub (u=0.04, v=0.71) + cavitation micro-bubbles!
    const int hubX = cx + (flipX ? (w / 2 - 2) : -(w / 2 - 2));
    const int hubY = cy + 7;
    const float spin = cosf(elapsed * 22.0f);
    const int bladeH = std::max(1, int(fabsf(spin) * 5.0f + 0.5f));
    const uint16_t brassHi = applyTint(rgb(252, 214, 108), rMap, gMap, bMap);
    const uint16_t brassLo = applyTint(rgb(148, 104, 62), rMap, gMap, bMap);
    for (int by = -bladeH; by <= bladeH; ++by) {
        const int py = hubY + by;
        if (py < 26 || py >= H) continue;
        const uint16_t bCol = (by == 0) ? brassLo : ((by < 0) == (spin >= 0) ? brassHi : brassLo);
        if (hubX >= 0 && hubX < W) blendPixel(p[py * W + hubX], bCol, 14);
        const int px2 = hubX + (flipX ? 1 : -1);
        if (px2 >= 0 && px2 < W && std::abs(by) <= bladeH - 1) blendPixel(p[py * W + px2], brassHi, 11);
    }
    for (int b = 0; b < 3; ++b) {
        const float cyc = fmodf(elapsed * 2.4f + b * 0.33f, 1.0f);
        const int bx = hubX + (flipX ? 1 : -1) * int(4.0f + cyc * 14.0f);
        const int by = hubY + int(sinf(cyc * 7.0f + b * 2.0f) * 3.0f) - int(cyc * 4.0f);
        if (bx >= 1 && bx < W - 1 && by >= 27 && by < H - 1) {
            blendPixel(p[by * W + bx], rgb(224, 248, 255), static_cast<unsigned>(clampf((1.0f - cyc) * 11.0f, 2.0f, 11.0f)));
        }
    }
}

static void drawAnimatedMermaid(uint16_t *p, int cx, int cy, bool flipX, uint8_t stage,
                                float elapsed, const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap) {
    const auto &sp = wonder_sprites::mermaid;
    const int w = sp.width, h = sp.height;
    const int left = cx - w / 2, top = cy - h / 2;
    constexpr int pad = 3;
    const float invW = 1.0f / float(w), invH = 1.0f / float(h);
    const float hairWaveY = sinf(elapsed * 2.6f) * 2.2f;
    const float hairWaveX = cosf(elapsed * 2.1f) * 1.5f;
    // Gentle hello wave while peeking (stage 1), joyful excited wave when greeted (stage 2)!
    const float waveAmp = (stage == 2) ? 3.6f : (stage == 1 ? 1.8f : 0.8f);
    const float waveFreq = (stage == 2) ? 11.5f : 5.2f;
    const float handWaveY = sinf(elapsed * waveFreq) * waveAmp;
    const float handWaveX = cosf(elapsed * waveFreq) * (waveAmp * 0.35f);
    // Precompute progressive tail swish per column!
    float tailShift[80];
    for (int ci = 0; ci < w + 2 * pad && ci < 80; ++ci) {
        const int dx = ci - pad;
        const float u = (dx + 0.5f) * invW;
        const float su = flipX ? (1.0f - u) : u;
        float tw = 0.0f;
        if (su < 0.68f) {
            const float f = (0.68f - su) / 0.68f;
            tw = sinf(elapsed * 3.4f + f * 3.8f) * 3.0f * f;
        }
        tailShift[ci] = tw;
    }
    for (int dy = -pad; dy < h + pad; ++dy) {
        const int sy = top + dy;
        if (sy < 26 || sy >= H) continue;
        const float sv = (dy + 0.5f) * invH;
        uint16_t *dstRow = p + sy * W;
        for (int ci = 0; ci < w + 2 * pad && ci < 80; ++ci) {
            const int dx = ci - pad;
            const int sx = left + dx;
            if (sx < 0 || sx >= W) continue;
            const float u = (dx + 0.5f) * invW;
            const float su = flipX ? (1.0f - u) : u;
            float visX = 0.0f, visY = 0.0f;
            if (sv > 0.54f && su < 0.70f) {
                // Mermaid tail gentle progressive underwater swish!
                const float vF = clampf((sv - 0.54f) / 0.14f, 0.0f, 1.0f);
                visY += tailShift[ci] * vF;
            } else if (su >= 0.16f && su <= 0.58f && sv >= 0.12f && sv <= 0.60f) {
                // Flowing coral-pink hair ribbons!
                const float hF = clampf((0.58f - su) / 0.30f, 0.0f, 1.0f) *
                                 clampf(std::min((sv - 0.12f) * 5.0f, (0.60f - sv) * 5.0f), 0.0f, 1.0f);
                visY += hairWaveY * hF;
                visX += hairWaveX * hF;
            } else if (su > 0.72f && sv >= 0.44f && sv <= 0.74f) {
                // Outstretched waving hand!
                const float aF = clampf((su - 0.72f) / 0.24f, 0.0f, 1.0f) *
                                 clampf(std::min((sv - 0.44f) * 6.0f, (0.74f - sv) * 6.0f), 0.0f, 1.0f);
                visY += handWaveY * aF;
                visX += handWaveX * aF;
            }
            const float fSrcX = su * float(w) - visX;
            const float fSrcY = sv * float(h) - visY;
            if (fSrcX < 0.0f || fSrcX >= float(w) || fSrcY < 0.0f || fSrcY >= float(h)) continue;
            blendSrcPixel(dstRow[sx], sp.pixels[int(fSrcY) * w + int(fSrcX)], rMap, gMap, bMap);
        }
    }
    // Expressive mermaid eyes at (0.69, 0.34) & (0.84, 0.34): happy '^ ^' when greeted, 'o o' when startled, natural blink when peeking!
    const bool happy = (stage == 2);
    const bool startled = (stage == 3);
    const bool blink = (!happy && !startled && fmodf(elapsed, 3.8f) < 0.16f);
    if (happy || startled || blink) {
        const uint16_t skinCol = applyTint(rgb(252, 214, 190), rMap, gMap, bMap);
        const uint16_t eyeInk = applyTint(rgb(48, 44, 74), rMap, gMap, bMap);
        const uint16_t whiteCol = applyTint(rgb(255, 254, 248), rMap, gMap, bMap);
        const float eyesU[2] = {0.69f, 0.84f};
        for (int e = 0; e < 2; ++e) {
            const float eu = flipX ? (1.0f - eyesU[e]) : eyesU[e];
            const int ex = left + int(eu * w);
            const int ey = top + int(0.34f * h);
            if (ex < 3 || ex >= W - 3 || ey < 28 || ey >= H - 3) continue;
            if (startled) {
                ellipse(p, ex, ey, 2, 2, whiteCol);
                p[ey * W + ex] = eyeInk;
            } else {
                ellipse(p, ex, ey, 3, 2, skinCol);
                for (int dx = -2; dx <= 2; ++dx) {
                    const int py = ey + (happy ? (std::abs(dx) == 2 ? 1 : (dx == 0 ? -1 : 0)) : (dx == 0 ? 1 : 0));
                    blendPixel(p[py * W + ex + dx], eyeInk, 15);
                }
            }
        }
        if (happy) {
            const int b1 = left + int((flipX ? 0.35f : 0.65f) * w);
            const int b2 = left + int((flipX ? 0.12f : 0.88f) * w);
            const int by = top + int(0.42f * h);
            blendEllipse(p, b1, by, 2, 1, rgb(255, 150, 174), 11);
            blendEllipse(p, b2, by, 2, 1, rgb(255, 150, 174), 11);
        }
    }
}

static void drawAnimatedCrab(uint16_t *p, const prop_sprites::PropSprite &sp, int cx, int bottomY,
                             bool walking, bool waving, bool shy, float walkPhase, float time,
                             const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap) {
    const int w = sp.width, h = sp.height;
    const int left = cx - w / 2, top = bottomY - h;
    constexpr int pad = 4;
    const float invW = 1.0f / float(w), invH = 1.0f / float(h);
    const float stride = walking ? sinf(walkPhase * 12.0f) : 0.0f;
    const float strideC = walking ? cosf(walkPhase * 12.0f) : 0.0f;
    const float lLegY = walking ? (-std::max(0.0f, stride) * 2.3f) : 0.0f;
    const float rLegY = walking ? (-std::max(0.0f, -stride) * 2.3f) : 0.0f;
    const float lLegX = walking ? (strideC * 1.7f) : 0.0f;
    const float rLegX = -lLegX;
    const float lClawY = waving ? (-2.6f - sinf(time * 15.0f) * 1.8f) : (walking ? sinf(walkPhase * 6.0f) * 1.1f : (shy ? 1.5f : 0.0f));
    const float rClawY = waving ? (-2.6f - sinf(time * 15.0f + 1.5f) * 1.8f) : (walking ? -sinf(walkPhase * 6.0f) * 1.1f : (shy ? 1.5f : 0.0f));
    const float lClawX = waving ? (cosf(time * 15.0f) * 1.1f) : 0.0f;
    const float rClawX = waving ? (-cosf(time * 15.0f + 1.5f) * 1.1f) : 0.0f;

    // Zero stack arrays: stream su incrementally across each scanline; rigid torso core uses direct integer indexing!
    const float fW = float(w), fH = float(h);
    const float startSu = (-pad + 0.5f) * invW;
    for (int dy = -pad; dy < h + pad; ++dy) {
        const int sy = top + dy;
        if (sy < 26 || sy >= H) continue;
        const float sv = (dy + 0.5f) * invH;
        const float baseSy = sv * fH;
        const bool inLegBand = (sv >= 0.58f);
        const float legV = inLegBand ? clampf((sv - 0.58f) / 0.36f, 0.0f, 1.0f) : 0.0f;
        const float clawV = (!inLegBand) ? clampf((0.58f - sv) / 0.16f, 0.0f, 1.0f) : 0.0f;
        uint16_t *dstRow = p + sy * W;
        float su = startSu;
        for (int dx = -pad; dx < w + pad; ++dx, su += invW) {
            const int sx = left + dx;
            if (sx < 0 || sx >= W) continue;
            int srcX = dx, srcY = dy;
            if (!inLegBand && su < 0.28f) {
                const float cW = clampf((0.28f - su) / 0.24f, 0.0f, 1.0f) * clawV;
                const float fSrcX = su * fW - lClawX * cW;
                const float fSrcY = baseSy - lClawY * cW;
                if (fSrcX < 0.0f || fSrcX >= fW || fSrcY < 0.0f || fSrcY >= fH) continue;
                srcX = int(fSrcX); srcY = int(fSrcY);
            } else if (!inLegBand && su > 0.72f) {
                const float cW = clampf((su - 0.72f) / 0.24f, 0.0f, 1.0f) * clawV;
                const float fSrcX = su * fW - rClawX * cW;
                const float fSrcY = baseSy - rClawY * cW;
                if (fSrcX < 0.0f || fSrcX >= fW || fSrcY < 0.0f || fSrcY >= fH) continue;
                srcX = int(fSrcX); srcY = int(fSrcY);
            } else if (inLegBand && su < 0.34f) {
                const float lW = legV * clampf((0.34f - su) / 0.20f, 0.0f, 1.0f);
                const float fSrcX = su * fW - lLegX * lW;
                const float fSrcY = baseSy - lLegY * lW;
                if (fSrcX < 0.0f || fSrcX >= fW || fSrcY < 0.0f || fSrcY >= fH) continue;
                srcX = int(fSrcX); srcY = int(fSrcY);
            } else if (inLegBand && su > 0.66f) {
                const float lW = legV * clampf((su - 0.66f) / 0.20f, 0.0f, 1.0f);
                const float fSrcX = su * fW - rLegX * lW;
                const float fSrcY = baseSy - rLegY * lW;
                if (fSrcX < 0.0f || fSrcX >= fW || fSrcY < 0.0f || fSrcY >= fH) continue;
                srcX = int(fSrcX); srcY = int(fSrcY);
            } else {
                if (srcX < 0 || srcX >= w || srcY < 0 || srcY >= h) continue;
            }
            const uint32_t packed = sp.pixels[srcY * w + srcX];
            if (packed >= 0x10000u) blendSrcPixel(dstRow[sx], packed, rMap, gMap, bMap);
        }
    }
    // Expressive crab eyes at (0.36, 0.45) & (0.64, 0.45): cheerful '^ ^' when waving, natural cute blinks!
    const bool blink = (!waving && fmodf(time, 4.3f) < 0.16f);
    if (waving || blink) {
        const uint16_t shellCol = applyTint(rgb(244, 134, 102), rMap, gMap, bMap);
        const uint16_t eyeInk = applyTint(rgb(42, 46, 76), rMap, gMap, bMap);
        const int exs[2] = {left + int(0.36f * w), left + int(0.64f * w)};
        const int ey = top + int(0.45f * h);
        for (int e = 0; e < 2; ++e) {
            const int ex = exs[e];
            if (ex < 2 || ex >= W - 2 || ey < 28 || ey >= H - 2) continue;
            ellipse(p, ex, ey, 2, 2, shellCol);
            for (int dx = -2; dx <= 2; ++dx) {
                const int py = ey + (waving ? (std::abs(dx) == 2 ? 1 : (dx == 0 ? -1 : 0)) : (dx == 0 ? 1 : 0));
                blendPixel(p[py * W + ex + dx], eyeInk, 15);
            }
        }
    }
}

static void drawLeviathanWhale(uint16_t *p, const wonder_sprites::WonderSprite &sprite,
                               int cx, int cy, bool flipX, float night,
                               uint16_t mistColor, float elapsed,
                               const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap) {
    if (!p) return;
    const int srcW = sprite.width, srcH = sprite.height;
    const int dstW = srcW * 2; // 376px wide (> full 320px glass!)
    const int dstH = srcH * 2; // 160px tall colossal deep-ocean silhouette!
    const int left = cx - dstW / 2, top = cy - dstH / 2;
    const int x0 = std::max(0, left), x1 = std::min(W - 1, left + dstW - 1);
    const int y0 = std::max(26, top - 16), y1 = std::min(208, top + dstH + 16);
    if (x0 > x1 || y0 > y1) return;

    // Precompute slow majestic tail-fluke & spine heave per visible screen column (static BSS, 0 stack!).
    static int8_t colWaveY[W];
    const float invDstW = 1.0f / float(dstW);
    const float flukeBeat = elapsed * 1.15f;
    for (int sx = x0; sx <= x1; ++sx) {
        const float uScreen = float(sx - left) * invDstW;
        const float u = flipX ? (1.0f - uScreen) : uScreen; // u=0 tail fluke, u=1 giant brow!
        float wave = 0.0f;
        if (u < 0.38f) {
            const float tail = (0.38f - u) / 0.38f;
            wave = sinf(flukeBeat + tail * 3.4f) * tail * tail * 14.5f;
        } else if (u < 0.74f) {
            wave = sinf(flukeBeat + (1.0f - u) * 2.2f) * 2.0f;
        }
        colWaveY[sx] = int8_t(clampf(wave, -20.0f, 20.0f));
    }

    // Slow sweeping pectoral flipper scalars (calibrated to whale.png u=0.42..0.66, sv>0.56).
    const float flipPhase = elapsed * 0.85f;
    const float flipMoveX = -cosf(flipPhase) * 3.6f;
    const float flipMoveY = sinf(flipPhase) * 3.0f;

    const unsigned mistR = (mistColor >> 11) & 31;
    const unsigned mistG = (mistColor >> 5) & 63;
    const unsigned mistB = mistColor & 31;
    const uint16_t rimCol = night > 0.4f ? rgb(148, 212, 242) : rgb(196, 248, 246);
    const unsigned rimR = (rimCol >> 11) & 31;
    const unsigned rimG = (rimCol >> 5) & 63;
    const unsigned rimB = rimCol & 31;
    const unsigned baseOpacity = night > 0.4f ? 9u : 11u;
    const float invDstH = 1.0f / float(dstH);

    for (int sy = y0; sy <= y1; ++sy) {
        uint16_t *dstRow = p + sy * W;
        // Fade gently into distant seabed haze near bottom sand horizon (y > 186).
        const unsigned rowOp = sy > 186 ? std::max(2u, baseOpacity * unsigned(210 - sy) / 24u) : baseOpacity;
        for (int sx = x0; sx <= x1; ++sx) {
            const int dy = sy - top - colWaveY[sx];
            if (dy < -8 || dy >= dstH + 8) continue;
            const float sv = float(dy) * invDstH;
            const float uScreen = float(sx - left) * invDstW;
            const float u = flipX ? (1.0f - uScreen) : uScreen;

            float fSrcX = u * float(srcW);
            float fSrcY = sv * float(srcH);
            // Gentle 2D oar-like sweep on the colossal pectoral flipper!
            if (sv > 0.56f && u >= 0.42f && u <= 0.68f) {
                const float fW = clampf((sv - 0.56f) / 0.36f, 0.0f, 1.0f) *
                                 clampf(std::min((u - 0.42f) * 7.5f, (0.68f - u) * 7.5f), 0.0f, 1.0f);
                fSrcX -= flipMoveX * fW;
                fSrcY -= flipMoveY * fW;
            }
            const int ix = int(fSrcX);
            const int iy = int(fSrcY);
            if (ix < 0 || ix >= srcW || iy < 0 || iy >= srcH) continue;
            const uint32_t packed = sprite.pixels[iy * srcW + ix];
            const unsigned alpha = (packed >> 16) & 15;
            if (!alpha) continue;

            uint16_t col = packed & 0xffff;
            if (rMap) {
                col = uint16_t((rMap[(col >> 11) & 31] << 11) |
                               (gMap[(col >> 5) & 63] << 5) |
                               bMap[col & 31]);
            }
            // Deep-sea vertical atmospheric depth: dorsal ridge catches sunlit surface rim, belly sinks into abyssal mist!
            const unsigned mistBld = sv < 0.24f ? 6u : (sv > 0.66f ? 11u : 8u);
            const unsigned invM = 16u - mistBld;
            unsigned r = (((col >> 11) & 31) * invM + mistR * mistBld + 8u) >> 4;
            unsigned g = (((col >> 5) & 63) * invM + mistG * mistBld + 8u) >> 4;
            unsigned b = ((col & 31) * invM + mistB * mistBld + 8u) >> 4;
            if (sv < 0.22f) {
                // Soft sunlit/moonlit water shimmer hugging the colossal whale's upper spine!
                const unsigned rimA = (sv < 0.12f) ? 4u : 2u;
                const unsigned invRim = 16u - rimA;
                r = (r * invRim + rimR * rimA + 8u) >> 4;
                g = (g * invRim + rimG * rimA + 8u) >> 4;
                b = (b * invRim + rimB * rimA + 8u) >> 4;
            }
            col = uint16_t((r << 11) | (g << 5) | b);
            const unsigned outAlpha = (alpha * rowOp + 8u) >> 4;
            if (outAlpha) blendPixel(dstRow[sx], col, outAlpha);
        }
    }
}

void Scene::drawBackgroundWonder(uint16_t *p, float night, const uint8_t *rMap,
                                 const uint8_t *gMap, const uint8_t *bMap) const {
    if (wonder.type == WonderType::None) return;
    // Deep ocean water-mist color matching current daylight/night atmosphere.
    const uint16_t mistCol = rgb(int(98 - 64 * night), int(172 - 96 * night), int(196 - 68 * night));
    if (wonder.type == WonderType::Whale) {
        const bool flipX = wonder.dir < 0;
        const int wx = int(wonder.x), wy = int(wonder.y);
        // Wide luminous surface shimmer glow overhead as the giant whale displaces deep water!
        for (int dx = -112; dx <= 112; dx += 2) {
            const int px = wx + dx;
            if (px >= 0 && px < W) {
                const unsigned a = static_cast<unsigned>(clampf((1.0f - fabsf(float(dx)) / 116.0f) * 5.5f, 0.0f, 5.5f));
                blendPixel(p[16 * W + px], rgb(224, 250, 248), a);
                blendPixel(p[17 * W + px], rgb(206, 244, 246), a);
            }
        }
        drawLeviathanWhale(p, wonder_sprites::whale, wx, wy, flipX, night, mistCol,
                           wonder.elapsed, rMap, gMap, bMap);
        // Slow-rising deep-sea micro-bubble curtain peeling off the giant whale's brow & dorsal ridge!
        const int blowX = wx + (flipX ? -82 : 82);
        const int blowY = wy - 58;
        const uint16_t blowCol = rgb(int(218 - 44 * night), int(248 - 40 * night), int(252 - 22 * night));
        for (int b = 0; b < 9; ++b) {
            const float cyc = fmodf(wonder.elapsed * (0.28f + (b % 3) * 0.06f) + b * 0.13f, 1.0f);
            const int startX = blowX + (flipX ? (b % 4) * 28 : -(b % 4) * 28);
            const int startY = blowY + (b % 3) * 14;
            const int bx = startX + int(sinf(cyc * 5.2f + b * 1.4f) * 4.0f) - (flipX ? -int(cyc * 8.0f) : int(cyc * 8.0f));
            const int by = startY - int(cyc * 48.0f);
            if (bx >= 2 && bx < W - 2 && by >= 27 && by < H - 2) {
                const unsigned ba = static_cast<unsigned>(clampf((1.0f - cyc) * 8.5f, 1.0f, 8.5f));
                blendPixel(p[by * W + bx], blowCol, ba);
                if (b % 2 == 0) {
                    blendPixel(p[by * W + bx + 1], blowCol, std::max(1u, ba / 2));
                    blendPixel(p[(by + 1) * W + bx], blowCol, std::max(1u, ba / 2));
                }
            }
        }
        // 10 tiny escort deep-sea minnow silhouettes streaming in a graceful curved arc around the leviathan!
        const uint16_t minnowCol = rgb(int(58 - 26 * night), int(112 - 50 * night), int(144 - 40 * night));
        static constexpr int8_t offsets[10][3] = {
            { 118, -46, 3}, { 96, -58, 2}, { 64, -68, 3}, { 28, -66, 2}, { -12, -58, 3},
            { -54, -46, 2}, { 104, 34, 2}, { 58,  52, 3}, { -96, -34, 2}, { -124, -18, 2}
        };
        for (int m = 0; m < 10; ++m) {
            const int mx = wx + (flipX ? -offsets[m][0] : offsets[m][0]) + int(sinf(wonder.elapsed * 1.9f + m * 1.1f) * 3.5f);
            const int my = wy + offsets[m][1] + int(cosf(wonder.elapsed * 1.5f + m * 1.4f) * 2.5f);
            if (mx < -6 || mx >= W + 6 || my < 28 || my >= 202) continue;
            const int rx = offsets[m][2];
            blendEllipse(p, mx, my, rx, rx > 2 ? 2 : 1, minnowCol, 8);
            const int tx = mx + (flipX ? (rx + 1) : -(rx + 1));
            if (tx >= 0 && tx < W && my >= 27 && my < 204) {
                blendPixel(p[(my - 1) * W + tx], minnowCol, 6);
                blendPixel(p[my * W + tx], minnowCol, 8);
                blendPixel(p[(my + 1) * W + tx], minnowCol, 6);
            }
        }
    } else if (wonder.type == WonderType::Manta) {
        // Giant Manta Squadron: 2 misty trailing wingmates gliding in staggered V-formation behind the 151x84 giant lead manta!
        const bool flipX = wonder.dir < 0;
        const int dirSign = flipX ? -1 : 1;
        const int mx = int(wonder.x), my = int(wonder.y);
        // Farther upper-trailing baby manta
        drawAnimatedManta(p, mx - dirSign * 78, my - 34 + int(sinf(wonder.elapsed * 1.1f + 1.4f) * 5.0f), flipX,
                          7, mistCol, 11, wonder.elapsed * 2.4f + 1.4f, rMap, gMap, bMap, 0.52f);
        // Closer lower-trailing baby manta
        drawAnimatedManta(p, mx - dirSign * 58, my + 32 + int(sinf(wonder.elapsed * 1.0f + 2.6f) * 5.0f), flipX,
                          8, mistCol, 10, wonder.elapsed * 2.2f + 2.6f, rMap, gMap, bMap, 0.64f);
        // Luminous deep-sea glide shimmer trailing softly behind the lead giant manta's wingtips!
        const uint16_t wakeCol = rgb(int(184 - 44 * night), int(244 - 42 * night), int(250 - 20 * night));
        for (int k = 0; k < 7; ++k) {
            const float f = float(k) / 7.0f;
            const int wx = mx - dirSign * (32 + k * 10);
            const int wy1 = my - 26 + int(sinf(wonder.elapsed * 2.1f - f * 3.0f) * 6.0f);
            const int wy2 = my + 24 + int(sinf(wonder.elapsed * 2.1f - f * 3.0f + 0.4f) * 6.0f);
            const unsigned wa = static_cast<unsigned>(clampf((1.0f - f) * 5.5f, 1.0f, 5.5f));
            if (wx >= 2 && wx < W - 2) {
                if (wy1 >= 27 && wy1 < 204) blendEllipse(p, wx, wy1, 3, 1, wakeCol, wa);
                if (wy2 >= 27 && wy2 < 204) blendEllipse(p, wx, wy2, 3, 1, wakeCol, wa);
            }
        }
        // Lead Giant Manta (~151x84 px)!
        drawAnimatedManta(p, mx, my, flipX,
                          night > 0.4f ? 10 : 12, mistCol, 8, wonder.elapsed * 2.1f, rMap, gMap, bMap, 1.50f);
    } else if (wonder.type == WonderType::Submarine) {
        const bool flipX = wonder.dir < 0;
        const int sx = int(wonder.x), sy = int(wonder.y);
        // Playful 2-flash Morse headlamp blink when tapped (wonder.stage == 1)!
        const bool morseFlash = (wonder.stage == 1 && wonder.stageTime < 1.8f);
        const bool beamOn = !morseFlash ||
                            (wonder.stageTime < 0.28f) ||
                            (wonder.stageTime >= 0.48f && wonder.stageTime < 0.86f) ||
                            (wonder.stageTime >= 1.12f);
        if (beamOn) {
            const int lampX = sx + (flipX ? -19 : 19);
            const int lampY = sy - 3;
            const uint16_t beamCol = morseFlash ? rgb(255, 252, 212) : rgb(255, 246, 188);
            const int peakBoost = morseFlash ? 7 : 5;
            for (int dist = 2; dist <= 64; ++dist) {
                const int px = lampX + (flipX ? -dist : dist);
                if (px < 0 || px >= W) continue;
                const int halfH = 2 + dist * 16 / 64;
                const unsigned baseA = static_cast<unsigned>(std::max(1, peakBoost - dist * (peakBoost - 1) / 64));
                for (int dy = -halfH; dy <= halfH; ++dy) {
                    const int py = lampY + dy;
                    if (py < 24 || py >= H - 24) continue;
                    const unsigned edgeA = (std::abs(dy) >= halfH - 2) ? std::max(1u, baseA / 2) : baseA;
                    blendPixel(p[py * W + px], beamCol, edgeA);
                }
            }
        }
        drawAnimatedSubmarine(p, sx, sy, flipX, 13, mistCol, 4,
                              wonder.stage ? wonder.elapsed * 1.75f : wonder.elapsed, rMap, gMap, bMap);
    } else if (wonder.type == WonderType::BlueTears) {
        // Night-only "Blue Tears" Bioluminescent Wave: electric-ice-cyan glowing surf crest along the top waterline!
        const float env = wonder.elapsed < 2.5f ? (wonder.elapsed / 2.5f)
                        : wonder.elapsed > (wonder.duration - 3.5f) ? ((wonder.duration - wonder.elapsed) / 3.5f)
                        : 1.0f;
        const float clampedEnv = clampf(env, 0.0f, 1.0f);
        const uint16_t tearCore = rgb(162, 252, 255);
        const uint16_t tearHalo = rgb(44, 182, 250);
        for (int x = 0; x < W; x += 2) {
            const float wave = sinf(x * 0.045f - wonder.elapsed * 2.4f) * 2.6f +
                               cosf(x * 0.022f + wonder.elapsed * 1.6f) * 1.8f;
            const int wy = 28 + int(wave);
            const float shimmer = 0.58f + 0.42f * sinf(x * 0.11f + wonder.elapsed * 5.2f);
            const unsigned ca = static_cast<unsigned>(clampf(clampedEnv * shimmer * 13.0f, 1.0f, 13.0f));
            const unsigned ha = std::max(1u, ca / 2u);
            for (int dy = -2; dy <= 5; ++dy) {
                const int py = wy + dy;
                if (py < 24 || py >= 56) continue;
                const unsigned a = (dy == 0 || dy == 1) ? ca : (dy > 2 ? std::max(1u, ha / 2u) : ha);
                const uint16_t col = (dy == 0 || dy == 1) ? tearCore : tearHalo;
                blendPixel(p[py * W + x], col, a);
                if (x + 1 < W) blendPixel(p[py * W + x + 1], col, a);
            }
            if (((x / 2 + int(wonder.elapsed * 14.0f)) % 19) == 0 && wy >= 25 && wy < 46) {
                blendPixel(p[wy * W + x], rgb(240, 255, 255), std::min(15u, ca + 2u));
            }
        }
    } else if (wonder.type == WonderType::MoonJellies) {
        // Smooth fade in/out over the 26s moonlight wonder.
        const float env = wonder.elapsed < 3.0f ? (wonder.elapsed / 3.0f)
                        : wonder.elapsed > (wonder.duration - 4.0f) ? ((wonder.duration - wonder.elapsed) / 4.0f)
                        : 1.0f;
        const float clampedEnv = clampf(env, 0.0f, 1.0f);
        // 3 dreamy diagonal moonlight shafts descending from top surface.
        const uint16_t shaftCol = rgb(186, 232, 250);
        constexpr int shaftBase[3] = {74, 160, 244};
        for (int s = 0; s < 3; ++s) {
            const float pulse = 0.75f + 0.25f * sinf(wonder.elapsed * 0.9f + s * 2.0f);
            const unsigned peakA = static_cast<unsigned>(clampf(clampedEnv * pulse * 4.2f, 0.0f, 5.0f));
            if (!peakA) continue;
            for (int y = 0; y < 206; ++y) {
                const int cx = shaftBase[s] + y * 22 / 206;
                const int halfW = 11 + y * 9 / 206;
                const unsigned rowA = (y > 165) ? (peakA * (206 - y) / 41) : peakA;
                if (!rowA) continue;
                const int x0 = std::max(0, cx - halfW), x1 = std::min(W - 1, cx + halfW);
                for (int px = x0; px <= x1; ++px) {
                    const int edge = std::min(px - x0, x1 - px);
                    const unsigned a = edge < 4 ? std::max(1u, rowA * (edge + 1) / 5) : rowA;
                    blendPixel(p[y * W + px], shaftCol, a);
                }
            }
        }
        // 5 drifting luminous moon-jellyfish gracefully rising through the deep background!
        const unsigned jAlpha = static_cast<unsigned>(clampf(clampedEnv * 11.0f, 0.0f, 11.0f));
        for (int j = 0; j < 5; ++j) {
            const int jx = 42 + j * 58 + int(sinf(wonder.elapsed * (0.75f + j * 0.12f) + j * 1.7f) * 14.0f);
            const int jy = 212 - int(fmodf(wonder.elapsed * (7.5f + (j % 3) * 2.0f) + j * 39.0f, 186.0f));
            drawMoonJellySilhouette(p, jx, jy, wonder.elapsed * 2.6f + j * 1.4f, jAlpha, (j % 2) == 0);
        }
    } else if (wonder.type == WonderType::RainRainbow && wonder.stage == 1) {
        // Post-rain warm golden diagonal sunbeams & dreamy 5-band pastel underwater rainbow!
        const float st = wonder.stageTime;
        const float env = st < 2.2f ? (st / 2.2f)
                        : st > 10.0f ? clampf((14.0f - st) / 4.0f, 0.0f, 1.0f)
                        : 1.0f;
        const float e = clampf(env, 0.0f, 1.0f);
        // 3 warm sunlit diagonal shafts with soft feathered edges
        const uint16_t sunCol = rgb(255, 246, 198);
        constexpr int rayBase[3] = {54, 122, 194};
        const unsigned rayA = static_cast<unsigned>(clampf(e * 4.0f, 0.0f, 4.0f));
        if (rayA) {
            for (int r = 0; r < 3; ++r) {
                for (int y = 0; y < 192; ++y) {
                    const int cx = rayBase[r] + y * 36 / 192;
                    const int halfW = 10 + y * 8 / 192;
                    const unsigned rowA = (y > 146) ? (rayA * (192 - y) / 46) : rayA;
                    if (!rowA) continue;
                    const int x0 = std::max(0, cx - halfW), x1 = std::min(W - 1, cx + halfW);
                    for (int px = x0; px <= x1; ++px) {
                        const int edge = std::min(px - x0, x1 - px);
                        const unsigned a = edge < 5 ? std::max(1u, rowA * (edge + 1) / 6) : rowA;
                        blendPixel(p[y * W + px], sunCol, a);
                    }
                }
            }
        }
        // Dreamy 5-band pastel underwater rainbow arc cleanly below HUD and above sand!
        const unsigned rbA = static_cast<unsigned>(clampf(e * 5.0f, 0.0f, 5.0f));
        if (rbA) {
            const uint16_t bands[5] = {
                rgb(255, 166, 174), // pastel coral-rose
                rgb(255, 206, 152), // warm peach
                rgb(255, 242, 162), // butter yellow
                rgb(162, 236, 208), // soft mint-aqua
                rgb(184, 196, 252), // dreamy periwinkle
            };
            constexpr int rcx = 166, rcy = 202;
            constexpr int r2[6] = {114 * 114, 119 * 119, 124 * 124, 129 * 129, 134 * 134, 139 * 139};
            for (int py = 36; py <= 174; ++py) {
                const int dy = py - rcy;
                const int dy2 = dy * dy;
                const unsigned a = (py > 148) ? std::max(1u, rbA * (175 - py) / 27) : rbA;
                for (int px = 34; px < W - 26; ++px) {
                    const int dx = px - rcx;
                    const int d2 = dx * dx + dy2;
                    if (d2 < r2[0] || d2 >= r2[5]) continue;
                    const int band = d2 >= r2[4] ? 0 : d2 >= r2[3] ? 1 : d2 >= r2[2] ? 2 : d2 >= r2[1] ? 3 : 4;
                    blendPixel(p[py * W + px], bands[band], a);
                }
            }
        }
    }
}

void Scene::drawMidgroundWonder(uint16_t *p, float night, const uint8_t *rMap,
                                const uint8_t *gMap, const uint8_t *bMap) const {
    // Rising surprise charm from an opened drift bottle!
    if (charm.active) {
        const unsigned a = static_cast<unsigned>(clampf((2.8f - charm.age) * 14.0f, 0.0f, 16.0f));
        const int cx = int(charm.x + sinf(charm.age * 4.0f) * 3.0f);
        const int cy = int(charm.y);
        blendEllipse(p, cx, cy, 8, 8, rgb(255, 246, 196), a / 3);
        drawBottleCharm(p, cx, cy, charm.kind, a);
    }
    if (wonder.type == WonderType::Mermaid) {
        const bool flipX = (wonder.stage >= 2) ? (wonder.dir > 0) : (wonder.dir < 0);
        const int mx = int(wonder.x), my = int(wonder.y);
        // Soft multi-ring moon-pearl luminescence behind our little storybook mermaid (no hard edge!).
        blendEllipse(p, mx, my, 38, 30, rgb(216, 224, 255), 1);
        blendEllipse(p, mx, my, 29, 23, rgb(228, 228, 255), 2);
        blendEllipse(p, mx, my - 2, 19, 15, rgb(255, 236, 224), 2);
        drawAnimatedMermaid(p, mx, my, flipX, wonder.stage, wonder.elapsed, rMap, gMap, bMap);
        // Cute orbiting twinkling stars around her!
        for (int s = 0; s < 4; ++s) {
            const float ang = wonder.elapsed * 1.4f + s * 1.57f;
            const int sx = mx + int(cosf(ang) * 33.0f);
            const int sy = my - 4 + int(sinf(ang) * 23.0f);
            if (sx >= 2 && sx < W - 2 && sy >= 2 && sy < H - 2) {
                const uint16_t sc = (s % 2) ? rgb(255, 220, 234) : rgb(255, 246, 184);
                blendPixel(p[sy * W + sx], rgb(255, 255, 244), 14);
                blendPixel(p[sy * W + sx - 1], sc, 10);
                blendPixel(p[sy * W + sx + 1], sc, 10);
                blendPixel(p[(sy - 1) * W + sx], sc, 10);
                blendPixel(p[(sy + 1) * W + sx], sc, 10);
            }
        }
        // Extra cute blush sparkle when she happily greets you, or '!' when startled!
        if (wonder.stage == 2 && wonder.stageTime < 1.2f) {
            drawMusicNote(p, mx + (flipX ? -18 : 18), std::max(16, my - 26), rgb(255, 198, 220), 15);
        } else if (wonder.stage == 3) {
            drawExclamation(p, mx, std::max(16, my - 30));
        }
    } else if (wonder.type == WonderType::Bottle) {
        const int bx = int(wonder.x), by = int(wonder.y + sinf(wonder.elapsed * 2.8f) * 2.5f);
        // Soft feathered golden shimmer beckoning the player to tap & open the drift bottle!
        const unsigned aura = 2 + unsigned(2.0f * (0.5f + 0.5f * sinf(wonder.elapsed * 4.0f)));
        blendEllipse(p, bx, by, 14, 16, rgb(255, 246, 186), std::max(1u, aura / 2));
        blendEllipse(p, bx, by, 9, 11, rgb(255, 250, 212), aura);
        drawWonderSprite(p, wonder_sprites::bottle, bx, by, false, 16, 0, 0,
                         0.0f, 0.0f, 0.0f, rMap, gMap, bMap);
        const int sx = bx + int(cosf(wonder.elapsed * 2.6f) * 11.0f);
        const int sy = by - 11 + int(sinf(wonder.elapsed * 3.1f) * 4.0f);
        if (sx >= 2 && sx < W - 2 && sy >= 2 && sy < H - 2) {
            blendPixel(p[sy * W + sx], rgb(255, 254, 232), 15);
            blendPixel(p[sy * W + sx - 1], rgb(255, 234, 142), 11);
            blendPixel(p[sy * W + sx + 1], rgb(255, 234, 142), 11);
            blendPixel(p[(sy - 1) * W + sx], rgb(255, 234, 142), 11);
            blendPixel(p[(sy + 1) * W + sx], rgb(255, 234, 142), 11);
        }
    }
    (void)night;
}

void Scene::drawForegroundWeather(uint16_t *p, float night) const {
    const bool wonderRain = (wonder.type == WonderType::RainRainbow && wonder.stage == 0);
    const float lvl = rainAudioLevel();
    if (lvl <= 0.02f) return;
    const float rainClk = wonderRain ? wonder.elapsed : ambientTime;
    const uint16_t dropCore = rgb(int(248 - 45 * night), int(254 - 35 * night), int(255 - 16 * night));
    const uint16_t dropTint = rgb(int(146 - 48 * night), int(206 - 58 * night), int(236 - 36 * night));
    const uint16_t ringCol = rgb(int(246 - 45 * night), int(254 - 35 * night), int(255 - 16 * night));
    const uint16_t ringShadow = rgb(int(96 - 40 * night), int(164 - 55 * night), int(196 - 36 * night));
    // Gentle diagonal raindrop streaks falling into the upper water surface.
    const int streakCount = wonderRain ? 16 : 10;
    for (int i = 0; i < streakCount; ++i) {
        const float cyc = fmodf(rainClk * (1.7f + (i % 4) * 0.35f) + i * 0.27f, 1.0f);
        const int rx = 18 + ((i * 37 + 11) % (W - 36));
        const int ry = int(cyc * 54.0f);
        const unsigned a = static_cast<unsigned>(clampf((1.0f - cyc * 0.55f) * lvl * 13.0f, 0.0f, 13.0f));
        if (a && ry < 56) {
            for (int k = 0; k < 9; ++k) {
                const int px = rx + k / 3, py = ry - k;
                if (px >= 1 && px < W - 1 && py >= 0 && py < H) {
                    const unsigned ka = a * (10 - k) / 10;
                    blendPixel(p[py * W + px], dropCore, ka);
                    blendPixel(p[py * W + px - 1], dropTint, ka / 2);
                }
            }
        }
    }
    // Expanding double-ring concentric raindrop ripples across the top water surface!
    const int rippleCount = wonderRain ? 8 : 5;
    for (int i = 0; i < rippleCount; ++i) {
        const float cyc = fmodf(rainClk * (0.78f + (i % 3) * 0.20f) + i * 0.37f, 1.0f);
        const int cx = 36 + ((i * 41 + 17) % (W - 72));
        const int cy = 16 + (i % 3) * 8;
        const int rx = 3 + int(cyc * 16.0f);
        const int ry = 1 + int(cyc * 4.5f);
        const unsigned a = static_cast<unsigned>(clampf((1.0f - cyc) * lvl * 14.0f, 0.0f, 14.0f));
        if (!a) continue;
        for (int step = 0; step < 24; ++step) {
            const float ang = step * (6.2831853f / 24.0f);
            const int px = cx + int(cosf(ang) * rx);
            const int py = cy + int(sinf(ang) * ry);
            if (px >= 0 && px < W && py >= 1 && py < H - 1) {
                blendPixel(p[(py + 1) * W + px], ringShadow, a / 2);
                blendPixel(p[py * W + px], ringCol, a);
            }
            if (cyc > 0.25f) {
                const int ix = cx + int(cosf(ang) * (rx * 0.55f));
                const int iy = cy + int(sinf(ang) * (ry * 0.55f));
                if (ix >= 0 && ix < W && iy >= 0 && iy < H) blendPixel(p[iy * W + ix], ringCol, a * 2 / 3);
            }
        }
        // Cute tiny splash bead leaping right as the raindrop hits!
        if (cyc < 0.25f) {
            const int sy = cy - int(sinf(cyc * 12.56f) * 5.0f);
            if (sy >= 0 && sy < H) blendPixel(p[sy * W + cx], ringCol, 14);
        }
    }
}

enum class EyeExpr : uint8_t { Normal = 0, Blink, Happy, Surprised, Sleepy, Starry };

struct FishLighting {
    bool enabled = false;
    float depthZ = 0.52f;
    float rayLit = 0.0f;
    float nightAmt = 0.0f;
    float causticPhase = 0.0f;
    uint16_t fogCol = 0;
    uint16_t rimCol = 0;
    uint16_t shadeCol = 0;
    float clamGlow = 0.0f;
    uint16_t clamCol = 0;
};

static void drawFish(uint16_t *p, unsigned id, int x, int y, int direction,
                     float size, float phase, bool blink, float puff = 0,
                     float reaction = 0, float scared = 0, float vy = 0,
                     float hop = 0, const uint8_t *rMap = nullptr,
                     const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr,
                     const uint32_t *cachedPixels = nullptr, int cachedW = 0, int cachedH = 0,
                     FishQuirk quirk = FishQuirk::None, bool hasMood = false,
                     float facing = 0.0f, EyeExpr eyeExpr = EyeExpr::Normal,
                     int8_t gazeX = 0, int8_t gazeY = 0, float chewRem = 0.0f,
                     bool stuffed = false, float swimEffort = 0.35f,
                     float smoothPitch = 99.0f, float turnWhip = 0.0f,
                     float eatOpen = 0.0f, float chompPulse = 0.0f,
                     float finDrag = 0.0f, float cStart = 0.0f,
                     float breathePhase = 0.0f, float napPose = 0.0f,
                     float sipRem = 0.0f, bool glassPeek = false,
                     float rollAngle = 0.0f, float giggleRem = 0.0f,
                     float camoAmt = 0.0f, bool rosyBlush = false,
                     float stretchAmt = 0.0f,
                     const FishLighting *lit = nullptr) {
    if (!p || id >= TotalSpeciesCount) return;
    const auto &sprite = fish_sprites::sprites[id];
    const float puffAmt = isPuffer(id) ? clampf(puff, 0, 1.55f) : 0.0f;
    // Graceful 2.5D S-curve turnaround (~0.28s) with volume-preserving 3D plumpness & subtle banking dip!
    float turnScaleX = 1.0f;
    float turnPlumpY = 1.0f;
    int turnDipY = 0;
    if (fabsf(facing) > 0.001f) {
        direction = facing >= 0.0f ? 1 : -1;
        const float af = fastSin(clampf(fabsf(facing), 0.0f, 1.0f) * 1.5707963f);
        turnScaleX = (id == 14) ? (0.76f + 0.24f * af) : (0.34f + 0.66f * af);
        turnPlumpY = (id == 14) ? 1.0f : (1.0f + 0.085f * (1.0f - af));
        turnDipY = (id == 14) ? 0 : int((1.0f - af) * 2.6f);
    }
    // Elastic bite squash-and-stretch recoil right on chomp impact (stretch forward -> happy plump recoil!).
    float chompX = 1.0f, chompY = 1.0f;
    if (chompPulse > 0.001f) {
        const float cp = clampf(chompPulse / 0.28f, 0.0f, 1.0f);
        const float wave = fastSin((1.0f - cp) * 6.2831853f) * cp;
        chompX = 1.0f + 0.11f * wave;
        chompY = 1.0f - 0.08f * wave;
    }
    // Elastic C-Start coil-and-launch recoil on playful tap / startle / rivalry snap!
    float cStartX = 1.0f, cStartY = 1.0f;
    if (cStart > 0.001f) {
        if (cStart > 0.07f) {
            const float coil = fastSin(((cStart - 0.07f) / 0.07f) * 3.1415926f);
            cStartX = 1.0f - 0.10f * coil;
            cStartY = 1.0f + 0.07f * coil;
        } else {
            const float launch = fastSin((cStart / 0.07f) * 3.1415926f);
            cStartX = 1.0f + 0.09f * launch;
            cStartY = 1.0f - 0.06f * launch;
        }
    }
    // Calm organic gill-breathing expansion (strongest while hovering, stuffed, or napping!).
    const float breathAmp = (0.015f + (isPuffer(id) ? 0.036f : 0.016f) * napPose + (stuffed ? 0.012f : 0.0f)) *
                            (1.0f - clampf(swimEffort, 0.0f, 1.0f) * 0.45f);
    const float breathWave = fastSin(breathePhase) * breathAmp;
    // Realistic + kawaii 2-phase squash-and-stretch jet propulsion for Jellyfish (14) & Coral Octopus (16)!
    float jellySquish = 0.0f;
    if (id == 14) {
        const float jc = fmodf(phase * 0.22f, 1.0f);
        // Quick tall bell-squeeze jet (0..0.30), then wide graceful umbrella parachute open (0.30..1.0)!
        const float naturalPulse = jc < 0.30f ? fastSin((jc / 0.30f) * 3.1415926f) * 0.14f
                                              : -fastSin(((jc - 0.30f) / 0.70f) * 3.1415926f) * 0.11f;
        const float tapBoing = reaction > 1.6f ? fastSin((2.6f - reaction) * 14.0f) * 0.14f * (reaction - 1.6f) : 0.0f;
        jellySquish = naturalPulse + tapBoing;
    } else if (id == 16) {
        const float oc = fmodf(phase * 0.25f, 1.0f);
        const float octoPulse = oc < 0.32f ? fastSin((oc / 0.32f) * 3.1415926f) * 0.11f
                                           : -fastSin(((oc - 0.32f) / 0.68f) * 3.1415926f) * 0.07f;
        const float tapBoing = reaction > 1.8f ? fastSin((2.6f - reaction) * 13.0f) * 0.10f : 0.0f;
        jellySquish = (octoPulse * (1.0f - 0.70f * napPose)) + tapBoing;
    }
    const float puffBounce = puffAmt > 0.01f ? 1.0f + 0.055f * std::min(1.2f, puffAmt) * fastSin(phase * (puffAmt > 1.05f ? 7.5f : 3.4f)) : 1.0f;
    const float hopStretch = hop > 0.01f ? fastSin(hop * 3.14159f) * 0.16f : 0.0f;
    const float tuckScale = (id == 17 && quirk == FishQuirk::TurtleTuck) ? 0.92f : 1.0f;
    const float flareScale = ((id == 11 || id == 2) && quirk != FishQuirk::SulkyPout &&
                              (reaction > 0 || quirk == FishQuirk::TerritorialFlare)) ? 1.13f : 1.0f;
    const float octoNapX = (id == 16) ? (1.0f + 0.07f * napPose) : 1.0f;
    const float octoNapY = (id == 16) ? (1.0f - 0.05f * napPose) : 1.0f;
    const float yawnX = 1.0f + 0.13f * clampf(stretchAmt, 0.0f, 1.0f);
    const float yawnY = 1.0f - 0.10f * clampf(stretchAmt, 0.0f, 1.0f);
    const float growthY = (1.0f + .94f * puffAmt) * puffBounce * flareScale * tuckScale * turnPlumpY * chompY * cStartY * octoNapY * yawnY * (1.0f + hopStretch + jellySquish + breathWave) * (stuffed ? 1.06f : 1.0f);
    const float growthX = (1.0f + .94f * puffAmt) * (2.0f - puffBounce) * flareScale * tuckScale * chompX * cStartX * octoNapX * yawnX * (1.0f - hopStretch * 0.6f - jellySquish * 0.92f - breathWave * 0.45f) * turnScaleX * (stuffed ? 1.03f : 1.0f);
    const int height = std::max(1, int(sprite.displayHeight * size * growthY + .5f));
    const int width = std::max(1, int(sprite.width * sprite.displayHeight * size * growthX / sprite.height + .5f));
    const bool wingSwimmer = false;                           // Reserved
    const bool glideSwimmer = (id == 17 || id == 20 || id == 21); // Sea Turtle, Beluga & Ice Leafy Seadragon glide!
    const bool hoverSwimmer = (id == 18);                     // Yellow Boxfish rigid hover + busy tail-fan!
    const bool uprightSwimmer = (id == 10);                   // Seahorse upright bob + fluttering dorsal fin!
    const int swimBob = id == 14 ? int(fastSin(phase * 1.38f) * 2.8f)
                      : id == 16 ? int(fastSin(phase * 0.90f) * 2.4f)
                      : id == 21 ? int(fastSin(phase * 0.95f) * 1.9f)
                      : uprightSwimmer ? int(fastSin(phase * 1.25f) * 1.8f)
                      : hoverSwimmer ? int(fastSin(phase * 1.35f) * 1.2f) : 0;
    // Mega-balloon tremble right before puffer BOOM + shy shell wobble for tucked Baby Sea Turtle + belly-tickle giggle shimmy!
    const float giggleAmp = clampf(giggleRem, 0.0f, 1.0f);
    const float giggleWave = giggleAmp > 0.01f ? fastSin(phase * 15.5f) * giggleAmp : 0.0f;
    const float effRoll = rollAngle + giggleWave * 0.16f;
    const int jitterX = (isPuffer(id) && puffAmt > 1.05f) ? int(fastSin(phase * 22.0f) * 1.8f)
                      : (id == 17 && quirk == FishQuirk::TurtleTuck) ? int(fastSin(phase * 14.0f) * 1.4f)
                      : giggleAmp > 0.01f ? int(giggleWave * 2.2f) : 0;
    const int jitterY = (isPuffer(id) && puffAmt > 1.05f) ? int(fastCos(phase * 19.0f) * 1.5f)
                      : giggleAmp > 0.01f ? int(fabsf(giggleWave) * -1.8f) : 0;
    const int drawX = x + jitterX;
    const int drawY = y - int(hopStretch * 16.0f) + swimBob + turnDipY + jitterY;
    const int left = drawX - width / 2, top = drawY - height / 2;
    const uint16_t ink = rgb(39, 47, 78);
    // Smooth velocity-coupled pitch shear (uses smoothPitch when supplied, fallback to vy for babies/guests!).
    const float rawPitch = (smoothPitch < 50.0f) ? smoothPitch
                         : (id == 16 || wingSwimmer || uprightSwimmer) ? 0.0f
                         : id == 14 ? clampf(vy * 0.004f, -0.09f, 0.09f)
                         : hoverSwimmer ? (sinf(phase * 0.9f) * 0.05f)
                         : (clampf(vy * (glideSwimmer ? 0.0085f : 0.0065f), -0.18f, 0.18f) +
                            (glideSwimmer ? sinf(phase * 0.65f) * 0.055f : 0.0f));
    const float pitch = (id == 14) ? (direction * 0.07f + rawPitch)
                      : (rawPitch * (direction >= 0 ? 1.0f : -1.0f));

    // Smooth multi-step feathered bioluminescent pastel halo behind Starlight Jellyfish!
    if (id == 14) {
        const unsigned hBoost = quirk == FishQuirk::JellyPulse ? 1u : 0u;
        blendEllipse(p, drawX, drawY - 2, width * 3 / 4 + 4, height / 2 + 6, rgb(206, 188, 255), 1u + hBoost);
        blendEllipse(p, drawX, drawY - 3, width * 2 / 3 + 1, height / 2 + 2, rgb(228, 206, 255), 2u + hBoost);
        blendEllipse(p, drawX, drawY - 4, width / 2 + 1, height / 3 + 2, rgb(246, 228, 255), 2u + hBoost);
        blendEllipse(p, drawX, drawY - 5, width / 3 + 2, height / 4 + 1, rgb(255, 248, 212), 2u);
    } else if (id == 10) {
        // Seahorse lively fluttering translucent dorsal fin behind its upright back!
        const int fx = drawX - direction * (width / 3 + 2);
        const int fy = drawY - 1 + int(sinf(phase * 5.6f) * 1.8f);
        const int fw = 2 + ((int(phase * 6.0f) & 1) ? 1 : 0);
        blendEllipse(p, fx, fy, fw, 4, applyTint(rgb(216, 248, 240), rMap, gMap, bMap), 8);
    } else if (id == 21 && (reaction > 0 || quirk == FishQuirk::AngelHeart)) {
        blendEllipse(p, drawX, drawY, width * 2 / 3, height / 2 + 3, rgb(184, 232, 255), 5);
    } else if (id == 19 && (reaction > 0 || quirk == FishQuirk::KoiZen)) {
        blendEllipse(p, drawX, drawY, width / 2 + 4, height / 2 + 3, rgb(255, 238, 178), 4);
    }

    // Draw 12 crisp chubby crayon puffer spines right along the inflated contour (bigger at mega-puff!).
    if (isPuffer(id) && puffAmt > .08f) {
        const float radiusX = std::max(5.0f, width * .36f);
        const float radiusY = std::max(5.0f, height * .37f);
        const uint16_t spineFill = puffAmt > 1.05f ? rgb(255, 224, 178) : rgb(255, 242, 202);
        for (int spine = 0; spine < 12; ++spine) {
            const float angle = spine * .5235988f + .18f;
            const float ca = cosf(angle), sa = sinf(angle);
            const float reach = 2.0f + puffAmt * 3.1f;
            const int baseX = drawX + int(ca * (radiusX - 1.5f));
            const int baseY = drawY + int(sa * (radiusY - 1.5f));
            const int tipX = drawX + int(ca * (radiusX + reach));
            const int tipY = drawY + int(sa * (radiusY + reach));
            const int px = int(-sa * (2.5f + puffAmt * 0.7f)), py = int(ca * (2.5f + puffAmt * 0.7f));
            triangle(p, {baseX + px, baseY + py}, {baseX - px, baseY - py}, {tipX, tipY}, ink);
            const int midX = drawX + int(ca * (radiusX + reach * .45f));
            const int midY = drawY + int(sa * (radiusY + reach * .45f));
            rect(p, midX, midY, 2, 2, spineFill);
        }
    }

    // 2D Regional Limb/Fin Articulation for featured creatures (Sea Turtle flippers, Dumbo ears,
    // Axolotl legs & gills, Jellyfish tentacles, Sea Angel wings, Beluga fluke & fin, silk veil fins!),
    // while streamlined fish & tiny babies stay on the ultra-fast 1D column-shift SRAM path!
    // Stack-safe compact int16_t scratch arrays (< 560 bytes total on stack for ESP32-S3 loopTask!).
    constexpr int MaxFishW = 128;
    const int clampedW = std::min(width, MaxFishW);
    const bool useCache = (cachedPixels != nullptr && cachedW > 0 && cachedH > 0 &&
                           size <= 1.20f && puffAmt < 0.05f && flareScale <= 1.02f);
    const bool articulated2D = (size >= 0.72f) &&
                               (id == 0 || id == 2 || id == 4 || id == 5 || id == 8 ||
                                id == 10 || id == 11 || id == 14 || id == 15 ||
                                id == 16 || id == 17 || id == 19 || id == 20 || id == 21);

    static int16_t colTmpA[MaxFishW + 12]; // Shared static BSS scratch (0 stack on ESP32-S3 loopTask!)
    static int16_t colTmpB[MaxFishW + 12]; // Shared static BSS scratch: colSrcX (1D)
    const float effortAmp = 0.80f + 0.75f * clampf(swimEffort, 0.0f, 1.0f);
    const float whipKick = clampf(turnWhip, -1.0f, 1.0f);

    // Far-side pectoral fin drawn BEHIND torso (paired with brighter near-side fin in front -> instant 3D body thickness!).
    if (size >= 0.72f && fabsf(turnScaleX) > 0.56f && puffAmt < 0.25f && fabsf(effRoll) < 0.025f &&
        (id == 0 || id == 1 || id == 3 || id == 5 || id == 6 || id == 7 || id == 9 || id == 12 || id == 13 || id == 18 || id == 19)) {
        const bool hovering = (swimEffort < 0.38f || napPose > 0.25f || reaction > 0.2f);
        const float pFreq = (id == 18) ? 6.8f : (hovering ? 5.2f : 2.6f);
        const float flapFar = sinf(phase * pFreq + 1.55f);
        const int fxFar = left + int((direction >= 0 ? 0.62f : 0.38f) * width) + direction * 2 - direction * int(flapFar * 1.4f);
        const int fyFar = top + int(0.68f * height) + 2 + int(cosf(phase * pFreq + 1.55f) * 1.1f);
        if (fxFar >= 2 && fxFar < W - 2 && fyFar >= 28 && fyFar < H - 2) {
            const int rxF = (id == 7 || id == 5) ? 2 : 3;
            blendEllipse(p, fxFar, fyFar, rxF, 2, applyTint(ink, rMap, gMap, bMap), 7);
            const uint16_t farCol = applyTint(species[id].fins, rMap, gMap, bMap);
            blendEllipse(p, fxFar, fyFar, std::max(1, rxF - 1), 1, farCol, 8);
            if (lit && lit->enabled) blendEllipse(p, fxFar, fyFar, std::max(1, rxF - 1), 1, lit->shadeCol, 5);
        }
    }

    // Per-scanline 3D volumetric lighting helper (vivid dorsal rim light + caustic ripple + belly AO + turn scale-shimmer + deep fog!).
    const bool litOn = (lit != nullptr && lit->enabled);
    const unsigned fogA16 = litOn ? static_cast<unsigned>(clampf((0.50f - lit->depthZ) * 10.5f, 0.0f, 5.2f)) : 0u;
    const float absFace = fabsf(facing);
    const float turnGlint = (litOn && absFace > 0.28f && absFace < 0.80f && lit->nightAmt < 0.72f)
        ? sinf((absFace - 0.28f) / 0.52f * 3.1415926f) : 0.0f;
    const auto computeRowLighting = [&](float sv, uint32_t &mixColMul, unsigned &invMix16, bool &preserveInk) {
        if (!litOn) { invMix16 = 16u; mixColMul = 0x01004008u; preserveInk = false; return; }
        unsigned rimA = 0u;
        unsigned shadeA = 0u;
        if (sv < 0.36f) {
            const float dT = (0.36f - sv) / 0.36f;
            const float caust = (lit->rayLit > 0.05f || lit->nightAmt < 0.55f)
                ? (0.5f + 0.5f * fastSin(lit->causticPhase + sv * 6.5f)) : 0.0f;
            const float fogDamp = 1.0f - float(fogA16) * 0.14f;
            const float nearBoost = 0.85f + lit->depthZ * 0.40f;
            rimA = static_cast<unsigned>(clampf(dT * (3.1f + lit->rayLit * 3.9f + caust * (1.1f + lit->rayLit * 2.1f)) * fogDamp * nearBoost, 0.0f, 7.0f));
        } else if (sv > 0.66f && lit->clamGlow > 0.05f) {
            // Warm Pearl Clam underside glow illuminates fish bellies gliding right above the open clam!
            const float bT = (sv - 0.66f) / 0.34f;
            const unsigned cA = static_cast<unsigned>(clampf(bT * lit->clamGlow * 5.6f, 0.0f, 5.5f));
            if (cA > 0u) {
                invMix16 = 16u - cA;
                mixColMul = packRgb565(lit->clamCol) * cA + 0x01004008u;
                preserveInk = true;
                return;
            }
        } else if (sv > 0.68f) {
            const float vT = (sv - 0.68f) / 0.32f;
            shadeA = static_cast<unsigned>(clampf(vT * (3.0f + lit->depthZ * 1.1f), 0.0f, 4.2f));
        }
        if (turnGlint > 0.15f && sv >= 0.24f && sv <= 0.68f) {
            const unsigned gA = static_cast<unsigned>(clampf(turnGlint * (2.6f + lit->rayLit * 2.4f), 0.0f, 5.0f));
            if (gA > rimA) rimA = gA;
        }
        if (rimA > 0u) {
            invMix16 = 16u - rimA;
            mixColMul = packRgb565(lit->rimCol) * rimA + 0x01004008u;
            preserveInk = true;
        } else if (shadeA > 0u) {
            invMix16 = 16u - shadeA;
            mixColMul = packRgb565(lit->shadeCol) * shadeA + 0x01004008u;
            preserveInk = false;
        } else if (fogA16 > 0u) {
            invMix16 = 16u - fogA16;
            mixColMul = packRgb565(lit->fogCol) * fogA16 + 0x01004008u;
            preserveInk = false;
        } else {
            invMix16 = 16u;
            mixColMul = 0x01004008u;
            preserveInk = false;
        }
    };

    const bool useRotatedOrCamo = (fabsf(effRoll) > 0.025f || camoAmt > 0.02f);
    const float cosRoll = useRotatedOrCamo ? cosf(effRoll) : 1.0f;
    const float sinRoll = useRotatedOrCamo ? sinf(effRoll) : 0.0f;

    if (useRotatedOrCamo) {
        // Exact 2D rotated & translucent camouflage sprite path (zero heap/stack overhead; active only during tricks/camo!).
        const uint32_t *srcPix = useCache ? cachedPixels : sprite.pixels;
        const int srcW = useCache ? cachedW : int(sprite.width);
        const int srcH = useCache ? cachedH : int(sprite.height);
        const float halfW = float(width) * 0.5f;
        const float halfH = float(height) * 0.5f;
        const float absC = fabsf(cosRoll), absS = fabsf(sinRoll);
        const int boundX = std::min(88, int(halfW * absC + halfH * absS + 2.0f));
        const int boundY = std::min(88, int(halfW * absS + halfH * absC + 2.0f));
        const float invW = float(srcW) / std::max(1.0f, float(width));
        const float invH = float(srcH) / std::max(1.0f, float(height));
        const float camoClamped = clampf(camoAmt, 0.0f, 1.0f);
        const unsigned op16 = static_cast<unsigned>(clampf(16.0f - camoClamped * 7.5f, 7.0f, 16.0f));
        const unsigned tintA16 = static_cast<unsigned>(camoClamped * 6.5f);
        const uint16_t camoTint = rgb(252, 206, 224); // Shy sakura-water shimmer!
        for (int dy = -boundY; dy <= boundY; ++dy) {
            const int screenY = drawY + dy;
            if (screenY < 26 || screenY >= H) continue;
            uint16_t *dstRow = p + screenY * W;
            const float fdy = float(dy);
            const float rxBase = fdy * sinRoll;
            const float ryBase = fdy * cosRoll;
            for (int dx = -boundX; dx <= boundX; ++dx) {
                const int screenX = drawX + dx;
                if (screenX < 0 || screenX >= W) continue;
                const float fdx = float(dx);
                const float rx = fdx * cosRoll + rxBase;
                const float ry = -fdx * sinRoll + ryBase;
                const float su = (rx + halfW) * invW;
                const float syF = (ry + halfH) * invH;
                const int sxRaw = int(su);
                const int sy = int(syF);
                if (sxRaw < 0 || sxRaw >= srcW || sy < 0 || sy >= srcH) continue;
                const int sx = direction >= 0 ? sxRaw : (srcW - 1 - sxRaw);
                const uint32_t packed = srcPix[sy * srcW + sx];
                if (packed >= 0x10000u) blendSrcPixelMod(dstRow[screenX], packed, rMap, gMap, bMap, op16, camoTint, tintA16);
            }
        }
    } else if (articulated2D) {
        const uint32_t *srcPix = useCache ? cachedPixels : sprite.pixels;
        const int srcW = useCache ? cachedW : int(sprite.width);
        const int srcH = useCache ? cachedH : int(sprite.height);
        const int pad = (id == 17 || id == 16 || id == 14 || id == 21 || id == 15 || id == 20) ? 3 : 2;
        const float invW = 1.0f / float(width);
        const float invH = 1.0f / float(height);
        const float sc = float(srcH) / 24.0f;
        const float pitchScale = pitch * float(width) * (float(srcH) / float(height));
        const float waveAmp = (reaction > 0 ? 1.85f : 1.30f) * effortAmp * sc;
        const int totalCols = std::min(clampedW + 2 * pad, MaxFishW + 12);
        const float fSrcW = float(srcW), fSrcH = float(srcH);
        const float suStep = direction >= 0 ? invW : -invW;
        const float startSu = direction >= 0 ? ((-pad + 0.5f) * invW) : (1.0f - (-pad + 0.5f) * invW);
        const float sxStep = suStep * fSrcW;
        const float startSx = startSu * fSrcW;

        // Precompute species-specific limb/fin scalars ONCE per fish per frame (zero libm sinf/cosf)!
        const float turtleAng = phase * 0.65f;
        const bool turtleTuck = (id == 17 && quirk == FishQuirk::TurtleTuck);
        const float tNap = (id == 17 && !turtleTuck) ? napPose * 0.72f : 0.0f;
        const float tFlX = turtleTuck ? -0.8f * sc : ((-fastCos(turtleAng) * 3.8f * (1.0f - tNap) - 1.1f * tNap) * sc);
        const float tFlY = turtleTuck ? -3.0f * sc : ((fastSin(turtleAng) * 2.2f * (1.0f - tNap) - 2.6f * tNap) * sc);
        const float tFarX = turtleTuck ? -1.8f * sc : ((-fastCos(turtleAng + 0.55f) * 2.8f * (1.0f - tNap) - 1.6f * tNap) * sc);
        const float tFarY = turtleTuck ? -2.4f * sc : ((fastSin(turtleAng + 0.55f) * 1.6f * (1.0f - tNap) - 2.1f * tNap) * sc);
        const float tRearX = turtleTuck ? 2.0f * sc : ((-fastCos(turtleAng + 2.30f) * 2.2f * (1.0f - tNap) + 1.6f * tNap) * sc);
        const float tRearY = turtleTuck ? -2.0f * sc : ((fastSin(turtleAng + 2.30f) * 1.5f * (1.0f - tNap) - 1.6f * tNap) * sc);
        const float tHeadX = turtleTuck ? -3.6f * sc : ((fastSin(turtleAng) * 0.7f * (1.0f - tNap) - 2.0f * tNap) * sc);
        const float tHeadY = turtleTuck ? 1.2f * sc : ((-fastSin(turtleAng) * 0.5f * (1.0f - tNap) + 0.8f * tNap) * sc);

        const float dumboTent = fastSin(phase * 0.90f - 0.7f) * (1.0f - 0.65f * napPose);
        const float dumboSway = fastSin(phase * 1.35f) * (1.0f - 0.65f * napPose);
        const float dragPull = clampf(finDrag, -0.55f, 1.0f) * 2.3f * sc;

        const bool axoStroll = (id == 15 && quirk == FishQuirk::AxolotlStroll);
        const float axoAng = phase * (axoStroll ? 2.6f : 1.65f);
        const float axoFLegX = fastCos(axoAng) * (axoStroll ? 2.4f : 1.8f) * sc;
        const float axoFLegY = fastSin(axoAng) * (axoStroll ? 1.5f : 1.1f) * sc;
        const float axoGillS = fastSin(phase * 1.85f) * sc;
        const float axoGillC = fastCos(phase * 1.85f) * sc;

        const float jellyFlare = -jellySquish * 4.4f * sc;
        const float belugaPecX = -fastCos(phase * 1.15f) * 2.4f * sc;
        const float belugaPecY = fastSin(phase * 1.15f) * 1.5f * sc;
        const float veilSin = fastSin(phase * 1.35f + 1.2f) * sc;
        const float veilCos = fastCos(phase * 1.35f + 1.2f) * sc;
        const float lionPlume = fastSin(phase * 1.15f) * (reaction > 0 ? 1.55f : 1.05f) * sc;
        const float horseCurl = (fastSin(phase * 1.35f) * (1.0f - 0.65f * napPose) * 1.8f - 2.6f * napPose) * sc;

        // Precompute Q4 column vertical wave (colTmpA) AND horizontal veil tail sway (colTmpB) ONCE outside dy loop!
        const bool isVeilFish = (id == 0 || id == 2 || id == 5 || id == 8 || id == 19);
        const float veilTailCoeff = (veilCos * 0.90f - dragPull * 0.75f) / 0.46f;
        float suInit = startSu;
        for (int ci = 0; ci < totalCols; ++ci, suInit += suStep) {
            const float u = (ci - pad + 0.5f) * invW;
            float w = 0.0f;
            if (id == 15) {
                if (suInit < 0.34f) {
                    const float t = (0.34f - suInit) / 0.34f;
                    w = (fastSin(phase + t * 3.4f) * 2.1f * effortAmp + whipKick * 2.2f) * t * sc;
                }
            } else if (id == 20) {
                if (suInit < 0.34f) {
                    const float t = (0.34f - suInit) / 0.34f;
                    w = (fastSin(phase * 1.15f + t * 3.4f) * 2.8f * effortAmp + whipKick * 2.4f) * t * sc;
                }
            } else if (id == 21) {
                if (suInit < 0.42f) {
                    const float t = (0.42f - suInit) / 0.42f;
                    w = (fastSin(phase * 1.10f + t * 3.8f) * 2.2f * effortAmp + whipKick * 2.4f) * t * sc;
                }
            } else if (isVeilFish || id == 4 || id == 11) {
                const float start = (id == 19) ? 0.42f : (id == 2 ? 0.58f : (id == 5 ? 0.50f : 0.48f));
                if (suInit < start) {
                    const float t = (start - suInit) / start;
                    w = fastSin(phase + t * 4.4f) * t * waveAmp + whipKick * t * t * 2.8f * sc;
                }
            }
            const float cw = w + (u - 0.5f) * pitchScale;
            colTmpA[ci] = int16_t(cw * 16.0f);
            colTmpB[ci] = (isVeilFish && suInit < 0.46f) ? int16_t((veilTailCoeff * (0.46f - suInit)) * 16.0f) : 0;
        }
        const int32_t sxStepQ16 = int32_t(sxStep * 65536.0f);
        const int32_t startSxQ16 = int32_t(startSx * 65536.0f);

        for (int dy = -pad; dy < height + pad; ++dy) {
            const int screenY = top + dy;
            if (screenY < 26 || screenY >= H) continue;
            const float sv = (dy + 0.5f) * invH;
            const float baseSy = sv * fSrcH;
            const int baseSyInt = int(baseSy);
            float rowWaveX = 0.0f;
            if (id == 14 && sv > 0.50f) {
                const float tW = clampf((sv - 0.50f) / 0.48f, 0.0f, 1.0f);
                rowWaveX = (fastSin(phase * 1.55f - tW * 4.4f) * 3.1f - (1.4f + finDrag * 1.6f) * direction) * tW * sc;
            }
            // Expanded fixed-point integer fast path covering 60-80% of torso scanlines across 12 articulated species!
            const bool rigidRow = (isVeilFish && sv >= 0.32f && sv <= 0.68f) ||
                                  (id == 4 && sv >= 0.28f && sv <= 0.72f) ||
                                  (id == 10 && sv <= 0.70f) ||
                                  (id == 11 && sv >= 0.36f && sv <= 0.70f) ||
                                  (id == 15 && sv >= 0.64f && sv <= 0.72f) ||
                                  (id == 16 && sv <= 0.48f) ||
                                  (id == 20 && sv <= 0.62f) ||
                                  (id == 21 && sv >= 0.38f && sv <= 0.62f);
            uint16_t *dstRow = p + screenY * W;
            uint32_t rowMixMul = 0x01004008u;
            unsigned rowInvMix = 16u;
            bool rowKeepInk = false;
            computeRowLighting(sv, rowMixMul, rowInvMix, rowKeepInk);
            if (rigidRow) {
                const int ci0 = isVeilFish ? 0 : pad;
                const int ci1 = isVeilFish ? totalCols : (totalCols - pad);
                int32_t bSxQ16 = startSxQ16 + sxStepQ16 * ci0;
                const int xBase = left - pad;
                if (rowInvMix < 16u) {
                    for (int ci = ci0; ci < ci1; ++ci, bSxQ16 += sxStepQ16) {
                        const int screenX = xBase + ci;
                        if (unsigned(screenX) >= unsigned(W)) continue;
                        const int sx = (bSxQ16 - int32_t(colTmpB[ci]) * 4096) >> 16;
                        const int sy = baseSyInt - ((colTmpA[ci] + 8) >> 4);
                        if (unsigned(sx) >= unsigned(srcW) || unsigned(sy) >= unsigned(srcH)) continue;
                        const uint32_t packed = srcPix[sy * srcW + sx];
                        if (packed >= 0x10000u) blendSrcPixelLit(dstRow[screenX], packed, rMap, gMap, bMap, rowMixMul, rowInvMix, rowKeepInk);
                    }
                } else if (!rMap) {
                    for (int ci = ci0; ci < ci1; ++ci, bSxQ16 += sxStepQ16) {
                        const int screenX = xBase + ci;
                        if (unsigned(screenX) >= unsigned(W)) continue;
                        const int sx = (bSxQ16 - int32_t(colTmpB[ci]) * 4096) >> 16;
                        const int sy = baseSyInt - ((colTmpA[ci] + 8) >> 4);
                        if (unsigned(sx) >= unsigned(srcW) || unsigned(sy) >= unsigned(srcH)) continue;
                        const uint32_t packed = srcPix[sy * srcW + sx];
                        if (packed < 0x10000u) continue;
                        if ((packed & 0xF0000u) == 0xF0000u) { dstRow[screenX] = uint16_t(packed); continue; }
                        const unsigned alpha = (packed >> 16) & 15u;
                        const unsigned a16 = alpha + (alpha >> 3);
                        const uint32_t s = packRgb565(uint16_t(packed));
                        const uint32_t d = packRgb565(dstRow[screenX]);
                        const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
                        dstRow[screenX] = uint16_t(res | (res >> 16));
                    }
                } else {
                    for (int ci = ci0; ci < ci1; ++ci, bSxQ16 += sxStepQ16) {
                        const int screenX = xBase + ci;
                        if (unsigned(screenX) >= unsigned(W)) continue;
                        const int sx = (bSxQ16 - int32_t(colTmpB[ci]) * 4096) >> 16;
                        const int sy = baseSyInt - ((colTmpA[ci] + 8) >> 4);
                        if (unsigned(sx) >= unsigned(srcW) || unsigned(sy) >= unsigned(srcH)) continue;
                        const uint32_t packed = srcPix[sy * srcW + sx];
                        if (packed >= 0x10000u) blendSrcPixel(dstRow[screenX], packed, rMap, gMap, bMap);
                    }
                }
                continue;
            }
            // Hoist per-row sv-only weights ONCE outside the horizontal ci loop!
            const float vTopSv = isVeilFish && sv < 0.32f ? clampf((0.32f - sv) / 0.28f, 0.0f, 1.0f) : 0.0f;
            const float vBotSv = isVeilFish && sv > 0.68f ? clampf((sv - 0.68f) / 0.28f, 0.0f, 1.0f) : 0.0f;
            const float veilTopX = (veilCos * 1.25f - dragPull * 0.95f) * vTopSv;
            const float veilTopY = veilSin * 1.10f * vTopSv;
            const float veilBotX = (-veilCos * 1.35f - dragPull * 1.05f) * vBotSv;
            const float veilBotY = veilSin * 1.10f * vBotSv;
            float su = startSu;
            float bSx = startSx;
            for (int ci = 0; ci < totalCols; ++ci, su += suStep, bSx += sxStep) {
                const int screenX = left + ci - pad;
                if (unsigned(screenX) >= unsigned(W)) continue;
                float visX = float(colTmpB[ci]) * 0.0625f;
                float visY = float(colTmpA[ci]) * 0.0625f;

                if (isVeilFish) {
                    if (vTopSv > 0.0f && su < 0.74f) {
                        const float uW = clampf((0.74f - su) * 4.0f, 0.0f, 1.0f);
                        visX += veilTopX * uW; visY += veilTopY * uW;
                    } else if (vBotSv > 0.0f && su < 0.80f) {
                        const float uW = clampf((0.80f - su) * 4.545f, 0.0f, 1.0f);
                        visX += veilBotX * uW; visY += veilBotY * uW;
                    }
                } else if (id == 17) {
                    // Calibrated to refined soulful Baby Sea Turtle (front flipper 0.36..0.68, far 0.68..0.86, rear <0.28, head >0.68)
                    if (sv > 0.54f && su >= 0.36f && su <= 0.68f) {
                        const float arm = clampf((sv - 0.54f) / 0.40f, 0.0f, 1.0f);
                        const float hW = clampf(std::min((su - 0.36f) * 6.5f, (0.68f - su) * 6.5f), 0.0f, 1.0f);
                        const float w = arm * hW;
                        visX += tFlX * w; visY += tFlY * w;
                    } else if (sv > 0.50f && su > 0.68f && su <= 0.86f) {
                        const float arm = clampf((sv - 0.50f) / 0.36f, 0.0f, 1.0f);
                        const float hW = clampf(std::min((su - 0.68f) * 7.5f, (0.86f - su) * 7.5f), 0.0f, 1.0f);
                        const float w = arm * hW;
                        visX += tFarX * w; visY += tFarY * w;
                    } else if (sv > 0.54f && su < 0.28f) {
                        const float arm = clampf((sv - 0.54f) / 0.36f, 0.0f, 1.0f);
                        const float hW = clampf((0.28f - su) * 5.0f, 0.0f, 1.0f);
                        const float w = arm * hW;
                        visX += tRearX * w; visY += tRearY * w;
                    }
                    if (sv <= 0.52f && su > 0.68f) {
                        const float hw = clampf((su - 0.68f) / 0.14f, 0.0f, 1.0f) *
                                         clampf((0.52f - sv) / 0.14f, 0.0f, 1.0f);
                        visX += tHeadX * hw; visY += tHeadY * hw;
                    }
                } else if (id == 16) {
                    // Earless Baby Coral Octopus: 6 lively curling tentacles waving + velocity trail + cozy sand-mushroom nap tuck!
                    if (sv > 0.48f) {
                        const float tW = clampf((sv - 0.48f) / 0.48f, 0.0f, 1.0f);
                        const float napCurlX = (0.50f - su) * napPose * 4.2f * sc;
                        visX += (((su - 0.50f) * dumboTent * 3.4f + dumboSway * 1.5f) * sc - dragPull * 0.85f + napCurlX) * tW;
                        visY -= (dumboTent * 1.1f + napPose * 2.1f) * sc * tW;
                    }
                } else if (id == 15) {
                    // Calibrated to new Sakura Axolotl (legs >0.72, left gills 0.24..0.50, right gills >0.80)
                    if (sv > 0.72f && su > 0.22f && su < 0.84f) {
                        const float lW = clampf((sv - 0.72f) / 0.26f, 0.0f, 1.0f);
                        if (su >= 0.52f) { visX += axoFLegX * lW; visY += axoFLegY * lW; }
                        else { visX -= axoFLegX * lW; visY -= axoFLegY * lW; }
                    } else if (su >= 0.24f && su <= 0.50f && sv < 0.60f) {
                        const float gW = clampf((0.60f - sv) / 0.32f, 0.0f, 1.0f) *
                                         clampf(std::min((su - 0.24f) * 7.0f, (0.50f - su) * 7.0f), 0.0f, 1.0f);
                        visX += axoGillS * 1.3f * gW; visY += axoGillC * 1.0f * gW;
                    } else if (su > 0.80f && sv < 0.64f) {
                        const float gW = clampf((su - 0.80f) / 0.18f, 0.0f, 1.0f) *
                                         clampf((0.64f - sv) / 0.24f, 0.0f, 1.0f);
                        visX += axoGillS * 1.2f * gW; visY -= axoGillS * 0.9f * gW;
                    }
                } else if (id == 14) {
                    if (sv <= 0.50f) visX += (su - 0.50f) * jellyFlare * clampf(sv / 0.50f, 0.0f, 1.0f);
                    else visX += rowWaveX;
                } else if (id == 21) {
                    // Ice Leafy Seadragon: flowing dorsal/crown leafy fronds & belly fronds sway and trail with velocity inertia!
                    if (sv < 0.38f && su < 0.84f) {
                        const float fW = clampf((0.38f - sv) / 0.34f, 0.0f, 1.0f);
                        visX += (veilCos * 1.7f - dragPull * 1.05f) * fW; visY += veilSin * 1.3f * fW;
                    } else if (sv > 0.62f && su < 0.78f) {
                        const float fW = clampf((sv - 0.62f) / 0.34f, 0.0f, 1.0f);
                        visX += (-veilCos * 1.8f - dragPull * 1.05f) * fW; visY += veilSin * 1.2f * fW;
                    }
                } else if (id == 20) {
                    // Calibrated to new Baby Beluga (front flipper 0.36..0.62, far flipper >0.72)
                    if (sv > 0.62f && su >= 0.36f && su <= 0.64f) {
                        const float fW = clampf((sv - 0.62f) / 0.34f, 0.0f, 1.0f) *
                                         clampf(std::min((su - 0.36f) * 7.0f, (0.64f - su) * 7.0f), 0.0f, 1.0f);
                        visX += belugaPecX * fW; visY += belugaPecY * fW;
                    } else if (sv > 0.66f && su > 0.70f && su <= 0.88f) {
                        const float fW = clampf((sv - 0.66f) / 0.30f, 0.0f, 1.0f);
                        visX += belugaPecX * 0.6f * fW; visY += belugaPecY * 0.6f * fW;
                    }
                } else if (id == 11) {
                    if (sv < 0.36f) {
                        const float pW = clampf((0.36f - sv) / 0.32f, 0.0f, 1.0f);
                        visY -= lionPlume * 1.4f * pW;
                        visX += (su - 0.50f) * lionPlume * 2.2f * pW;
                    } else if (sv > 0.70f) {
                        const float pW = clampf((sv - 0.70f) / 0.28f, 0.0f, 1.0f);
                        visY += lionPlume * 1.3f * pW;
                        visX += (su - 0.50f) * lionPlume * 1.8f * pW;
                    }
                } else if (id == 10) {
                    if (sv > 0.70f) visX += horseCurl * clampf((sv - 0.70f) / 0.28f, 0.0f, 1.0f);
                } else if (id == 4) {
                    // Pearl Gourami bouncy chin feelers & flowing fins with smooth velocity trailing!
                    if (sv > 0.72f && su > 0.54f) {
                        const float fW = clampf((sv - 0.72f) / 0.24f, 0.0f, 1.0f);
                        visX += (veilCos * 1.6f - dragPull * 0.9f) * fW; visY += veilSin * 1.2f * fW;
                    } else if (sv < 0.28f && su < 0.66f) {
                        const float vW = clampf((0.28f - sv) / 0.24f, 0.0f, 1.0f);
                        visX += (veilCos * 1.1f - dragPull * 0.7f) * vW; visY += veilSin * 1.0f * vW;
                    }
                }

                const float fSx = bSx - visX;
                const float fSy = baseSy - visY;
                if (fSx < 0.0f || fSx >= fSrcW || fSy < 0.0f || fSy >= fSrcH) continue;
                const uint32_t packed = srcPix[int(fSy) * srcW + int(fSx)];
                if (packed >= 0x10000u) {
                    if (rowInvMix < 16u) blendSrcPixelLit(dstRow[screenX], packed, rMap, gMap, bMap, rowMixMul, rowInvMix, rowKeepInk);
                    else blendSrcPixel(dstRow[screenX], packed, rMap, gMap, bMap);
                }
            }
        }
    } else if (useCache) {
        // Ultra-fast internal-SRAM path (also handles 2.5D turnaround scaling + propulsion wave + tail-whip!).
        const float invW = 1.0f / float(width);
        const float waveAmp = (reaction > 0 ? 1.75f : 1.25f) * effortAmp;
        const float yScale = float(cachedH) / float(height);
        for (int dx = 0; dx < clampedW; ++dx) {
            const float u = (dx + .5f) * invW;
            const float tail = direction >= 0 ? 1.0f - u : u;
            const float tNorm = hoverSwimmer ? clampf((tail - 0.72f) / 0.28f, 0.0f, 1.0f)
                                             : clampf((tail - 0.40f) / 0.60f, 0.0f, 1.0f);
            const float wave = tNorm > 0.0f
                ? (fastSin(phase * (hoverSwimmer ? 2.5f : 1.0f) + tNorm * 4.8f) * tNorm * waveAmp +
                   whipKick * tNorm * tNorm * 2.5f)
                : 0.0f;
            const float sh = (wave + (u - 0.5f) * pitch * width) * yScale;
            colTmpA[dx] = int16_t(sh >= 0 ? sh + 0.5f : sh - 0.5f);
            const int sx = std::min(int(u * cachedW), cachedW - 1);
            colTmpB[dx] = int16_t(direction >= 0 ? sx : (cachedW - 1 - sx));
        }
        const float invHCache = 1.0f / float(height);
        for (int dy = 0; dy < height; ++dy) {
            const int screenY = top + dy;
            if (screenY < 26 || screenY >= H) continue;
            const int baseSy = (height == cachedH) ? dy : std::min(int((dy + 0.5f) * yScale), cachedH - 1);
            uint16_t *dstRow = p + screenY * W;
            uint32_t rowMixMul = 0x01004008u;
            unsigned rowInvMix = 16u;
            bool rowKeepInk = false;
            computeRowLighting((dy + 0.5f) * invHCache, rowMixMul, rowInvMix, rowKeepInk);
            if (rowInvMix < 16u) {
                for (int dx = 0; dx < clampedW; ++dx) {
                    const int screenX = left + dx;
                    if (screenX < 0 || screenX >= W) continue;
                    const int sy = baseSy - colTmpA[dx];
                    if (sy < 0 || sy >= cachedH) continue;
                    const uint32_t packed = cachedPixels[sy * cachedW + colTmpB[dx]];
                    if (packed >= 0x10000u) blendSrcPixelLit(dstRow[screenX], packed, rMap, gMap, bMap, rowMixMul, rowInvMix, rowKeepInk);
                }
            } else {
                for (int dx = 0; dx < clampedW; ++dx) {
                    const int screenX = left + dx;
                    if (screenX < 0 || screenX >= W) continue;
                    const int sy = baseSy - colTmpA[dx];
                    if (sy < 0 || sy >= cachedH) continue;
                    const uint32_t packed = cachedPixels[sy * cachedW + colTmpB[dx]];
                    if (packed >= 0x10000u) blendSrcPixel(dstRow[screenX], packed, rMap, gMap, bMap);
                }
            }
        }
    } else {
        const float yScale = float(sprite.height) / float(height);
        const float waveAmp = (reaction > 0 ? 1.75f : 1.25f) * effortAmp;
        for (int dx = 0; dx < clampedW; ++dx) {
            const float u = (dx + .5f) / width;
            const float tail = direction >= 0 ? 1.0f - u : u;
            const float tNorm = hoverSwimmer ? clampf((tail - 0.72f) / 0.28f, 0.0f, 1.0f)
                                             : clampf((tail - 0.40f) / 0.60f, 0.0f, 1.0f);
            const float wave = tNorm > 0.0f
                ? (fastSin(phase * (hoverSwimmer ? 2.5f : 1.0f) + tNorm * 4.8f) * tNorm * waveAmp +
                   whipKick * tNorm * tNorm * 2.5f)
                : 0.0f;
            const float sh = (wave + (u - 0.5f) * pitch * width) * yScale;
            colTmpA[dx] = int16_t(sh >= 0 ? sh + 0.5f : sh - 0.5f);
            const int sourceX = std::min(int(u * sprite.width), int(sprite.width) - 1);
            colTmpB[dx] = int16_t(direction >= 0 ? sourceX : int(sprite.width) - 1 - sourceX);
        }
        const float invHRaw = 1.0f / float(height);
        for (int dy = 0; dy < height; ++dy) {
            const int screenY = top + dy;
            if (screenY < 26 || screenY >= H) continue;
            const int baseSy = std::min(int((dy + 0.5f) * yScale), int(sprite.height) - 1);
            uint16_t *dstRow = p + screenY * W;
            uint32_t rowMixMul = 0x01004008u;
            unsigned rowInvMix = 16u;
            bool rowKeepInk = false;
            computeRowLighting((dy + 0.5f) * invHRaw, rowMixMul, rowInvMix, rowKeepInk);
            if (rowInvMix < 16u) {
                for (int dx = 0; dx < clampedW; ++dx) {
                    const int screenX = left + dx;
                    if (screenX < 0 || screenX >= W) continue;
                    const int sourceY = baseSy - colTmpA[dx];
                    if (sourceY < 0 || sourceY >= sprite.height) continue;
                    const uint32_t packed = sprite.pixels[sourceY * sprite.width + colTmpB[dx]];
                    if (packed >= 0x10000u) blendSrcPixelLit(dstRow[screenX], packed, rMap, gMap, bMap, rowMixMul, rowInvMix, rowKeepInk);
                }
            } else {
                for (int dx = 0; dx < clampedW; ++dx) {
                    const int screenX = left + dx;
                    if (screenX < 0 || screenX >= W) continue;
                    const int sourceY = baseSy - colTmpA[dx];
                    if (sourceY < 0 || sourceY >= sprite.height) continue;
                    const uint32_t packed = sprite.pixels[sourceY * sprite.width + colTmpB[dx]];
                    if (packed >= 0x10000u) blendSrcPixel(dstRow[screenX], packed, rMap, gMap, bMap);
                }
            }
        }
    }

    // Expressive translucent side pectoral fins: rapid treading flutter while hovering/braking/napping, sleekly tucked when sprinting!
    if (id == 18 && fabsf(turnScaleX) > 0.55f) {
        const float flap = sinf(phase * 6.8f);
        const int fx = left + int((direction >= 0 ? 0.56f : 0.44f) * width) - direction * int(flap * 1.6f);
        const int fy = top + int(0.60f * height) + int(cosf(phase * 6.8f) * 1.4f);
        if (fx >= 2 && fx < W - 2 && fy >= 28 && fy < H - 2) {
            blendEllipse(p, fx, fy, 3, 2, applyTint(rgb(138, 102, 62), rMap, gMap, bMap), 9);
            blendEllipse(p, fx, fy, 2, 1, applyTint(rgb(255, 248, 206), rMap, gMap, bMap), 14);
        }
    } else if (size >= 0.72f && fabsf(turnScaleX) > 0.58f && puffAmt < 0.25f &&
               (id == 0 || id == 1 || id == 3 || id == 5 || id == 6 || id == 7 || id == 9 || id == 12 || id == 13 || id == 19)) {
        const bool hovering = (swimEffort < 0.38f || napPose > 0.25f || reaction > 0.2f);
        const float pFreq = hovering ? 5.2f : 2.6f;
        const float pAmp = hovering ? 1.8f : 0.7f;
        const float tuckBack = swimEffort > 0.62f ? 2.2f : 0.0f;
        const float flap = sinf(phase * pFreq);
        const int fx = left + int((direction >= 0 ? 0.57f : 0.43f) * width) - direction * int(tuckBack + flap * pAmp);
        const int fy = top + int(0.62f * height) + int(cosf(phase * pFreq) * (hovering ? 1.3f : 0.5f));
        if (fx >= 2 && fx < W - 2 && fy >= 28 && fy < H - 2) {
            const int rx = (id == 7 || id == 5) ? 2 : 3;
            const int ry = hovering ? 2 : 1;
            blendEllipse(p, fx, fy, rx, ry, applyTint(ink, rMap, gMap, bMap), 5);
            blendEllipse(p, fx, fy, std::max(1, rx - 1), 1, applyTint(species[id].fins, rMap, gMap, bMap), 11);
        }
    }

    // Full 22-species Expressive Dynamic Eyes (Blink, Happy '^ ^', Surprised 'o o', Sleepy '- -', Starry '✦', Gaze Pupil & Rosy Blush)!
    if (species[id].eyeU > 0.0f && fabsf(turnScaleX) > 0.52f && camoAmt < 0.45f) {
        const auto &sp = species[id];
        const uint16_t skinCol = applyTint(sp.faceCol, rMap, gMap, bMap);
        const uint16_t eyeInk = applyTint(ink, rMap, gMap, bMap);
        const uint16_t whiteCol = applyTint(rgb(255, 254, 248), rMap, gMap, bMap);
        const uint16_t starGold = applyTint(rgb(255, 236, 118), rMap, gMap, bMap);
        const uint16_t blushCol = applyTint(rgb(255, 134, 158), rMap, gMap, bMap);
        EyeExpr expr = eyeExpr;
        if (expr == EyeExpr::Normal) {
            if (scared > 0.0f || puffAmt > 0.18f) expr = EyeExpr::Surprised;
            else if (reaction > 0.35f) expr = EyeExpr::Happy;
            else if (blink) expr = EyeExpr::Blink;
        }
        // Species #13 (Coral Puffer) naturally has smiling closed arcs in its artwork; keep them crisp for Blink/Happy.
        const bool skipSoftCover = (id == 13 && (expr == EyeExpr::Blink || expr == EyeExpr::Happy));
        const bool daintyEye = (sp.eye2U > 0.0f || id == 5 || id == 7 || id == 10 || id == 17 || id == 20);
        const float tHeadNap = (id == 17 && quirk != FishQuirk::TurtleTuck) ? napPose * 0.72f : 0.0f;
        const float headShiftX = (id == 17 && quirk == FishQuirk::TurtleTuck) ? (-3.6f * direction * size)
                               : (-2.0f * tHeadNap * direction * size);
        const float headShiftY = (id == 17 && quirk == FishQuirk::TurtleTuck) ? (1.2f * size)
                               : (0.8f * tHeadNap * size);
        const bool showBlush = (rosyBlush || expr == EyeExpr::Happy || giggleAmp > 0.05f) && size >= 0.75f;
        const bool softBlush = !showBlush && (size >= 0.84f) && (expr == EyeExpr::Normal || expr == EyeExpr::Starry);
        const auto mapLocalPoint = [&](float lx0, float ly0, int &ox, int &oy) {
            if (fabsf(effRoll) > 0.025f) {
                ox = drawX + int(lx0 * cosRoll - ly0 * sinRoll);
                oy = drawY + int(lx0 * sinRoll + ly0 * cosRoll);
            } else {
                ox = drawX + int(lx0);
                oy = drawY + int(ly0);
            }
        };
        const auto drawOneEye = [&](float eu, float ev, bool withBlush) {
            if (eu <= 0.0f) return;
            const float u = direction >= 0 ? eu : (1.0f - eu);
            const float lx0 = (u - 0.5f) * width + headShiftX;
            const float ly0 = (ev - 0.5f) * height + headShiftY + (u - 0.5f) * pitch * width;
            int ex = 0, ey = 0;
            mapLocalPoint(lx0, ly0, ex, ey);
            if (ex < 2 || ex >= W - 2 || ey < 27 || ey >= H - 2) return;
            if (withBlush && (showBlush || softBlush)) {
                int bx = 0, by = 0;
                mapLocalPoint(lx0 - direction * (daintyEye ? 1.5f : 2.5f), ly0 + (daintyEye ? 2.5f : 3.2f), bx, by);
                if (bx >= 2 && bx < W - 2 && by >= 27 && by < H - 2) {
                    blendEllipse(p, bx, by, daintyEye ? 2 : 3, 1, blushCol, showBlush ? 11u : 5u);
                }
            }
            if (expr == EyeExpr::Normal) {
                // Live eye-tracking pupil shift + double-glint chibi sparkle catchlights!
                if (gazeX != 0 || gazeY != 0) {
                    const int gx = ex + gazeX, gy = ey + gazeY;
                    if (gx >= 1 && gx < W - 1 && gy >= 27 && gy < H - 1) {
                        blendPixel(p[gy * W + gx], eyeInk, 11);
                        const int hx = ex + (gazeX > 0 ? 1 : 0);
                        const int hy = std::max(27, ey - 1 + (gazeY > 0 ? 1 : 0));
                        blendPixel(p[hy * W + hx], whiteCol, 14);
                    }
                } else if (size >= 0.84f && id != 13) {
                    // Subtle glossy chibi double-catchlight on bright close/mid fish eyes
                    if (ey - 1 >= 27 && ex - direction >= 1 && ex - direction < W - 1) {
                        blendPixel(p[(ey - 1) * W + (ex - direction)], whiteCol, 11);
                    }
                    if (size >= 0.96f && !daintyEye && ey + 1 < H - 1 && ex + direction >= 1 && ex + direction < W - 1) {
                        blendPixel(p[(ey + 1) * W + (ex + direction)], whiteCol, 7);
                    }
                }
                return;
            }
            if (skipSoftCover) return;
            const int r = daintyEye ? 1 : std::max(1, std::min(2, int(height * 0.075f)));
            if (expr == EyeExpr::Starry) {
                // Gleaming 4-point starry eye '✦' when spotting yummy food, star pellets, or wonder!
                blendEllipse(p, ex, ey, r + 1, r + 1, eyeInk, 12);
                p[ey * W + ex] = whiteCol;
                const int sr = daintyEye ? 1 : 2;
                for (int d = 1; d <= sr; ++d) {
                    const uint16_t sc = (d == 1) ? starGold : whiteCol;
                    if (ex - d >= 0) p[ey * W + (ex - d)] = sc;
                    if (ex + d < W) p[ey * W + (ex + d)] = sc;
                    if (ey - d >= 27) p[(ey - d) * W + ex] = sc;
                    if (ey + d < H) p[(ey + d) * W + ex] = sc;
                }
            } else if (expr == EyeExpr::Surprised) {
                for (int dy = -r; dy <= r; ++dy) {
                    for (int dx = -r; dx <= r; ++dx) {
                        if (dx * dx + dy * dy <= r * r + 1) {
                            const int px = ex + dx, py = ey + dy;
                            if (px >= 0 && px < W && py >= 27 && py < H) {
                                p[py * W + px] = (dx == 0 && dy == 0) ? eyeInk : whiteCol;
                            }
                        }
                    }
                }
                if (ey - r - 1 >= 27) blendPixel(p[(ey - r - 1) * W + ex], eyeInk, 12);
                if (ey + r + 1 < H) blendPixel(p[(ey + r + 1) * W + ex], eyeInk, 12);
            } else {
                const int mr = daintyEye ? 1 : (r + 1);
                for (int dy = -mr; dy <= mr; ++dy) {
                    for (int dx = -mr; dx <= mr; ++dx) {
                        if (dx * dx + dy * dy <= mr * mr + (daintyEye ? 1 : 0)) {
                            const int px = ex + dx, py = ey + dy;
                            if (px >= 0 && px < W && py >= 27 && py < H) {
                                const unsigned a = (!daintyEye && (std::abs(dx) == mr || std::abs(dy) == mr)) ? 10u : 15u;
                                blendPixel(p[py * W + px], skinCol, a);
                            }
                        }
                    }
                }
                const int half = daintyEye ? 1 : std::max(1, std::min(2, r));
                for (int dx = -half; dx <= half; ++dx) {
                    const int px = ex + dx;
                    const int curve = (expr == EyeExpr::Happy) ? (std::abs(dx) == half ? 1 : (dx == 0 ? -1 : 0))
                                    : (expr == EyeExpr::Sleepy) ? (std::abs(dx) == half ? 0 : 1)
                                    : (dx == 0 ? 1 : 0);
                    const int py = ey + curve;
                    if (px >= 0 && px < W && py >= 27 && py < H) {
                        blendPixel(p[py * W + px], eyeInk, 15);
                    }
                }
            }
        };
        drawOneEye(sp.eyeU, sp.eyeV, true);
        if (sp.eye2U > 0.0f) drawOneEye(sp.eye2U, sp.eye2V, true);
    }

    // 3-Stage Joyful Eating Mouth (plus dainty calm water-sip 'o' flicker!) rendered at exact calibrated (mouthU, mouthV)!
    if ((eatOpen > 0.14f || chewRem > 0.02f || sipRem > 0.01f) && fabsf(turnScaleX) > 0.55f) {
        const auto &sp = species[id];
        const float mu = direction >= 0 ? sp.mouthU : (1.0f - sp.mouthU);
        const float mHeadShiftX = (id == 17 && quirk == FishQuirk::TurtleTuck) ? (-3.6f * direction * size) : 0.0f;
        const float mHeadShiftY = (id == 17 && quirk == FishQuirk::TurtleTuck) ? (1.2f * size) : 0.0f;
        const int mx = left + int(mu * width + mHeadShiftX);
        const int my = top + int(sp.mouthV * height + mHeadShiftY + (mu - 0.5f) * pitch * width);
        if (mx >= 3 && mx < W - 3 && my >= 27 && my < H - 3) {
            const uint16_t mInk = applyTint(ink, rMap, gMap, bMap);
            const uint16_t mPink = applyTint(rgb(255, 162, 168), rMap, gMap, bMap);
            const uint16_t mLight = applyTint(rgb(255, 212, 206), rMap, gMap, bMap);
            if (eatOpen > 0.14f) {
                // Wide eager anticipation 'O' mouth growing from 1px -> 3px as fish closes in on pellet!
                const int mrX = eatOpen > 0.62f ? 3 : 2;
                const int mrY = eatOpen > 0.45f ? 3 : 2;
                blendEllipse(p, mx, my, mrX, mrY, mInk, 15);
                blendEllipse(p, mx, my, std::max(1, mrX - 1), std::max(1, mrY - 1), mPink, 15);
                if (mrX >= 3) p[my * W + mx] = mLight;
            } else if (chewRem > 0.02f) {
                // Rhythmic 3.5-cycle "munch-munch-munch" chewing + tiny satisfied blush wiggle!
                const float chewOsc = sinf(chewRem * 26.0f);
                if (chewOsc > 0.05f) {
                    const int openR = chewOsc > 0.55f ? 2 : 1;
                    blendEllipse(p, mx, my, openR + 1, openR, mInk, 14);
                    blendEllipse(p, mx, my, openR, std::max(1, openR - 1), mPink, 15);
                } else {
                    blendPixel(p[my * W + mx], mInk, 14);
                    blendPixel(p[my * W + mx - direction], mInk, 12);
                    blendPixel(p[(my - 1) * W + mx + direction], mInk, 10);
                }
            } else {
                // Gentle calm water-sip tiny pink 'o' flicker!
                blendEllipse(p, mx, my, 2, 1, mInk, 11);
                blendPixel(p[my * W + mx], mPink, 13);
            }
        }
    }
    if (isPuffer(id) && puffAmt > .18f) {
        // Adorable rosy blush cheeks (brighter coral-red during mega-charge!) & comical 'O' mouth!
        const bool mega = puffAmt > 1.05f;
        const int mouthX = drawX + direction * int(width * .32f);
        const int mouthY = drawY + int(height * .12f);
        const int cheekX = drawX + direction * int(width * .18f);
        const int cheekY = drawY + int(height * .10f);
        blendEllipse(p, cheekX, cheekY, mega ? 5 : 4, mega ? 3 : 2, mega ? rgb(255, 114, 134) : rgb(252, 152, 165), mega ? 13 : 11);
        ellipse(p, mouthX, mouthY, mega ? 3 : 2, mega ? 3 : 2, ink);
        ellipse(p, mouthX, mouthY, mega ? 2 : 1, mega ? 2 : 1, rgb(255, 224, 198));
    }
    if (id == 14) {
        // Starlight Jellyfish subtle golden starlight crown shimmer (new crayon sprite already has rosy cheeks!).
        const unsigned coreA = 4u + unsigned((0.5f + 0.5f * sinf(phase * 1.8f)) * 5.0f);
        blendEllipse(p, drawX, drawY - height / 4, 3, 2, rgb(255, 248, 186), coreA);
    } else if (id == 21) {
        // Ice Leafy Seadragon subtle frost-aurora crystalline sparkle near its dorsal leaf fronds!
        const unsigned aCore = 3u + unsigned((0.5f + 0.5f * sinf(phase * 1.8f)) * 4.0f);
        blendEllipse(p, drawX - direction * 3, drawY - 2, width / 3, height / 3, rgb(194, 240, 255), aCore);
    } else if (id == 18 && reaction > 0.4f) {
        // Yellow Boxfish adorable puckered kissy 'o' lips when blowing its 3 rapid bubbles!
        const int lx = drawX + direction * (width / 2 - 1), ly = drawY + 1;
        ellipse(p, lx, ly, 2, 2, ink);
        if (lx >= 0 && lx < W && ly >= 0 && ly < H) p[ly * W + lx] = rgb(255, 212, 192);
    } else if (!isPuffer(id) && (reaction > 0.35f || glassPeek)) {
        // Universal kawaii rosy blush glow on happy/petted reactions or curious close-to-glass peek!
        const int bx = drawX + direction * int(width * 0.22f);
        const int by = drawY + int(height * 0.08f);
        blendEllipse(p, bx, by, 2, 1, rgb(255, 156, 178), glassPeek ? 11 : 9);
    }
    if (id == 7 && (reaction > 0 || quirk == FishQuirk::NeonFlash)) {
        // Neon Tetra electric cyan & ruby shimmer racing along its stripes!
        const bool flashBit = (int(phase * 7.0f) & 1) == 0;
        const uint16_t neonCol = flashBit ? rgb(120, 248, 255) : rgb(255, 126, 148);
        blendEllipse(p, drawX, drawY, width / 2 + 2, height / 2 + 1, neonCol, 6);
    }
    if (id == 0 && reaction > 0) {
        const auto sparkle = rgb(255, 240, 164);
        for (int i = 0; i < 3; ++i) {
            const int sx = x + (i - 1) * 8;
            const int sy = drawY - height / 2 - 4 - (i % 2) * 3;
            line(p, sx - 2, sy, sx + 2, sy, sparkle);
            line(p, sx, sy - 2, sx, sy + 2, sparkle);
        }
    } else if (id == 1 && reaction > 0) {
        const auto dash = rgb(206, 245, 255);
        for (int i = 0; i < 3; ++i)
            line(p, x - direction * (width / 2 + 3 + i * 3), drawY - 3 + i * 3,
                 x - direction * (width / 2 + 7 + i * 3), drawY - 3 + i * 3, dash);
    } else if (id == 2 && reaction > 0 && quirk != FishQuirk::SulkyPout) {
        const auto flare = rgb(240, 206, 252);
        for (int i = 0; i < 5; ++i) {
            const int sy = drawY - height / 2 + i * 2;
            line(p, x - width / 2 - 2, sy, x - width / 2 - 5, sy - 2, flare);
            line(p, x + width / 2 + 2, sy, x + width / 2 + 5, sy - 2, flare);
        }
    } else if (id == 3 && reaction > 0) {
        for (int i = 0; i < 3; ++i) {
            const int drift = int(fmodf(phase * 1.7f + i * 4, 10));
            const int bx = x - direction * (width / 2 + 3 + i % 2 * 4);
            const int by = drawY - height / 3 - drift;
            drawBubble(p, bx, by, 2 + i % 2, 0.0f);
        }
    } else if (id == 4 && reaction > 0) {
        drawBubble(p, x + direction * (width / 2 + 4), drawY - 1, 3, 0.0f);
        drawBubble(p, x + direction * (width / 2 + 8), drawY - 6, 2, 0.0f);
    } else if (id == 5 && reaction > 0) {
        const auto sparkle = rgb(255, 232, 166);
        rect(p, x - width / 2 - 3, drawY - height / 2 - 4, 2, 2, sparkle);
        rect(p, x + width / 2 + 2, drawY - height / 2, 2, 2, sparkle);
    } else if (id == 8 && reaction > 0) {
        // Gentle luminous starlight aura & diamond sparkles for Angelfish (replaces harsh solid vertical lines!).
        const uint16_t shimmer = rgb(246, 254, 228);
        blendEllipse(p, drawX, drawY, width / 2 + 3, height / 2 + 2, shimmer, 3u);
        const int sx1 = clampf(float(drawX - width / 3), 2.0f, float(W - 4));
        const int sy1 = clampf(float(drawY - height / 2 - 2), 28.0f, float(H - 4));
        const int sx2 = clampf(float(drawX + width / 3), 2.0f, float(W - 4));
        const int sy2 = clampf(float(drawY + height / 2), 28.0f, float(H - 4));
        blendEllipse(p, sx1, sy1, 2, 2, shimmer, 12u);
        blendEllipse(p, sx2, sy2, 2, 1, shimmer, 11u);
    } else if ((id == 7 || id == 9) && reaction > 0) {
        const auto glint = rgb(248, 254, 224);
        for (int dot = 0; dot < 8; ++dot) {
            const float angle = dot * .785398f + phase * .25f;
            rect(p, x + int(cosf(angle) * (width * .58f)),
                 drawY + int(sinf(angle) * (height * .58f)), 2, 2, glint);
        }
    } else if (id == 10 && reaction > 0) {
        for (int i = 0; i < 3; ++i) {
            const int offset = int(fmodf(phase * 2 + i * 4, 10));
            drawBubble(p, x + direction * int(width * .12f) + (i - 1) * 4,
                       drawY - int(height * .42f) - offset, 2 + i % 2, 0.0f);
        }
    } else if (id == 11 && reaction > 0) {
        const auto flare = rgb(255, 232, 182);
        for (int ray = 0; ray < 10; ++ray) {
            const float angle = ray * .628319f;
            const int innerX = int(cosf(angle) * width * .44f);
            const int innerY = int(sinf(angle) * height * .40f);
            const int outerX = int(cosf(angle) * (width * .50f + 3));
            const int outerY = int(sinf(angle) * (height * .46f + 3));
            line(p, x + innerX, drawY + innerY, x + outerX, drawY + outerY, flare);
        }
    } else if (id == 14 && reaction > 0) {
        // Starlight Jellyfish shimmers with orbiting golden stars!
        for (int s = 0; s < 5; ++s) {
            const float a = s * 1.2566f + phase * 0.7f;
            const int sx = x + int(cosf(a) * (width * .62f));
            const int sy = drawY + int(sinf(a) * (height * .52f));
            rect(p, sx - 1, sy, 3, 1, rgb(255, 245, 178));
            rect(p, sx, sy - 1, 1, 3, rgb(255, 245, 178));
        }
    } else if (id == 15 && reaction > 0) {
        // Sakura Axolotl flutters soft blossom sparkles!
        for (int s = 0; s < 4; ++s) {
            const float a = s * 1.57f + phase * 0.6f;
            const int sx = x + int(cosf(a) * (width * .55f));
            const int sy = drawY - 4 + int(sinf(a) * (height * .48f));
            ellipse(p, sx, sy, 2, 2, rgb(255, 212, 224));
            if (sx >= 0 && sx < W && sy >= 0 && sy < H) p[sy * W + sx] = rgb(255, 250, 238);
        }
    } else if (id == 16 && reaction > 0) {
        // Dumbo Octopus rosy blush shimmer!
        blendEllipse(p, x, drawY, width / 2 + 3, height / 2 + 2, rgb(244, 186, 236), 4);
    } else if ((id == 17 || id == 18) && reaction > 0) {
        // Sea Turtle & Yellow Boxfish happy little front bubble stream!
        for (int i = 0; i < 3; ++i) {
            drawBubble(p, x + direction * (width / 2 + 3 + i * 4), drawY - 2 - i * 4, 2, 0.0f);
        }
    } else if (id == 19 && reaction > 0) {
        // Tancho Koi delicate golden ripple halo!
        blendEllipse(p, x, drawY, width / 2 + 5, height / 2 + 4, rgb(255, 232, 168), 4);
    } else if (id == 20 && reaction > 0) {
        // Smiling Beluga joyful blue-gold star sparkles!
        for (int s = 0; s < 4; ++s) {
            const float a = s * 1.57f + phase * 0.8f;
            const int sx = x + int(cosf(a) * (width * .56f));
            const int sy = drawY - 3 + int(sinf(a) * (height * .46f));
            rect(p, sx - 1, sy, 3, 1, rgb(216, 244, 255));
            rect(p, sx, sy - 1, 1, 3, rgb(255, 248, 210));
        }
    } else if (id == 21) {
        // Ice Sea Angel always carries a soft icy-pink bioluminescent halo!
        blendEllipse(p, x, drawY, width / 2 + 3, height / 2 + 3, rgb(198, 232, 255), reaction > 0 ? 5 : 2);
    }
    // Cute floating musical note on happy tap reactions (skipped when explicit FishMood icon is active).
    if (!hasMood && reaction > 0.3f && scared <= 0.0f && !isPuffer(id)) {
        const float age = clampf(2.6f - reaction, 0.0f, 2.3f);
        const int ny = std::max(10, drawY - height / 2 - 7 - int(age * 6.5f));
        const int nx = x + direction * 4 + int(sinf(age * 4.5f) * 3.0f);
        const unsigned alpha = static_cast<unsigned>(clampf((reaction - 0.3f) * 14.0f, 0.0f, 16.0f));
        drawMusicNote(p, nx, ny, rgb(255, 236, 148), alpha);
    }
    if (!hasMood && scared > 0) {
        const int markX = x - direction * int(width * .24f);
        const int markY = std::max(8, drawY - height / 2 - 7);
        drawExclamation(p, markX, markY);
    }
}

static void drawMiniCrown(uint16_t *p, int cx, int cy) {
    static constexpr const char *crown[7] = {
        ".o...o...o.",
        "o#o.o#o.o#o",
        "o##o###o##o",
        "o####*####o",
        "o#########o",
        ".ooooooooo.",
        "...........",
    };
    const int left = cx - 5, top = cy - 3;
    for (int r = 0; r < 6; ++r) {
        const int py = top + r;
        if (py < 0 || py >= H) continue;
        for (int c = 0; c < 11; ++c) {
            const int px = left + c;
            if (px < 0 || px >= W) continue;
            const char ch = crown[r][c];
            if (ch == '.') continue;
            p[py * W + px] = ch == 'o' ? rgb(39, 47, 78) : ch == '*' ? rgb(255, 248, 226) : rgb(255, 214, 96);
        }
    }
}

static void drawMiniSantaHat(uint16_t *p, int cx, int cy) {
    static constexpr const char *hat[8] = {
        "....ooo....",
        "...o##lo...",
        "..o###l#oo.",
        "..o####o*wo",
        ".o#####o*wo",
        "owwwwwwwwoo",
        "owwwwwwwwo.",
        ".oooooooo..",
    };
    const int left = cx - 5, top = cy - 5;
    for (int r = 0; r < 8; ++r) {
        const int py = top + r;
        if (py < 0 || py >= H) continue;
        for (int c = 0; c < 11; ++c) {
            const int px = left + c;
            if (px < 0 || px >= W) continue;
            const char ch = hat[r][c];
            if (ch == '.') continue;
            const uint16_t col = ch == 'o' ? rgb(46, 38, 66)
                               : ch == 'w' ? rgb(255, 250, 240)
                               : ch == '*' ? rgb(255, 255, 252)
                               : ch == 'l' ? rgb(252, 118, 112) : rgb(228, 60, 68);
            p[py * W + px] = col;
        }
    }
}

static void drawMiniPinkBow(uint16_t *p, int cx, int cy) {
    static constexpr const char *bow[6] = {
        ".ooo...ooo.",
        "o##lo.ol##o",
        "o###o*o###o",
        "o##lo.ol##o",
        ".ooo...ooo.",
        "...........",
    };
    const int left = cx - 5, top = cy - 3;
    for (int r = 0; r < 5; ++r) {
        const int py = top + r;
        if (py < 0 || py >= H) continue;
        for (int c = 0; c < 11; ++c) {
            const int px = left + c;
            if (px < 0 || px >= W) continue;
            const char ch = bow[r][c];
            if (ch == '.') continue;
            p[py * W + px] = ch == 'o' ? rgb(46, 38, 66)
                           : ch == '*' ? rgb(255, 246, 224)
                           : ch == 'l' ? rgb(255, 198, 222) : rgb(250, 128, 174);
        }
    }
}

static void drawMiniPirateHat(uint16_t *p, int cx, int cy) {
    static constexpr const char *hat[7] = {
        "...ooooo...",
        "..o#####o..",
        ".o###*###o.",
        "o##*#*#*##o",
        "ogggggggggo",
        ".ooooooooo.",
        "...........",
    };
    const int left = cx - 5, top = cy - 4;
    for (int r = 0; r < 6; ++r) {
        const int py = top + r;
        if (py < 0 || py >= H) continue;
        for (int c = 0; c < 11; ++c) {
            const int px = left + c;
            if (px < 0 || px >= W) continue;
            const char ch = hat[r][c];
            if (ch == '.') continue;
            p[py * W + px] = ch == 'o' ? rgb(26, 30, 48)
                           : ch == '*' ? rgb(252, 248, 236)
                           : ch == 'g' ? rgb(246, 204, 86) : rgb(56, 62, 92);
        }
    }
}

static void drawMiniSprout(uint16_t *p, int cx, int cy) {
    static constexpr const char *sp[7] = {
        ".ooo...ooo.",
        "o#l#o.o#l#o",
        "o###o.o###o",
        ".ooo.o.ooo.",
        "....oso....",
        "....oso....",
        ".....o.....",
    };
    const int left = cx - 5, top = cy - 5;
    for (int r = 0; r < 7; ++r) {
        const int py = top + r;
        if (py < 0 || py >= H) continue;
        for (int c = 0; c < 11; ++c) {
            const int px = left + c;
            if (px < 0 || px >= W) continue;
            const char ch = sp[r][c];
            if (ch == '.') continue;
            p[py * W + px] = ch == 'o' ? rgb(38, 62, 54)
                           : ch == 'l' ? rgb(198, 246, 148)
                           : ch == 's' ? rgb(98, 178, 92) : rgb(116, 212, 114);
        }
    }
}

static void drawFishHat(uint16_t *p, int cx, int cy, uint8_t style, bool isChristmas) {
    if (style == 4) return; // None
    if (style == 1) drawMiniPinkBow(p, cx, cy);
    else if (style == 2) drawMiniPirateHat(p, cx, cy);
    else if (style == 3) drawMiniSprout(p, cx, cy);
    else if (isChristmas) drawMiniSantaHat(p, cx, cy);
    else drawMiniCrown(p, cx, cy);
}

static void drawStarBadge(uint16_t *p, int cx, int cy, bool filled) {
    static constexpr const char *star[9] = {
        "....o....",
        "...o#o...",
        "ooo###ooo",
        "o#######o",
        ".o#####o.",
        "..o###o..",
        ".o##o##o.",
        ".oo...oo.",
        ".........",
    };
    const uint16_t fill = filled ? rgb(255, 212, 92) : rgb(214, 234, 236);
    const uint16_t outline = filled ? rgb(72, 62, 86) : rgb(134, 174, 184);
    drawGlyphBitmap(p, cx, cy, star, 8, 9, fill, outline, 16);
}

static void drawHeart(uint16_t *pixels, int cx, int cy, float size, unsigned opacity) {
    // Plump, cozy hand-drawn crayon heart with dark-berry outline, rosy highlight,
    // glossy cream specular crescent, and warm berry shading.
    static constexpr char sprite[15][18] = {
        "...oooo...oooo...",
        "..obbbbo.obbbbo..",
        ".ob**bbbobbbllbo.",
        "ob***bbbbbbblllbo",
        "ob**pppppppppllbo",
        "ob*pppppppppppbo.",
        "obppppppppppppbo.",
        ".obppppppppppdbo.",
        "..obppppppppdbo..",
        "...obppppppdbo...",
        "....obppppdbo....",
        ".....obppdbo.....",
        "......obdbo......",
        ".......obo.......",
        "........o........",
    };
    // Keep exact rgb(245, 103, 151) for 'p' so meal heart visuals & tests stay crisp.
    const uint16_t outline = rgb(58, 38, 72);
    const uint16_t pink    = rgb(245, 103, 151);
    const uint16_t blush   = rgb(252, 134, 170);
    const uint16_t peach   = rgb(255, 168, 186);
    const uint16_t shine   = rgb(255, 242, 246);
    const uint16_t shade   = rgb(214, 76, 124);
    const int width = std::max(1, int(17 * size + .5f));
    const int height = std::max(1, int(15 * size + .5f));
    const int left = cx - width / 2, top = cy - height / 2;
    for (int row = 0; row < height; ++row) {
        const int y = top + row;
        if (y < 0 || y >= H) continue;
        const int sr = row * 15 / height;
        for (int col = 0; col < width; ++col) {
            const int x = left + col;
            if (x < 0 || x >= W) continue;
            const char mark = sprite[sr][col * 17 / width];
            if (mark == '.') continue;
            uint16_t color = outline;
            if (mark == 'p') color = pink;
            else if (mark == 'b') color = blush;
            else if (mark == 'l') color = peach;
            else if (mark == '*') color = shine;
            else if (mark == 'd') color = shade;
            blendPixel(pixels[y * W + x], color, opacity);
        }
    }
}

static void drawMiniHeart(uint16_t *pixels, int cx, int cy, unsigned opacity) {
    static constexpr char mini[6][8] = {
        ".oo.oo.",
        "o*pobpo",
        "opppppo",
        ".oppdo.",
        "..odo..",
        "...o...",
    };
    const int left = cx - 3, top = cy - 3;
    for (int r = 0; r < 6; ++r) {
        const int y = top + r;
        if (y < 0 || y >= H) continue;
        for (int c = 0; c < 7; ++c) {
            const int x = left + c;
            if (x < 0 || x >= W) continue;
            const char m = mini[r][c];
            if (m == '.') continue;
            const uint16_t col = m == 'o' ? rgb(58, 38, 72) : m == '*' ? rgb(255, 242, 246)
                               : m == 'b' ? rgb(255, 168, 186) : m == 'd' ? rgb(214, 76, 124)
                               : rgb(252, 134, 170);
            blendPixel(pixels[y * W + x], col, opacity);
        }
    }
}

static void roundedCard(uint16_t *p, int x, int y, int w, int h, int radius, uint16_t color);

static void drawWeatherIcon(uint16_t *p, int cx, int cy, WeatherKind wk, bool night, uint16_t bgCol);
static void drawAsciiText(uint16_t *p, int x, int y, const char *s, uint16_t color, int scale);
static void drawLabel(uint16_t *p, int x, int y, const guide_text::Label &label, uint16_t color);
static int asciiTextWidth(const char *s, int scale);

// Soft translucent rounded capsule-stroke helper for our Minimalist Desk Big Clock (drawn behind fish!).
static void blendCapsuleH(uint16_t *p, int x0, int x1, int cy, int r, uint16_t col, unsigned alpha) {
    if (x0 > x1) std::swap(x0, x1);
    for (int dy = -r; dy <= r; ++dy) {
        const int sy = cy + dy;
        if (sy < 0 || sy >= H) continue;
        const int cap = int(sqrtf(float(std::max(0, r * r - dy * dy))) + 0.5f);
        const int lx = std::max(0, x0 - cap), rx = std::min(W - 1, x1 + cap);
        uint16_t *row = p + sy * W;
        for (int sx = lx; sx <= rx; ++sx) blendPixel(row[sx], col, alpha);
    }
}
static void blendCapsuleV(uint16_t *p, int cx, int y0, int y1, int r, uint16_t col, unsigned alpha) {
    if (y0 > y1) std::swap(y0, y1);
    for (int dy = -r; dy <= (y1 - y0) + r; ++dy) {
        const int sy = y0 + dy;
        if (sy < 0 || sy >= H) continue;
        int hw = r;
        if (dy < 0) hw = int(sqrtf(float(std::max(0, r * r - dy * dy))) + 0.5f);
        else if (dy > y1 - y0) {
            const int dd = dy - (y1 - y0);
            hw = int(sqrtf(float(std::max(0, r * r - dd * dd))) + 0.5f);
        }
        const int lx = std::max(0, cx - hw), rx = std::min(W - 1, cx + hw);
        uint16_t *row = p + sy * W;
        for (int sx = lx; sx <= rx; ++sx) blendPixel(row[sx], col, alpha);
    }
}
static void drawBigRoundedDigit(uint16_t *p, int x, int y, int digit, uint16_t fg, uint16_t sh, unsigned fgA, unsigned shA) {
    // 7-segment bitmask: bit0=top, bit1=topRight, bit2=botRight, bit3=bot, bit4=botLeft, bit5=topLeft, bit6=mid
    static constexpr uint8_t mask[11] = {
        0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x40 // 0..9, 10='-'
    };
    if (digit < 0 || digit > 10) return;
    const uint8_t m = mask[digit];
    constexpr int w = 22, h = 40, mid = 20, r = 2;
    const auto drawLayer = [&](int ox, int oy, uint16_t col, unsigned a) {
        if (m & 0x01) blendCapsuleH(p, x + ox + 3, x + ox + w - 3, y + oy + 2, r, col, a);
        if (m & 0x40) blendCapsuleH(p, x + ox + 3, x + ox + w - 3, y + oy + mid, r, col, a);
        if (m & 0x08) blendCapsuleH(p, x + ox + 3, x + ox + w - 3, y + oy + h - 2, r, col, a);
        if (m & 0x20) blendCapsuleV(p, x + ox + 2, y + oy + 4, y + oy + mid - 3, r, col, a);
        if (m & 0x02) blendCapsuleV(p, x + ox + w - 2, y + oy + 4, y + oy + mid - 3, r, col, a);
        if (m & 0x10) blendCapsuleV(p, x + ox + 2, y + oy + mid + 3, y + oy + h - 4, r, col, a);
        if (m & 0x04) blendCapsuleV(p, x + ox + w - 2, y + oy + mid + 3, y + oy + h - 4, r, col, a);
    };
    drawLayer(1, 2, sh, shA);
    drawLayer(0, 0, fg, fgA);
}
static void drawBigDeskClock(uint16_t *p, const Scene &scene, float night) {
    const int mins = scene.currentClockMinutes();
    const int d0 = mins >= 0 ? (mins / 60) / 10 : 10;
    const int d1 = mins >= 0 ? (mins / 60) % 10 : 10;
    const int d2 = mins >= 0 ? (mins % 60) / 10 : 10;
    const int d3 = mins >= 0 ? (mins % 60) % 10 : 10;
    const BigClockStyle sty = scene.bigClockStyle();
    // Eye-friendly low-blue-light Warm Amber bedside clock digits at night; crisp cream in daytime!
    const bool warmAmberNight = (night > 0.35f) || (sty == BigClockStyle::MinimalAmber);
    if (sty == BigClockStyle::MinimalAmber) {
        // Ultra-serene bedside minimal night glaze: eliminates glare in pitch-black bedrooms!
        const unsigned veilA = night > 0.35f ? 7u : 4u;
        const uint32_t vPack = packRgb565(rgb(14, 18, 28)) * veilA + 0x01004008u;
        const unsigned vInv = 16u - veilA;
        for (int y = 0; y < H; ++y) blendSpanFast(p + y * W, 0, W - 1, vPack, vInv);
    }
    const uint16_t fg = sty == BigClockStyle::MinimalAmber ? rgb(238, 174, 92)
                      : warmAmberNight ? rgb(255, 206, 134) : rgb(255, 253, 242);
    const uint16_t sh = warmAmberNight ? rgb(34, 20, 14) : rgb(42, 92, 114);
    const unsigned fgA = sty == BigClockStyle::MinimalAmber ? 9u : (warmAmberNight ? 9u : 11u);
    const unsigned shA = sty == BigClockStyle::MinimalAmber ? 4u : (warmAmberNight ? 5u : 4u);
    const int baseY = sty == BigClockStyle::FlipClock ? 49 : 48;
    const int x0 = 100; // Total width = 22+7+22+18+22+7+22 = 120 -> dead-center x=100..220!

    if (sty == BigClockStyle::AnalogDial) {
        // v12.0 Translucent Submerged Scandinavian Analog Dial (fish swim gracefully in front & behind!)
        const int cx = W / 2, cy = 104, rad = 50;
        const uint16_t dialTint = warmAmberNight ? rgb(32, 42, 66) : rgb(228, 250, 252);
        const uint16_t rimCol = warmAmberNight ? rgb(255, 206, 134) : rgb(255, 253, 242);
        const uint16_t secCol = rgb(252, 138, 122);
        blendEllipse(p, cx, cy, rad, rad, dialTint, warmAmberNight ? 4u : 3u);
        // Continuous silky-smooth luminous circular glass ring
        for (int a = 0; a < 180; ++a) {
            const float ang = float(a) * (6.2831853f / 180.0f);
            const int rx = cx + int(fastCos(ang) * float(rad) + 0.5f);
            const int ry = cy + int(fastSin(ang) * float(rad) + 0.5f);
            if (rx >= 1 && rx < W - 1 && ry >= 1 && ry < H - 1) {
                blendPixel(p[ry * W + rx], rimCol, 10u);
            }
        }
        // 12 pearlescent hour markers (cardinal 12/3/6/9 slightly larger!)
        for (int h = 0; h < 12; ++h) {
            const float ang = float(h) * (6.2831853f / 12.0f) - 1.5707963f;
            const bool card = (h % 3) == 0;
            const int mx = cx + int(fastCos(ang) * float(rad - 7) + 0.5f);
            const int my = cy + int(fastSin(ang) * float(rad - 7) + 0.5f);
            blendEllipse(p, mx, my, card ? 2 : 1, card ? 2 : 1, rimCol, card ? 14u : 9u);
        }
        const float curM = mins >= 0 ? float(mins % 60) : 0.0f;
        const float curH = mins >= 0 ? float((mins / 60) % 12) + curM / 60.0f : 10.15f;
        const float curS = fmodf(scene.time, 60.0f);
        auto drawHand = [&](float ang, float len, float tail, uint16_t col, bool thick) {
            const float ca = fastCos(ang), sa = fastSin(ang);
            const int x1 = cx - int(ca * tail + 0.5f), y1 = cy - int(sa * tail + 0.5f);
            const int x2 = cx + int(ca * len + 0.5f), y2 = cy + int(sa * len + 0.5f);
            line(p, x1 + 1, y1 + 1, x2 + 1, y2 + 1, sh);
            line(p, x1, y1, x2, y2, col);
            if (thick) {
                line(p, x1 + (fabsf(sa) > 0.5f ? 1 : 0), y1 + (fabsf(ca) > 0.5f ? 1 : 0),
                     x2 + (fabsf(sa) > 0.5f ? 1 : 0), y2 + (fabsf(ca) > 0.5f ? 1 : 0), col);
            }
        };
        const float hAng = curH * (6.2831853f / 12.0f) - 1.5707963f;
        const float mAng = (curM + curS / 60.0f) * (6.2831853f / 60.0f) - 1.5707963f;
        const float sAng = curS * (6.2831853f / 60.0f) - 1.5707963f;
        drawHand(hAng, 25.0f, 4.0f, rimCol, true);
        drawHand(mAng, 37.0f, 5.0f, rimCol, true);
        drawHand(sAng, 41.0f, 9.0f, secCol, false);
        ellipse(p, cx, cy, 3, 3, sh);
        ellipse(p, cx, cy, 2, 2, secCol);
        ellipse(p, cx, cy, 1, 1, rimCol);
    } else if (sty == BigClockStyle::FlipClock) {
        // Retro Storybook Split-Flap Desk Flip-Clock Cards ([H0 H1] : [M0 M1]) with 0.38s real split-flap fold!
        const uint16_t ink = night > 0.35f ? rgb(24, 34, 58) : rgb(39, 47, 78);
        const uint16_t cardBg = night > 0.35f ? rgb(40, 56, 86) : rgb(255, 249, 232);
        const uint16_t cardTop = night > 0.35f ? rgb(50, 68, 102) : rgb(255, 253, 242);
        const uint16_t flapShade = night > 0.35f ? rgb(28, 40, 64) : rgb(232, 222, 198);
        const uint16_t digitCol = night > 0.35f ? rgb(255, 206, 134) : rgb(39, 47, 78);
        const uint16_t digitSh = night > 0.35f ? rgb(18, 24, 42) : rgb(216, 208, 188);
        const float flipP = scene.clockFlipProgress();
        const int fromM = scene.clockFlipFromMinutes();
        const int o0 = fromM >= 0 ? (fromM / 60) / 10 : d0;
        const int o1 = fromM >= 0 ? (fromM / 60) % 10 : d1;
        const int o2 = fromM >= 0 ? (fromM % 60) / 10 : d2;
        const int o3 = fromM >= 0 ? (fromM % 60) % 10 : d3;
        const auto drawFlipTile = [&](int tx, int digL, int digR, bool rolling) {
            const uint32_t shPack = packRgb565(ink) * 4u + 0x01004008u;
            for (int yy = baseY - 3; yy < baseY + 51; ++yy) {
                blendSpanFast(p + yy * W, tx + 3, tx + 67, shPack, 12u);
            }
            roundedCard(p, tx, baseY - 6, 66, 54, 9, ink);
            roundedCard(p, tx + 2, baseY - 4, 62, 50, 7, cardBg);
            const uint32_t topPack = packRgb565(cardTop) * 8u + 0x01004008u;
            for (int yy = baseY - 3; yy < baseY + 20; ++yy) {
                blendSpanFast(p + yy * W, tx + 3, tx + 62, topPack, 8u);
            }
            drawBigRoundedDigit(p, tx + 7, baseY, digL, digitCol, digitSh, 15u, 4u);
            drawBigRoundedDigit(p, tx + 36, baseY, digR, digitCol, digitSh, 15u, 4u);
            const int midY = baseY + 21;
            // True 0.38s split-flap folding leaf sweep across the hinge when digit changes!
            if (rolling && flipP >= 0.0f && flipP < 1.0f) {
                if (flipP < 0.5f) {
                    const float c = cosf(flipP * 3.1415926f);
                    const int fh = std::max(2, int(23.0f * c + 0.5f));
                    roundedCard(p, tx + 3, midY - fh, 60, fh, 3, flapShade);
                    span(p, midY - fh, tx + 3, tx + 63, ink);
                } else {
                    const float s = sinf((flipP - 0.5f) * 3.1415926f);
                    const int fh = std::max(2, int(23.0f * s + 0.5f));
                    const uint32_t foldSh = packRgb565(ink) * 5u + 0x01004008u;
                    for (int yy = midY + 1; yy <= midY + fh && yy < H; ++yy) {
                        blendSpanFast(p + yy * W, tx + 3, tx + 62, foldSh, 11u);
                    }
                    span(p, midY + fh, tx + 3, tx + 63, ink);
                }
            }
            const uint32_t hPack = packRgb565(ink) * 9u + 0x01004008u;
            blendSpanFast(p + midY * W, tx + 2, tx + 63, hPack, 7u);
            rect(p, tx + 1, midY - 2, 3, 5, ink);
            rect(p, tx + 62, midY - 2, 3, 5, ink);
        };
        drawFlipTile(85, d0, d1, flipP >= 0.0f && (d0 != o0 || d1 != o1));
        drawFlipTile(169, d2, d3, flipP >= 0.0f && (d2 != o2 || d3 != o3));
        const float pulse = 0.55f + 0.45f * sinf(scene.time * 3.14159f);
        const unsigned cA = static_cast<unsigned>(clampf(pulse * 13.0f, 3.0f, 13.0f));
        blendEllipse(p, 160, baseY + 13, 2, 2, fg, cA);
        blendEllipse(p, 160, baseY + 27, 2, 2, fg, cA);
    } else {
        drawBigRoundedDigit(p, x0,      baseY, d0, fg, sh, fgA, shA);
        drawBigRoundedDigit(p, x0 + 29, baseY, d1, fg, sh, fgA, shA);
        const float pulse = 0.55f + 0.45f * sinf(scene.time * 3.14159f);
        const unsigned cA = static_cast<unsigned>(clampf(pulse * float(fgA), 2.0f, float(fgA)));
        blendEllipse(p, x0 + 61, baseY + 14, 2, 2, sh, shA);
        blendEllipse(p, x0 + 61, baseY + 28, 2, 2, sh, shA);
        blendEllipse(p, x0 + 60, baseY + 13, 2, 2, fg, cA);
        blendEllipse(p, x0 + 60, baseY + 27, 2, 2, fg, cA);
        drawBigRoundedDigit(p, x0 + 69, baseY, d2, fg, sh, fgA, shA);
        drawBigRoundedDigit(p, x0 + 98, baseY, d3, fg, sh, fgA, shA);
    }

    // Floating translucent sub-row: [Date]  [WeatherIcon] [Temp] cleanly centered!
    const auto date = scene.calendarDate();
    const bool hasTemp = scene.hasRealTemp();
    const WeatherKind wk = scene.liveWeatherKind();
    char dateBuf[12]{}, tempBuf[12]{};
    if (date.valid()) snprintf(dateBuf, sizeof(dateBuf), "%02u/%02u", unsigned(date.month), unsigned(date.day));
    if (hasTemp) snprintf(tempBuf, sizeof(tempBuf), "%d*C", int(scene.realTemperatureC()));
    if (dateBuf[0] || tempBuf[0]) {
        const int dw = dateBuf[0] ? asciiTextWidth(dateBuf, 1) : 0;
        const int tw = tempBuf[0] ? asciiTextWidth(tempBuf, 1) : 0;
        const int icW = (hasTemp && wk != WeatherKind::Unknown) ? 12 : 0;
        const int gap = (dw && (icW || tw)) ? 10 : 0;
        const int totalW = dw + gap + icW + tw;
        int sx = (W - totalW) / 2;
        const int sy = sty == BigClockStyle::AnalogDial ? 162
                     : (baseY + (sty == BigClockStyle::FlipClock ? 53 : 49));
        blendEllipse(p, W / 2, sy + 3, totalW / 2 + 12, 7, sh, 4);
        if (dw) {
            drawAsciiText(p, sx + 1, sy + 1, dateBuf, sh, 1);
            drawAsciiText(p, sx, sy, dateBuf, fg, 1);
            sx += dw + gap;
        }
        if (icW) {
            drawWeatherIcon(p, sx + 4, sy + 3, wk, warmAmberNight, sh);
            sx += icW;
        }
        if (tw) {
            drawAsciiText(p, sx + 1, sy + 1, tempBuf, sh, 1);
            drawAsciiText(p, sx, sy, tempBuf, fg, 1);
        }
    }
    // Compact translucent Pomodoro Focus / Sea-Break bar + crisp MM:SS readout in BigClock mode!
    const bool hasFocusBar = scene.pomodoroActive();
    const bool hasBreakBar = !hasFocusBar && scene.pomodoroInBreak();
    if (hasFocusBar || hasBreakBar) {
        const int barX = 104, barY = (sty == BigClockStyle::AnalogDial ? 173 : (baseY + 62)), barW = 112;
        const float rem = clampf(1.0f - (hasFocusBar ? scene.pomodoroProgress() : scene.pomodoroBreakProgress()), 0.0f, 1.0f);
        const uint16_t barCol = hasFocusBar ? rgb(255, 194, 174) : rgb(156, 236, 198);
        for (int dy = 0; dy < 4; ++dy) {
            for (int dx = 0; dx < barW; ++dx) {
                blendPixel(p[(barY + dy) * W + (barX + dx)], sh, 5);
            }
        }
        const int fillW = int(float(barW) * rem + 0.5f);
        for (int dy = 1; dy < 3; ++dy) {
            for (int dx = 0; dx < fillW; ++dx) {
                blendPixel(p[(barY + dy) * W + (barX + dx)], barCol, 13);
            }
        }
        const uint16_t sec = hasFocusBar ? scene.pomodoroRemainingSec() : scene.pomodoroBreakRemainingSec();
        char tLbl[20];
        snprintf(tLbl, sizeof(tLbl), "%s %02u:%02u", hasFocusBar ? "FOCUS" : "BREAK",
                 unsigned(sec / 60), unsigned(sec % 60));
        const int tw = asciiTextWidth(tLbl, 1);
        const int tx = (W - tw) / 2, ty = barY + 6;
        drawAsciiText(p, tx + 1, ty + 1, tLbl, sh, 1);
        drawAsciiText(p, tx, ty, tLbl, barCol, 1);
    }
    // Minimal pure-battery bedside capsule on BigClock so users on battery can glance at remaining charge!
    if (!scene.isUsbPoweredHint() && scene.batteryPercentHint() >= 0) {
        const int pct = int(scene.batteryPercentHint());
        char bTxt[8];
        snprintf(bTxt, sizeof(bTxt), "%d%%", pct);
        const int bw = 16 + 4 + asciiTextWidth(bTxt, 1);
        const int bx = (W - bw) / 2;
        const int by = sty == BigClockStyle::AnalogDial
                     ? ((hasFocusBar || hasBreakBar) ? 189 : 173)
                     : ((hasFocusBar || hasBreakBar) ? (baseY + 78) : (baseY + 63));
        const uint16_t bCol = pct <= 18 ? rgb(246, 128, 118)
                            : warmAmberNight ? rgb(255, 206, 134) : rgb(186, 244, 214);
        blendEllipse(p, W / 2, by + 3, bw / 2 + 8, 6, sh, 4);
        // Mini 14x7 translucent battery icon + terminal nub
        for (int x = bx; x < bx + 14; ++x) {
            blendPixel(p[by * W + x], bCol, 10);
            blendPixel(p[(by + 6) * W + x], bCol, 10);
        }
        for (int y = by + 1; y < by + 6; ++y) {
            blendPixel(p[y * W + bx], bCol, 10);
            blendPixel(p[y * W + (bx + 13)], bCol, 10);
        }
        blendPixel(p[(by + 2) * W + (bx + 14)], bCol, 10);
        blendPixel(p[(by + 3) * W + (bx + 14)], bCol, 10);
        blendPixel(p[(by + 4) * W + (bx + 14)], bCol, 10);
        const int fw = std::max(1, (10 * pct + 50) / 100);
        for (int y = by + 2; y <= by + 4; ++y) {
            for (int x = bx + 2; x < bx + 2 + fw; ++x) blendPixel(p[y * W + x], bCol, 12);
        }
        drawAsciiText(p, bx + 19, by + 1, bTxt, sh, 1);
        drawAsciiText(p, bx + 18, by, bTxt, bCol, 1);
    }
}

static AQ_IRAM void drawV4Sprite(uint16_t *p, const v4_sprites::Sprite &sp, int cx, int cy,
                         bool flipX, const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                         uint16_t tintCol = 0, unsigned tintMix16 = 0) {
    if (!p || !sp.pixels) return;
    const int w = sp.width, h = sp.height;
    const int left = cx - w / 2, top = cy - h / 2;
    const uint32_t tMul = tintMix16 ? (packRgb565(tintCol) * tintMix16 + 0x01004008u) : 0u;
    const unsigned tInv = 16u - tintMix16;
    for (int dy = 0; dy < h; ++dy) {
        const int sy = top + dy;
        if (sy < 26 || sy >= H) continue;
        const int dx0 = std::max(0, -left), dx1 = std::min(w, W - left);
        if (dx0 >= dx1) continue;
        const uint32_t *srcRow = sp.pixels + dy * w;
        uint16_t *dstRow = p + sy * W + left;
        const int step = flipX ? -1 : 1;
        int sx = flipX ? (w - 1 - dx0) : dx0;
        if (!rMap && tintMix16 == 0) {
            for (int dx = dx0; dx < dx1; ++dx, sx += step) {
                const uint32_t packed = srcRow[sx];
                if (packed < 0x10000u) continue;
                if ((packed & 0xF0000u) == 0xF0000u) { dstRow[dx] = uint16_t(packed); continue; }
                const unsigned alpha = (packed >> 16) & 15u;
                const unsigned a16 = alpha + (alpha >> 3);
                const uint32_t s = packRgb565(uint16_t(packed));
                const uint32_t d = packRgb565(dstRow[dx]);
                const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
                dstRow[dx] = uint16_t(res | (res >> 16));
            }
        } else {
            for (int dx = dx0; dx < dx1; ++dx, sx += step) {
                const uint32_t packed = srcRow[sx];
                if (packed < 0x10000u) continue;
                const unsigned alpha = (packed >> 16) & 15u;
                uint16_t src = uint16_t(packed);
                if (rMap) {
                    src = uint16_t((rMap[(src >> 11) & 31u] << 11) |
                                   (gMap[(src >> 5) & 63u] << 5) |
                                   bMap[src & 31u]);
                }
                if (tintMix16 > 0) {
                    const bool darkOutline = ((src >> 11) < 10u && ((src >> 5) & 63u) < 20u && (src & 31u) < 14u);
                    if (!darkOutline) {
                        const uint32_t m = ((packRgb565(src) * tInv + tMul) >> 4) & 0x07E0F81Fu;
                        src = uint16_t(m | (m >> 16));
                    }
                }
                if (alpha == 15u) { dstRow[dx] = src; continue; }
                const unsigned a16 = alpha + (alpha >> 3);
                const uint32_t s = packRgb565(src);
                const uint32_t d = packRgb565(dstRow[dx]);
                const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
                dstRow[dx] = uint16_t(res | (res >> 16));
            }
        }
    }
}

// 90-degree rotated sprite blit for wall-clinging Golden Mystery Snail (rotMode: 0=LeftUp, 1=LeftDown, 2=RightUp, 3=RightDown).
static void drawV4SpriteWall(uint16_t *p, const v4_sprites::Sprite &sp, int cx, int cy,
                             uint8_t rotMode, const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap) {
    if (!p || !sp.pixels) return;
    const int sw = sp.width, sh = sp.height;
    const int outW = sh, outH = sw;
    const int left = cx - outW / 2, top = cy - outH / 2;
    for (int oy = 0; oy < outH; ++oy) {
        const int py = top + oy;
        if (py < 26 || py >= H) continue;
        uint16_t *dstRow = p + py * W;
        for (int ox = 0; ox < outW; ++ox) {
            const int px = left + ox;
            if (px < 0 || px >= W) continue;
            int sx = 0, sy = 0;
            if (rotMode == 0) { sx = sw - 1 - oy; sy = sh - 1 - ox; }
            else if (rotMode == 1) { sx = oy; sy = sh - 1 - ox; }
            else if (rotMode == 2) { sx = sw - 1 - oy; sy = ox; }
            else { sx = oy; sy = ox; }
            const uint32_t packed = sp.pixels[sy * sw + sx];
            if (packed < 0x10000u) continue;
            const unsigned alpha = (packed >> 16) & 15u;
            uint16_t src = uint16_t(packed);
            if (rMap) {
                src = uint16_t((rMap[(src >> 11) & 31u] << 11) |
                               (gMap[(src >> 5) & 63u] << 5) |
                               bMap[src & 31u]);
            }
            if (alpha == 15u) { dstRow[px] = src; continue; }
            const unsigned a16 = alpha + (alpha >> 3);
            const uint32_t s = packRgb565(src);
            const uint32_t d = packRgb565(dstRow[px]);
            const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
            dstRow[px] = uint16_t(res | (res >> 16));
        }
    }
}

static AQ_IRAM void drawV4SpriteAnchored(uint16_t *p, const v4_sprites::Sprite &sp, int cx, int bottomY,
                                 bool flipX, const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap,
                                 float swayTip = 0.0f, float waveAmp = 0.0f, float wavePhase = 0.0f,
                                 int maxBottomY = H, int squashY = 0) {
    if (!p || !sp.pixels) return;
    const int w = sp.width, h = sp.height;
    const int dstH = std::max(4, h + squashY);
    const int top = bottomY - dstH;
    const float invH = 1.0f / float(std::max(1, dstH - 1));
    for (int dy = 0; dy < dstH; ++dy) {
        const int sy = top + dy;
        if (sy < 20 || sy >= H || sy > maxBottomY) continue;
        const int srcY = std::min(h - 1, (dy * h) / dstH);
        const float bend = 1.0f - float(dy) * invH; // 0 at root, 1 at top tip
        const float quad = bend * bend;
        const int rowShift = int(roundf(swayTip * quad + waveAmp * bend * fastSin(wavePhase + bend * 2.8f)));
        const int left = cx - w / 2 + rowShift;
        const int dx0 = std::max(0, -left), dx1 = std::min(w, W - left);
        if (dx0 >= dx1) continue;
        const uint32_t *srcRow = sp.pixels + srcY * w;
        uint16_t *dstRow = p + sy * W + left;
        const int step = flipX ? -1 : 1;
        int sx = flipX ? (w - 1 - dx0) : dx0;
        if (!rMap) {
            for (int dx = dx0; dx < dx1; ++dx, sx += step) {
                const uint32_t packed = srcRow[sx];
                if (packed < 0x10000u) continue;
                if ((packed & 0xF0000u) == 0xF0000u) { dstRow[dx] = uint16_t(packed); continue; }
                const unsigned alpha = (packed >> 16) & 15u;
                const unsigned a16 = alpha + (alpha >> 3);
                const uint32_t s = packRgb565(uint16_t(packed));
                const uint32_t d = packRgb565(dstRow[dx]);
                const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
                dstRow[dx] = uint16_t(res | (res >> 16));
            }
        } else {
            for (int dx = dx0; dx < dx1; ++dx, sx += step) {
                const uint32_t packed = srcRow[sx];
                if (packed < 0x10000u) continue;
                const unsigned alpha = (packed >> 16) & 15u;
                const uint16_t raw = uint16_t(packed);
                const uint16_t src = uint16_t((rMap[(raw >> 11) & 31u] << 11) |
                                              (gMap[(raw >> 5) & 63u] << 5) |
                                              bMap[raw & 31u]);
                if (alpha == 15u) { dstRow[dx] = src; continue; }
                const unsigned a16 = alpha + (alpha >> 3);
                const uint32_t s = packRgb565(src);
                const uint32_t d = packRgb565(dstRow[dx]);
                const uint32_t res = ((s * a16 + d * (16u - a16) + 0x01004008u) >> 4) & 0x07E0F81Fu;
                dstRow[dx] = uint16_t(res | (res >> 16));
            }
        }
    }
}

static void drawLanternfish(uint16_t *p, int cx, int cy, int dir, float phase,
                            uint8_t bulbColor, float pulseAmt, float night,
                            const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr) {
    const uint16_t bulbCol = bulbColor == 1 ? rgb(255, 166, 214)
                           : bulbColor == 2 ? rgb(136, 240, 255)
                           : rgb(255, 224, 118);
    const uint16_t bulbCore = rgb(255, 254, 240);
    const int bob = int(fastSin(phase * 1.4f) * 2.0f);
    const int y = cy + bob;
    // Tip of dangling forehead lantern bulb in the 50x36 crayon sprite (~+20px front, -6px up)!
    const int bx = cx + dir * 20;
    const int by = y - 6;
    const float glowScale = 1.0f + pulseAmt * 0.40f;
    // Multi-step feathered bioluminescent deep-sea radial glow (no harsh circular banding!)
    const unsigned nBoost = night > 0.3f ? 1u : 0u;
    blendEllipse(p, bx, by, int(35.0f * glowScale), int(30.0f * glowScale), bulbCol, 1u);
    blendEllipse(p, bx, by, int(26.0f * glowScale), int(22.0f * glowScale), bulbCol, 1u + nBoost);
    blendEllipse(p, bx, by, int(18.0f * glowScale), int(16.0f * glowScale), bulbCol, 2u + nBoost);
    blendEllipse(p, bx, by, int(12.0f * glowScale), int(11.0f * glowScale), bulbCol, 3u);
    blendEllipse(p, bx, by, int(7.0f * glowScale),  int(7.0f * glowScale),  bulbCore, 3u);
    // Hand-painted storybook crayon baby lanternfish sprite!
    drawV4Sprite(p, v4_sprites::lanternfish, cx, y, dir < 0, rMap, gMap, bMap);
    // Soft glowing teardrop bulb + gentle twinkling firefly motes orbiting the lantern!
    blendEllipse(p, bx, by, 4, 5, bulbCol, bulbColor == 0 ? 7u : 11u);
    blendEllipse(p, bx, by, 2, 2, bulbCore, 12u);
    for (int m = 0; m < 3; ++m) {
        const float ang = phase * (1.5f + m * 0.4f) + m * 2.1f;
        const int mx = bx + int(fastCos(ang) * (9.0f + m * 4.5f));
        const int my = by + int(fastSin(ang) * (7.0f + m * 3.5f));
        const unsigned ma = 4u + unsigned((0.5f + 0.5f * fastSin(phase * 3.8f + m * 1.9f)) * 7.0f);
        if (mx >= 2 && mx < W - 2 && my >= 28 && my < H - 4) {
            blendPixel(p[my * W + mx], bulbCore, ma);
            if (ma >= 8u) blendPixel(p[my * W + mx + 1], bulbCol, ma / 2);
        }
    }
}

static void drawTreasureChest(uint16_t *p, int cx, int cy, bool open, float time, float night,
                              const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr) {
    const uint16_t gold = rgb(248, 206, 86);
    const uint16_t goldHi = rgb(255, 244, 176);
    // Soft sand shadow under chest
    blendEllipse(p, cx, cy + 4, 15, 3, rgb(104, 92, 80), 6);
    const int hop = open ? -int(fabsf(fastSin(time * 6.0f)) * 1.6f) : 0;
    if (open) {
        // Warm golden treasure aura spilling out around the open chest!
        const float pulse = 0.78f + 0.22f * fastSin(time * 5.8f);
        blendEllipse(p, cx, cy - 11, 24, 17, gold, unsigned(5.0f * pulse));
        blendEllipse(p, cx, cy - 10, 13, 10, goldHi, unsigned(7.0f * pulse));
    }
    // Hand-painted storybook crayon sunken treasure chest sprite!
    drawV4Sprite(p, v4_sprites::treasure_chest, cx, cy - 8 + hop, false, rMap, gMap, bMap);
    if (open) {
        // Sparkling floating gold coin glints hovering right above the chest rim!
        for (int k = 0; k < 3; ++k) {
            const int gx = cx - 7 + k * 7 + int(fastSin(time * 4.5f + k * 2.1f) * 2.0f);
            const int gy = cy - 18 - int(fmodf(time * 12.0f + k * 5.0f, 12.0f));
            if (gx >= 2 && gx < W - 2 && gy >= 28 && gy < H - 2) {
                ellipse(p, gx, gy, 2, 2, (k == 1) ? rgb(255, 148, 184) : gold);
                p[gy * W + gx] = goldHi;
            }
        }
    } else if (night < 0.7f) {
        // Tiny aqua shimmer along the cracked lid where oxygen bubbles escape
        blendEllipse(p, cx, cy - 11, 6, 2, rgb(216, 250, 255), 4);
    }
}

static void drawSpiralShell(uint16_t *p, int cx, int cy, uint8_t style, int dir, float night,
                            const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr) {
    (void)night;
    const uint16_t tintC = style == 1 ? rgb(255, 168, 206) : rgb(255, 224, 114);
    const unsigned tintM = style == 0 ? 0u : (style == 1 ? 5u : 6u);
    blendEllipse(p, cx, cy + 2, 11, 2, rgb(104, 92, 80), 4);
    drawV4Sprite(p, v4_sprites::hermit_shell_empty, cx, cy - 6, dir < 0, rMap, gMap, bMap, tintC, tintM);
}

static void drawHermitCrab(uint16_t *p, int cx, int cy, int dir, uint8_t shellStyle,
                           bool hiding, bool dancing, float time, float night,
                           const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr,
                           float hideRem = 0.0f) {
    (void)night;
    const int hop = dancing ? -int(fabsf(fastSin(time * 12.0f)) * 4.5f)
                  : (!hiding ? -int(fabsf(fastSin(time * 7.5f)) * 1.4f) : 0);
    const int y = cy + hop;
    const uint16_t tintC = shellStyle == 1 ? rgb(255, 168, 206) : rgb(255, 224, 114);
    const unsigned tintM = shellStyle == 0 ? 0u : (shellStyle == 1 ? 5u : 6u);
    if (hiding) {
        // Hand-painted storybook crayon shell with the shy baby crab tucked snugly inside!
        const int shiver = (hideRem > 3.15f) ? int(roundf(fastSin(time * 42.0f))) : 0;
        const int sx = cx - dir * 2 + shiver;
        blendEllipse(p, sx, cy + 2, 11, 2, rgb(104, 92, 80), 5);
        drawV4Sprite(p, v4_sprites::hermit_crab_tucked, sx, y - 7, dir < 0, rMap, gMap, bMap, tintC, tintM);
        // After the initial startled tuck, shyly peek out with two glossy blinking eyes!
        const bool blink = fmodf(time + 0.35f, 1.75f) < 0.14f;
        if (hideRem <= 3.15f && !blink) {
            const uint16_t pupil = night > 0.45f ? rgb(34, 22, 30) : rgb(52, 30, 34);
            const uint16_t glint = night > 0.45f ? rgb(212, 224, 236) : rgb(255, 250, 240);
            const int ey = y - 4;
            const int exs[2] = {sx + dir * 6, sx + dir * 9};
            for (int k = 0; k < 2; ++k) {
                const int ex = exs[k];
                if (ex >= 1 && ex < W - 1 && ey >= 28 && ey < H - 2) {
                    p[ey * W + ex] = glint;
                    p[ey * W + ex + dir] = pupil;
                    p[(ey + 1) * W + ex] = pupil;
                    p[(ey + 1) * W + ex + dir] = pupil;
                }
            }
        }
        return;
    }
    blendEllipse(p, cx, cy + 2, 12, 2, rgb(104, 92, 80), 5);
    // Hand-painted storybook crayon baby hermit crab (with gentle rose/gold tint for swapped shell styles 1 & 2!)
    drawV4Sprite(p, v4_sprites::hermit_crab, cx, y - 8, dir < 0, rMap, gMap, bMap, tintC, tintM);
}

static void drawShootingStar(uint16_t *p, float sx, float sy, float vx, float vy, float frac) {
    const float env = frac < 0.15f ? (frac / 0.15f)
                    : frac > 0.72f ? clampf((1.0f - frac) / 0.28f, 0.0f, 1.0f) : 1.0f;
    if (env <= 0.02f) return;
    const uint16_t tailCol = rgb(196, 240, 255);
    const uint16_t goldCol = rgb(255, 244, 182);
    const uint16_t headCol = rgb(255, 255, 246);
    const float invLen = 1.0f / std::max(1.0f, sqrtf(vx * vx + vy * vy));
    const float ux = vx * invLen, uy = vy * invLen;
    // Silky luminous meteor tail (strictly y >= 8 so y=0 invariant stays untouched!)
    for (int s = 0; s < 32; ++s) {
        const int px = int(sx - ux * float(s) * 1.4f);
        const int py = int(sy - uy * float(s) * 1.4f);
        if (px < 1 || px >= W - 1 || py < 8 || py >= H - 2) continue;
        const unsigned a = static_cast<unsigned>(clampf((1.0f - float(s) / 32.0f) * 14.0f * env, 1.0f, 14.0f));
        const uint16_t col = s < 8 ? goldCol : tailCol;
        blendPixel(p[py * W + px], col, a);
        if (s < 14) blendPixel(p[(py + 1) * W + px], col, a / 2);
    }
    const int hx = int(sx), hy = int(sy);
    if (hx >= 4 && hx < W - 4 && hy >= 10 && hy < H - 4) {
        blendEllipse(p, hx, hy, 5, 5, goldCol, static_cast<unsigned>(clampf(env * 7.0f, 1.0f, 7.0f)));
        ellipse(p, hx, hy, 2, 2, headCol);
        for (int d = -4; d <= 4; ++d) {
            blendPixel(p[hy * W + hx + d], headCol, static_cast<unsigned>(clampf(env * 12.0f, 1.0f, 12.0f)));
            blendPixel(p[(hy + d) * W + hx], headCol, static_cast<unsigned>(clampf(env * 12.0f, 1.0f, 12.0f)));
        }
    }
}

static void drawSeasonDecorations(uint16_t *p, uint8_t season, float ambientTime, float slosh, float night,
                                  const uint8_t *rMap = nullptr, const uint8_t *gMap = nullptr, const uint8_t *bMap = nullptr) {
    if (season == 255) return;
    if (season == 0) {
        // Spring (Mar-May): tender crayon duckweed leaves bobbing gently along the surface!
        const uint16_t ink = night > 0.45f ? rgb(34, 58, 66) : rgb(48, 86, 72);
        const uint16_t leaf = night > 0.45f ? rgb(86, 152, 118) : rgb(126, 214, 128);
        const uint16_t leafHi = night > 0.45f ? rgb(126, 186, 148) : rgb(198, 248, 166);
        for (int i = 0; i < 5; ++i) {
            const int dx = 42 + i * 58 + int(fastSin(ambientTime * 1.1f + i * 1.8f) * 6.0f + slosh * 0.4f);
            const int dy = 29 + int(fastSin(ambientTime * 2.2f + i * 1.3f) * 1.2f);
            if (dx >= 8 && dx < W - 8) {
                blendEllipse(p, dx + 1, dy + 2, 5, 2, rgb(32, 72, 88), 3);
                ellipse(p, dx, dy, 5, 2, ink);
                ellipse(p, dx, dy, 4, 1, leaf);
                ellipse(p, dx + 4, dy + 1, 3, 2, ink);
                ellipse(p, dx + 4, dy + 1, 2, 1, leafHi);
            }
        }
    } else if (season == 1) {
        // Summer (Jun-Aug): hand-painted storybook crayon floating Water Lily Pads with blooming pink lotus!
        const int xs[2] = {88, 198};
        for (int i = 0; i < 2; ++i) {
            const int lx = xs[i] + int(fastSin(ambientTime * 0.9f + i * 2.3f) * 5.0f + slosh * 0.45f);
            const int ly = 36 + int(fastSin(ambientTime * 2.0f + i * 1.7f) * 1.2f);
            blendEllipse(p, lx, ly + 4, 14, 3, rgb(28, 68, 86), 4);
            drawV4SpriteAnchored(p, v4_sprites::lilypad_lotus, lx, ly + 5, i == 0, rMap, gMap, bMap);
        }
    } else if (season == 2) {
        // Autumn (Sep-Nov): 3 warm amber-crimson drifting maple leaves spinning softly underwater!
        const uint16_t mA = night > 0.45f ? rgb(174, 86, 62) : rgb(238, 118, 66);
        const uint16_t mB = night > 0.45f ? rgb(196, 128, 66) : rgb(248, 176, 78);
        for (int i = 0; i < 3; ++i) {
            const float cyc = fmodf(ambientTime * (0.036f + i * 0.008f) + i * 0.34f, 1.0f);
            const int mx = (54 + i * 96 + int(fastSin(ambientTime * 1.4f + i * 2.2f) * 18.0f + slosh * 0.5f) + W) % (W - 24) + 12;
            const int my = 30 + int(cyc * 150.0f);
            const uint16_t col = (i & 1) ? mB : mA;
            const int tilt = int(fastSin(ambientTime * 3.1f + i * 1.9f) * 2.0f);
            ellipse(p, mx, my, 4, 2, col);
            ellipse(p, mx + tilt, my - 2, 2, 2, col);
            if (mx >= 2 && mx < W - 2 && my + 2 < H) p[(my + 2) * W + mx - tilt / 2] = rgb(146, 78, 46);
        }
    } else if (season == 3) {
        // Winter (Dec-Feb): Delicate translucent frost crystals etched softly in the bottom glass corners!
        const uint16_t frost = rgb(228, 248, 255);
        for (int side = 0; side < 2; ++side) {
            const int bx = side == 0 ? 4 : W - 5;
            const int dir = side == 0 ? 1 : -1;
            const int by = H - 5;
            for (int r = 0; r < 18; ++r) {
                const unsigned a = static_cast<unsigned>(clampf((18 - r) * 0.45f, 1.0f, 7.0f));
                const int px = bx + dir * r;
                const int py = by - r;
                if (px >= 1 && px < W - 1 && py >= 28 && py < H - 1) {
                    blendPixel(p[py * W + px], frost, a);
                    if ((r % 4) == 0 && r > 2) {
                        blendPixel(p[(py - 2) * W + px], frost, a);
                        blendPixel(p[py * W + px + dir * 2], frost, a);
                    }
                }
            }
            blendEllipse(p, bx + dir * 4, by - 4, 12, 9, frost, 2);
        }
    }
}

void Scene::draw(uint16_t *p, bool includeHearts) const {
    if (!p) return;
    const float night = 1.0f - daylight;
    const float warm = std::max(warmGlow * (1.0f - quietBlend), sunriseGlow * 0.85f);
    const uint8_t themeId = static_cast<uint8_t>(tankTheme);
    const float thR = tankTheme == TankTheme::Sakura ? 1.13f
                    : tankTheme == TankTheme::Aurora ? 0.76f
                    : tankTheme == TankTheme::Amber  ? 1.18f : 1.0f;
    const float thG = tankTheme == TankTheme::Sakura ? 0.94f
                    : tankTheme == TankTheme::Aurora ? 1.05f
                    : tankTheme == TankTheme::Amber  ? 0.99f : 1.0f;
    const float thB = tankTheme == TankTheme::Sakura ? 1.04f
                    : tankTheme == TankTheme::Aurora ? 1.18f
                    : tankTheme == TankTheme::Amber  ? 0.74f : 1.0f;
    const float thRAdd = tankTheme == TankTheme::Sakura ? 2.4f
                       : tankTheme == TankTheme::Amber  ? 2.8f : 0.0f;
    const float thBAdd = tankTheme == TankTheme::Aurora ? 2.2f
                       : tankTheme == TankTheme::Sakura ? 0.8f : 0.0f;
    const auto sceneColor = [night, warm, thR, thG, thB](int red, int green, int blue) {
        const float rScale = (1.0f - .68f * night) * (1.0f + .22f * warm) * thR;
        const float gScale = (1.0f - .52f * night) * (1.0f - .03f * warm) * thG;
        const float bScale = (1.0f - .28f * night) * (1.0f - .24f * warm) * thB;
        return rgb(std::min(255, int(red * rScale)),
                   std::min(255, int(green * gScale)),
                   std::min(255, int(blue * bScale)));
    };
    const int farPx = int(parallaxX * 9.5f);
    const int farPy = int(parallaxY * 3.0f);
    const uint16_t farReefCol = tankTheme == TankTheme::Sakura ? sceneColor(142, 146, 186)
                              : tankTheme == TankTheme::Aurora ? sceneColor(62, 118, 154)
                              : tankTheme == TankTheme::Amber  ? sceneColor(164, 124, 98)
                              : sceneColor(72, 148, 178);
    // Helper: row-major distant reef dunes renderer (fast contiguous scanlines, also pre-baked into bgCache when flat!).
    const auto drawFarReefDunes = [&](uint16_t *dst, int offX, int offY) {
        uint8_t crestArr[160], ridgeArr[160];
        int minY = 200;
        for (int ci = 0; ci < 160; ++ci) {
            const float wx = float(ci * 2 - offX);
            const float h1 = fastSin(wx * 0.019f + 0.6f) * 14.0f + fastSin(wx * 0.043f + 2.1f) * 7.0f;
            const float h2 = fastSin(wx * 0.027f + 3.4f) * 10.0f;
            const int cY = std::max(148, std::min(198, int(178.0f + h1 + float(offY))));
            const int rY = std::max(158, std::min(200, int(187.0f + h2 + float(offY))));
            crestArr[ci] = static_cast<uint8_t>(cY);
            ridgeArr[ci] = static_cast<uint8_t>(rY);
            if (cY < minY) minY = cY;
        }
        const uint32_t pack3 = packRgb565(farReefCol) * 3u + 0x01004008u;
        const uint32_t pack2 = packRgb565(farReefCol) * 2u + 0x01004008u;
        for (int y = minY; y < 201; ++y) {
            uint16_t *row = dst + y * W;
            int ci = 0;
            while (ci < 160) {
                const uint8_t lvl = (y >= ridgeArr[ci]) ? 2u : (y >= crestArr[ci] ? 1u : 0u);
                const int start = ci++;
                while (ci < 160) {
                    const uint8_t nl = (y >= ridgeArr[ci]) ? 2u : (y >= crestArr[ci] ? 1u : 0u);
                    if (nl != lvl) break;
                    ++ci;
                }
                if (lvl > 0u) {
                    blendSpanFast(row, start * 2, ci * 2 - 1, lvl == 2u ? pack3 : pack2, lvl == 2u ? 13u : 14u);
                }
            }
        }
    };
    // Helper: bake static flat-pose background accents (far reef dunes, 3D interior box seams, ultra-clear glass edges, cloudy veil) into bgCache!
    const auto drawStaticGlassAccents = [&](uint16_t *dst) {
        const uint16_t seamHi = night > 0.45f ? rgb(126, 184, 218) : rgb(228, 252, 255);
        const uint16_t seamSh = night > 0.45f ? rgb(24, 46, 82) : sceneColor(74, 144, 174);
        const unsigned hiA = night > 0.45f ? 2u : 3u;
        const int backL = 26, backR = W - 27, backFloorY = 197;
        for (int y = 34; y < backFloorY; ++y) {
            const unsigned ya = (y < 48) ? std::max(1u, hiA * unsigned(y - 34) / 14u) : hiA;
            blendPixel(dst[y * W + backL], seamHi, ya);
            if (y >= 44) blendPixel(dst[y * W + backL - 1], seamSh, 1u);
            blendPixel(dst[y * W + backR], seamHi, ya);
            if (y >= 44) blendPixel(dst[y * W + backR + 1], seamSh, 1u);
        }
        const int floorSpan = (H - 1) - backFloorY;
        for (int dy = 0; dy <= floorSpan; ++dy) {
            const int sy = backFloorY + dy;
            if (sy >= H) break;
            const int lx = backL - (backL * dy) / floorSpan;
            const int rx = backR + ((W - 1 - backR) * dy) / floorSpan;
            blendPixel(dst[sy * W + lx], seamHi, 2u);
            blendPixel(dst[sy * W + rx], seamHi, 2u);
        }
        const uint16_t glassLeft = night > 0.5f ? rgb(146, 198, 224) : rgb(232, 252, 255);
        const uint16_t glassRight = night > 0.5f ? rgb(118, 178, 206) : rgb(198, 244, 242);
        const unsigned e0 = night > 0.5f ? 3u : 6u;
        const unsigned e1 = night > 0.5f ? 2u : 3u;
        for (int y = 26; y < H; ++y) {
            uint16_t *row = dst + y * W;
            blendPixel(row[0], glassLeft, e0);
            blendPixel(row[1], glassLeft, e1);
            blendPixel(row[2], glassLeft, 1u);
            blendPixel(row[W - 1], glassRight, e0 > 1 ? e0 - 1 : 1);
            blendPixel(row[W - 2], glassRight, e1);
            blendPixel(row[W - 3], glassRight, 1u);
        }
        if (tankTheme == TankTheme::Sunlit && daylight > 0.35f && !quiet && liveWeather == WeatherKind::Cloudy) {
            const uint32_t ovPack = packRgb565(rgb(206, 224, 234));
            const uint32_t ov2 = ovPack * 2u + 0x01004008u;
            const uint32_t ov1 = ovPack * 1u + 0x01004008u;
            for (int y = 26; y < 74; y += 2) {
                const bool upper = y < 50;
                blendSpanFast(dst + y * W, 0, W - 1, upper ? ov2 : ov1, upper ? 14u : 15u);
            }
        }
        if (warm > 0.12f) {
            const uint32_t sunsetPack = packRgb565(rgb(255, 206, 174));
            const unsigned ga = static_cast<unsigned>(clampf(warm * 3.5f, 1.0f, 4.0f));
            for (int y = 0; y < 68; ++y) {
                const unsigned ra = (y > 38) ? std::max(1u, ga * (68 - y) / 30) : ga;
                blendSpanFast(dst + y * W, 0, W - 1, sunsetPack * ra + 0x01004008u, 16u - ra);
            }
        }
    };
    const bool tintActive = night > 0.004f || warm > 0.004f || tankTheme != TankTheme::Sunlit;
    const uint8_t wxKey = static_cast<uint8_t>(liveWeather);
    uint8_t redMap[32], greenMap[64], blueMap[32];
    uint8_t fishRedMap[32], fishGreenMap[64], fishBlueMap[32];
    const bool flatReefBake = (bgCache != nullptr && farPx == 0 && farPy == 0);
    if (tintActive) {
        const float rScale = (1.0f - .68f * night) * (1.0f + .20f * warm) * thR;
        const float gScale = (1.0f - .52f * night) * (1.0f - .04f * warm) * thG;
        const float bScale = (1.0f - .28f * night) * (1.0f - .24f * warm) * thB;
        const float rBoost = 3.2f * warm + thRAdd * (1.0f - 0.55f * night);
        const float bBoost = thBAdd * (1.0f - 0.35f * night);
        for (int i = 0; i < 32; ++i) {
            redMap[i] = static_cast<uint8_t>(std::min(31.0f, i * rScale + rBoost + .5f));
            blueMap[i] = static_cast<uint8_t>(std::min(31.0f, i * bScale + bBoost + .5f));
            fishRedMap[i] = static_cast<uint8_t>(std::min(31.0f, i * (1.0f - .34f * night) * (1.0f + .10f * warm) + .5f));
            fishBlueMap[i] = static_cast<uint8_t>(std::min(31.0f, i * (1.0f - .12f * night) * (1.0f - .10f * warm) + .5f));
        }
        for (int i = 0; i < 64; ++i) {
            greenMap[i] = static_cast<uint8_t>(std::min(63.0f, i * gScale + 1.5f * warm + .5f));
            fishGreenMap[i] = static_cast<uint8_t>(std::min(63.0f, i * (1.0f - .24f * night) + .5f));
        }
        if (bgCache) {
            if (fabsf(night - cachedNight) > 0.004f || fabsf(warm - cachedWarm) > 0.004f ||
                cachedTheme != themeId || cachedReefBaked != flatReefBake || cachedWeather != wxKey) {
                for (int i = 0; i < W * H; ++i) {
                    const uint16_t source = background_sprite::pixels[i];
                    bgCache[i] = uint16_t((redMap[(source >> 11) & 31] << 11) |
                                          (greenMap[(source >> 5) & 63] << 5) | blueMap[source & 31]);
                }
                if (flatReefBake) {
                    drawFarReefDunes(bgCache, 0, 0);
                    drawStaticGlassAccents(bgCache);
                }
                cachedNight = night;
                cachedWarm = warm;
                cachedTheme = themeId;
                cachedReefBaked = flatReefBake;
                cachedWeather = wxKey;
            }
            std::memcpy(p, bgCache, W * H * sizeof(uint16_t));
        } else {
            for (int i = 0; i < W * H; ++i) {
                const uint16_t source = background_sprite::pixels[i];
                p[i] = uint16_t((redMap[(source >> 11) & 31] << 11) |
                                (greenMap[(source >> 5) & 63] << 5) | blueMap[source & 31]);
            }
        }
    } else {
        if (bgCache) {
            if (cachedNight != 0.0f || cachedWarm != 0.0f || cachedTheme != themeId ||
                cachedReefBaked != flatReefBake || cachedWeather != wxKey) {
                std::memcpy(bgCache, background_sprite::pixels, W * H * sizeof(uint16_t));
                if (flatReefBake) {
                    drawFarReefDunes(bgCache, 0, 0);
                    drawStaticGlassAccents(bgCache);
                }
                cachedNight = 0.0f;
                cachedWarm = 0.0f;
                cachedTheme = themeId;
                cachedReefBaked = flatReefBake;
                cachedWeather = wxKey;
            }
            std::memcpy(p, bgCache, W * H * sizeof(uint16_t));
        } else {
            std::memcpy(p, background_sprite::pixels, W * H * sizeof(uint16_t));
        }
    }
    // Theme ambient flourishes in upper/mid water (SWAR-optimized for silky 28-30 FPS!).
    if (tankTheme == TankTheme::Aurora) {
        // Soft swaying emerald-cyan & lavender aurora curtains across upper ocean!
        for (int b = 0; b < 3; ++b) {
            const float bx0 = 64.0f + b * 92.0f + fastSin(ambientTime * 0.45f + b * 1.9f) * 18.0f;
            const uint16_t aCol = b == 1 ? rgb(196, 174, 255) : rgb(126, 252, 222);
            const uint32_t aPack = packRgb565(aCol);
            const unsigned baseA = b == 1 ? 3u : 4u;
            for (int y = 28; y < 126; y += 2) {
                const int cx = int(bx0 + fastSin(y * 0.035f + ambientTime * 0.7f + b) * 14.0f);
                const int hw = 18 - (y - 28) / 8;
                const unsigned a = y < 44 ? (baseA * unsigned(y - 28)) / 16 : (baseA * unsigned(126 - y)) / 82;
                if (a == 0 || hw <= 2) continue;
                const int x0 = std::max(0, cx - hw), x1 = std::min(W - 1, cx + hw);
                const int core0 = std::max(x0, cx - hw / 2), core1 = std::min(x1, cx + hw / 2);
                const uint32_t sCore = aPack * a + 0x01004008u;
                const unsigned invCore = 16u - a;
                const uint32_t sEdge = aPack * 1u + 0x01004008u;
                uint16_t *r0 = p + y * W;
                uint16_t *r1 = (y + 1 < H) ? (r0 + W) : nullptr;
                if (a > 1) {
                    if (x0 < core0) {
                        blendSpanFast(r0, x0, core0 - 1, sEdge, 15u);
                        if (r1) blendSpanFast(r1, x0, core0 - 1, sEdge, 15u);
                    }
                    if (core1 < x1) {
                        blendSpanFast(r0, core1 + 1, x1, sEdge, 15u);
                        if (r1) blendSpanFast(r1, core1 + 1, x1, sEdge, 15u);
                    }
                }
                blendSpanFast(r0, core0, core1, sCore, invCore);
                if (r1) blendSpanFast(r1, core0, core1, sCore, invCore);
            }
        }
        // Twinkling icy starlight diamond dust drifting gently across Aurora deep sea (gravity-coupled)!
        for (int s = 0; s < 10; ++s) {
            const int sx = (s * 33 + 14 + int(fastSin(ambientTime * 0.6f + s * 1.9f) * 12.0f + slosh * 0.72f) + W * 2) % W;
            const int sy = 34 + ((s * 29 + int(ambientTime * (4.0f + (s % 3)))) % 156);
            const unsigned tw = 4u + unsigned((0.5f + 0.5f * fastSin(ambientTime * 3.1f + s * 2.3f)) * 7.0f);
            if (sx >= 1 && sx < W - 1 && sy >= 30 && sy < H - 24) {
                blendPixel(p[sy * W + sx], rgb(228, 252, 255), tw);
                if (tw > 8) {
                    blendPixel(p[sy * W + sx - 1], rgb(168, 236, 255), tw / 2);
                    blendPixel(p[sy * W + sx + 1], rgb(168, 236, 255), tw / 2);
                }
            }
        }
    } else if (tankTheme == TankTheme::Sakura) {
        // Gentle drifting pastel sakura petals + warm rose-pearl underwater shimmer motes!
        const uint16_t petalLight = rgb(255, 224, 236);
        const uint16_t petalMid = rgb(252, 182, 206);
        for (int i = 0; i < 9; ++i) {
            const float cycle = fmodf(ambientTime * (0.045f + (i % 3) * 0.012f) + i * 0.13f, 1.0f);
            const int px = (i * 39 + 18 + int(fastSin(ambientTime * 0.9f + i * 1.4f) * 16.0f + slosh * 0.80f) + W * 2) % W;
            const int py = 28 + int(cycle * 170.0f);
            if (py < 28 || py >= H - 26) continue;
            const unsigned a = cycle < 0.12f ? unsigned(cycle * 90.0f)
                             : cycle > 0.85f ? unsigned((1.0f - cycle) * 75.0f) : 11u;
            if (a > 0) {
                blendEllipse(p, px, py, 3, 2, (i & 1) ? petalMid : petalLight, a);
                if (px + 1 < W) blendPixel(p[py * W + px + 1], rgb(255, 246, 250), a);
            }
        }
        for (int m = 0; m < 7; ++m) {
            const int mx = (m * 47 + 20 + int(fastSin(ambientTime * 0.7f + m * 1.7f + 1.57f) * 10.0f) + W) % W;
            const int my = 42 + ((m * 31 + int(ambientTime * 3.5f)) % 140);
            const unsigned ma = 3u + unsigned((0.5f + 0.5f * fastSin(ambientTime * 2.4f + m)) * 5.0f);
            if (mx >= 1 && mx < W - 1 && my >= 32 && my < H - 28) {
                blendPixel(p[my * W + mx], rgb(255, 242, 236), ma);
            }
        }
    } else if (tankTheme == TankTheme::Amber) {
        // Warm Lo-Fi Sunset Café Reef: honey-peach upper glow + lazy golden floating bokeh motes!
        const uint32_t ambPack = packRgb565(rgb(255, 198, 128));
        const unsigned baseA = night > 0.45f ? 2u : 3u;
        for (int y = 24; y < 86; y += 2) {
            const unsigned ra = y < 56 ? baseA : std::max(1u, baseA * unsigned(86 - y) / 30u);
            blendSpanFast(p + y * W, 0, W - 1, ambPack * ra + 0x01004008u, 16u - ra);
            if (y + 1 < H) blendSpanFast(p + (y + 1) * W, 0, W - 1, ambPack * ra + 0x01004008u, 16u - ra);
        }
        const uint16_t goldDust = rgb(255, 236, 168);
        const uint16_t peachDust = rgb(255, 198, 152);
        for (int m = 0; m < 10; ++m) {
            const float cyc = fmodf(ambientTime * (0.032f + (m % 3) * 0.009f) + m * 0.13f, 1.0f);
            const int mx = (24 + m * 31 + int(fastSin(ambientTime * 0.55f + m * 1.6f) * 12.0f + slosh * 0.6f) + W * 2) % W;
            const int my = 34 + int(cyc * 158.0f);
            const unsigned ma = 3u + unsigned((0.5f + 0.5f * fastSin(ambientTime * 2.1f + m * 1.9f)) * 6.0f);
            if (mx >= 3 && mx < W - 3 && my >= 30 && my < H - 26) {
                blendEllipse(p, mx, my, (m % 3 == 0) ? 2 : 1, (m % 3 == 0) ? 2 : 1, (m & 1) ? goldDust : peachDust, ma);
            }
        }
    } else if (daylight > 0.35f && !quiet) {
        // Live outdoor Clear/Cloudy/Windy upper-water lighting flourishes!
        const bool isClear = (liveWeather == WeatherKind::Clear);
        const bool isCloudy = (liveWeather == WeatherKind::Cloudy);
        const bool isWindy = (liveWeather == WeatherKind::Windy);
        if (isCloudy) {
            // Cozy overcast sky: pale veil is pre-baked into bgCache when flat; animate two gentle drifting cloud shadows!
            if (!flatReefBake) {
                const uint32_t ovPack = packRgb565(rgb(206, 224, 234));
                const uint32_t ov2 = ovPack * 2u + 0x01004008u;
                const uint32_t ov1 = ovPack * 1u + 0x01004008u;
                for (int y = 26; y < 74; y += 2) {
                    const bool upper = y < 50;
                    blendSpanFast(p + y * W, 0, W - 1, upper ? ov2 : ov1, upper ? 14u : 15u);
                }
            }
            const uint32_t shPack = packRgb565(rgb(76, 118, 146)) * 2u + 0x01004008u;
            for (int c = 0; c < 2; ++c) {
                const int cx = int(fmodf(ambientTime * (7.5f + c * 3.2f) + c * 170.0f, float(W + 120))) - 60;
                const int cy = 44 + c * 22;
                const int crx = 46 + c * 14, cry = 12 + c * 3;
                for (int dy = -cry; dy <= cry; dy += 2) {
                    const int sy = cy + dy;
                    if (sy < 26 || sy >= 104) continue;
                    const int hw = crx * (cry - std::abs(dy) + 3) / (cry + 3);
                    const int x0 = std::max(0, cx - hw), x1 = std::min(W - 1, cx + hw);
                    if (x0 < x1) {
                        blendSpanFast(p + sy * W, x0, x1, shPack, 14u);
                        if (sy + 1 < 104) blendSpanFast(p + (sy + 1) * W, x0, x1, shPack, 14u);
                    }
                }
            }
        }
        const uint16_t sunSpark = isClear ? rgb(255, 250, 198) : isWindy ? rgb(238, 254, 255) : rgb(228, 250, 246);
        const int sparkCount = isClear ? 12 : (isCloudy ? 5 : 9);
        const float driftSpeed = isWindy ? 2.6f : 1.3f;
        for (int s = 0; s < sparkCount; ++s) {
            const int sx = (s * 29 + 12 + int(fastSin(ambientTime * driftSpeed + s * 1.8f) * (isWindy ? 22.0f : 14.0f)) + W) % W;
            const int sy = 28 + (s % 3) * 5;
            const unsigned sa = (isClear ? 3u : 2u) + unsigned((0.5f + 0.5f * fastSin(ambientTime * 2.8f + s * 2.1f)) * (isCloudy ? 3.0f : 5.5f));
            if (sx >= 2 && sx < W - 2) {
                blendPixel(p[sy * W + sx], sunSpark, sa);
                blendPixel(p[sy * W + sx + 1], sunSpark, sa);
                blendPixel(p[sy * W + sx - 1], sunSpark, std::max(1u, sa / 2));
            }
        }
    }
    // LAYER 0 (3D Diorama Far Depth, z = -0.30): Hazy Distant Ocean Reef Silhouettes + 3D Glass Tank Interior Perspective Box!
    {
        if (!flatReefBake) {
            drawFarReefDunes(p, farPx, farPy);
        }
        const uint16_t farKelpCol = tankTheme == TankTheme::Sakura ? sceneColor(126, 134, 176)
                                  : tankTheme == TankTheme::Amber  ? sceneColor(148, 114, 92)
                                  : sceneColor(58, 134, 162);
        // 3 faint distant swaying deep-ocean kelp silhouettes anchored on the far ridge!
        constexpr int fkBase[3] = {56, 168, 266};
        for (int k = 0; k < 3; ++k) {
            const int kx0 = fkBase[k] + farPx;
            const int kh = 32 + (k % 2) * 10;
            for (int s = 0; s < kh; s += 2) {
                const float f = float(s) / float(kh);
                const int sx = kx0 + int(fastSin(ambientTime * 0.85f + k * 2.1f + f * 2.6f) * (3.5f * f));
                const int sy = 196 + farPy - s;
                if (sy < 120 || sy >= 200 || sx < 2 || sx >= W - 3) continue;
                const int hw = f > 0.72f ? 1 : 2;
                blendSpanFast(p + sy * W, sx - hw, sx + hw, packRgb565(farKelpCol) * 2u + 0x01004008u, 14u);
            }
        }
        // Subtle 3D Glass Tank Interior Back-Corner Perspective Seams (creates instant Looking-Glass 3D box depth when tilting!)
        // 3D Glass Tank Interior Perspective Box (already pre-baked into bgCache when resting flat!).
        if (!flatReefBake) {
            const int backL = std::max(8, std::min(56, 26 + farPx));
            const int backR = std::max(W - 57, std::min(W - 9, W - 27 + farPx));
            const int backFloorY = std::max(186, std::min(206, 197 + farPy));
            const uint16_t seamHi = night > 0.45f ? rgb(126, 184, 218) : rgb(228, 252, 255);
            const uint16_t seamSh = night > 0.45f ? rgb(24, 46, 82) : sceneColor(74, 144, 174);
            const unsigned hiA = night > 0.45f ? 2u : 3u;
            for (int y = 34; y < backFloorY; ++y) {
                const unsigned ya = (y < 48) ? std::max(1u, hiA * unsigned(y - 34) / 14u) : hiA;
                blendPixel(p[y * W + backL], seamHi, ya);
                if (backL > 1 && y >= 44) blendPixel(p[y * W + backL - 1], seamSh, 1u);
                blendPixel(p[y * W + backR], seamHi, ya);
                if (backR < W - 2 && y >= 44) blendPixel(p[y * W + backR + 1], seamSh, 1u);
            }
            const int floorSpan = std::max(1, (H - 1) - backFloorY);
            for (int dy = 0; dy <= floorSpan; ++dy) {
                const int sy = backFloorY + dy;
                if (sy >= H) break;
                const int lx = backL - (backL * dy) / floorSpan;
                const int rx = backR + ((W - 1 - backR) * dy) / floorSpan;
                if (lx >= 0 && lx < W) blendPixel(p[sy * W + lx], seamHi, 2u);
                if (rx >= 0 && rx < W) blendPixel(p[sy * W + rx], seamHi, 2u);
            }
        }
    }
    // Time-shifting underwater sunlit God Rays (silky multi-tier feathered conical beams; diffused away on overcast/rainy days!).
    if (daylight > 0.38f && !quiet && wonder.type != WonderType::RainRainbow && liveWeather != WeatherKind::Cloudy) {
        const float sunPhase = clockMin >= 0 ? clampf((float(clockMin) - 360.0f) / 780.0f, 0.0f, 1.0f) : 0.45f;
        const float slant = (0.5f - sunPhase) * 64.0f + (fabsf(0.5f - sunPhase) < 0.12f ? 18.0f : 0.0f);
        const bool sunnyBoost = (liveWeather == WeatherKind::Clear);
        const bool overcastDim = (liveWeather == WeatherKind::Cloudy);
        const uint16_t rayCol = warm > 0.25f ? rgb(255, 224, 174)
                              : tankTheme == TankTheme::Sakura ? rgb(255, 236, 244)
                              : tankTheme == TankTheme::Amber ? rgb(255, 222, 162)
                              : sunnyBoost ? rgb(246, 254, 232) : rgb(228, 252, 248);
        const uint32_t rayPack = packRgb565(rayCol);
        const uint32_t sEdge1 = rayPack * 1u + 0x01004008u;
        const uint32_t sEdge2 = rayPack * 2u + 0x01004008u;
        constexpr int baseX[3] = {68, 158, 248};
        const bool whaleShadow = (wonder.type == WonderType::Whale && wonder.x > -175.0f && wonder.x < W + 175.0f);
        for (int r = 0; r < 3; ++r) {
            const float sway = fastSin(ambientTime * 0.42f + r * 2.1f) * 9.0f;
            const float maxIntensity = overcastDim ? 1.3f : (sunnyBoost ? 3.2f : 2.5f);
            for (int y = 24; y < 186; y += 2) {
                const float frac = float(y - 24) * (1.0f / 162.0f);
                const float envTop = frac < 0.10f ? (frac / 0.10f) : 1.0f;
                const float envBot = (1.0f - frac) * (1.0f - frac * 0.45f);
                float fAlpha = maxIntensity * envTop * envBot;
                const int cx = int(baseX[r] + sway + slant * frac);
                const int hw = 6 + int(frac * 16.0f);
                if (whaleShadow && fabsf(float(cx) - wonder.x) < 156.0f && float(y) > wonder.y - 36.0f) {
                    fAlpha *= 0.35f;
                }
                const unsigned a = static_cast<unsigned>(fAlpha + 0.35f);
                if (a == 0u) continue;
                const int x0 = std::max(0, cx - hw), x1 = std::min(W - 1, cx + hw);
                if (x0 >= x1) continue;
                uint16_t *r0 = p + y * W;
                uint16_t *r1 = (y + 1 < H) ? (r0 + W) : nullptr;
                if (a == 1u || x1 - x0 < 10) {
                    blendSpanFast(r0, x0, x1, sEdge1, 15u);
                    if (r1) blendSpanFast(r1, x0, x1, sEdge1, 15u);
                } else {
                    const int wing = std::max(3, (x1 - x0) / 4);
                    const int mid0 = x0 + wing, mid1 = x1 - wing;
                    blendSpanFast(r0, x0, mid0 - 1, sEdge1, 15u);
                    blendSpanFast(r0, mid1 + 1, x1, sEdge1, 15u);
                    if (r1) {
                        blendSpanFast(r1, x0, mid0 - 1, sEdge1, 15u);
                        blendSpanFast(r1, mid1 + 1, x1, sEdge1, 15u);
                    }
                    if (a == 2u || mid1 - mid0 < 6) {
                        blendSpanFast(r0, mid0, mid1, sEdge2, 14u);
                        if (r1) blendSpanFast(r1, mid0, mid1, sEdge2, 14u);
                    } else {
                        const int c0 = mid0 + (mid1 - mid0) / 5;
                        const int c1 = mid1 - (mid1 - mid0) / 5;
                        const uint32_t sCore = rayPack * 3u + 0x01004008u;
                        blendSpanFast(r0, mid0, c0 - 1, sEdge2, 14u);
                        blendSpanFast(r0, c0, c1, sCore, 13u);
                        blendSpanFast(r0, c1 + 1, mid1, sEdge2, 14u);
                        if (r1) {
                            blendSpanFast(r1, mid0, c0 - 1, sEdge2, 14u);
                            blendSpanFast(r1, c0, c1, sCore, 13u);
                            blendSpanFast(r1, c1 + 1, mid1, sEdge2, 14u);
                        }
                    }
                }
            }
        }
    }
    const auto getProp = [&](int idx, const prop_sprites::PropSprite &fallback) -> prop_sprites::PropSprite {
        if (propCacheReady && propCache[idx].pixels) {
            return {propCache[idx].w, propCache[idx].h, propCache[idx].pixels};
        }
        return fallback;
    };
    syncActiveFishSramCache();
    const auto getFastFish = [&](uint8_t sp) -> const CachedSprite * {
        if (sp < TotalSpeciesCount && fastFishCache[sp].pixels) return &fastFishCache[sp];
        return (fishCacheReady && sp < TotalSpeciesCount) ? &fishCache[sp] : nullptr;
    };
    const auto drawHotOrProp = [&](int idx, const prop_sprites::PropSprite &fallback,
                                   int cx, int bottomY, const uint8_t *rM, const uint8_t *gM, const uint8_t *bM,
                                   bool flipX = false, float swayTip = 0.0f,
                                   float waveAmp = 0.0f, float waveFreq = 0.0f, float wavePhase = 0.0f) {
        if (hotPropCacheReady && idx >= 0 && idx < 4 && hotPropCache[idx].pixels) {
            const auto &tp = hotPropCache[idx];
            drawTrimmedPropSprite(p, tp.w, tp.h, tp.rowMinX, tp.rowMaxX, tp.rowOff, tp.pixels,
                                  cx, bottomY, rM, gM, bM, flipX, swayTip, waveAmp, waveFreq, wavePhase);
        } else {
            drawPropSprite(p, getProp(idx, fallback), cx, bottomY, rM, gM, bM, flipX, swayTip, waveAmp, waveFreq, wavePhase);
        }
    };
    // Avoid identity LUT lookups on fish/babies/crab during bright Aurora/Sakura daytime (+4-6 FPS gain!).
    const bool fishTintActive = night > 0.004f || warm > 0.004f;
    const uint8_t *pRed = tintActive ? redMap : nullptr;
    const uint8_t *pGreen = tintActive ? greenMap : nullptr;
    const uint8_t *pBlue = tintActive ? blueMap : nullptr;
    const uint8_t *fRed = fishTintActive ? fishRedMap : nullptr;
    const uint8_t *fGreen = fishTintActive ? fishGreenMap : nullptr;
    const uint8_t *fBlue = fishTintActive ? fishBlueMap : nullptr;
    // Soft golden-coral sunset horizon shimmer across the upper water during golden hour (pre-baked into bgCache when flat!).
    if (warm > 0.12f && !flatReefBake) {
        const uint32_t sunsetPack = packRgb565(rgb(255, 206, 174));
        const unsigned ga = static_cast<unsigned>(clampf(warm * 3.5f, 1.0f, 4.0f));
        for (int y = 0; y < 68; ++y) {
            const unsigned ra = (y > 38) ? std::max(1u, ga * (68 - y) / 30) : ga;
            blendSpanFast(p + y * W, 0, W - 1, sunsetPack * ra + 0x01004008u, 16u - ra);
        }
    }
    // Dynamic undulating seabed sunlight caustic light-ribbon net across the warm sandy floor!
    if (daylight > 0.25f) {
        const bool isClear = (liveWeather == WeatherKind::Clear);
        const bool isCloudy = (liveWeather == WeatherKind::Cloudy);
        const uint16_t caustCol = (warm > 0.25f || isClear) ? rgb(255, 242, 182)
                                : tankTheme == TankTheme::Sakura ? rgb(255, 232, 236)
                                : rgb(248, 255, 218);
        const unsigned cAlpha = static_cast<unsigned>(clampf((daylight - 0.2f) * (isClear ? 5.8f : isCloudy ? 2.6f : 4.6f), 1.0f, 6.0f));
        const uint32_t cPack = packRgb565(caustCol) * cAlpha + 0x01004008u;
        const unsigned cInv = 16u - cAlpha;
        const uint32_t cSoft = packRgb565(caustCol) * std::max(1u, cAlpha / 2u) + 0x01004008u;
        const unsigned cSoftInv = 16u - std::max(1u, cAlpha / 2u);
        // Flowing diamond-mesh caustic ribbons dancing across sand bed (y=205..235)!
        for (int band = 0; band < 4; ++band) {
            const int baseY = 207 + band * 8;
            const float spd = 1.05f + band * 0.16f;
            for (int seg = 0; seg < 6; ++seg) {
                const int cx = (seg * 56 + 18 + band * 21 + int(fastSin(ambientTime * spd + seg * 1.7f + band) * 14.0f + slosh * 0.28f) + W * 2) % W;
                const int cy = baseY + int(fastCos(ambientTime * 0.9f + seg * 1.4f + band * 0.8f) * 2.0f);
                const int hw = 10 + ((seg + band) & 1) * 5 + int(fastSin(ambientTime * 1.4f + seg) * 2.5f);
                const int x0 = std::max(2, cx - hw), x1 = std::min(W - 3, cx + hw);
                if (cy >= 203 && cy < H - 2 && x0 < x1) {
                    blendSpanFast(p + cy * W, x0, x1, cPack, cInv);
                    const int i0 = std::max(2, cx - hw * 2 / 3), i1 = std::min(W - 3, cx + hw * 2 / 3);
                    if (i0 < i1) {
                        blendSpanFast(p + (cy - 1) * W, i0, i1, cSoft, cSoftInv);
                        blendSpanFast(p + (cy + 1) * W, i0, i1, cSoft, cSoftInv);
                    }
                }
            }
        }
    }
    // Soft translucent water-surface glints preserve the crayon paper texture.
    const uint32_t glintPack7 = packRgb565(sceneColor(225, 252, 245)) * 7u + 0x01004008u;
    const uint32_t glintPack5 = packRgb565(sceneColor(225, 252, 245)) * 5u + 0x01004008u;
    for (int ray = 0; ray < 5; ++ray) {
        const int x = 18 + ray * 68 + int(fastSin(ambientTime * .35f + ray) * 3.0f + slosh * .08f);
        const int y = 36 + ray % 3 * 19 + int(fastSin(ambientTime * .42f + ray * 1.7f) * 2.0f);
        const int len = 10 + ray % 3 * 4;
        const int x0 = std::max(0, x), x1 = std::min(W - 1, x + len - 1);
        if (y >= 0 && y < H && x0 <= x1) blendSpanFast(p + y * W, x0, x1, glintPack7, 9u);
        const int b0 = std::max(0, x + 2), b1 = std::min(W - 1, x + len - 3);
        if (y + 1 >= 0 && y + 1 < H && b0 <= b1) blendSpanFast(p + (y + 1) * W, b0, b1, glintPack5, 11u);
    }
    // Dreamy bioluminescent sea-fireflies + real-date nighttime Starry Sky & Lunar Phase underwater reflection!
    if (night > 0.12f) {
        if (night > 0.18f) {
            const float starVis = clampf((night - 0.18f) * 1.45f, 0.0f, 1.0f);
            // Soft twinkling starry reflection through upper surface glass (gently drifts with slosh).
            for (int s = 0; s < 14; ++s) {
                const int sx = (16 + s * 22 + int(fastSin(ambientTime * 0.55f + s * 1.7f) * 3.0f + slosh * 0.28f) + W) % W;
                const int sy = 15 + ((s * 17) % 58);
                const float tw = 0.42f + 0.58f * fastSin(ambientTime * (1.7f + (s % 3) * 0.5f) + s * 2.4f);
                const unsigned sa = static_cast<unsigned>(clampf(starVis * tw * 10.0f, 0.0f, 10.0f));
                if (sa >= 2 && sx >= 1 && sx < W - 1 && sy >= 12 && sy < 86) {
                    const uint16_t sCol = (s % 4 == 0) ? rgb(255, 244, 198) : rgb(214, 242, 255);
                    blendPixel(p[sy * W + sx], sCol, sa);
                    if (sa >= 7 && (s % 3 == 0)) {
                        blendPixel(p[sy * W + sx - 1], sCol, sa / 2);
                        blendPixel(p[sy * W + sx + 1], sCol, sa / 2);
                        blendPixel(p[(sy - 1) * W + sx], sCol, sa / 2);
                        blendPixel(p[(sy + 1) * W + sx], sCol, sa / 2);
                    }
                }
            }
            // Real-Date Lunar Phase underwater reflection (cleanly tucked at upper-right x=258, y=48!).
            const bool superMoon = (currentHoliday() == HolidayKind::MidAutumn);
            const float phase = superMoon ? 0.50f : currentLunarPhase(); // 0=new, 0.5=full
            const int mcx = 258 + int(slosh * 0.18f);
            const int mcy = 48;
            const int mr = superMoon ? 13 : 10;
            const float illum = 0.5f * (1.0f - cosf(phase * 6.2831853f)); // 0..1 brightness fraction
            const uint16_t moonCol = superMoon ? rgb(255, 228, 140) : rgb(246, 242, 214);
            const uint16_t haloCol = superMoon ? rgb(255, 206, 114) : rgb(186, 218, 248);
            const unsigned haloA = static_cast<unsigned>(clampf(starVis * (2.5f + illum * (superMoon ? 5.5f : 3.2f)), 1.0f, 8.0f));
            blendEllipse(p, mcx, mcy, mr + (superMoon ? 9 : 6), mr + (superMoon ? 9 : 6), haloCol, haloA);
            const float cosP = cosf(phase * 6.2831853f); // +1 new, 0 quarter, -1 full
            const bool waxing = phase <= 0.5f;
            const unsigned litA = static_cast<unsigned>(clampf(starVis * (superMoon ? 13.0f : 10.5f), 2.0f, 13.0f));
            const unsigned dimA = static_cast<unsigned>(clampf(starVis * 2.5f, 1.0f, 3.0f));
            for (int dy = -mr; dy <= mr; ++dy) {
                const int py = mcy + dy;
                if (py < 14 || py >= H - 20) continue;
                const float halfW = sqrtf(float(std::max(0, mr * mr - dy * dy)));
                const float termX = halfW * cosP; // terminator X inside [-halfW, +halfW]
                const int rippleDx = int(fastSin(float(py) * 0.45f - ambientTime * 1.9f) * 1.1f);
                const int iHW = int(halfW);
                for (int dx = -iHW; dx <= iHW; ++dx) {
                    const int px = mcx + dx + rippleDx;
                    if (px < 0 || px >= W) continue;
                    const bool lit = waxing ? (float(dx) >= termX) : (float(dx) <= -termX);
                    blendPixel(p[py * W + px], lit ? moonCol : haloCol, lit ? litA : dimA);
                }
            }
            // Soft shimmering moonlight water-reflection bands dancing beneath the moon!
            const int bands = superMoon ? 7 : 5;
            for (int b = 0; b < bands; ++b) {
                const int by = mcy + mr + 6 + b * 6;
                if (by >= H - 30) break;
                const int bw = std::max(3, int((float(mr) * (1.05f - b * 0.12f)) * (0.45f + 0.55f * illum)));
                const int bx = mcx + int(fastSin(ambientTime * 2.1f + b * 1.3f) * (3.2f + b * 0.7f));
                const unsigned ba = static_cast<unsigned>(clampf(starVis * (0.35f + 0.65f * illum) * (superMoon ? 8.0f : 5.5f) * (1.0f - b * 0.11f), 1.0f, 8.0f));
                blendEllipse(p, bx, by, bw, 1, moonCol, ba);
            }
        }
        for (int m = 0; m < 12; ++m) {
            const float pulse = 0.45f + 0.55f * sinf(ambientTime * (1.1f + (m % 4) * .25f) + m * 2.1f);
            const unsigned alpha = static_cast<unsigned>(clampf(night * pulse * 12.0f, 0.0f, 12.0f));
            if (alpha < 2) continue;
            const int mx = (24 + m * 27 + int(sinf(ambientTime * .45f + m * 1.3f) * 14.0f) + W) % W;
            const int my = 48 + ((m * 37 + 180 - int(fmodf(ambientTime * (3.5f + m % 3), 145.0f))) % 145);
            const uint16_t glow = (m % 3 == 0) ? rgb(255, 240, 172) : rgb(156, 248, 224);
            blendEllipse(p, mx, my, 3, 3, glow, alpha / 3);
            blendEllipse(p, mx, my, 1, 1, rgb(255, 253, 232), alpha);
        }
    }
    // Deep background ocean wonders (Whale, Manta, Mini Submarine, Moonlight Jellies, Post-Rain Rainbow).
    drawBackgroundWonder(p, night, pRed, pGreen, pBlue);
    // v13.0 Ambient Distant Deep-Sea Silver Minnow School (soft misty background depth behind kelp & fish!)
    {
        static constexpr int8_t mOffX[6] = {0, -9, -11, -19, -22, -29};
        static constexpr int8_t mOffY[6] = {0, -5, 5, -9, 2, 7};
        const int d = school.dir >= 0 ? 1 : -1;
        const uint16_t silCol = night > 0.45f ? rgb(98, 162, 196)
                              : tankTheme == TankTheme::Sakura ? rgb(216, 206, 224)
                              : tankTheme == TankTheme::Amber ? rgb(214, 212, 184) : rgb(172, 226, 232);
        const unsigned silA = night > 0.45f ? 3u : 4u;
        for (int m = 0; m < 6; ++m) {
            const int mx = int(school.cx + float(d * mOffX[m]) + fastSin(school.phase + float(m) * 1.1f) * 2.2f);
            const int my = int(school.cy + float(mOffY[m]) + fastCos(school.phase * 0.8f + float(m) * 0.9f) * 1.8f);
            if (mx >= 6 && mx < W - 6 && my >= 36 && my < 176) {
                blendEllipse(p, mx, my, 4, 1, silCol, silA);
                blendEllipse(p, mx - d * 5, my, 1, 2, silCol, silA > 1u ? silA - 1u : 1u);
            }
        }
    }

    // 5-Layer Naked-Eye 3D IMU Parallax offsets (strictly 0 when flat/at rest!) & volumetric underwater lighting palette!
    const int bgPx = int(parallaxX * 6.5f);
    const int midBackPx = int(parallaxX * 3.2f);
    const int fgGrassPx = int(parallaxX * -5.8f);
    const int fgSandPx = int(parallaxX * -7.8f);
    const int ultraFgPx = int(parallaxX * -13.0f);
    const int ultraFgPy = int(parallaxY * -4.2f);
    const float sunPhase3D = clockMin >= 0 ? clampf((float(clockMin) - 360.0f) / 780.0f, 0.0f, 1.0f) : 0.45f;
    const float sunSlant3D = (0.5f - sunPhase3D) * 56.0f;
    const float castSlant = night > 0.55f ? 8.0f : (0.5f - sunPhase3D) * 30.0f;
    const uint16_t fogCol3D = tankTheme == TankTheme::Sakura
        ? sceneColor(178, 178, 212)
        : tankTheme == TankTheme::Aurora ? sceneColor(94, 152, 186)
        : sceneColor(122, 184, 206);
    const uint16_t rimCol3D = night > 0.45f ? rgb(194, 238, 255)
        : warm > 0.25f ? rgb(255, 232, 182)
        : tankTheme == TankTheme::Sakura ? rgb(255, 238, 246)
        : rgb(238, 255, 246);
    const uint16_t shadeCol3D = night > 0.45f ? rgb(26, 44, 78)
        : tankTheme == TankTheme::Sakura ? rgb(124, 106, 138)
        : rgb(48, 92, 118);
    const bool clamGlowing = (time < clamOpenUntil || pomodoroActive());
    const float clamGlowStrength = (time < clamOpenUntil)
        ? (0.78f + 0.22f * fastSin(time * 5.2f))
        : (pomodoroActive() ? (0.32f + 0.55f * pomodoroProgress()) : 0.0f);
    const uint16_t clamLightCol = tankTheme == TankTheme::Sakura ? rgb(255, 206, 228)
                                : tankTheme == TankTheme::Aurora ? rgb(184, 246, 255)
                                : rgb(255, 238, 178);
    const uint16_t lanternLightCol = lantern.bulbColor == 1 ? rgb(255, 168, 214)
                                   : lantern.bulbColor == 2 ? rgb(138, 240, 255)
                                   : rgb(255, 226, 124);
    const float lanternBulbX = lantern.x + (lantern.vx >= 0.0f ? 21.0f : -21.0f);
    const float lanternBulbY = lantern.y - 4.0f;
    const auto computeLocalUnderGlow = [&](int fx, int fy, uint16_t &outCol) -> float {
        float best = 0.0f;
        outCol = clamLightCol;
        if (clamGlowing) {
            const float dx = float(fx) - (clamX + float(midBackPx));
            const float dy = float(fy) - (clamY - 18.0f);
            if (dy <= 16.0f) {
                const float d2 = dx * dx + dy * dy;
                if (d2 < 76.0f * 76.0f) {
                    best = clampf((1.0f - d2 * (1.0f / (76.0f * 76.0f))) * clamGlowStrength, 0.0f, 1.0f);
                }
            }
        }
        if (lantern.active) {
            const float dx = float(fx) - lanternBulbX;
            const float dy = float(fy) - lanternBulbY;
            const float d2 = dx * dx + dy * dy;
            if (d2 < 92.0f * 92.0f) {
                const float g = clampf((1.0f - d2 * (1.0f / (92.0f * 92.0f))) * 1.15f, 0.0f, 1.0f);
                if (g > best) { best = g; outCol = lanternLightCol; }
            }
        }
        if (time < chestOpenUntil) {
            const float dx = float(fx) - (chestX + float(fgSandPx));
            const float dy = float(fy) - (chestY - 12.0f);
            const float d2 = dx * dx + dy * dy;
            if (d2 < 68.0f * 68.0f) {
                const float g = clampf((1.0f - d2 * (1.0f / (68.0f * 68.0f))) * 0.85f, 0.0f, 1.0f);
                if (g > best) { best = g; outCol = rgb(255, 232, 136); }
            }
        }
        return best;
    };
    const auto computeFishRayLit = [&](int fx, int fy) -> float {
        float best = 0.0f;
        if (daylight > 0.38f && !quiet && wonder.type != WonderType::RainRainbow) {
            constexpr int baseX[3] = {74, 162, 246};
            const float frac = clampf(float(fy - 26) * (1.0f / 150.0f), 0.0f, 1.0f);
            const float hw = 18.0f + frac * 12.0f;
            for (int r = 0; r < 3; ++r) {
                const float sway = fastSin(ambientTime * 0.48f + r * 2.1f) * 8.0f;
                const float cx = float(baseX[r]) + sway + sunSlant3D * frac;
                const float d = fabsf(float(fx) - cx);
                if (d < hw) best = std::max(best, 1.0f - d / hw);
            }
            if (liveWeather == WeatherKind::Clear) best = std::min(1.0f, best * 1.25f);
            else if (liveWeather == WeatherKind::Cloudy) best *= 0.45f;
        } else if (wonder.type == WonderType::MoonJellies) {
            constexpr int shaftBase[3] = {74, 160, 244};
            for (int s = 0; s < 3; ++s) {
                const float scx = float(shaftBase[s] + fy * 22 / 206);
                const float d = fabsf(float(fx) - scx);
                if (d < 28.0f) best = std::max(best, (1.0f - d / 28.0f) * 0.85f);
            }
        } else if (wonder.type == WonderType::BlueTears) {
            best = 0.45f;
        }
        return best;
    };

    // Real-Time Seabed Cast Shadows for swimming fish, babies & guests (scales with height, depth Z & sun slant!).
    {
        const uint16_t shadowCol = sceneColor(78, 86, 94);
        const auto castShadow = [&](float fx, float fy, float fz, float extraScale) {
            const float hFrac = clampf((204.0f - fy) / 168.0f, 0.0f, 1.0f);
            const float dScale = fishDepthScale(fz) * extraScale;
            const int shX = int(fx + (0.5f - fz) * parallaxX * 15.5f + castSlant * hFrac);
            const int shY = std::max(208, std::min(233, int(210.0f + fz * 19.0f + (0.5f - fz) * parallaxY * 3.2f)));
            const int rx = std::max(4, int((11.0f + hFrac * 6.0f) * dScale));
            const int ry = std::max(2, int((2.5f + hFrac * 1.3f) * dScale));
            const unsigned sa = static_cast<unsigned>(clampf((8.2f - hFrac * 4.6f) * (1.0f - night * 0.52f), 1.0f, 8.0f));
            if (sa >= 1u && shX >= -rx && shX < W + rx) {
                blendEllipse(p, shX, shY, rx, ry, shadowCol, sa);
            }
        };
        for (int i = 0; i < activeFishCount; ++i) {
            const auto &f = fish[i];
            if (f.activity != FishActivity::Swim) continue;
            const float pScale = isPuffer(f.species) ? (1.0f + 0.55f * f.puff) : 1.0f;
            castShadow(f.x + f.edgeOffset, f.y, f.z, pScale);
        }
        for (const auto &b : babies) {
            if (!b.active || b.parentIdx >= activeFishCount || fish[b.parentIdx].activity != FishActivity::Swim) continue;
            castShadow(b.x, b.y, fish[b.parentIdx].z, 0.55f);
        }
        if (dropIn.active) castShadow(dropIn.x, dropIn.y, 0.55f, 0.95f);
    }

    // Build back-to-front depth-sorted order for all active fish (far Z=0 -> near Z=1)!
    int fishOrder[N]{};
    for (int i = 0; i < activeFishCount; ++i) fishOrder[i] = i;
    for (int a = 1; a < activeFishCount; ++a) {
        const int key = fishOrder[a];
        const float kz = fish[key].z;
        int b = a - 1;
        while (b >= 0 && fish[fishOrder[b]].z > kz) {
            fishOrder[b + 1] = fishOrder[b];
            --b;
        }
        fishOrder[b + 1] = key;
    }

    // Reusable 3-pass depth-layered fish renderer:
    // pass 0: far back fish (z < 0.34) BEHIND waterweed & cave
    // pass 1: mid fish (0.34 <= z < 0.72) + cave/grass-transition fish IN FRONT of waterweed/cave, BEHIND foreground grass
    // pass 2: front-glass fish (z >= 0.72) IN FRONT of foreground grass clumps!
    const auto drawFishPass = [&](int pass) {
        for (int oi = 0; oi < activeFishCount; ++oi) {
            const int i = fishOrder[oi];
            const auto &f = fish[i];
            const int fishLayer = (f.activity != FishActivity::Swim) ? 1
                                : (f.z < 0.34f ? 0 : (f.z < 0.72f ? 1 : 2));
            if (fishLayer != pass) continue;
            if (f.activity == FishActivity::Hidden) {
                // Sleeping fish stay cozy inside the cave; soft rounded 'zZ' floats above.
                if (!f.hiding) {
                    const float cycle = fmodf(time * 0.55f + i * 0.37f, 1.0f);
                    const int zx = caveX + midBackPx - 6 + (i % 2) * 12 + int(sinf(cycle * 6.283f) * 3.0f);
                    const int zy = caveY - 30 - int(cycle * 16.0f);
                    const unsigned alpha = static_cast<unsigned>(clampf((1.0f - cycle) * 20.0f, 0.0f, 15.0f));
                    drawSleepZ(p, zx, zy, cycle > 0.45f, alpha, night);
                }
                continue;
            }
            if (f.activity == FishActivity::HiddenGrass) continue;
            if (f.activity == FishActivity::PeekGrass) {
                if (f.peekFront) continue;
                const auto &patch = Grass[f.grassPatch];
                if (fabsf(f.x - grassX[f.grassPatch]) < 8) continue;
                const int px = int(f.x) + fgGrassPx + patch.exitDirection * 7 + int(sinf(time * 2.2f + f.phase) * 1.5f);
                const int py = int(f.y) - 6 + int(sinf(time * 2.9f + f.phase) * 1.5f);
                const bool blinking = fmodf(time + f.phase * .17f, 4.1f) > 3.88f;
                const auto *fc = getFastFish(f.species);
                drawFish(p, f.species, px, py, patch.exitDirection, 0.92f, f.phase,
                         blinking, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                         fRed, fGreen, fBlue, fc ? fc->pixels : nullptr, fc ? fc->w : 0, fc ? fc->h : 0);
                continue;
            }
            const int fPx = (f.activity == FishActivity::Swim) ? int((0.5f - f.z) * parallaxX * 15.5f) : midBackPx;
            const int fPy = (f.activity == FishActivity::Swim) ? int((0.5f - f.z) * parallaxY * 6.0f) : 0;
            const int x = int(f.x + f.edgeOffset) + fPx;
            const int y = int(f.y) + fPy;
            const bool atCave = inCave(f.activity) && f.x > caveX - 30 && fabsf(f.y - caveY) < 14;
            const bool isGlassPeek = (f.activity == FishActivity::Swim && time < f.glassPeekUntil);
            const float dScale = (f.activity == FishActivity::Swim) ? fishDepthScale(f.z) : 1.0f;
            const float size = atCave ? clampf((caveX - f.x) / 25, .24f, 1) : dScale;
            const float reactionRem = std::max(0.0f, f.reactionUntil - time);
            const float fedRem = std::max(0.0f, f.fedUntil - time);
            const float hop = reactionRem > 2.2f ? (2.6f - reactionRem) / 0.4f
                            : fedRem > 0.45f ? (0.75f - fedRem) / 0.30f : 0.0f;
            if (wonder.type == WonderType::MoonJellies && f.activity == FishActivity::Swim) {
                constexpr int shaftBase[3] = {74, 160, 244};
                for (int s = 0; s < 3; ++s) {
                    const int scx = shaftBase[s] + y * 22 / 206;
                    if (std::abs(x - scx) <= 22) {
                        blendEllipse(p, x, y, 18, 13, rgb(212, 246, 255), 4);
                        break;
                    }
                }
            }
            const auto *fc = getFastFish(f.species);
            const bool showMood = f.activity == FishActivity::Swim && f.mood != FishMood::None && time < f.moodUntil && size > 0.72f;
            const float chewRem = std::max(0.0f, f.chewUntil - time);
            const bool blinking = fmodf(time + i * 1.7f, 6.2f) < .16f;
            int8_t gazeX = 0, gazeY = 0;
            bool foodNearby = false;
            bool starSighting = false;
            if (f.activity == FishActivity::Swim && size > 0.76f) {
                if (stirring && fabsf(stirX - f.x) < 115.0f && fabsf(stirY - f.y) < 88.0f) {
                    const float gdx = stirX - f.x, gdy = stirY - f.y;
                    if (fabsf(gdx) > 8.0f) gazeX = gdx > 0 ? 1 : -1;
                    if (fabsf(gdy) > 8.0f) gazeY = gdy > 0 ? 1 : -1;
                } else if (wonder.type == WonderType::Whale && wonder.x > -135.0f && wonder.x < W + 135.0f && !isGlassPeek) {
                    gazeY = -1;
                    const float gdx = wonder.x - f.x;
                    if (fabsf(gdx) > 18.0f) gazeX = gdx > 0 ? 1 : -1;
                    if (fabsf(wonder.x - f.x) < 110.0f) starSighting = true;
                } else {
                    float bestFoodD2 = 108.0f * 108.0f;
                    for (int fi = 0; fi < MAX_FOOD; ++fi) {
                        if (!food[fi].active) continue;
                        const float gdx = food[fi].x - f.x, gdy = food[fi].y - f.y;
                        const float d2 = gdx * gdx + gdy * gdy;
                        if (d2 < bestFoodD2) {
                            bestFoodD2 = d2;
                            foodNearby = true;
                            gazeX = fabsf(gdx) > 6.0f ? (gdx > 0 ? 1 : -1) : 0;
                            gazeY = fabsf(gdy) > 6.0f ? (gdy > 0 ? 1 : -1) : 0;
                            if (food[fi].starlight || (d2 < 68.0f * 68.0f && time >= f.fullUntil)) starSighting = true;
                        }
                    }
                    if (!foodNearby && activeKeepyBalls() > 0) {
                        for (const auto &kb : bigBubbles) {
                            if (!kb.active || !kb.keepyBall) continue;
                            const float gdx = kb.x - f.x, gdy = kb.y - f.y;
                            if (gdx * gdx + gdy * gdy < 120.0f * 120.0f) {
                                if (fabsf(gdx) > 6.0f) gazeX = gdx > 0 ? 1 : -1;
                                if (fabsf(gdy) > 6.0f) gazeY = gdy > 0 ? 1 : -1;
                                starSighting = true;
                                break;
                            }
                        }
                    }
                    if (!foodNearby && !starSighting && time < clamOpenUntil && fabsf(clamX - f.x) < 95.0f) {
                        const float gdx = clamX - f.x, gdy = (clamY - 12.0f) - f.y;
                        if (fabsf(gdx) > 8.0f) gazeX = gdx > 0 ? 1 : -1;
                        if (fabsf(gdy) > 8.0f) gazeY = gdy > 0 ? 1 : -1;
                        if (fabsf(gdx) < 58.0f) starSighting = true;
                    } else if (!foodNearby) {
                        float bestBuddyD2 = 64.0f * 64.0f;
                        for (int bi = 0; bi < activeFishCount; ++bi) {
                            if (bi == i || fish[bi].activity != FishActivity::Swim) continue;
                            const float gdx = fish[bi].x - f.x, gdy = fish[bi].y - f.y;
                            const float d2 = gdx * gdx + gdy * gdy;
                            if (d2 < bestBuddyD2) {
                                bestBuddyD2 = d2;
                                if (fabsf(gdx) > 6.0f) gazeX = gdx > 0 ? 1 : -1;
                                if (fabsf(gdy) > 6.0f) gazeY = gdy > 0 ? 1 : -1;
                            }
                        }
                    }
                }
            }
            EyeExpr eyeExpr = EyeExpr::Normal;
            const bool happyBliss = (time < f.petBlissUntil || time < f.giggleUntil || f.quirk == FishQuirk::HeadPet ||
                                     f.quirk == FishQuirk::BellyTickle || f.quirk == FishQuirk::LoopRoll ||
                                     f.quirk == FishQuirk::BellyFloat);
            if (f.quirk == FishQuirk::YawnStretch) {
                eyeExpr = EyeExpr::Sleepy;
            } else if (f.scareUntil > time || (isPuffer(f.species) && f.puff > 0.18f) ||
                       (showMood && (f.mood == FishMood::Surprised || f.mood == FishMood::Dizzy))) {
                eyeExpr = EyeExpr::Surprised;
            } else if (f.quirk == FishQuirk::ChaseOwnBubble || laserActive()) {
                eyeExpr = EyeExpr::Starry;
            } else if (happyBliss || reactionRem > 0.35f || fedRem > 0.0f ||
                       (showMood && (f.mood == FishMood::Heart || f.mood == FishMood::Note))) {
                eyeExpr = EyeExpr::Happy;
            } else if (starSighting && !quiet && f.quirk != FishQuirk::SulkyPout) {
                eyeExpr = EyeExpr::Starry;
            } else if ((showMood && f.mood == FishMood::Sleep) || f.napPose > 0.55f ||
                       ((quiet || isLateNightAwake()) && !foodNearby && !stirring && fmodf(time + i * 2.3f, 8.0f) < 3.4f)) {
                eyeExpr = EyeExpr::Sleepy;
            } else if (blinking) {
                eyeExpr = EyeExpr::Blink;
            }
            const float sipRem = std::max(0.0f, f.sipUntil - time);
            const float giggleRem = std::max(0.0f, f.giggleUntil - time);
            const float camoRem = std::max(0.0f, f.camoUntil - time);
            const float camoAmt = camoRem > 0.0f ? clampf(std::min(camoRem * 2.5f, (2.6f - camoRem) * 4.0f), 0.0f, 1.0f) : 0.0f;
            const bool rosyBlush = happyBliss || time < f.fullUntil || time < f.socialUntil;
            const float stretchAmt = (f.quirk == FishQuirk::YawnStretch)
                ? sinf(clampf((0.95f - (f.quirkUntil - time)) / 0.95f, 0.0f, 1.0f) * 3.1415926f)
                : 0.0f;
            uint16_t localGlowCol = clamLightCol;
            const float localGlow = (f.activity == FishActivity::Swim) ? computeLocalUnderGlow(x, y, localGlowCol) : 0.0f;
            const FishLighting fishLit{
                true,
                f.activity == FishActivity::Swim ? f.z : 0.52f,
                f.activity == FishActivity::Swim ? computeFishRayLit(x, y) : 0.0f,
                night,
                ambientTime * 2.4f + f.x * 0.05f,
                fogCol3D, rimCol3D, shadeCol3D,
                localGlow,
                localGlowCol
            };
            drawFish(p, f.species, x, y, f.vx >= 0 ? 1 : -1, size, f.phase,
                     blinking, f.puff,
                     reactionRem, f.scareUntil - time, f.vy, hop,
                     fRed, fGreen, fBlue,
                     fc ? fc->pixels : nullptr, fc ? fc->w : 0, fc ? fc->h : 0, f.quirk, showMood,
                     f.facing, eyeExpr, gazeX, gazeY, chewRem, time < f.fullUntil,
                     f.swimEffort, f.smoothPitch, f.turnWhip, f.eatOpen, f.chompPulse,
                     f.finDrag, f.cStartTimer, f.breathePhase, f.napPose, sipRem, isGlassPeek,
                     f.rollAngle, giggleRem, camoAmt, rosyBlush, stretchAmt, &fishLit);
            // v11.0 Sunbeam Dorsal Highlight: warm golden shimmer on upper back when swimming through daytime sun shafts!
            if (night < 0.45f && f.activity == FishActivity::Swim && f.y < 176.0f && fabsf(f.rollAngle) < 0.35f) {
                const float beamShift = (f.y - 24.0f) * 0.28f + slosh * 0.45f;
                const float dBeam0 = fabsf(f.x - (74.0f + beamShift));
                const float dBeam1 = fabsf(f.x - (168.0f + beamShift));
                const float minD = dBeam0 < dBeam1 ? dBeam0 : dBeam1;
                if (minD < 28.0f) {
                    const float glowF = (1.0f - minD / 28.0f) * (1.0f - night / 0.45f);
                    const unsigned ga = std::max(1u, static_cast<unsigned>(glowF * 5.0f));
                    const uint16_t sunCol = tankTheme == TankTheme::Aurora ? rgb(210, 252, 255)
                                          : tankTheme == TankTheme::Sakura ? rgb(255, 240, 244) : rgb(255, 248, 206);
                    blendEllipse(p, x, y - std::max(4, int(7.0f * size)), std::max(5, int(9.0f * size)), 2, sunCol, ga);
                }
            }
            if (f.activity == FishActivity::Swim && f.quirk == FishQuirk::ChaseOwnBubble) {
                drawBubble(p, int(f.quirkAnchorX) + fPx, int(f.quirkAnchorY) + fPy, 4, night);
            }
            const int hScaled = int(fish_sprites::sprites[f.species].displayHeight * size *
                                    (isPuffer(f.species) ? (1.0f + 0.94f * clampf(f.puff, 0.0f, 1.55f)) : 1.0f));
            if (f.activity == FishActivity::Swim && affectionStars(f.species) >= 3 && size > 0.72f && fabsf(f.rollAngle) < 0.45f) {
                const uint8_t hatStyle = speciesHat(f.species);
                const int cy = std::max(8, y - hScaled / 2 - 4 + int(sinf(time * 3.0f + i) * 1.2f));
                drawFishHat(p, x, cy, hatStyle, currentHoliday() == HolidayKind::Christmas);
                if (hatStyle != 4 && time < f.crownGlintUntil) {
                    const float gPhase = sinf((f.crownGlintUntil - time) * 14.0f);
                    if (gPhase > -0.2f) {
                        const int gx = x + 4, gy = std::max(6, cy - 3);
                        const uint16_t gw = rgb(255, 255, 232);
                        const uint16_t gg = rgb(255, 224, 96);
                        p[gy * W + gx] = gw;
                        if (gx > 1 && gx < W - 2 && gy > 1 && gy < H - 2) {
                            p[gy * W + gx - 1] = p[gy * W + gx + 1] = gg;
                            p[(gy - 1) * W + gx] = p[(gy + 1) * W + gx] = gg;
                            if (gPhase > 0.45f) {
                                p[gy * W + gx - 2] = p[gy * W + gx + 2] = gw;
                                p[(gy - 2) * W + gx] = p[(gy + 2) * W + gx] = gw;
                            }
                        }
                    }
                }
            }
            if (showMood) {
                const int mx = x + (f.mood == FishMood::Dizzy ? 0 : (f.vx >= 0 ? 10 : -10));
                const int my = y - hScaled / 2 - (f.mood == FishMood::Dizzy ? 7 : 10);
                drawFishMood(p, mx, my, f.mood, time + i * 0.7f, night);
            } else if (f.activity == FishActivity::Swim && (quiet || isLateNightAwake()) &&
                       f.napPose > 0.68f && reactionRem <= 0.0f && f.scareUntil <= time && !vortexActive() &&
                       fmodf(time * 0.45f + i * 0.41f, 1.8f) < 1.0f) {
                const float cyc = fmodf(time * 0.45f + i * 0.41f, 1.8f);
                const int zx = x + (f.vx >= 0 ? 7 : -7) + int(sinf(cyc * 6.283f) * 2.5f);
                const int zy = std::max(18, y - hScaled / 2 - 6 - int(cyc * 12.0f));
                const unsigned za = static_cast<unsigned>(clampf((1.0f - cyc) * 18.0f, 2.0f, 14.0f));
                drawSleepZ(p, zx, zy, cyc > 0.45f, za, night);
            } else if (f.activity == FishActivity::Swim && f.hunger > 0.72f && reactionRem <= 0.0f &&
                       f.scareUntil <= time && fmodf(time + i * 2.3f, 8.5f) < 2.1f) {
                drawHungryBubble(p, x + (f.vx >= 0 ? 8 : -8), std::max(14, y - 19), night);
            }
            // Draw any 3-star companion Baby Fish right alongside its parent's depth pass!
            for (const auto &b : babies) {
                if (!b.active || b.parentIdx != i || f.activity != FishActivity::Swim) continue;
                const auto *bfc = getFastFish(b.species);
                const int bx = int(b.x) + fPx, by = int(b.y) + fPy;
                drawFish(p, b.species, bx, by, b.vx >= 0 ? 1 : -1, 0.54f * dScale, b.phase,
                         fmodf(time + b.phase * 0.2f, 5.5f) < 0.14f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                         fRed, fGreen, fBlue, bfc ? bfc->pixels : nullptr, bfc ? bfc->w : 0, bfc ? bfc->h : 0,
                         FishQuirk::None, false, b.facing, EyeExpr::Normal, 0, 0, 0.0f, false,
                         0.35f, 99.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, b.rollAngle,
                         0.0f, 0.0f, false, 0.0f, &fishLit);
                if (b.wandering) {
                    drawFishMood(p, bx + (b.vx >= 0 ? 6 : -6), std::max(14, by - 13), FishMood::Question, time, night);
                }
            }
        }
    };

    // Glossy round hand-drawn bubbles rising lazily through the tank (sway gently with gravity tilt & deep parallax!).
    for (int i = 0; i < 14; ++i) {
        const int x = (i * 73 + 21 + bgPx + int(sinf(ambientTime * 1.1f + i * 1.4f) * 3.5f + slosh * 0.45f) + W * 2) % (W - 12) + 6;
        const int y = 204 - int(fmodf(ambientTime * (6.5f + (i % 4) * 1.4f) + i * 31, 186));
        const int radius = (i % 5 == 0) ? 4 : (i % 2 == 0) ? 3 : 2;
        drawBubble(p, x, y, radius, night);
    }
    // Delicate Underwater Marine Snow (translucent sunlit motes drifting across 3D parallax layers!).
    {
        const int moteCount = batteryEcoActive ? 6 : 12;
        const uint16_t moteCol = night > 0.5f ? rgb(176, 224, 248)
                               : tankTheme == TankTheme::Sakura ? rgb(255, 240, 246)
                               : rgb(236, 254, 250);
        for (int m = 0; m < moteCount; ++m) {
            const float mz = (m % 3 == 0) ? 0.20f : ((m % 3 == 1) ? 0.55f : 0.86f);
            const int mPx = int((0.5f - mz) * parallaxX * 15.5f);
            const int mPy = int((0.5f - mz) * parallaxY * 6.0f);
            const int mx = (17 + m * 29 + mPx + int(fastSin(ambientTime * (0.28f + (m % 4) * 0.07f) + m * 1.7f) * 10.0f + slosh * (0.18f + mz * 0.25f)) + W * 2) % (W - 12) + 6;
            const int my = 34 + ((m * 37 + int(fmodf(ambientTime * (2.2f + (m % 3) * 0.9f), 156.0f))) % 156) + mPy;
            if (my < 30 || my >= 198) continue;
            const float tw = 0.45f + 0.55f * fastSin(ambientTime * (1.5f + (m % 3) * 0.4f) + m * 2.3f);
            const unsigned ma = static_cast<unsigned>(clampf((3.0f + mz * 3.8f) * tw * (1.0f - night * 0.35f), 1.0f, 7.0f));
            blendPixel(p[my * W + mx], moteCol, ma);
            if (mz > 0.7f && ma >= 5u && mx + 1 < W - 4) {
                blendPixel(p[my * W + mx + 1], moteCol, ma / 2);
            }
        }
    }
    // PASS 0 (3D Back Layer): Far-depth fish (z < 0.34) genuinely swim BEHIND tall ribbon kelp & cobblestone cave!
    drawFishPass(0);

    // Slender background ribbon kelp (crayon sprite with smooth wave bending + dissolved-food nourish + windy breeze!).
    const float windyGust = (liveWeather == WeatherKind::Windy && !quiet) ? sinf(ambientTime * 2.5f) * 7.5f : 0.0f;
    for (unsigned plant = 0; plant < sizeof(WaterPlants) / sizeof(WaterPlants[0]); ++plant) {
        const int rootX = waterPlantX[plant] + midBackPx;
        const int rootY = int(waterPlantY[plant]);
        const float stirDist = fabsf(stirX - rootX);
        const float localStir = (stirEnergy > 0.08f && stirDist < 60.0f)
            ? clampf(stirVx * 0.16f * stirEnergy * (1.0f - stirDist / 60.0f), -12.0f, 12.0f) : 0.0f;
        const float nourWave = plantNourish[plant] > 0.01f
            ? sinf(time * 9.0f + plant * 1.5f) * 5.5f * plantNourish[plant] : 0.0f;
        const float swayTip = tiltX * 22.0f + slosh * 0.24f + localStir + nourWave + waterPlantFishBrush[plant] + windyGust;
        const float phase = ambientTime * ((plant ? 1.15f : 0.92f) * (liveWeather == WeatherKind::Windy ? 1.45f : 1.0f)) + plant * 2.1f;
        drawHotOrProp(3, prop_sprites::waterweed, rootX, rootY + 4,
                      pRed, pGreen, pBlue, plant == 1,
                      swayTip, 3.6f + plantNourish[plant] * 2.4f + (liveWeather == WeatherKind::Windy ? 2.2f : 0.0f), 3.8f, phase);
    }
    // Minimalist Desk Big Clock / Bedside Night Clock floats softly in water BEHIND foreground fish!
    if (pureViewMode == PureViewMode::BigClock) {
        drawBigDeskClock(p, *this, night);
    }
    // Interactive Giant Pearl Clam (draggable & gently settles back onto the sand!).
    {
        const bool clamOpen = time < clamOpenUntil;
        const bool pomoGrow = pomodoroActive();
        const int bounceLift = clamBounce > 0.01f ? int(sinf(clamBounce * 3.14159f) * 4.5f) : 0;
        const int cx = int(clamX + 0.5f) + midBackPx, cy = int(clamY + 0.5f);
        const float liftFrac = clampf((ClamDefaultY - clamY) / 90.0f, 0.0f, 1.0f);
        if (clamGlowing && liftFrac < 0.35f) {
            // Soft local warm pearl light pool spilled across the surrounding sand floor!
            const unsigned poolA = static_cast<unsigned>(clampf(clamGlowStrength * (4.2f + night * 2.4f), 2.0f, 6.0f));
            blendEllipse(p, cx, int(ClamDefaultY) + 1, 44, 10, clamLightCol, std::max(1u, poolA / 2));
            blendEllipse(p, cx, int(ClamDefaultY) + 1, 26, 6, clamLightCol, poolA);
        }
        blendEllipse(p, cx, int(ClamDefaultY) - 1, std::max(8, int(18.0f - liftFrac * 7.0f)), 4,
                     sceneColor(102, 92, 82), static_cast<unsigned>(std::max(2, int(5.0f - liftFrac * 3.0f))));
        drawPropSprite(p, (clamOpen || pomoGrow) ? getProp(5, prop_sprites::clam_open) : getProp(4, prop_sprites::clam_closed),
                       cx, cy - bounceLift, pRed, pGreen, pBlue);
        if (pomoGrow && !clamOpen) {
            // Focus Growth Ritual: Giant Pearl Clam slowly crystallizes a luminous Focus Pearl proportional to Pomodoro progress!
            const float prog = pomodoroProgress();
            const float pulse = 0.72f + 0.28f * sinf(time * 4.2f);
            const int py = cy - 13 - bounceLift - int(prog * 4.0f);
            const int pr = 2 + int(prog * 3.8f + 0.5f);
            const int hr = 5 + int(prog * 8.0f);
            const unsigned haloA = static_cast<unsigned>(clampf((4.0f + prog * 7.5f) * pulse, 2.0f, 12.0f));
            const uint16_t fHalo = rgb(255, 206, 186);
            const uint16_t fCore = rgb(255, 248, 230);
            blendEllipse(p, cx, py, hr, hr, fHalo, haloA);
            ellipse(p, cx, py, pr, pr, fHalo);
            ellipse(p, cx - 1, py - 1, std::max(1, pr - 2), std::max(1, pr - 2), fCore);
            if (prog > 0.35f) {
                for (int s = 0; s < 2; ++s) {
                    const float ang = time * 2.6f + s * 3.14159f;
                    const int sx = cx + int(cosf(ang) * float(hr + 2));
                    const int sy = py + int(sinf(ang) * 4.0f);
                    if (sx >= 1 && sx < W - 1 && sy >= 26 && sy < H - 1) p[sy * W + sx] = fCore;
                }
            }
        }
        if (clamOpen) {
            const float pulse = 0.65f + 0.35f * sinf(time * 5.2f);
            const unsigned haloA = static_cast<unsigned>(clampf((6.0f + 5.0f * night) * pulse, 2.0f, 12.0f));
            // Theme/weather-tinted Lucky Pearl! (Sakura Pink / Aurora Ice-Cyan / Sunlit Warm Gold)
            const uint16_t pearlHalo = tankTheme == TankTheme::Sakura ? rgb(255, 198, 224)
                                     : tankTheme == TankTheme::Aurora ? rgb(176, 244, 255)
                                     : rgb(255, 244, 194);
            const uint16_t pearlCore = tankTheme == TankTheme::Sakura ? rgb(255, 234, 244)
                                     : tankTheme == TankTheme::Aurora ? rgb(228, 252, 255)
                                     : rgb(255, 252, 232);
            const int py = cy - 14 - bounceLift;
            blendEllipse(p, cx, py, 9, 9, pearlHalo, haloA);
            ellipse(p, cx, py, 4, 4, pearlHalo);
            ellipse(p, cx - 1, py - 1, 2, 2, pearlCore);
            const int sparkX = cx + int(cosf(time * 3.0f) * 10.0f);
            const int sparkY = cy - 22 - bounceLift + int(sinf(time * 4.0f) * 3.0f);
            rect(p, sparkX - 1, sparkY, 3, 1, pearlCore);
            rect(p, sparkX, sparkY - 1, 1, 3, pearlCore);
        }
        // Rising shimmering Daily Lucky Pearl orb when claimed!
        if (luckyPearlOrbAge >= 0.0f) {
            const float prog = clampf(luckyPearlOrbAge / 2.2f, 0.0f, 1.0f);
            const int ox = cx + int(sinf(prog * 8.0f) * 6.0f);
            const int oy = cy - 24 - int(prog * 44.0f);
            const unsigned oa = static_cast<unsigned>(clampf((1.0f - prog * 0.7f) * 15.0f, 3.0f, 15.0f));
            const uint16_t orbCol = tankTheme == TankTheme::Sakura ? rgb(255, 206, 230)
                                  : tankTheme == TankTheme::Aurora ? rgb(184, 248, 255)
                                  : rgb(255, 236, 162);
            blendEllipse(p, ox, oy, 8, 8, orbCol, oa / 2);
            blendEllipse(p, ox, oy, 4, 4, rgb(255, 254, 242), oa);
            if (ox >= 3 && ox < W - 3 && oy >= 3 && oy < H - 3) {
                blendPixel(p[oy * W + ox - 6], rgb(255, 252, 214), oa);
                blendPixel(p[oy * W + ox + 6], rgb(255, 252, 214), oa);
                blendPixel(p[(oy - 6) * W + ox], rgb(255, 252, 214), oa);
                blendPixel(p[(oy + 6) * W + ox], rgb(255, 252, 214), oa);
            }
        }
    }
    // Cute plump colorful pellets (plus smooth final-2s sand-sink dissolving into seabed!).
    const float pelBottomHold = allSwimmingFishFull() ? 10.0f : 6.0f;
    for (int i = 0; i < MAX_FOOD; ++i) {
        const auto &pellet = food[i];
        if (!pellet.active) continue;
        const int variant = (fabsf(pellet.drift) > 0.01f || pellet.sink != 13.0f) ? (i % 3) : 0;
        float dissolve = 0.0f;
        if (pellet.settledAt >= 0.0f) {
            const float rem = pelBottomHold - (time - pellet.settledAt);
            if (rem < 2.0f) dissolve = clampf((2.0f - rem) * 0.5f, 0.0f, 1.0f);
        }
        drawPellet(p, int(pellet.x), int(pellet.y), variant, night, pellet.starlight, time, dissolve, pellet.fairy);
    }
    // v8.0 Four Themes' Exclusive Hand-Painted Miniature Landmarks on the mid-background sand ridge (x=124)!
    {
        const int lmX = 124 + midBackPx;
        const int lmBotY = 213;
        blendEllipse(p, lmX, lmBotY + 1, 13, 3, sceneColor(94, 88, 78), 5);
        if (tankTheme == TankTheme::Sakura) {
            // Miniature mossy Japanese stone lantern (toro) with warm honey-gold glowing window!
            const float lanPulse = 0.78f + 0.22f * fastSin(ambientTime * 2.6f);
            const unsigned gA = static_cast<unsigned>((night > 0.35f ? 6.5f : 3.0f) * lanPulse);
            blendEllipse(p, lmX, lmBotY - 16, 17, 15, rgb(255, 212, 128), std::max(1u, gA / 2u));
            blendEllipse(p, lmX, lmBotY - 16, 9, 8, rgb(255, 238, 178), gA);
            drawV4Sprite(p, v4_sprites::theme_sakura_lantern, lmX, lmBotY - 16, false, pRed, pGreen, pBlue);
        } else if (tankTheme == TankTheme::Aurora) {
            // Glowing pastel cyan-violet arctic ice crystal cluster!
            const float cryPulse = 0.72f + 0.28f * fastSin(ambientTime * 2.2f);
            const unsigned cA = static_cast<unsigned>((night > 0.35f ? 6.5f : 3.5f) * cryPulse);
            blendEllipse(p, lmX, lmBotY - 13, 18, 16, rgb(134, 238, 255), std::max(1u, cA / 2u));
            blendEllipse(p, lmX, lmBotY - 13, 10, 10, rgb(204, 248, 255), cA);
            drawV4Sprite(p, v4_sprites::theme_ice_crystal, lmX, lmBotY - 13, false, pRed, pGreen, pBlue);
        } else if (tankTheme == TankTheme::Amber) {
            // Retro brass café underwater oil lantern radiating warm flickering candlelight!
            const float flk = 0.80f + 0.20f * fastSin(ambientTime * 5.8f);
            const unsigned lA = static_cast<unsigned>((night > 0.35f ? 7.5f : 4.5f) * flk);
            blendEllipse(p, lmX, lmBotY - 16, 26, 20, rgb(255, 194, 102), std::max(1u, lA / 3u));
            blendEllipse(p, lmX, lmBotY - 16, 15, 13, rgb(255, 224, 146), std::max(2u, lA * 2u / 3u));
            blendEllipse(p, lmX, lmBotY - 16, 7, 7, rgb(255, 248, 208), lA);
            drawV4Sprite(p, v4_sprites::theme_amber_lamp, lmX, lmBotY - 19, false, pRed, pGreen, pBlue);
        } else {
            // Sunlit shallow reef: swaying hand-painted pink-peach staghorn sea coral!
            const float cSway = fastSin(ambientTime * 1.4f) * 1.6f + tiltX * 2.5f;
            drawV4SpriteAnchored(p, v4_sprites::theme_coral, lmX, lmBotY, false, pRed, pGreen, pBlue, cSway, 0.5f, ambientTime * 2.0f);
        }
    }
    // Cozy hand-drawn cobblestone cave with subtle grounded shadow & knock wobble!
    const int knockShift = caveKnockBounce > 0.01f ? int(sinf(caveKnockBounce * 18.8f) * 2.5f * caveKnockBounce) : 0;
    blendEllipse(p, caveX + midBackPx, caveY + 23, 38, 6, sceneColor(94, 88, 78), 6);
    drawHotOrProp(0, prop_sprites::cave, caveX + midBackPx + knockShift, caveY + 25, pRed, pGreen, pBlue);
    // v8.0 Cold-Weather Cozy Warm Hearth Glow softly shining inside the Stone Cave archway (temp <= 5°C)!
    if (isColdWeatherActive()) {
        const float hFlick = 0.82f + 0.18f * fastSin(ambientTime * 4.8f);
        const int hx = caveX + midBackPx + knockShift + 1;
        const int hy = caveY + 12;
        const unsigned aOut = static_cast<unsigned>((night > 0.35f ? 6.2f : 4.2f) * hFlick);
        const unsigned aMid = static_cast<unsigned>((night > 0.35f ? 10.0f : 6.8f) * hFlick);
        blendEllipse(p, hx, hy, 19, 14, rgb(255, 148, 56), aOut);
        blendEllipse(p, hx, hy + 1, 11, 9, rgb(255, 198, 96), aMid);
        blendEllipse(p, hx, hy + 2, 5, 4, rgb(255, 242, 178), std::min(13u, aMid + 3u));
    }
    // v8.0 Sakura Theme Exclusive: Blossoming Sakura Branch arching gracefully over the Stone Cave crown!
    if (tankTheme == TankTheme::Sakura) {
        const int bx = clampf(float(caveX + midBackPx + knockShift + 14), 26.0f, float(W - 22));
        const int by = caveY - 17 + int(fastSin(ambientTime * 1.3f) * 1.2f);
        drawV4Sprite(p, v4_sprites::theme_sakura_branch, bx, by, false, pRed, pGreen, pBlue);
    }
    // v9.0 Snowy Outdoor Weather: Soft hand-painted crayon snow cap draped over the Stone Cave crown!
    if (liveWeather == WeatherKind::Snow) {
        const int scx = caveX + midBackPx + knockShift;
        const int scy = caveY - 15;
        const uint16_t snowInk = night > 0.45f ? rgb(56, 78, 114) : rgb(84, 114, 152);
        const uint16_t snowSh = night > 0.45f ? rgb(148, 178, 214) : rgb(206, 228, 246);
        const uint16_t snowHi = night > 0.45f ? rgb(194, 220, 244) : rgb(250, 254, 255);
        // Subtle crayon outline rim + soft snow blanket hugging the cobblestone arch
        blendEllipse(p, scx, scy + 1, 24, 6, snowInk, 7u);
        blendEllipse(p, scx - 11, scy + 4, 12, 5, snowInk, 7u);
        blendEllipse(p, scx + 11, scy + 4, 11, 5, snowInk, 7u);
        blendEllipse(p, scx, scy + 2, 22, 5, snowSh, 13u);
        blendEllipse(p, scx - 10, scy + 4, 10, 4, snowSh, 12u);
        blendEllipse(p, scx + 11, scy + 4, 9, 4, snowSh, 12u);
        blendEllipse(p, scx, scy, 20, 4, snowHi, 15u);
        blendEllipse(p, scx - 10, scy + 2, 9, 3, snowHi, 14u);
        blendEllipse(p, scx + 10, scy + 2, 8, 3, snowHi, 14u);
        // Subtle frosted cream snow tufts along seafloor sand ridges
        blendEllipse(p, 48 + fgSandPx, 229, 18, 3, snowHi, 5u);
        blendEllipse(p, 168 + fgSandPx, 231, 22, 3, snowHi, 5u);
        blendEllipse(p, 266 + fgSandPx, 229, 16, 3, snowHi, 5u);
    }
    // If the user knocked on an occupied cave, ONLY show the peeking face while that exact resident is STILL Hidden inside!
    if (time < cavePeekUntil && !caveDragged && !caveSettling &&
        cavePeekFishIdx >= 0 && cavePeekFishIdx < activeFishCount &&
        fish[cavePeekFishIdx].activity == FishActivity::Hidden &&
        fish[cavePeekFishIdx].species == cavePeekSpecies) {
        const float rem = cavePeekUntil - time;
        const float out = rem > 2.4f ? (2.8f - rem) / 0.4f : rem < 0.45f ? rem / 0.45f : 1.0f;
        const int px = caveX + midBackPx - 1 - int(clampf(out, 0.0f, 1.0f) * 8.0f);
        const int py = caveY + 8 + int(sinf(time * 3.4f) * 1.5f);
        const auto *fc = fishCacheReady ? &fishCache[cavePeekSpecies] : nullptr;
        drawFish(p, cavePeekSpecies, px, py, -1, 0.86f, time * 2.5f,
                 fmodf(time, 2.2f) > 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                 fRed, fGreen, fBlue, fc ? fc->pixels : nullptr, fc ? fc->w : 0, fc ? fc->h : 0);
        if (out > 0.65f) drawQuestionMark(p, px - 2, std::max(16, py - 20));
    }

    // Gentle translucent Swirling Water Vortex (summoned by drawing a finger circle!) drawn behind orbiting fish!
    if (vortexStrength > 0.04f) {
        const int vx = int(vortexCx + 0.5f), vy = int(vortexCy + 0.5f);
        const uint16_t vCore = night > 0.4f ? rgb(146, 224, 255) : rgb(212, 252, 250);
        const uint16_t vRim  = night > 0.4f ? rgb(196, 240, 255) : rgb(246, 255, 252);
        const unsigned coreA = static_cast<unsigned>(clampf(vortexStrength * 5.0f, 1.0f, 5.0f));
        blendEllipse(p, vx, vy, 22, 13, vCore, coreA);
        blendEllipse(p, vx, vy, 10, 6, vRim, std::min(7u, coreA + 2u));
        for (int arm = 0; arm < 3; ++arm) {
            const float armOff = float(arm) * 2.094395f + vortexAngle;
            for (int step = 1; step <= 18; ++step) {
                const float t = float(step) / 18.0f;
                const float rX = 7.0f + t * 44.0f;
                const float rY = 4.5f + t * 25.0f;
                const float ang = armOff - vortexDir * t * 3.1f;
                const int sx = vx + int(cosf(ang) * rX);
                const int sy = vy + int(sinf(ang) * rY);
                const float edgeFade = (t < 0.2f ? (t / 0.2f) : (1.0f - (t - 0.2f) / 0.85f));
                const unsigned a = static_cast<unsigned>(clampf(vortexStrength * edgeFade * 11.0f, 1.0f, 11.0f));
                if (sx >= 2 && sx < W - 2 && sy >= 26 && sy < H - 14) {
                    blendEllipse(p, sx, sy, (step % 5 == 0) ? 2 : 1, 1, (step % 3 == 0) ? vRim : vCore, a);
                }
            }
        }
    }

    // PASS 1 (3D Mid Layer): mid-depth fish (0.34 <= z < 0.72) + cave/grass transitions
    // drawn IN FRONT of ribbon kelp & cave, and BEHIND foreground seagrass clumps!
    drawFishPass(1);
    // Visiting Hidden Mystery Resident glowing gently across the tank!
    if (visitor.active) {
        const int vx = int(visitor.x), vy = int(visitor.y);
        blendEllipse(p, vx, vy, 20, 16, rgb(255, 245, 202), 4);
        drawFish(p, visitor.species, vx, vy, visitor.vx >= 0 ? 1 : -1, 1.05f, visitor.phase,
                 false, 0.0f, 1.5f, 0.0f, 0.0f, 0.0f);
    }
    // Eco-attracted Drop-In Wild Guest (gentle inviting twinkle halo + tap to adopt into tank)!
    if (dropIn.active) {
        const int gx = int(dropIn.x), gy = int(dropIn.y);
        const auto *fc = fishCacheReady ? &fishCache[dropIn.species] : nullptr;
        if (!dropIn.leaving) {
            blendEllipse(p, gx, gy, 17, 13, rgb(216, 250, 244), 3);
            const int sx = gx + int(cosf(time * 3.2f) * 14.0f);
            const int sy = gy - 11 + int(sinf(time * 4.0f) * 3.0f);
            if (sx >= 1 && sx < W - 1 && sy >= 18 && sy < H - 1) {
                p[sy * W + sx] = rgb(255, 252, 224);
                p[sy * W + sx - 1] = p[sy * W + sx + 1] = rgb(255, 238, 162);
            }
        }
        const bool gMood = dropIn.mood != FishMood::None && time < dropIn.moodUntil;
        const EyeExpr gEye = (gMood && (dropIn.mood == FishMood::Heart || dropIn.mood == FishMood::Note))
                           ? EyeExpr::Happy : (fmodf(time, 5.2f) < 0.16f ? EyeExpr::Blink : EyeExpr::Normal);
        drawFish(p, dropIn.species, gx, gy, dropIn.vx >= 0 ? 1 : -1, 1.0f, dropIn.phase,
                 fmodf(time, 5.2f) < 0.16f, 0.0f, 0.0f, 0.0f, dropIn.vy, 0.0f,
                 fRed, fGreen, fBlue, fc ? fc->pixels : nullptr, fc ? fc->w : 0, fc ? fc->h : 0,
                 FishQuirk::None, gMood, dropIn.facing, gEye);
        if (gMood) {
            const int gh = fish_sprites::sprites[dropIn.species].displayHeight;
            drawFishMood(p, gx + (dropIn.vx >= 0 ? 10 : -10), gy - gh / 2 - 10, dropIn.mood, time, night);
        }
    }
    // Gracefully departing fish waving goodbye out the edge of the tank!
    for (const auto &lf : leaving) {
        if (!lf.active) continue;
        const int lx = int(lf.x), ly = int(lf.y);
        const auto *fc = fishCacheReady ? &fishCache[lf.species] : nullptr;
        drawFish(p, lf.species, lx, ly, lf.vx >= 0 ? 1 : -1, 1.0f, lf.phase,
                 false, 0.0f, 0.0f, 0.0f, lf.vy, 0.0f,
                 fRed, fGreen, fBlue, fc ? fc->pixels : nullptr, fc ? fc->w : 0, fc ? fc->h : 0,
                 FishQuirk::None, true);
        if (lx >= 12 && lx <= W - 12) {
            const int lh = fish_sprites::sprites[lf.species].displayHeight;
            drawFishMood(p, lx - (lf.vx >= 0 ? 8 : -8), ly - lh / 2 - 9, lf.mood, time, night);
        }
    }
    // Interactive mid-foreground wonders (Nighttime Peeking Mermaid, Drift Bottle & rising Charm!).
    drawMidgroundWonder(p, night, fRed, fGreen, fBlue);
    // Foreground crayon shelter clumps drawn after fish for real natural occlusion.
    const int grassOrder[GrassCount] = {
        Grass[0].root + int(grassY[0] - Grass[0].restY) < Grass[1].root + int(grassY[1] - Grass[1].restY) ? 0 : 1,
        Grass[0].root + int(grassY[0] - Grass[0].restY) < Grass[1].root + int(grassY[1] - Grass[1].restY) ? 1 : 0,
    };
    for (int order = 0; order < GrassCount; ++order) {
        const int i = grassOrder[order];
        const auto &patch = Grass[i];
        const int patchX = grassX[i] + fgGrassPx;
        const int root = patch.root + int(grassY[i] - patch.restY);
        const float stirDist = fabsf(stirX - grassX[i]);
        const float localStir = (stirEnergy > 0.08f && stirDist < 65.0f)
            ? clampf(stirVx * 0.12f * stirEnergy * (1.0f - stirDist / 65.0f), -8.0f, 8.0f) : 0.0f;
        const float swayTip = tiltX * (i ? 9.0f : 7.0f) + slosh * 0.14f + localStir + grassFishBrush[i] + windyGust * 0.55f;
        const float phase = ambientTime * (i ? .82f : 1.02f) + i * 1.9f;
        blendEllipse(p, patchX, root + 3, i ? 24 : 29, 4, sceneColor(84, 92, 84), 5);
        drawHotOrProp(i ? 2 : 1, i ? prop_sprites::grass_right : prop_sprites::grass_left,
                      patchX, root + (i ? 6 : 5), pRed, pGreen, pBlue, false,
                      swayTip, 2.0f, 2.4f, phase);
        // Soft bioluminescent bud glow in twilight / quiet mode.
        if (night > 0.15f) {
            const float pulse = 0.65f + 0.35f * sinf(ambientTime * 1.5f + i * 2.1f);
            const unsigned glowA = static_cast<unsigned>(clampf(night * pulse * 9.0f, 0.0f, 9.0f));
            if (i == 1) {
                // Align with the 3 luminous pearl buds on grass-right (56x68).
                const int buds[3][2] = {{-11, -24}, {1, -38}, {11, -33}};
                for (const auto &b : buds) {
                    blendEllipse(p, patchX + b[0], root + 6 + b[1], 6, 6, rgb(252, 245, 184), glowA);
                }
            } else {
                // Align with the 3 cozy pink buds on grass-left (66x52).
                const int buds[3][2] = {{-12, -19}, {-2, -31}, {13, -20}};
                for (const auto &b : buds) {
                    blendEllipse(p, patchX + b[0], root + 5 + b[1], 5, 5, rgb(255, 214, 198), glowA);
                }
            }
        }
    }
    // Classic adorable front-facing peering faces & floating badges for fish hiding/peeking in seagrass!
    for (int i = 0; i < activeFishCount; ++i) {
        const auto &f = fish[i];
        if (f.grassPatch < 0) continue;
        const auto &patch = Grass[f.grassPatch];
        const int patchX = grassX[f.grassPatch] + fgGrassPx;
        if (f.activity == FishActivity::PeekGrass) {
            if (f.peekFront) {
                // Restored fan-favorite: plump front-facing fish face peeking straight out through the seagrass leaves!
                const int fx = patchX + (f.grassSlot ? 6 : -5) + int(sinf(time * 2.4f + f.phase) * 1.5f);
                const int fy = int(grassY[f.grassPatch]) - 11 + int(sinf(time * 3.8f + f.phase) * 1.8f);
                const auto &sp = species[f.species];
                const uint16_t ink = applyTint(rgb(39, 47, 78), fRed, fGreen, fBlue);
                const uint16_t bodyCol = applyTint(sp.body, fRed, fGreen, fBlue);
                const uint16_t finCol = applyTint(sp.fins, fRed, fGreen, fBlue);
                const uint16_t cheekCol = applyTint(rgb(255, 166, 174), fRed, fGreen, fBlue);
                const uint16_t whiteCol = applyTint(rgb(255, 253, 244), fRed, fGreen, fBlue);
                const int finWig = int(sinf(time * 7.0f + f.phase) * 1.5f);
                // Tiny peeking side finlets
                ellipse(p, fx - 10, fy + 1 + finWig, 3, 2, ink);
                ellipse(p, fx - 10, fy + 1 + finWig, 2, 1, finCol);
                ellipse(p, fx + 10, fy + 1 - finWig, 3, 2, ink);
                ellipse(p, fx + 10, fy + 1 - finWig, 2, 1, finCol);
                // Plump round front-facing crayon head
                ellipse(p, fx, fy, 9, 7, ink);
                ellipse(p, fx, fy, 8, 6, bodyCol);
                blendEllipse(p, fx, fy - 3, 5, 2, whiteCol, 4);
                // Two big curious front-facing eyes peering right at you (with natural blinking & subtle glance)!
                const bool blinking = fmodf(time + f.phase * 0.21f, 3.6f) > 3.40f;
                const int glance = int(roundf(sinf(time * 1.1f + f.phase) * 0.85f));
                for (const int eo : {-4, 4}) {
                    if (blinking) {
                        rect(p, fx + eo - 2, fy - 1, 5, 1, ink);
                    } else {
                        ellipse(p, fx + eo, fy - 1, 3, 3, whiteCol);
                        ellipse(p, fx + eo + glance, fy - 1, 2, 2, ink);
                        const int hx = fx + eo + glance - 1, hy = fy - 2;
                        if (hx >= 0 && hx < W && hy >= 0 && hy < H) p[hy * W + hx] = whiteCol;
                    }
                }
                // Rosy cheeks + cute tiny curious 'o' mouth!
                if (fy + 2 < H) {
                    if (fx - 6 >= 0) blendPixel(p[(fy + 2) * W + (fx - 6)], cheekCol, 12);
                    if (fx + 6 < W) blendPixel(p[(fy + 2) * W + (fx + 6)], cheekCol, 12);
                    if (fx >= 1 && fx < W - 1) p[(fy + 2) * W + fx] = ink;
                }
                drawQuestionMark(p, fx, std::max(12, fy - 14));
            } else if (fabsf(f.x - patchX) >= 8) {
                const int qx = int(f.x) + patch.exitDirection * 13;
                const int qy = std::max(12, int(f.y) - 21 + int(sinf(time * 3.1f + f.phase) * 1.5f));
                drawQuestionMark(p, qx, qy);
            }
        } else if (f.activity == FishActivity::HiddenGrass && !f.hiding && quiet) {
            const float cycle = fmodf(time * 0.48f + i * 0.41f, 1.0f);
            const int zx = patchX + (f.grassSlot ? 8 : -8) + int(sinf(cycle * 6.283f) * 2.5f);
            const int zy = int(grassY[f.grassPatch]) - 24 - int(cycle * 14.0f);
            const unsigned alpha = static_cast<unsigned>(clampf((1.0f - cycle) * 18.0f, 0.0f, 14.0f));
            drawSleepZ(p, zx, zy, cycle > 0.5f, alpha, night);
        }
    }
    // PASS 2 (3D Front-Glass Layer): Close foreground fish (z >= 0.72) swim RIGHT IN FRONT of seagrass clumps!
    drawFishPass(2);
    // Night-Exclusive Cute Glowing Lanternfish Visitor (casts dynamic colored underwater halo!)
    if (lantern.active) {
        const float pulseAmt = time < lantern.pulseUntil ? clampf((lantern.pulseUntil - time) / 1.4f, 0.0f, 1.0f) : 0.0f;
        drawLanternfish(p, int(lantern.x) + midBackPx, int(lantern.y),
                        lantern.vx >= 0.0f ? 1 : -1, lantern.phase, lantern.bulbColor, pulseAmt, night, fRed, fGreen, fBlue);
    }
    // Gentle Hydrate / Stretch Reminder: cute floating mini water-cup speech bubble above our messenger fish!
    if (hydratePrompt && hydrateFishIdx >= 0 && hydrateFishIdx < activeFishCount) {
        const auto &hf = fish[hydrateFishIdx];
        const int bx = int(clampf(hf.x, 34.0f, float(W - 34)));
        const int by = int(clampf(hf.y - 30.0f + sinf(time * 3.6f) * 2.0f, 44.0f, 148.0f));
        const uint16_t ink = rgb(39, 47, 78);
        const uint16_t cream = rgb(255, 250, 236);
        const uint16_t waterCol = rgb(104, 206, 246);
        const uint16_t waterHi = rgb(198, 244, 255);
        // Speech bubble card + tail pointing down to the fish
        triangle(p, {bx - 4, by + 9}, {bx + 4, by + 9}, {bx, by + 15}, ink);
        roundedCard(p, bx - 13, by - 11, 26, 22, 8, ink);
        roundedCard(p, bx - 11, by - 9, 22, 18, 6, cream);
        triangle(p, {bx - 3, by + 8}, {bx + 3, by + 8}, {bx, by + 13}, cream);
        // Cute mini glass of cool blue water + rim highlight + sparkle droplet!
        rect(p, bx - 5, by - 5, 10, 11, ink);
        rect(p, bx - 4, by - 4, 8, 9, rgb(240, 250, 254));
        rect(p, bx - 4, by - 1, 8, 6, waterCol);
        rect(p, bx - 3, by - 1, 6, 1, waterHi);
        rect(p, bx - 3, by + 1, 1, 3, waterHi);
        // Tiny blue water droplet popping above the glass
        const int dy = int(sinf(time * 6.0f) * 1.5f);
        if (by - 7 + dy >= 1) p[(by - 7 + dy) * W + bx + 6] = waterCol;
    }
    // Swaying hand-painted storybook crayon Coral-Pink Sea Anemone (draggable & gently settles onto the sand!).
    {
        const int ax = int(anemoneX + 0.5f) + fgSandPx, ay = int(anemoneY + 0.5f);
        const float bounce = anemoneBounce > 0.01f ? fastSin(anemoneBounce * 12.5f) * 3.8f * anemoneBounce : 0.0f;
        const int squashY = anemoneBounce > 0.02f ? int(roundf(fastSin(anemoneBounce * 15.0f) * 3.0f * anemoneBounce)) : 0;
        const float liftFrac = clampf((AnemoneDefaultY - anemoneY) / 90.0f, 0.0f, 1.0f);
        blendEllipse(p, ax, int(AnemoneDefaultY) + 3, std::max(6, int(14.0f - liftFrac * 5.0f)), 3,
                     sceneColor(102, 88, 78), static_cast<unsigned>(std::max(2, int(6.0f - liftFrac * 3.0f))));
        if (night > 0.35f) {
            blendEllipse(p, ax, ay - 14, 18, 12, rgb(255, 186, 206), 2);
        }
        const float swayTip = tiltX * 4.5f + bounce + anemoneFishBrush * 0.85f;
        drawV4SpriteAnchored(p, v4_sprites::anemone, ax, ay + 4, false, pRed, pGreen, pBlue,
                             swayTip, 1.8f, ambientTime * 2.2f, H, squashY);
    }
    // Hand-painted storybook crayon Garden Eels peeking out of sand burrows, swaying & turning curiously!
    for (int ei = 0; ei < GardenEelCount; ++ei) {
        const auto &e = eels[ei];
        const int bx = int(e.x) + fgSandPx, by = int(e.y);
        blendEllipse(p, bx, by + 1, 5, 2, sceneColor(134, 112, 86), 9);
        const bool nibbling = time < e.nibbleUntil;
        const float nibAmt = nibbling ? fastSin(clampf((e.nibbleUntil - time) / 0.95f, 0.0f, 1.0f) * 3.14159f) : 0.0f;
        const int h = int((e.maxH + nibAmt * 4.5f) * (1.0f - e.retract) + 0.5f);
        if (h < 3) continue;
        const float lookAmt = nibbling ? clampf(e.nibbleDir * (1.0f + nibAmt * 0.8f), -1.4f, 1.4f)
                                       : clampf(e.look, -1.0f, 1.0f);
        const bool flipLeft = lookAmt < 0.0f;
        const auto &eelSp = e.style ? v4_sprites::eel_striped : v4_sprites::eel_spotted;
        // Smoothly slide the eel sprite up from its burrow hole at y=by (strictly clipped at maxBottomY=by)!
        const int visibleH = std::min(int(eelSp.height), h + 4);
        const int eelBottomY = by + (int(eelSp.height) - visibleH);
        const float swayTip = lookAmt * 2.4f + tiltX * 4.2f;
        drawV4SpriteAnchored(p, eelSp, bx + (flipLeft ? -1 : 1), eelBottomY, flipLeft, pRed, pGreen, pBlue,
                             swayTip, 1.9f, e.phase, by);
        // Subtle cozy sand rim right over the burrow lip so the eel looks genuinely planted in sand!
        blendEllipse(p, bx, by + 1, 4, 1, sceneColor(246, 224, 178), 11);
    }
    // v11.0 Daytime Underwater Caustics Light Net shimmering across the seabed sand (zero-overhead SWAR spans!)
    if (night < 0.55f) {
        const float cStrength = (1.0f - night / 0.55f) * (liveWeather == WeatherKind::Cloudy ? 0.52f : 1.0f);
        const unsigned caA = std::max(1u, static_cast<unsigned>(cStrength * 4.5f));
        const unsigned caInv = 16u - caA;
        const uint16_t caCol = tankTheme == TankTheme::Aurora ? rgb(198, 248, 255)
                             : tankTheme == TankTheme::Sakura ? rgb(255, 238, 242) : rgb(255, 250, 214);
        const uint32_t caPack = packRgb565(caCol) * caA + 0x01004008u;
        const float waveT = ambientTime * 1.45f;
        for (int cy = 204; cy <= 234; cy += 3) {
            uint16_t *row = p + cy * W;
            const float rowPh = float(cy - 204) * 0.24f;
            for (int k = 0; k < 3; ++k) {
                const float baseX = 56.0f + float(k) * 98.0f + fastSin(waveT + rowPh + float(k) * 2.1f) * 22.0f + slosh * 0.65f;
                const int halfW = 11 + int(fastCos(waveT * 0.85f + float(k) * 1.7f - rowPh) * 5.0f);
                const int x0 = std::max(10, int(baseX) - halfW);
                const int x1 = std::min(W - 11, int(baseX) + halfW);
                if (x0 <= x1) blendSpanFast(row, x0, x1, caPack, caInv);
            }
        }
    }
    // v10.0 Night-Only Bioluminescent Sand Ripples & Footprints (glowing cyan-teal on seabed!)
    if (night > 0.35f) {
        const uint16_t bioOuter = rgb(58, 224, 246);
        const uint16_t bioCore = rgb(192, 255, 255);
        for (const auto &bs : bioSand) {
            if (!bs.active) continue;
            const float fade = clampf(1.0f - bs.age / 1.55f, 0.0f, 1.0f);
            const float grow = 1.0f + bs.age * 0.45f;
            const int bx = int(bs.x + 0.5f) + fgSandPx;
            const int by = int(bs.y + 0.5f);
            const int rx = std::max(3, int(bs.r * grow));
            const int ry = std::max(2, int(bs.r * 0.36f * grow));
            const unsigned aOut = std::max(1u, static_cast<unsigned>(fade * 8.5f));
            const unsigned aIn = std::max(1u, static_cast<unsigned>(fade * 13.0f));
            blendEllipse(p, bx, by, rx, ry, bioOuter, aOut);
            blendEllipse(p, bx, by, std::max(2, rx / 2), std::max(1, ry / 2), bioCore, aIn);
        }
    }
    // v13.0 Tactile Seabed Fine Sand Puffs (kicked up gently by fingertip swipes, crab & board shake!)
    {
        const uint16_t puffOut = sceneColor(246, 224, 174);
        const uint16_t puffIn = sceneColor(255, 244, 212);
        for (const auto &sp : sandPuffs) {
            if (!sp.active) continue;
            const float fade = clampf(1.0f - sp.age / 1.35f, 0.0f, 1.0f);
            const float swell = 1.0f + sp.age * 0.55f;
            const int sx = int(sp.x + 0.5f) + fgSandPx;
            const int sy = int(sp.y + 0.5f);
            const int rx = std::max(2, int(sp.r * swell + 0.5f));
            const int ry = std::max(2, int(sp.r * 0.72f * swell + 0.5f));
            const unsigned aOut = std::max(1u, static_cast<unsigned>(fade * 6.0f));
            const unsigned aIn = std::max(1u, static_cast<unsigned>(fade * 9.0f));
            blendEllipse(p, sx, sy, rx, ry, puffOut, aOut);
            blendEllipse(p, sx, sy - 1, std::max(1, rx / 2), std::max(1, ry / 2), puffIn, aIn);
        }
    }
    // Cute baby sand crab patrolling the sunny foreground sand bed (draggable & flutters softly down!).
    {
        const bool lifted = crabDragged || crabSettling;
        const bool shy = !lifted && time < crabShyUntil;
        const bool walking = lifted || (!shy && crabPause <= 0.0f);
        const bool waving = lifted || (!shy && time < crabWaveUntil) || crabHop > 0.22f;
        const int walkBob = (!lifted && walking) ? int(fabsf(sinf(crabWalk * 6.0f)) * 1.4f) : 0;
        const int hopLift = (!lifted && crabHop > 0.01f) ? int(sinf(crabHop * 3.14159f) * 6.0f) : 0;
        const int shyDuck = shy ? 6 : 0;
        const int cx = int(crabX + 0.5f) + fgSandPx;
        const int bottomY = int(crabY + 0.5f) - walkBob - hopLift + shyDuck;
        const float liftFrac = clampf((float(CrabBottomY) - crabY) / 90.0f, 0.0f, 1.0f);
        blendEllipse(p, cx, CrabBottomY - 1, std::max(7, int(16.0f - liftFrac * 6.0f)), 3,
                     sceneColor(102, 92, 82), static_cast<unsigned>(std::max(2, int(5.0f - liftFrac * 3.0f))));
        drawAnimatedCrab(p, getProp(6, prop_sprites::crab), cx, bottomY,
                         walking, waving, shy, crabWalk, time, fRed, fGreen, fBlue);
        if (shy) {
            // Cozy little sand pillow tucked over its lower half when shy!
            blendEllipse(p, cx, CrabBottomY - 1, 17, 5, sceneColor(246, 224, 178), 15);
            blendEllipse(p, cx, CrabBottomY - 3, 13, 3, sceneColor(252, 236, 198), 11);
        }
        if (crabHop > 0.35f) {
            drawExclamation(p, cx, std::max(12, bottomY - 24));
        }
    }
    // Interactive Sand Treasure Hunt: subtly glinting buried starfish/conch/sea-glass waiting to be brushed out!
    if (treasure.active) {
        const int tx = int(treasure.x + 0.5f), ty = int(treasure.y + 0.5f);
        const uint16_t tInk = sceneColor(48, 52, 82);
        if (!treasure.revealed) {
            const uint16_t tipCol = treasure.kind == 0 ? rgb(252, 146, 134)
                                  : treasure.kind == 1 ? rgb(164, 232, 220) : rgb(146, 224, 255);
            ellipse(p, tx, ty + 1, 5, 2, sceneColor(178, 152, 114));
            triangle(p, {tx - 4, ty + 1}, {tx + 4, ty + 1}, {tx, ty - 4}, tInk);
            triangle(p, {tx - 2, ty + 1}, {tx + 2, ty + 1}, {tx, ty - 3}, tipCol);
            const float cyc = fmodf(time * 0.85f, 1.0f);
            if (cyc < 0.36f) {
                const float gl = sinf((cyc / 0.36f) * 3.14159f);
                const unsigned ga = static_cast<unsigned>(clampf(gl * 15.0f, 2.0f, 15.0f));
                const int gy = ty - 5;
                if (tx >= 4 && tx < W - 4 && gy >= 28 && gy < H - 4) {
                    blendPixel(p[gy * W + tx], rgb(255, 254, 224), ga);
                    blendPixel(p[gy * W + tx - 2], rgb(255, 240, 162), ga * 2 / 3);
                    blendPixel(p[gy * W + tx + 2], rgb(255, 240, 162), ga * 2 / 3);
                    blendPixel(p[(gy - 2) * W + tx], rgb(255, 240, 162), ga * 2 / 3);
                    blendPixel(p[(gy + 2) * W + tx], rgb(255, 240, 162), ga * 2 / 3);
                }
            }
        } else {
            const float pop = treasure.age < 0.55f ? sinf((treasure.age / 0.55f) * 3.14159f) * 16.0f : 0.0f;
            const float fade = treasure.age > 3.8f ? clampf((4.8f - treasure.age), 0.0f, 1.0f) : 1.0f;
            const unsigned ta = static_cast<unsigned>(clampf(fade * 16.0f, 2.0f, 16.0f));
            const int ry = ty - 4 - int(pop);
            blendEllipse(p, tx, ty + 2, 7, 2, sceneColor(118, 102, 86), std::max(1u, ta / 3u));
            blendEllipse(p, tx, ry, 9, 9, rgb(255, 246, 188), std::max(1u, ta / 4u));
            if (treasure.kind == 0) {
                drawBottleCharm(p, tx, ry, 0, ta, 2);
            } else if (treasure.kind == 1) {
                drawBottleCharm(p, tx, ry, 1, ta, 2);
            } else {
                blendEllipse(p, tx, ry, 6, 5, tInk, ta);
                blendEllipse(p, tx, ry, 4, 3, rgb(124, 228, 248), ta);
                blendEllipse(p, tx - 1, ry - 1, 2, 1, rgb(236, 254, 255), ta);
            }
        }
    }
    // Sunken Miniature Treasure Chest (right-corner open sand with bubble-surfing stream & coin pop!).
    {
        const int tcx = int(chestX + 0.5f) + fgSandPx;
        const int tcy = int(chestY + 0.5f);
        drawTreasureChest(p, tcx, tcy, time < chestOpenUntil, time, night, pRed, pGreen, pBlue);
    }
    // v6.0 Hand-Painted Crayon Seabed Air Stone Bubbler + Effervescent Rising Micro-Bubble Curtain!
    {
        const int asx = int(airStoneX + 0.5f) + fgSandPx;
        const int asy = int(airStoneY + 0.5f);
        const float liftFrac = clampf((AirStoneDefaultY - airStoneY) / 90.0f, 0.0f, 1.0f);
        blendEllipse(p, asx, int(AirStoneDefaultY) + 2, std::max(6, int(13.0f - liftFrac * 5.0f)), 2,
                     sceneColor(96, 86, 76), static_cast<unsigned>(std::max(2, int(5.0f - liftFrac * 3.0f))));
        if (airStoneMode > 0 && !airStoneDragged) {
            const unsigned fizzA = airStoneMode == 2 ? 5u : 3u;
            blendEllipse(p, asx - 1, asy - 9, airStoneMode == 2 ? 12 : 9, 4, rgb(212, 248, 255), fizzA);
        }
        drawV4Sprite(p, v4_sprites::air_stone, asx, asy - 4, false, pRed, pGreen, pBlue);
        for (const auto &ab : airBubbles) {
            if (!ab.active) continue;
            const int bx = int(ab.x + 0.5f) + fgSandPx;
            const int by = int(ab.y + 0.5f);
            if (bx >= 3 && bx < W - 3 && by >= 24 && by < H - 4) {
                drawBubble(p, bx, by, int(ab.r + 0.5f), night);
            }
        }
    }
    // Shy Shell-Swapping Mini Hermit Crab patrolling left-center sand (with optional spare shiny shell!).
    {
        if (hermit.spareActive) {
            const int spx = int(hermit.spareX + 0.5f) + fgSandPx;
            const int spy = int(hermit.spareY + 0.5f);
            const unsigned shimmer = 3u + unsigned(2.5f * (0.5f + 0.5f * fastSin(time * 5.0f)));
            blendEllipse(p, spx, spy - 4, 10, 7, rgb(255, 246, 198), shimmer);
            drawSpiralShell(p, spx, spy, hermit.spareStyle, -1, night, pRed, pGreen, pBlue);
        }
        const int hcx = int(hermit.x + 0.5f) + fgSandPx;
        const int hcy = int(hermit.y + 0.5f);
        drawHermitCrab(p, hcx, hcy, hermit.facing >= 0.0f ? 1 : -1, hermit.shellStyle,
                       time < hermit.hideUntil, time < hermit.danceUntil, time, night,
                       pRed, pGreen, pBlue, hermit.hideUntil - time);
        if (hermit.inspectUntil > time) {
            drawQuestionMark(p, hcx, std::max(24, hcy - 19));
        } else if (time < hermit.danceUntil) {
            drawFishMood(p, hcx, std::max(24, hcy - 19), FishMood::Note, time, night);
        }
    }
    // v10.0 Gravity-Rolling Iridescent Pearl Marble (tilts with board, bounces off props with chimes!)
    if (pearl.active) {
        const int px = int(pearl.x + 0.5f) + fgSandPx;
        const int py = int(pearl.y + 0.5f);
        const float lift = clampf((229.0f - pearl.y) / 48.0f, 0.0f, 1.0f);
        const int shR = std::max(3, int(6.5f - lift * 2.5f));
        blendEllipse(p, px, 233, shR, 2, sceneColor(96, 86, 78), static_cast<unsigned>(std::max(2, int(6.0f - lift * 3.0f))));
        // Soft pearlescent aura + dark crayon ink rim + blush-ivory marble body + rolling iridescent glint!
        blendEllipse(p, px, py, 8, 8, rgb(228, 246, 255), night > 0.4f ? 6 : 4);
        ellipse(p, px, py, 5, 5, sceneColor(48, 52, 82));
        ellipse(p, px, py, 4, 4, rgb(252, 240, 246));
        const int gx = px + int(fastCos(pearl.rot) * 2.2f);
        const int gy = py + int(fastSin(pearl.rot) * 2.2f);
        const uint16_t iridCol = ((int(time * 4.0f) & 1) == 0) ? rgb(176, 242, 252) : rgb(255, 212, 232);
        blendEllipse(p, gx, gy, 2, 2, iridCol, 11);
        ellipse(p, px - 2, py - 2, 1, 1, rgb(255, 255, 255));
    }
    // Collectible souvenir charm placed on the foreground sandy seabed (with 4 playful interactive mechanisms + zero-G snowglobe lift!).
    const float zeroGLift = snowglobeLift();
    if (equippedCharm >= 1 && equippedCharm <= SeabedCharmCount) {
        const bool animNow = (charmAnimAge >= 0.0f && charmAnimKind == equippedCharm);
        const int hopY = (animNow && (equippedCharm == 1 || equippedCharm == 2))
            ? -int(sinf(clampf(charmAnimAge / 0.80f, 0.0f, 1.0f) * 3.14159f) * (equippedCharm == 1 ? 10.0f : 6.0f))
            : 0;
        const int snowLiftY = zeroGLift > 0.01f ? -int(zeroGLift * 26.0f + fastSin(time * 4.5f) * 3.0f * zeroGLift) : 0;
        const int wobX = (animNow && equippedCharm == 4)
            ? int(sinf(charmAnimAge * 24.0f) * 2.5f * clampf(1.0f - charmAnimAge / 0.8f, 0.0f, 1.0f))
            : (animNow && equippedCharm == 1 ? int(sinf(charmAnimAge * 16.0f) * 2.0f) : 0)
            + (zeroGLift > 0.01f ? int(fastSin(time * 3.2f) * 6.0f * zeroGLift) : 0);
        const int chX = int(charmX + 0.5f) + fgSandPx + wobX;
        const int chY = int(charmY + 0.5f) + hopY + snowLiftY;
        const float liftFrac = clampf((CharmDefaultY - float(chY)) / 90.0f, 0.0f, 1.0f);
        blendEllipse(p, int(charmX + 0.5f) + fgSandPx, int(CharmDefaultY) + 5, std::max(4, int(9.0f - liftFrac * 4.0f)), 3,
                     sceneColor(102, 92, 82), static_cast<unsigned>(std::max(2, int(5.0f - liftFrac * 3.0f))));
        if (equippedCharm <= 3) {
            const uint16_t glowCol = (animNow && equippedCharm == 3) ? rgb(156, 246, 178)
                                   : (animNow && equippedCharm == 2) ? rgb(255, 198, 224)
                                   : rgb(255, 246, 198);
            const unsigned glowA = animNow ? 7u : (2u + unsigned(2.0f * (0.5f + 0.5f * sinf(ambientTime * 2.5f))));
            blendEllipse(p, chX, chY, animNow ? 13 : 8, animNow ? 13 : 8, glowCol, glowA);
            drawBottleCharm(p, chX, chY, equippedCharm - 1, 16, 1, fRed, fGreen, fBlue);
        } else {
            blendEllipse(p, chX, chY - 4, animNow ? 13 : 9, animNow ? 15 : 11, rgb(255, 242, 184), animNow ? 6 : 2);
            drawWonderSprite(p, wonder_sprites::bottle, chX, chY - 5, false, 16, 0, 0, 0, 0, 0, fRed, fGreen, fBlue);
            if (animNow) {
                const int floatY = std::max(24, chY - 22 - int(charmAnimAge * 9.0f));
                drawFishMood(p, chX, floatY, charmBottleMood, time, night);
            }
        }
    }
    // Expanding silky-smooth continuous shockwaves (Puffer mega-blast aqua ring, Koi Zen golden ripples, Jellyfish lantern wave)!
    for (const auto &w : shockWaves) {
        if (!w.active) continue;
        const float prog = clampf(w.age / w.duration, 0.0f, 1.0f);
        const float eased = 1.0f - (1.0f - prog) * (1.0f - prog);
        const int rx = std::max(5, int(6.0f + eased * w.maxRadius));
        const int ry = std::max(4, int((6.0f + eased * w.maxRadius) * (w.style == 1 ? 0.54f : 0.86f)));
        const unsigned a = static_cast<unsigned>(clampf((1.0f - prog) * (w.style == 0 ? 14.0f : 12.0f), 1.0f, 14.0f));
        const uint16_t ringCol = w.style == 1 ? rgb(255, 228, 134)
                               : w.style == 2 ? rgb(232, 188, 255)
                               : rgb(228, 252, 255);
        const uint16_t coreCol = w.style == 1 ? rgb(255, 248, 206)
                               : w.style == 2 ? rgb(250, 232, 255)
                               : rgb(255, 254, 248);
        static constexpr uint16_t rainbowCols[6] = {
            uint16_t((255>>3)<<11 | (156>>2)<<5 | (192>>3)),
            uint16_t((255>>3)<<11 | (202>>2)<<5 | (138>>3)),
            uint16_t((255>>3)<<11 | (242>>2)<<5 | (152>>3)),
            uint16_t((154>>3)<<11 | (242>>2)<<5 | (202>>3)),
            uint16_t((152>>3)<<11 | (222>>2)<<5 | (255>>3)),
            uint16_t((214>>3)<<11 | (182>>2)<<5 | (255>>3)),
        };
        const int cx = int(w.x), cy = int(w.y);
        const int segs = std::min(220, std::max(64, rx * 5));
        int prevX = -999, prevY = -999;
        for (int s = 0; s < segs; ++s) {
            const float ang = s * (6.283185f / float(segs));
            const int px = cx + int(cosf(ang) * rx);
            const int py = cy + int(sinf(ang) * ry);
            if (px == prevX && py == prevY) continue;
            prevX = px; prevY = py;
            const uint16_t rc = (w.style == 3) ? rainbowCols[(s * 6 / segs) % 6] : ringCol;
            const uint16_t cc = (w.style == 3) ? rainbowCols[((s * 6 / segs) + 1) % 6] : coreCol;
            if (px >= 1 && px < W - 1 && py >= 18 && py < H - 1) {
                blendPixel(p[py * W + px], cc, a);
                blendPixel(p[py * W + px + 1], rc, a * 2 / 3);
                if (w.style == 0 || w.style == 3) blendPixel(p[(py + 1) * W + px], rc, a * 2 / 3);
            }
            if (w.style == 3 && rx > 8 && (s & 1) == 0) {
                const int ix = cx + int(cosf(ang) * (rx - 4));
                const int iy = cy + int(sinf(ang) * std::max(3, ry - 4));
                if (ix >= 1 && ix < W - 1 && iy >= 18 && iy < H - 1) {
                    blendPixel(p[iy * W + ix], rainbowCols[((s * 6 / segs) + 3) % 6], a * 2 / 3);
                }
            }
        }
    }
    // Beluga's signature expanding Aquarium Bubble Rings (smooth glowing silver-aqua torus)!
    for (const auto &ring : bubbleRings) {
        if (!ring.active) continue;
        const float fade = clampf(1.0f - ring.age / 3.8f, 0.18f, 1.0f);
        const unsigned a = static_cast<unsigned>(fade * 14.0f);
        const int cx = int(ring.x), cy = int(ring.y);
        const int rx = std::max(6, int(ring.r));
        const int ry = std::max(3, int(ring.r * 0.44f));
        const uint16_t rim = rgb(212, 250, 255);
        const uint16_t shine = rgb(255, 254, 248);
        const int segs = std::min(120, std::max(48, rx * 6));
        int prevX = -999, prevY = -999;
        for (int s = 0; s < segs; ++s) {
            const float ang = s * (6.283185f / float(segs));
            const int px = cx + int(cosf(ang) * rx);
            const int py = cy + int(sinf(ang) * ry);
            if (px == prevX && py == prevY) continue;
            prevX = px; prevY = py;
            if (px >= 1 && px < W - 1 && py >= 18 && py < H - 1) {
                const uint16_t col = (sinf(ang) < -0.15f) ? shine : rim;
                blendPixel(p[py * W + px], col, a);
                blendPixel(p[(py + 1) * W + px], rim, a * 3 / 4);
                blendPixel(p[py * W + px + 1], col, a / 2);
            }
        }
    }
    // Floating sakura / koi petals & icy crystal stars!
    for (const auto &pt : petals) {
        if (!pt.active) continue;
        const float fade = clampf(1.0f - pt.age / 2.2f, 0.0f, 1.0f);
        const unsigned a = static_cast<unsigned>(fade * 15.0f);
        const int px = int(pt.x), py = int(pt.y);
        if (px < 2 || px >= W - 2 || py < 18 || py >= H - 2) continue;
        if (pt.kind == 2) {
            const uint16_t ice = rgb(206, 244, 255);
            blendPixel(p[py * W + px], rgb(255, 255, 255), a);
            blendPixel(p[py * W + px - 1], ice, a * 2 / 3);
            blendPixel(p[py * W + px + 1], ice, a * 2 / 3);
            blendPixel(p[(py - 1) * W + px], ice, a * 2 / 3);
            blendPixel(p[(py + 1) * W + px], ice, a * 2 / 3);
        } else {
            const uint16_t col = pt.kind == 0 ? rgb(255, 194, 214) : rgb(255, 224, 146);
            blendEllipse(p, px, py, 2, 1, col, a);
            blendPixel(p[py * W + px], rgb(255, 250, 242), a);
        }
    }
    // Dumbo Octopus dreamy pastel galaxy ink puffs!
    for (const auto &puff : inkPuffs) {
        if (!puff.active) continue;
        const float prog = clampf(puff.age / 1.85f, 0.0f, 1.0f);
        const unsigned a = static_cast<unsigned>(clampf((1.0f - prog) * 11.0f, 0.0f, 10.0f));
        const int px = int(puff.x), py = int(puff.y);
        const int r = 6 + int(prog * 14.0f);
        blendEllipse(p, px, py, r, r - 2, rgb(186, 146, 232), a);
        blendEllipse(p, px - 5, py - 2, r * 2 / 3, r / 2, rgb(246, 174, 214), a);
        blendEllipse(p, px + 5, py + 2, r * 2 / 3, r / 2, rgb(164, 212, 248), a);
        if (a > 3) {
            rect(p, px - r / 2, py - 1, 2, 2, rgb(255, 248, 204));
            rect(p, px + r / 3, py - r / 3, 2, 2, rgb(255, 248, 204));
        }
    }
    // Iridescent big play bubbles (plus golden-ringed Musical Note Bubbles from Pearl Clam!).
    for (const auto &b : bigBubbles) {
        if (!b.active) continue;
        const int cx = int(b.x), cy = int(b.y);
        const int r = std::max(5, int(b.r + 0.5f));
        const uint16_t hueRim[3] = {
            rgb(int(255 - 80 * night), int(236 - 65 * night), int(248 - 30 * night)),
            rgb(int(196 - 65 * night), int(252 - 55 * night), int(240 - 25 * night)),
            rgb(int(255 - 75 * night), int(248 - 60 * night), int(202 - 30 * night)),
        };
        const uint16_t rim = (b.note >= 0 || b.keepyBall) ? rgb(255, 232, 134) : hueRim[b.hue % 3];
        const uint16_t fill = b.note >= 0 ? rgb(255, 242, 214)
                            : b.keepyBall ? hueRim[b.hue % 3]
                            : rgb(int(210 - 85 * night), int(246 - 72 * night), int(255 - 35 * night));
        const uint16_t shine = rgb(int(255 - 50 * night), int(255 - 42 * night), int(248 - 20 * night));
        const int r2 = r * r + r - 1;
        const int inner2 = (r - 1) * (r - 1);
        for (int dy = -r; dy <= r; ++dy) {
            const int py = cy + dy;
            if (py < 0 || py >= H) continue;
            for (int dx = -r; dx <= r; ++dx) {
                const int px = cx + dx;
                if (px < 0 || px >= W) continue;
                const int d2 = dx * dx + dy * dy;
                if (d2 > r2) continue;
                if (d2 >= inner2) blendPixel(p[py * W + px], rim, (b.note >= 0 || b.keepyBall) ? 14 : 12);
                else blendPixel(p[py * W + px], fill, (b.note >= 0 || b.keepyBall) ? 6 : 4);
            }
        }
        if (b.note >= 0) {
            drawMusicNote(p, cx, cy, rgb(232, 98, 126), 15);
        } else if (b.keepyBall && cx >= 2 && cx < W - 2 && cy >= 2 && cy < H - 2) {
            // Sparkling golden star inside Keepy-Uppy toy bubble!
            p[cy * W + cx] = rgb(255, 255, 236);
            p[cy * W + cx - 1] = p[cy * W + cx + 1] = rgb(255, 232, 118);
            p[(cy - 1) * W + cx] = p[(cy + 1) * W + cx] = rgb(255, 232, 118);
            if (b.keepyHits >= 1) {
                p[cy * W + cx - 2] = p[cy * W + cx + 2] = rgb(255, 252, 210);
                p[(cy - 2) * W + cx] = p[(cy + 2) * W + cx] = rgb(255, 252, 210);
            }
        }
        // Cute curved twin specular shine on the upper-left of each big bubble.
        const int hx = cx - r / 2, hy = cy - r / 2;
        if (hx >= 0 && hx < W && hy >= 0 && hy < H) blendPixel(p[hy * W + hx], shine, 15);
        if (hx + 1 < W && hy - 1 >= 0) blendPixel(p[(hy - 1) * W + hx + 1], shine, 13);
        if (hx - 1 >= 0 && hy + 1 < H) blendPixel(p[(hy + 1) * W + hx - 1], shine, 11);
    }
    // Starburst sparkles when big bubbles pop!
    for (const auto &burst : popBursts) {
        if (!burst.active) continue;
        const float prog = clampf(burst.age / PopBurstLifetime, 0.0f, 1.0f);
        const float dist = 3.0f + prog * 15.0f;
        const unsigned alpha = static_cast<unsigned>(clampf((1.0f - prog) * 16.0f, 0.0f, 16.0f));
        const uint16_t palette[3] = {rgb(255, 238, 162), rgb(186, 250, 232), rgb(255, 224, 198)};
        const uint16_t c = palette[burst.hue % 3];
        for (int ray = 0; ray < 6; ++ray) {
            const float a = ray * 1.0471975f + 0.25f;
            const int sx = int(burst.x + cosf(a) * dist);
            const int sy = int(burst.y + sinf(a) * dist);
            if (sx >= 1 && sx < W - 1 && sy >= 1 && sy < H - 1) {
                blendPixel(p[sy * W + sx], rgb(255, 254, 240), alpha);
                blendPixel(p[sy * W + sx - 1], c, alpha * 3 / 4);
                blendPixel(p[sy * W + sx + 1], c, alpha * 3 / 4);
                blendPixel(p[(sy - 1) * W + sx], c, alpha * 3 / 4);
                blendPixel(p[(sy + 1) * W + sx], c, alpha * 3 / 4);
            }
        }
    }
    // Soft aqua-cream water swirl & bubble trail following the user's finger!
    for (const auto &dot : trail) {
        if (!dot.active) continue;
        const float prog = clampf(dot.age / TrailLifetime, 0.0f, 1.0f);
        const unsigned alpha = static_cast<unsigned>(clampf((1.0f - prog) * 14.0f, 0.0f, 14.0f));
        const int dx = int(dot.x), dy = int(dot.y);
        if (dot.size >= 3) {
            drawBubble(p, dx, dy, 2, night);
        } else {
            blendEllipse(p, dx, dy, 2, 2, rgb(235, 252, 248), alpha);
            if (dx >= 0 && dx < W && dy >= 0 && dy < H) blendPixel(p[dy * W + dx], rgb(255, 252, 224), alpha);
        }
    }
    // Glowing Firefly Fish-Teaser Wand around user's fingertip while gliding across the water!
    if (starlightWandActive()) {
        const int wx = int(stirX), wy = int(stirY);
        const float pulse = 0.78f + 0.22f * fastSin(time * 9.0f);
        const int wingFlap = int(fastSin(time * 28.0f) * 2.5f);
        // Warm pastel golden-mint radial firefly halo
        blendEllipse(p, wx, wy, 15, 15, rgb(255, 242, 166), unsigned(4.0f * pulse));
        blendEllipse(p, wx, wy, 8, 8, rgb(198, 252, 232), unsigned(8.0f * pulse));
        // Fluttering fairy-firefly wings above the luminous golden body!
        blendEllipse(p, wx - 4, wy - 3 + wingFlap / 2, 4, 2, rgb(232, 254, 252), 11);
        blendEllipse(p, wx + 4, wy - 3 - wingFlap / 2, 4, 2, rgb(232, 254, 252), 11);
        ellipse(p, wx, wy, 3, 3, rgb(255, 246, 178));
        ellipse(p, wx, wy, 2, 2, rgb(255, 254, 238));
        // Orbiting tiny golden firefly dust motes!
        for (int s = 0; s < 4; ++s) {
            const float a = time * 4.8f + s * 1.5708f;
            const int sx = wx + int(cosf(a) * 12.0f), sy = wy + int(sinf(a) * 10.0f);
            if (sx >= 1 && sx < W - 1 && sy >= 1 && sy < H - 1) {
                p[sy * W + sx] = rgb(255, 252, 218);
                blendPixel(p[sy * W + sx - 1], rgb(255, 230, 138), 11);
                blendPixel(p[sy * W + sx + 1], rgb(255, 230, 138), 11);
            }
        }
    }
    // Midnight Shooting Star reflection (tap anywhere in water while streaking to make a wish!)
    if (star.active && !star.wished) {
        const float frac = clampf(star.age / std::max(0.1f, star.duration), 0.0f, 1.0f);
        drawShootingStar(p, star.startX + star.vx * star.age, star.startY + star.vy * star.age,
                         star.vx, star.vy, frac);
    }
    // Four-Season floating water surface & corner micro-decorations!
    drawSeasonDecorations(p, currentSeason(), ambientTime, slosh, night, pRed, pGreen, pBlue);
    // Seasonal / Real-Date Holiday & Live-Weather underwater micro-decorations!
    const HolidayKind holiday = currentHoliday();
    if (snowActive()) {
        const uint16_t flakeCol = rgb(242, 252, 255);
        for (int i = 0; i < 10; ++i) {
            const float cyc = fmodf(ambientTime * (0.042f + (i % 3) * 0.011f) + i * 0.11f, 1.0f);
            const int fx = (i * 33 + 14 + int(sinf(ambientTime * 1.1f + i * 1.7f) * 12.0f) + W) % W;
            const int fy = 26 + int(cyc * 176.0f);
            if (fy < 26 || fy >= H - 24) continue;
            const unsigned a = cyc < 0.1f ? unsigned(cyc * 110.0f) : cyc > 0.85f ? unsigned((1.0f - cyc) * 80.0f) : 11u;
            if (fx >= 1 && fx < W - 1 && fy >= 1 && fy < H - 1) {
                blendPixel(p[fy * W + fx], flakeCol, a);
                blendPixel(p[fy * W + fx - 1], flakeCol, a / 2);
                blendPixel(p[fy * W + fx + 1], flakeCol, a / 2);
                blendPixel(p[(fy - 1) * W + fx], flakeCol, a / 2);
                blendPixel(p[(fy + 1) * W + fx], flakeCol, a / 2);
            }
        }
    }
    if (holiday == HolidayKind::Christmas || holiday == HolidayKind::NewYear) {
        // Warm gold & festive rose tiny starlight motes floating softly during Christmas week & New Year!
        const uint16_t festA = rgb(255, 224, 126);
        const uint16_t festB = holiday == HolidayKind::Christmas ? rgb(255, 246, 214) : rgb(255, 178, 198);
        for (int i = 0; i < 8; ++i) {
            const float cyc = fmodf(ambientTime * (0.048f + (i % 3) * 0.014f) + i * 0.14f, 1.0f);
            const int sx = (22 + i * 38 + int(fastSin(ambientTime * 1.2f + i * 1.9f) * 13.0f + slosh * 0.5f) + W) % W;
            const int sy = 32 + int(cyc * 158.0f);
            const float tw = 0.5f + 0.5f * fastSin(ambientTime * 3.8f + i * 2.1f);
            const unsigned a = static_cast<unsigned>(clampf(tw * 12.0f, 2.0f, 12.0f));
            if (sx >= 1 && sx < W - 1 && sy >= 26 && sy < H - 24) {
                const uint16_t c = (i & 1) ? festB : festA;
                blendPixel(p[sy * W + sx], c, a);
                if (a >= 8) {
                    blendPixel(p[sy * W + sx - 1], c, a / 2);
                    blendPixel(p[sy * W + sx + 1], c, a / 2);
                }
            }
        }
    } else if (lanternActive()) {
        const bool isCny = (holiday == HolidayKind::SpringFestival);
        const int lanternCount = isCny ? 4 : 3;
        for (int i = 0; i < lanternCount; ++i) {
            const float cyc = fmodf(ambientTime * 0.036f + i * (1.0f / float(lanternCount)), 1.0f);
            const int lx = (54 + i * (isCny ? 72 : 94) + int(sinf(ambientTime * 0.8f + i * 2.1f) * 10.0f)) % (W - 24) + 12;
            const int ly = 196 - int(cyc * 150.0f);
            if (ly < 36 || ly > 196) continue;
            blendEllipse(p, lx, ly, isCny ? 9 : 7, isCny ? 9 : 7, rgb(255, 206, 128), isCny ? 4 : 3);
            ellipse(p, lx, ly, 4, 5, rgb(232, 76, 68));
            rect(p, lx - 2, ly - 5, 5, 1, rgb(255, 214, 96));
            rect(p, lx - 2, ly + 5, 5, 1, rgb(255, 214, 96));
            rect(p, lx, ly + 6, 1, 3, rgb(255, 206, 102));
        }
    }
    // Dreamy Underwater Snowglobe Glitter & Levitating Tiny Seabed Shells (6.5s zero-G magic)!
    if (zeroGLift > 0.02f) {
        const uint16_t sgGold = rgb(255, 232, 134);
        const uint16_t sgPearl = rgb(255, 252, 234);
        const uint16_t sgMint = rgb(184, 248, 242);
        const float elapsed = time - snowglobeStart;
        // 30 swirling golden starlight glitter flakes drifting in zero-G currents
        for (int i = 0; i < 30; ++i) {
            const float seed = float(i) * 1.91f;
            const float gx = 16.0f + fmodf(float(i * 47) + elapsed * (14.0f + (i % 5) * 4.0f) * ((i & 1) ? 1.0f : -1.0f) + fastSin(elapsed * 2.4f + seed) * 18.0f + 640.0f, float(W - 32));
            const float rise = zeroGLift * (34.0f + float((i * 29) % 130));
            const float gy = clampf(218.0f - rise + fastSin(elapsed * 3.1f + seed * 1.3f) * 10.0f, 28.0f, 218.0f);
            const float tw = 0.5f + 0.5f * fastSin(elapsed * 7.5f + seed * 2.7f);
            const unsigned a = static_cast<unsigned>(clampf(zeroGLift * (6.0f + tw * 10.0f), 1.0f, 15.0f));
            const int px = int(gx), py = int(gy);
            if (px >= 2 && px < W - 2 && py >= 28 && py < H - 4) {
                const uint16_t col = (i % 3 == 0) ? sgGold : (i % 3 == 1) ? sgPearl : sgMint;
                blendPixel(p[py * W + px], col, a);
                if (tw > 0.55f) {
                    blendPixel(p[py * W + px - 1], col, a / 2);
                    blendPixel(p[py * W + px + 1], col, a / 2);
                    blendPixel(p[(py - 1) * W + px], col, a / 2);
                    blendPixel(p[(py + 1) * W + px], col, a / 2);
                }
            }
        }
        // 3 tiny levitating seabed treasures (mini starfish, pink shell, pearl) bobbing weightlessly!
        for (int k = 0; k < 3; ++k) {
            const int tx = clampf(62.0f + k * 96.0f + fastSin(elapsed * 1.9f + k * 2.1f) * 14.0f, 26.0f, float(W - 26));
            const int ty = 216 - int(zeroGLift * (22.0f + k * 7.0f) + fastSin(elapsed * 3.4f + k * 1.7f) * 4.0f * zeroGLift);
            blendEllipse(p, tx, ty, 7, 7, sgGold, static_cast<unsigned>(clampf(zeroGLift * 5.0f, 1.0f, 5.0f)));
            drawBottleCharm(p, tx, ty, k, static_cast<unsigned>(clampf(zeroGLift * 16.0f, 2.0f, 16.0f)));
        }
    }
    // Glowing Underwater Laser Dot Toy (coral-red cat-teaser ball with crisp motion tail!)
    if (laserActive()) {
        const uint16_t lCore = rgb(255, 248, 250);
        const uint16_t lRing = rgb(255, 64, 124);
        const uint16_t lHalo = rgb(255, 134, 178);
        for (int k = 3; k >= 0; --k) {
            const int tx = int(laserTrailX[k]), ty = int(laserTrailY[k]);
            if (tx >= 4 && tx < W - 4 && ty >= 28 && ty < H - 4) {
                blendEllipse(p, tx, ty, 3 - k / 2, 3 - k / 2, lHalo, unsigned(8 - k * 2));
            }
        }
        const int lx = int(laserX), ly = int(laserY);
        const float pulse = 0.80f + 0.20f * fastSin(time * 16.0f);
        blendEllipse(p, lx, ly, int(13.0f * pulse), int(13.0f * pulse), lHalo, 4);
        blendEllipse(p, lx, ly, 7, 7, lRing, 9);
        ellipse(p, lx, ly, 4, 4, lRing);
        ellipse(p, lx, ly, 2, 2, lCore);
    }
    // Serene 4-7-8 Underwater Breathing Guide Halo (4s Inhale -> 7s Hold -> 8s Exhale)!
    if (breathingActive()) {
        const uint8_t ph = breathingPhase();
        const float prog = breathingPhaseProgress();
        // Smooth cosine easing for inhale/exhale ring radius [26..56px]
        const float ease = 0.5f - 0.5f * cosf(prog * 3.14159265f);
        const float radF = ph == 0 ? (26.0f + 30.0f * ease)
                         : ph == 1 ? (56.0f + fastSin(time * 2.4f) * 1.5f)
                         : (56.0f - 30.0f * ease);
        const int r = int(radF + 0.5f);
        const int cx = 160, cy = 118;
        const uint16_t haloCol = ph == 0 ? rgb(146, 242, 224)
                               : ph == 1 ? rgb(255, 238, 172)
                               : rgb(186, 206, 252);
        const uint16_t coreCol = rgb(255, 253, 244);
        blendEllipse(p, cx, cy, r + 9, r + 9, haloCol, 2);
        blendEllipse(p, cx, cy, r + 2, r + 2, haloCol, 4);
        blendEllipse(p, cx, cy, std::max(14, r - 6), std::max(14, r - 6), rgb(26, 48, 72), 4);
        // Crisp 48-segment luminous ring outline + 6 gentle orbiting breath bubbles
        for (int s = 0; s < 48; ++s) {
            const float a = float(s) * (6.2831853f / 48.0f);
            const int rx = cx + int(cosf(a) * radF + 0.5f);
            const int ry = cy + int(sinf(a) * radF + 0.5f);
            if (rx >= 2 && rx < W - 2 && ry >= 26 && ry < H - 2) {
                blendPixel(p[ry * W + rx], coreCol, 13);
                blendPixel(p[ry * W + rx + 1], haloCol, 10);
            }
        }
        for (int b = 0; b < 6; ++b) {
            const float a = float(b) * 1.0472f + time * (ph == 0 ? 0.9f : ph == 1 ? 0.35f : -0.65f);
            const float br = ph == 0 ? (radF + 14.0f * (1.0f - prog)) : (radF + 3.0f);
            const int bx = cx + int(cosf(a) * br), by = cy + int(sinf(a) * br);
            if (bx >= 4 && bx < W - 4 && by >= 28 && by < H - 4) drawBubble(p, bx, by, 2, night);
        }
        // Centered Chinese breath phase + integer seconds countdown!
        const auto &bLbl = ph == 0 ? guide_text::breathInhale
                         : ph == 1 ? guide_text::breathHold : guide_text::breathExhale;
        drawLabel(p, cx - int(bLbl.w) / 2, cy - 13, bLbl, coreCol);
        char secBuf[12];
        const int remSec = std::min(9, std::max(1, int(ceilf(breathingPhaseRemaining()))));
        snprintf(secBuf, sizeof(secBuf), "%d", remSec);
        const int sw = asciiTextWidth(secBuf, 2);
        drawAsciiText(p, cx - sw / 2, cy + 4, secBuf, haloCol, 2);
        // Soft bottom exit hint pill
        const int hw = int(guide_text::breathSub.w) + 16;
        const int hx = std::max(4, (W - hw) / 2);
        const uint32_t pillPack = packRgb565(rgb(28, 44, 68)) * 8u + 0x01004008u;
        for (int yy = 212; yy < 230; ++yy) {
            blendSpanFast(p + yy * W, hx, std::min(W - 5, hx + hw - 1), pillPack, 8u);
        }
        drawLabel(p, hx + 8, 212 + (18 - int(guide_text::breathSub.h)) / 2, guide_text::breathSub, coreCol);
    }
    // Gentle surface rain ripples & falling droplets while raining!
    drawForegroundWeather(p, night);
    // LAYER 4 (Ultra-Foreground z = 1.25): Soft out-of-focus front-glass corner leaf tips + floating bokeh bubbles!
    {
        const uint16_t fgLeafA = night > 0.45f ? rgb(24, 58, 72) : sceneColor(48, 124, 114);
        const uint16_t fgLeafB = night > 0.45f ? rgb(34, 78, 92) : sceneColor(72, 162, 134);
        const uint16_t fgStone = night > 0.45f ? rgb(34, 48, 74) : sceneColor(98, 108, 128);
        const float fgSway = fastSin(ambientTime * 1.45f) * 2.5f + tiltX * 4.0f;
        // Bottom-left & bottom-right tiny tucked-in front-glass corner silhouettes (never block gameplay!)
        const int lx = 4 + ultraFgPx;
        const int rx = W - 5 + ultraFgPx;
        const int by = H - 2 + ultraFgPy / 2;
        blendEllipse(p, lx + 2, by + 1, 13, 6, fgStone, 8);
        blendEllipse(p, lx + 12, by + 2, 7, 4, fgStone, 6);
        blendEllipse(p, rx - 2, by + 1, 13, 6, fgStone, 8);
        blendEllipse(p, rx - 12, by + 2, 7, 4, fgStone, 6);
        // 2 delicate arching front-glass corner seagrass blades swaying gently in closest foreground!
        for (int s = 0; s < 22; s += 2) {
            const float f = float(s) / 22.0f;
            const int sy = by - s;
            if (sy < 190 || sy >= H) continue;
            const int sw = int(fgSway * f * f);
            const int blx = lx + int(f * 8.0f) + sw;
            const int brx = rx - int(f * 8.0f) + sw;
            const int hw = f > 0.7f ? 1 : 2;
            if (blx >= hw && blx < W - hw) blendEllipse(p, blx, sy, hw, 1, (s & 2) ? fgLeafB : fgLeafA, 7);
            if (brx >= hw && brx < W - hw) blendEllipse(p, brx, sy, hw, 1, (s & 2) ? fgLeafB : fgLeafA, 7);
        }
        // 3 large dreamy translucent ultra-foreground bokeh bubbles gliding right behind the front glass!
        const uint16_t bFill = night > 0.45f ? rgb(138, 204, 236) : rgb(224, 252, 255);
        const uint16_t bShine = rgb(255, 254, 248);
        for (int i = 0; i < 3; ++i) {
            const float cyc = fmodf(ambientTime * (0.045f + i * 0.011f) + i * 0.37f, 1.0f);
            const int bx = (38 + i * 116 + ultraFgPx + int(fastSin(ambientTime * 0.9f + i * 2.2f) * 9.0f) + W * 2) % (W - 20) + 10;
            const int byb = 224 - int(cyc * 188.0f) + ultraFgPy;
            if (byb < 32 || byb > H - 14) continue;
            const int br = (i == 1) ? 6 : 5;
            const unsigned ba = (cyc < 0.10f || cyc > 0.88f) ? 2u : 3u;
            blendEllipse(p, bx, byb, br, br, bFill, ba);
            // Soft luminous rim accent & upper-left bokeh specular crescent
            if (bx - br / 2 >= 1 && byb - br / 2 >= 26) {
                blendEllipse(p, bx - br / 2 + 1, byb - br / 2 + 1, 2, 1, bShine, ba + 5u);
            }
        }
    }
    // Miniature Ultra-Clear Glass Tank Wall Refraction Rims & Tilt-Responsive Specular Glint (edges pre-baked in bgCache when flat!).
    {
        const uint16_t glassLeft = night > 0.5f ? rgb(146, 198, 224) : rgb(232, 252, 255);
        const uint16_t glassRight = night > 0.5f ? rgb(118, 178, 206) : rgb(198, 244, 242);
        const unsigned e0 = night > 0.5f ? 3u : 6u;
        const unsigned e1 = night > 0.5f ? 2u : 3u;
        const unsigned e2 = 1u;
        if (!flatReefBake) {
            for (int y = 26; y < H; ++y) {
                uint16_t *row = p + y * W;
                blendPixel(row[0], glassLeft, e0);
                blendPixel(row[1], glassLeft, e1);
                blendPixel(row[2], glassLeft, e2);
                blendPixel(row[W - 1], glassRight, e0 > 1 ? e0 - 1 : 1);
                blendPixel(row[W - 2], glassRight, e1);
                blendPixel(row[W - 3], glassRight, e2);
            }
        }
        // Subtle bottom ultra-clear glass edge sheen
        const uint32_t botPack = packRgb565(glassRight);
        blendSpanFast(p + (H - 1) * W, 3, W - 4, botPack * e1 + 0x01004008u, 16u - e1);
        blendSpanFast(p + (H - 2) * W, 3, W - 4, botPack * 1u + 0x01004008u, 15u);
        // Silky studio twin-hairline glass specular glint gliding smoothly across the front glass as the board tilts!
        const float tiltMag = fabsf(parallaxX);
        if ((daylight > 0.42f && !quiet) || tiltMag > 0.14f) {
            const float glintBase = 104.0f + parallaxX * 88.0f + fastSin(ambientTime * 0.32f) * 9.0f;
            const uint32_t g1 = packRgb565(rgb(246, 255, 255)) * 1u + 0x01004008u;
            const uint32_t g2 = packRgb565(rgb(248, 255, 255)) * 2u + 0x01004008u;
            for (int y = 32; y < 176; y += 2) {
                const int cx = int(glintBase + float(y - 32) * 0.36f);
                const bool midBand = (y >= 48 && y <= 148);
                // Delicate main feathered reflection ribbon (4px soft + 2px core) + parallel 2px crystal hairline!
                const int a0 = std::max(4, cx - 5), a1 = std::min(W - 5, cx + 5);
                if (a0 < a1) {
                    blendSpanFast(p + y * W, a0, a1, g1, 15u);
                    blendSpanFast(p + (y + 1) * W, a0, a1, g1, 15u);
                }
                if (midBand && tiltMag > 0.18f && cx >= 6 && cx < W - 7) {
                    blendSpanFast(p + y * W, cx - 1, cx + 1, g2, 14u);
                }
                const int h0 = std::max(4, cx + 10), h1 = std::min(W - 5, cx + 12);
                if (midBand && h0 < h1) {
                    blendSpanFast(p + y * W, h0, h1, g1, 15u);
                }
            }
        }
    }
    // Floating custom nickname nameplate pill right above a tapped/petted nicknamed fish!
    if (namePopupFishIdx >= 0 && namePopupFishIdx < activeFishCount && time < namePopupUntil) {
        const auto &nf = fish[namePopupFishIdx];
        const auto *nick = fishNicknameForSpecies(nf.species);
        if (nick && nf.activity == FishActivity::Swim) {
            const int fPx = int((0.5f - nf.z) * parallaxX * 15.5f);
            const int fPy = int((0.5f - nf.z) * parallaxY * 6.0f);
            const int tw = nick->width > 0 ? int(nick->width) : asciiTextWidth(nick->asciiFallback, 1);
            const int pw = std::max(34, std::min(100, tw + 12));
            const int ph = 18;
            const int px = std::max(6, std::min(W - pw - 6, int(nf.x + nf.edgeOffset) + fPx - pw / 2));
            const int py = std::max(34, std::min(H - 42, int(nf.y) + fPy - 34));
            const uint16_t ink = rgb(39, 47, 78);
            roundedCard(p, px - 1, py - 1, pw + 2, ph + 2, 7, ink);
            roundedCard(p, px, py, pw, ph, 6, rgb(255, 250, 232));
            if (nick->width > 0 && nick->height > 0) {
                const int stride = (int(nick->width) + 7) / 8;
                const int ox = px + (pw - int(nick->width)) / 2;
                const int oy = py + (ph - int(nick->height)) / 2;
                for (int r = 0; r < int(nick->height); ++r) {
                    const int yy = oy + r;
                    if (yy < 0 || yy >= H) continue;
                    const uint8_t *rb = nick->bits + r * stride;
                    for (int c = 0; c < int(nick->width); ++c) {
                        if (rb[c >> 3] & (0x80u >> (c & 7))) {
                            const int xx = ox + c;
                            if (xx >= 0 && xx < W) p[yy * W + xx] = ink;
                        }
                    }
                }
            } else if (nick->asciiFallback[0]) {
                drawAsciiText(p, px + (pw - tw) / 2, py + 5, nick->asciiFallback, ink, 1);
            }
        }
    }
    // Unrolled Drift Bottle Custom Whisper Parchment Card (supports any Chinese/English/Emoji bitmap written from Phone Studio!)
    if (bottleNoteCardActive()) {
        const auto &note = bottleNotes[activeBottleNoteIdx];
        const int cw = 204, ch = 52;
        const int cx = (W - cw) / 2, cy = 42;
        const uint16_t ink = rgb(58, 46, 62);
        const uint16_t parch = rgb(255, 248, 226);
        const uint16_t wax = rgb(238, 108, 118);
        const uint16_t teal = rgb(44, 112, 128);
        roundedCard(p, cx - 2, cy - 2, cw + 4, ch + 4, 11, ink);
        roundedCard(p, cx, cy, cw, ch, 9, parch);
        // Cute coral wax seal + header label
        ellipse(p, cx + 14, cy + 12, 5, 5, ink);
        ellipse(p, cx + 14, cy + 12, 4, 4, wax);
        ellipse(p, cx + 13, cy + 11, 1, 1, rgb(255, 224, 228));
        drawLabel(p, cx + 24, cy + 6, guide_text::bottleNoteTitle, teal);
        rect(p, cx + 10, cy + 22, cw - 20, 1, rgb(224, 208, 178));
        if (note.width > 0 && note.height > 0) {
            const int stride = (int(note.width) + 7) / 8;
            const int ox = cx + (cw - int(note.width)) / 2;
            const int oy = cy + 26 + std::max(0, (20 - int(note.height)) / 2);
            for (int r = 0; r < int(note.height); ++r) {
                const int py = oy + r;
                if (py < 0 || py >= H) continue;
                const uint8_t *rowBits = note.bits + r * stride;
                for (int c = 0; c < int(note.width); ++c) {
                    if (rowBits[c >> 3] & (0x80u >> (c & 7))) {
                        const int px = ox + c;
                        if (px >= 0 && px < W) p[py * W + px] = ink;
                    }
                }
            }
        } else if (note.asciiFallback[0]) {
            const int tw = asciiTextWidth(note.asciiFallback, 1);
            drawAsciiText(p, cx + (cw - tw) / 2, cy + 32, note.asciiFallback, ink, 1);
        }
    }
    // Adorable Polaroid Camera Shutter Flash & Hand-Drawn Photo Frame Fade on double-tap group photo!
    if (polaroidFrameActive()) {
        const float age = photoFrameAge;
        // Brief soft vintage camera flash (0..0.18s)
        if (age < 0.18f) {
            const unsigned fA = static_cast<unsigned>(clampf((1.0f - age / 0.18f) * 9.0f, 1.0f, 9.0f));
            const uint32_t fPack = packRgb565(rgb(255, 253, 244)) * fA + 0x01004008u;
            const unsigned fInv = 16u - fA;
            for (int y = 0; y < H; ++y) blendSpanFast(p + y * W, 0, W - 1, fPack, fInv);
        }
        // Soft fading cream-white Polaroid border (top/sides 8px, bottom 22px with cute mini heart & stamp!)
        const float frameEnv = age < 0.12f ? (age / 0.12f)
                             : age > 1.05f ? clampf((1.55f - age) / 0.50f, 0.0f, 1.0f) : 1.0f;
        const unsigned bA = static_cast<unsigned>(clampf(frameEnv * 14.0f, 0.0f, 14.0f));
        if (bA >= 2u) {
            const uint16_t paper = rgb(255, 252, 242);
            const uint32_t pPack = packRgb565(paper) * bA + 0x01004008u;
            const unsigned pInv = 16u - bA;
            for (int y = 0; y < 8; ++y) blendSpanFast(p + y * W, 0, W - 1, pPack, pInv);
            for (int y = H - 22; y < H; ++y) blendSpanFast(p + y * W, 0, W - 1, pPack, pInv);
            for (int y = 8; y < H - 22; ++y) {
                blendSpanFast(p + y * W, 0, 7, pPack, pInv);
                blendSpanFast(p + y * W, W - 8, W - 1, pPack, pInv);
            }
            // Delicate inner photo outline + coral mini-heart & date/PHOTO stamp along bottom Polaroid strip!
            const uint16_t fInk = rgb(72, 82, 108);
            const unsigned iA = std::max(1u, bA * 2 / 3);
            for (int x = 8; x < W - 8; ++x) {
                blendPixel(p[8 * W + x], fInk, iA);
                blendPixel(p[(H - 23) * W + x], fInk, iA);
            }
            for (int y = 8; y < H - 22; ++y) {
                blendPixel(p[y * W + 8], fInk, iA);
                blendPixel(p[y * W + (W - 9)], fInk, iA);
            }
            if (bA >= 6u) {
                char stamp[24];
                if (calDate.valid()) {
                    snprintf(stamp, sizeof(stamp), "SNAP %02u/%02u #%u",
                             unsigned(calDate.month), unsigned(calDate.day), unsigned(photoCalls));
                } else {
                    snprintf(stamp, sizeof(stamp), "AQUARIUM SNAP #%u", unsigned(photoCalls));
                }
                const int sw = asciiTextWidth(stamp, 1);
                const int sx = (W - sw) / 2 + 6;
                drawAsciiText(p, sx, H - 14, stamp, fInk, 1);
                drawFishMood(p, sx - 10, H - 11, FishMood::Heart, 0.0f, night);
            }
        }
    }
    // 3D Translucent Gravity-Driven Waterline Ribbon (tilts like real water in a glass bowl, dual-harmonic waves + refraction band)!
    {
        const bool tiltedOrSloshing = fabsf(slosh) > 0.45f || fabsf(tiltX) > 0.03f || fabsf(tiltY) > 0.08f || disturbance > 0.02f;
        const bool windySurf = (liveWeather == WeatherKind::Windy && !quiet);
        const bool rainSurf = (wonder.type == WonderType::RainRainbow && wonder.stage == 0) || liveWeather == WeatherKind::Rain;
        const float baseY = clampf(11.0f + tiltY * 13.0f, 4.0f, 22.0f);
        const uint16_t airTint = night > 0.45f ? rgb(20, 36, 70) : sceneColor(232, 249, 255);
        const uint16_t backCol = night > 0.45f ? rgb(124, 178, 224) : sceneColor(178, 242, 246);
        const uint16_t foam = night > 0.45f ? rgb(196, 232, 250)
                            : isHotWeatherActive() ? rgb(208, 255, 248)
                            : warm > 0.30f ? rgb(255, 238, 212) : sceneColor(232, 253, 250);
        const uint16_t crest = night > 0.45f ? rgb(118, 176, 216)
                             : isHotWeatherActive() ? rgb(138, 246, 236) : sceneColor(168, 238, 244);
        const unsigned airA = tiltedOrSloshing ? (night > 0.45f ? 7u : 5u) : (night > 0.45f ? 2u : 1u);
        const unsigned backA = tiltedOrSloshing ? 6u : 4u;
        const unsigned foamA = tiltedOrSloshing ? 13u : (windySurf || rainSurf ? 10u : 8u);
        const unsigned crestA = tiltedOrSloshing ? 8u : (windySurf || rainSurf ? 6u : 4u);
        const uint32_t airPack = packRgb565(airTint) * airA + 0x01004008u;
        const unsigned airInv = 16u - airA;
        const uint32_t backPack = packRgb565(backCol) * backA + 0x01004008u;
        const unsigned backInv = 16u - backA;
        const uint32_t foamPack = packRgb565(foam) * foamA + 0x01004008u;
        const unsigned foamInv = 16u - foamA;
        const uint32_t crestPack = packRgb565(crest) * crestA + 0x01004008u;
        const unsigned crestInv = 16u - crestA;
        const uint32_t refractPack = packRgb565(crest) * 2u + 0x01004008u;
        const float waveAmp = 1.15f + (windySurf ? 2.35f : 0.0f) + (rainSurf ? 1.10f : 0.0f)
                            + disturbance * 3.4f + std::min(1.8f, fabsf(sloshVelocity) * 0.045f);
        // v12.0 Rainy Distant Sky-Flash gentle upper-water shimmer (soft double-pulse, never jarring!)
        if (stormFlashAge >= 0.0f && stormFlashAge < 0.48f) {
            const float p0 = stormFlashAge < 0.14f ? fastSin((stormFlashAge / 0.14f) * 3.14159f) : 0.0f;
            const float p1 = (stormFlashAge >= 0.20f && stormFlashAge < 0.44f)
                ? 0.65f * fastSin(((stormFlashAge - 0.20f) / 0.24f) * 3.14159f) : 0.0f;
            const float flash = std::max(p0, p1);
            if (flash > 0.08f) {
                for (int fy = 0; fy < 46; ++fy) {
                    const float falloff = 1.0f - float(fy) / 46.0f;
                    const unsigned fa = static_cast<unsigned>(flash * falloff * 5.0f);
                    if (fa > 0u) {
                        blendSpanFast(p + fy * W, 0, W - 1, packRgb565(rgb(218, 240, 255)) * fa + 0x01004008u, 16u - fa);
                    }
                }
            }
        }
        // v12.0 Windy Weather breezy surface wind-streak ribbons skimming the top air/waterline!
        if (windySurf) {
            const uint32_t gustPack = packRgb565(rgb(232, 252, 255)) * 5u + 0x01004008u;
            for (int g = 0; g < 3; ++g) {
                const int gx = int(fmodf(ambientTime * (74.0f + float(g) * 18.0f) + float(g) * 112.0f, float(W + 64))) - 48;
                const int gy = 10 + g * 8 + int(fastSin(ambientTime * 3.0f + float(g)) * 2.0f);
                const int x0 = std::max(4, gx), x1 = std::min(W - 5, gx + 34 + g * 8);
                if (x0 <= x1 && gy >= 2 && gy < 42) blendSpanFast(p + gy * W, x0, x1, gustPack, 11u);
            }
        }
        // Row-major Waterline + Snell's Window ceiling renderer (contiguous cache-friendly spans -> 3x faster!).
        uint8_t syArr[160], syBackArr[160];
        int maxSy = 2;
        for (int ci = 0; ci < 160; ++ci) {
            const int x = ci * 2;
            const float slope = (1.0f - 2.0f * float(x) / float(W - 1)) * slosh;
            const float fx = float(x);
            const float waveF = (fastSin(fx * 0.048f - waterWavePhase) + 0.42f * fastSin(fx * 0.095f + waterWavePhase * 1.35f)) * waveAmp;
            const float waveB = fastSin(fx * 0.042f + waterWavePhase * 0.72f + 1.4f) * (waveAmp * 0.75f);
            const int sy = std::max(2, std::min(38, int(baseY + slope + waveF + 0.5f)));
            const int syBack = std::max(1, std::min(sy - 1, int(baseY - 2.2f + slope * 0.88f + waveB + 0.5f)));
            syArr[ci] = static_cast<uint8_t>(sy);
            syBackArr[ci] = static_cast<uint8_t>(syBack);
            if (sy > maxSy) maxSy = sy;
        }
        const int snellH = 3 + int(clampf(tiltY * 4.0f, 0.0f, 3.0f));
        const int maxY = std::min(H - 1, maxSy + 2 + snellH);
        const uint32_t snell2 = packRgb565(foam) * 2u + 0x01004008u;
        const uint32_t snell1 = packRgb565(foam) * 1u + 0x01004008u;
        for (int y = 0; y <= maxY; ++y) {
            uint16_t *row = p + y * W;
            int ci = 0;
            while (ci < 160) {
                const int sy = syArr[ci];
                const int sb = syBackArr[ci];
                uint8_t zone = 0;
                if (y < sb) zone = 1;
                else if (y < sy) zone = 2;
                else if (y == sy) zone = 3;
                else if (y == sy + 1) zone = 4;
                else if (y == sy + 2) zone = 5;
                else if (y <= sy + 2 + snellH) {
                    const float sh = fastSin(float(ci * 2) * 0.075f + waterWavePhase * 1.15f + float(y - sy) * 0.9f);
                    zone = (sh > 0.15f) ? ((y <= sy + 4) ? 6u : 7u) : 0u;
                }
                const int start = ci++;
                if (zone <= 5) {
                    while (ci < 160) {
                        const int nsy = syArr[ci], nsb = syBackArr[ci];
                        uint8_t nz = 0;
                        if (y < nsb) nz = 1;
                        else if (y < nsy) nz = 2;
                        else if (y == nsy) nz = 3;
                        else if (y == nsy + 1) nz = 4;
                        else if (y == nsy + 2) nz = 5;
                        if (nz != zone) break;
                        ++ci;
                    }
                }
                const int x0 = start * 2, x1 = ci * 2 - 1;
                if (zone == 1) blendSpanFast(row, x0, x1, airPack, airInv);
                else if (zone == 2) blendSpanFast(row, x0, x1, backPack, backInv);
                else if (zone == 3) blendSpanFast(row, x0, x1, foamPack, foamInv);
                else if (zone == 4) blendSpanFast(row, x0, x1, crestPack, crestInv);
                else if (zone == 5) blendSpanFast(row, x0, x1, refractPack, 14u);
                else if (zone == 6) blendSpanFast(row, x0, x1, snell2, 14u);
                else if (zone == 7) blendSpanFast(row, x0, x1, snell1, 15u);
            }
        }
        // v7.0 Hand-Painted Crayon Origami Paper Boat surfing right along the sunlit top wave band (with v10.0 Wave-Hop!).
        if (boat.active) {
            const int bci = std::max(0, std::min(159, int(boat.x * 0.5f)));
            const int bx = int(boat.x + 0.5f);
            const int rockY = int(fastSin(boat.phase * 1.4f) * (1.2f + boat.rock * 2.8f));
            const int hopOff = int(boat.hopY + 0.5f);
            const int baseBy = std::max(42, int(syArr[bci]) + 15 + rockY);
            const int by = std::max(26, baseBy - hopOff);
            const uint32_t bRefPack = packRgb565(foam) * 6u + 0x01004008u;
            const int wakeW = 14 + (hopOff > 2 ? 4 : 0);
            if (baseBy + 7 < H) {
                blendSpanFast(p + (baseBy + 7) * W, std::max(2, bx - wakeW), std::min(W - 3, bx + wakeW), bRefPack, 10u);
            }
            if (baseBy + 9 < H) {
                blendSpanFast(p + (baseBy + 9) * W, std::max(2, bx - 9), std::min(W - 3, bx + 9), packRgb565(foam) * 3u + 0x01004008u, 13u);
            }
            drawV4Sprite(p, v4_sprites::paper_boat, bx, by, boat.vx < -0.5f, fRed, fGreen, fBlue);
        }
        // v10.0 Golden-Hour Water-Skimming Pastel Dragonfly!
        if (dfly.active) {
            const int dx = int(dfly.x + 0.5f);
            const int dy = int(dfly.y + 0.5f);
            const int dir = dfly.dir >= 0 ? 1 : -1;
            const uint16_t dInk = rgb(44, 52, 82);
            const uint16_t dBody = rgb(252, 148, 122);
            const uint16_t dTail = rgb(118, 220, 212);
            const uint16_t dWing = rgb(236, 254, 255);
            const int flap = int(fastSin(dfly.wingPhase) * 5.0f);
            // 4 translucent fluttering crayon wings
            blendEllipse(p, dx - dir * 2, dy - 4 + flap / 2, 7, 2 + std::abs(flap) / 3, dWing, 11);
            blendEllipse(p, dx - dir * 4, dy - 3 - flap / 2, 6, 2, rgb(255, 240, 216), 9);
            // Slender segmented tail trailing behind + warm coral thorax & head
            line(p, dx - dir * 13, dy + 1, dx - dir * 2, dy, dInk);
            line(p, dx - dir * 12, dy, dx - dir * 3, dy, dTail);
            ellipse(p, dx - dir * 1, dy, 4, 2, dInk);
            ellipse(p, dx - dir * 1, dy, 3, 1, dBody);
            ellipse(p, dx + dir * 3, dy, 3, 2, dInk);
            ellipse(p, dx + dir * 3, dy, 2, 1, rgb(255, 220, 152));
            if (dx + dir * 4 >= 0 && dx + dir * 4 < W && dy >= 0 && dy < H) {
                p[dy * W + dx + dir * 4] = rgb(255, 255, 255);
            }
        }
        // v8.0 Aurora Theme Exclusive: Floating Miniature Glacier Iceberg drifting serenely along the waterline!
        if (tankTheme == TankTheme::Aurora) {
            const float iceX = clampf(114.0f + fastSin(ambientTime * 0.24f) * 26.0f + slosh * 0.9f, 74.0f, 196.0f);
            const int ici = std::max(0, std::min(159, int(iceX * 0.5f)));
            const int ix = int(iceX + 0.5f);
            const int iy = std::max(44, int(syArr[ici]) + 15 + int(fastSin(ambientTime * 1.9f) * 1.4f));
            if (iy + 7 < H) {
                blendSpanFast(p + (iy + 7) * W, std::max(2, ix - 16), std::min(W - 3, ix + 16), packRgb565(foam) * 5u + 0x01004008u, 11u);
            }
            drawV4Sprite(p, v4_sprites::theme_ice_floe, ix, iy, false, fRed, fGreen, fBlue);
        }
        // Short-lived glossy bubbles rise from the sand when the tank is shaken.
        if (disturbance > .02f) {
            for (int i = 0; i < 14; ++i) {
                const float age = 1 - disturbance;
                const int x = 25 + (i * 71) % 259 + static_cast<int>(slosh);
                const int y = 203 - (i % 4) * 6 - static_cast<int>(age * (49 + i * 2));
                drawBubble(p, x, y, 2 + i % 3, night);
            }
        }
    }
    // Gentle corner glass mist condensation patches (wipe away with finger for sparkling clean bonus!).
    for (const auto &m : mist) {
        if (m.density <= 0.02f) continue;
        const unsigned aOuter = static_cast<unsigned>(clampf(m.density * 5.0f, 1.0f, 5.0f));
        const unsigned aInner = static_cast<unsigned>(clampf(m.density * 7.5f, 1.0f, 8.0f));
        const int mx = int(m.x), my = int(m.y);
        const uint16_t mistCol = sceneColor(226, 246, 242);
        blendEllipse(p, mx, my, int(m.rx), int(m.ry), mistCol, aOuter);
        blendEllipse(p, mx - 6, my + 4, int(m.rx * 0.68f), int(m.ry * 0.64f), rgb(240, 252, 248), aInner);
        blendEllipse(p, mx + 7, my - 5, int(m.rx * 0.56f), int(m.ry * 0.54f), rgb(232, 248, 244), aInner);
        // Cute tiny condensation droplets inside the mist patch
        for (int d = 0; d < 4; ++d) {
            const int dx = mx + ((d & 1) ? 8 : -9) + (d - 1) * 3;
            const int dy = my + (d - 2) * 7;
            blendEllipse(p, dx, dy, 2, 2, rgb(252, 255, 255), aInner + 2);
        }
    }
    // v11.0 Front-Glass Gravity Sliding Translucent Dewdrops!
    for (const auto &d : dewdrops) {
        if (!d.active) continue;
        const int dx = int(d.x + 0.5f), dy = int(d.y + 0.5f);
        const int rx = std::max(2, int(d.r + 0.5f));
        const int ry = std::max(3, int(d.r * 1.28f + 0.5f));
        // Subtle dark lower refraction rim + translucent crystal body + bright top-left specular dot
        blendEllipse(p, dx, dy + 1, rx + 1, ry, rgb(32, 74, 96), 5);
        blendEllipse(p, dx, dy, rx, ry, rgb(210, 248, 255), 8);
        blendEllipse(p, dx, dy + 1, std::max(1, rx - 1), std::max(1, ry - 1), rgb(242, 254, 255), 5);
        if (dx - 1 >= 0 && dx - 1 < W && dy - 1 >= 0 && dy - 1 < H) {
            p[(dy - 1) * W + (dx - 1)] = rgb(255, 255, 255);
        }
    }
    // v7.0 Hand-Painted Wall-Crawling Golden Mystery Snail (clings flush to glass walls & cleans mist!).
    {
        const bool tucked = time < snail.tuckedUntil;
        const int sx = int(snail.x + 0.5f);
        const int sy = int(snail.y + 0.5f);
        const auto &sp = tucked ? v4_sprites::golden_snail_tucked : v4_sprites::golden_snail;
        if (snail.falling || snail.surface == 1) {
            if (!snail.falling) {
                blendEllipse(p, sx, 236, 9, 2, sceneColor(96, 86, 76), 5);
            }
            drawV4Sprite(p, sp, sx, sy - 4, snail.dir < 0, pRed, pGreen, pBlue);
        } else if (snail.surface == 0) {
            drawV4SpriteWall(p, sp, sx, sy, snail.dir < 0 ? 0u : 1u, pRed, pGreen, pBlue);
        } else {
            drawV4SpriteWall(p, sp, sx, sy, snail.dir > 0 ? 2u : 3u, pRed, pGreen, pBlue);
        }
        if (tucked && !snail.falling && (snail.tuckedUntil - time) < 1.2f) {
            drawQuestionMark(p, clampf(float(sx), 14.0f, float(W - 14)), std::max(30, sy - 14));
        } else if (time < snailFishMeetUntil && !tucked && !snail.falling) {
            drawQuestionMark(p, clampf(float(sx + (snail.surface == 0 ? 12 : -12)), 16.0f, float(W - 16)), std::max(30, sy - 10));
        }
    }
    // v9.0 Horizontal Ocean Current Wave translucent sweeping ribbons!
    if (currentWaveTimer > 0.0f) {
        const float env = fastSin(clampf(currentWaveTimer / 2.8f, 0.0f, 1.0f) * 3.1415926f);
        const unsigned aMain = std::max(1u, static_cast<unsigned>(env * 9.0f));
        const unsigned aSoft = std::max(1u, aMain / 2u);
        const uint16_t wCol = night > 0.45f ? rgb(138, 224, 248) : rgb(224, 254, 252);
        const float prog = 1.0f - (currentWaveTimer / 2.8f);
        for (int b = 0; b < 3; ++b) {
            const float head = currentWaveDir > 0 ? (-10.0f + prog * float(W + 160) - float(b) * 28.0f)
                                                  : (float(W + 10) - prog * float(W + 160) + float(b) * 28.0f);
            const int baseY = std::max(44, std::min(194, int(currentWaveY) + (b - 1) * 22));
            for (int seg = 0; seg < 22; ++seg) {
                const int rx = int(head) - currentWaveDir * seg * 5;
                if (rx < 4 || rx >= W - 4) continue;
                const int ry = baseY + int(fastSin(float(rx) * 0.055f - float(currentWaveDir) * time * 7.5f + float(b)) * 4.5f);
                if (ry < 32 || ry >= H - 18) continue;
                const unsigned a = seg < 14 ? aMain : aSoft;
                blendSpanFast(p + ry * W, std::max(0, rx - 3), std::min(W - 1, rx + 3), packRgb565(wCol) * a + 0x01004008u, 16u - a);
                if (ry + 1 < H - 16) {
                    blendSpanFast(p + (ry + 1) * W, std::max(0, rx - 2), std::min(W - 1, rx + 2), packRgb565(wCol) * aSoft + 0x01004008u, 16u - aSoft);
                }
            }
        }
    }
    // v8.0 Cold-Weather Crystalline Winter Frost Filigree in the 4 glass corners (temp <= 5°C)!
    if (isColdWeatherActive()) {
        const uint16_t fIce = rgb(232, 248, 255);
        const uint16_t fGlow = rgb(192, 232, 252);
        const int corners[4][2] = {{4, 30}, {W - 5, 30}, {4, H - 5}, {W - 5, H - 5}};
        for (int c = 0; c < 4; ++c) {
            const int cx = corners[c][0], cy = corners[c][1];
            const int dx = (c & 1) ? -1 : 1;
            const int dy = (c >= 2) ? -1 : 1;
            blendEllipse(p, cx + dx * 6, cy + dy * 5, 16, 12, fGlow, 3u);
            blendEllipse(p, cx + dx * 3, cy + dy * 2, 9, 7, fIce, 5u);
            // Tiny twinkling frost crystal crosslet
            const int fx = cx + dx * 11, fy = cy + dy * 8;
            if (fx >= 2 && fx < W - 2 && fy >= 28 && fy < H - 2) {
                blendPixel(p[fy * W + fx], fIce, 11u);
                blendPixel(p[fy * W + fx - 1], fIce, 7u);
                blendPixel(p[fy * W + fx + 1], fIce, 7u);
                blendPixel(p[(fy - 1) * W + fx], fIce, 7u);
                blendPixel(p[(fy + 1) * W + fx], fIce, 7u);
            }
        }
    }
    // v8.0 Underwater Hide-and-Seek Playful Peeking Clues at each unfound hiding spot!
    if (hideSeek.active) {
        const int spotX[4] = {caveX + midBackPx, grassX[0] + fgGrassPx, grassX[1] + fgGrassPx, int(anemoneX + 0.5f) + fgSandPx};
        const int spotY[4] = {caveY + 10, int(grassY[0] + 0.5f) + 4, int(grassY[1] + 0.5f) + 22, int(anemoneY + 0.5f) - 10};
        const uint16_t eyeW = rgb(255, 254, 246);
        const uint16_t ink = rgb(39, 47, 78);
        for (uint8_t s = 0; s < hideSeek.totalCount; ++s) {
            if (hideSeek.spotFound[s]) continue;
            const int idx = hideSeek.fishIdx[s];
            const uint8_t sp = (idx >= 0 && idx < activeFishCount) ? fish[idx].species : 0;
            const uint16_t tailCol = species[sp].body;
            const int wig = int(fastSin(time * 7.5f + float(s) * 1.9f) * 2.2f);
            const int ex = std::max(10, std::min(W - 10, spotX[s] + wig));
            const int ey = std::max(34, std::min(H - 12, spotY[s]));
            // Cute wiggling peeking tail fin tip + blinking eyes peering out of hiding!
            ellipse(p, ex + 8, ey + 2, 4, 3, tailCol);
            const bool blink = fmodf(time + float(s) * 0.7f, 2.6f) > 2.42f;
            if (!blink) {
                ellipse(p, ex - 3, ey, 2, 2, eyeW);
                ellipse(p, ex + 2, ey, 2, 2, eyeW);
                p[ey * W + ex - 3] = ink;
                p[ey * W + ex + 2] = ink;
            }
            if (fmodf(time + float(s) * 0.5f, 1.8f) < 0.9f) {
                drawQuestionMark(p, ex, std::max(30, ey - 14));
            }
        }
    }
    // Same screen-space vector used by fish and food. Hidden in Pure Viewing Mode until HUD peeks.
    const float tiltMagnitude = hypotf(tiltX, tiltY);
    if (tiltMagnitude > .08f && hudVisible()) {
        constexpr int cx = 80, cy = 21;
        const float x = tiltX / tiltMagnitude, y = tiltY / tiltMagnitude;
        const int tipX = cx + lroundf(6 * x), tipY = cy + lroundf(6 * y);
        const auto ink = rgb(252, 249, 224);
        // Frosted teal-glass pebble for the tilt vector arrow at (80, 21).
        blendEllipse(p, cx, cy + 2, 12, 11, rgb(24, 52, 74), 3);
        blendEllipse(p, cx, cy, 11, 11, rgb(54, 116, 138), 13);
        blendEllipse(p, cx, cy - 5, 7, 2, rgb(206, 246, 255), 6);
        for (int dy = -12; dy <= 12; ++dy) {
            const int py = cy + dy;
            if (py < 0 || py >= H) continue;
            for (int dx = -12; dx <= 12; ++dx) {
                const int d2 = dx * dx + dy * dy;
                if (d2 >= 118 && d2 <= 148) {
                    const int px = cx + dx;
                    if (px >= 0 && px < W) blendPixel(p[py * W + px], rgb(42, 62, 92), 13);
                }
            }
        }
        line(p, cx - lroundf(5 * x), cy - lroundf(5 * y), tipX, tipY, ink);
        line(p, tipX, tipY, tipX + lroundf(-4 * x + 3 * y), tipY + lroundf(-4 * y - 3 * x), ink);
        line(p, tipX, tipY, tipX + lroundf(-4 * x - 3 * y), tipY + lroundf(-4 * y + 3 * x), ink);
    }
    // Bioluminescent "Blue Tears" sparkling wake motes floating gracefully in the water!
    for (const auto &bg : bioGlows) {
        if (!bg.active) continue;
        const float prog = clampf(bg.age / 1.35f, 0.0f, 1.0f);
        const unsigned a = static_cast<unsigned>(clampf((1.0f - prog) * 14.0f, 1.0f, 14.0f));
        const int gx = int(bg.x), gy = int(bg.y);
        if (gx >= 3 && gx < W - 3 && gy >= 25 && gy < 208) {
            blendEllipse(p, gx, gy, 3, 3, rgb(42, 188, 250), std::max(1u, a / 3u));
            blendEllipse(p, gx, gy, 1, 1, rgb(214, 254, 255), a);
        }
    }
    // Cute miniature surface-kiss waterline ripples spawned when lively fish 'boop' the top surface!
    for (const auto &mr : miniRipples) {
        if (!mr.active) continue;
        const float prog = clampf(mr.age / 0.85f, 0.0f, 1.0f);
        const float rx = 3.0f + prog * 15.0f;
        const float ry = 1.0f + prog * 3.5f;
        const unsigned a = static_cast<unsigned>(clampf((1.0f - prog) * 14.0f, 0.0f, 14.0f));
        const uint16_t ringCol = rgb(244, 254, 250);
        for (int k = 0; k < 20; ++k) {
            const float ang = k * (6.2831853f / 20.0f);
            const int px = int(mr.x + cosf(ang) * rx);
            const int py = int(mr.y + sinf(ang) * ry);
            if (px >= 0 && px < W && py >= 22 && py < H) blendPixel(p[py * W + px], ringCol, a);
        }
    }
    // Liquid-glass pixel refraction wave + soft double translucent ripple confirms taps cleanly!
    if (rippleTime > 0) {
        const float progress = clampf((.50f - rippleTime) / .50f, 0.0f, 1.0f);
        const float radius = 6.0f + progress * 28.0f;
        const int rcx = int(rippleX), rcy = int(rippleY);
        const int rOuter = int(radius + 4.0f);
        const int rInner = std::max(0, int(radius - 4.0f));
        const int rOuter2 = rOuter * rOuter, rInner2 = rInner * rInner;
        const int y0 = std::max(28, rcy - rOuter);
        const int y1 = std::min(H - 3, rcy + rOuter);
        const int x0 = std::max(2, rcx - rOuter);
        const int x1 = std::min(W - 3, rcx + rOuter);
        const int disp = (progress < 0.55f) ? 2 : 1;
        static uint16_t rippleRowBuf[W];
        for (int ry = y0; ry <= y1; ++ry) {
            const int dy = ry - rcy;
            const int dy2 = dy * dy;
            if (dy2 > rOuter2) continue;
            uint16_t *row = p + ry * W;
            std::memcpy(rippleRowBuf + x0 - 2, row + x0 - 2, size_t(x1 - x0 + 5) * sizeof(uint16_t));
            for (int rx = x0; rx <= x1; ++rx) {
                const int dx = rx - rcx;
                const int d2 = dx * dx + dy2;
                if (d2 >= rInner2 && d2 <= rOuter2) {
                    const int srcX = rx + (dx >= 0 ? -disp : disp);
                    row[rx] = rippleRowBuf[srcX];
                }
            }
        }
        const unsigned alpha = static_cast<unsigned>(clampf((1.0f - progress) * 14.0f, 0.0f, 14.0f));
        const uint16_t color = rgb(245, 253, 246);
        for (int i = 0; i < 32; ++i) {
            const float angle = i * (6.2831853f / 32);
            const int px = int(rippleX + fastCos(angle) * radius);
            const int py = int(rippleY + fastSin(angle) * radius);
            if (px >= 0 && px < W && py >= 0 && py < H) blendPixel(p[py * W + px], color, alpha);
            if (radius > 7) {
                const int ix = int(rippleX + cosf(angle) * (radius * 0.62f));
                const int iy = int(rippleY + sinf(angle) * (radius * 0.62f));
                if (ix >= 0 && ix < W && iy >= 0 && iy < H) blendPixel(p[iy * W + ix], color, alpha / 2);
            }
        }
    }
    if (includeHearts) drawHearts(p);
}

void Scene::drawHearts(uint16_t *p) const {
    if (!p) return;
    for (const auto &heart : hearts) {
        if (!heart.active) continue;
        int x = int(heart.x + sinf(heart.age * 4.2f) * 3.0f);
        const int y = std::max(10, int(heart.y - heart.age * 18.0f));
        // Keep upward-floating hearts out from behind the corner HUD.
        if (y < 48 && x < 84) x = 86;
        else if (y < 48 && x >= W - 128) x = W - 134;
        x = std::max(12, std::min(W - 12, x));
        const auto opacity = static_cast<unsigned>(clampf((HeartLifetime - heart.age) * 18.0f, 0, 16));
        // Elastic pop-in bounce: swells plumply then settles gently.
        const float pop = heart.age < 0.28f
            ? 0.72f + 0.48f * sinf((heart.age / 0.28f) * 2.15f)
            : 0.96f + 0.06f * sinf(heart.age * 5.0f);
        // Subtle soft warm glow halo behind the crayon heart.
        blendEllipse(p, x, y, 10, 9, rgb(255, 224, 232), opacity / 4);
        drawHeart(p, x, y, pop, opacity);
        // Cute trailing mini-heart & 4-point golden star sparkles!
        if (heart.age > .08f && heart.age < 1.15f) {
            const unsigned subAlpha = static_cast<unsigned>(clampf((1.15f - heart.age) * 18.0f, 0, opacity));
            const int dist = 9 + int(heart.age * 7.5f);
            drawMiniHeart(p, x + dist, std::max(8, y - 5 - int(heart.age * 4.0f)), subAlpha);
            const uint16_t starCol = rgb(255, 240, 174);
            const int sx = x - dist, sy = y + 2 - int(heart.age * 3.0f);
            if (sx >= 2 && sx < W - 2 && sy >= 2 && sy < H - 2) {
                blendPixel(p[sy * W + sx], rgb(255, 254, 244), subAlpha);
                blendPixel(p[sy * W + sx - 1], starCol, subAlpha);
                blendPixel(p[sy * W + sx + 1], starCol, subAlpha);
                blendPixel(p[(sy - 1) * W + sx], starCol, subAlpha);
                blendPixel(p[(sy + 1) * W + sx], starCol, subAlpha);
            }
        }
    }
}
static void roundedCard(uint16_t *p, int x, int y, int w, int h, int radius, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    radius = std::max(0, std::min(radius, std::min(w, h) / 2));
    if (w > 2 * radius) rect(p, x + radius, y, w - 2 * radius, h, color);
    if (h > 2 * radius) rect(p, x, y + radius, w, h - 2 * radius, color);
    if (radius > 0) {
        for (int column : {x + radius, x + w - radius - 1})
            for (int row : {y + radius, y + h - radius - 1})
                ellipse(p, column, row, radius, radius, color);
    }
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

static void drawFrostedCircleBadge(uint16_t *p, int cx, int cy, int r,
                                   uint16_t rimCol, uint16_t fillCol, unsigned fillAlpha, bool darkGlass = false) {
    // Soft translucent watercolor drop shadow + frosted warm cream-glass pill + fast exact 1px storybook indigo rim!
    blendEllipse(p, cx, cy + 2, r, r - 1, rgb(24, 52, 74), 3);
    if (fillAlpha >= 16u) {
        ellipse(p, cx, cy, r - 1, r - 1, fillCol);
    } else {
        blendEllipse(p, cx, cy, r - 1, r - 1, fillCol, fillAlpha);
    }
    blendEllipse(p, cx, cy - r / 2 + 1, r - 4, 2, rgb(255, 255, 250), darkGlass ? 4u : 8u);
    // Exact zero-sqrtf incremental circle rim tracer (touches only ~56 rim pixels instead of 625!)
    const int outer2 = r * r + r / 2;
    const int inner2 = (r - 1) * (r - 1) - 1;
    int ox = r, ix = r - 1;
    for (int dy = 0; dy <= r; ++dy) {
        const int dy2 = dy * dy;
        while (ox > 0 && ox * ox + dy2 > outer2) --ox;
        while (ix > 0 && ix * ix + dy2 >= inner2) --ix;
        const int rx0 = (dy2 >= inner2) ? 0 : (ix + 1);
        for (int s = 0; s < (dy ? 2 : 1); ++s) {
            const int py = s ? (cy - dy) : (cy + dy);
            if (py < 0 || py >= H) continue;
            uint16_t *row = p + py * W;
            for (int dx = rx0; dx <= ox; ++dx) {
                if (cx + dx >= 0 && cx + dx < W) blendPixel(row[cx + dx], rimCol, 13);
                if (dx > 0 && cx - dx >= 0 && cx - dx < W) blendPixel(row[cx - dx], rimCol, 13);
            }
        }
    }
}

static void drawFrostedPillCard(uint16_t *p, int x, int y, int w, int h, int cr,
                                uint16_t rimCol, uint16_t fillCol, unsigned fillAlpha, bool darkGlass = false) {
    const int r = std::max(2, std::min(cr, std::min(w, h) / 2));
    const uint32_t shPack = packRgb565(rgb(24, 52, 74)) * 3u + 0x01004008u;
    const uint32_t flPack = packRgb565(fillCol) * fillAlpha + 0x01004008u;
    const unsigned flInv = 16u - fillAlpha;
    const uint32_t hiPack = packRgb565(rgb(255, 255, 250)) * (darkGlass ? 3u : 7u) + 0x01004008u;
    const unsigned hiInv = darkGlass ? 13u : 9u;
    // Precompute integer quarter-circle insets (zero sqrtf calls per frame!)
    uint8_t cornerInset[16]{};
    const int rLim = std::min(r, 15);
    int cxHalf = r;
    for (int d = 0; d <= rLim; ++d) {
        while (cxHalf > 0 && cxHalf * cxHalf + d * d > r * r + r / 2) --cxHalf;
        cornerInset[d] = static_cast<uint8_t>(std::max(0, r - cxHalf));
    }
    for (int ry = 0; ry < h; ++ry) {
        int inset = 0;
        if (ry < r) {
            inset = cornerInset[std::min(rLim, r - ry)];
        } else if (ry >= h - r) {
            inset = cornerInset[std::min(rLim, ry - (h - 1 - r))];
        }
        const int lx = std::max(0, x + inset);
        const int rx = std::min(W - 1, x + w - 1 - inset);
        if (lx > rx) continue;
        if (y + ry + 2 >= 0 && y + ry + 2 < H) {
            blendSpanFast(p + (y + ry + 2) * W, lx, rx, shPack, 13u);
        }
        const int sy = y + ry;
        if (sy < 0 || sy >= H) continue;
        if (ry == 0 || ry == h - 1) {
            blendSpanFast(p + sy * W, lx, rx, packRgb565(rimCol) * 13u + 0x01004008u, 3u);
        } else {
            blendPixel(p[sy * W + lx], rimCol, 13);
            blendPixel(p[sy * W + rx], rimCol, 13);
            if (lx + 1 <= rx - 1) {
                if (fillAlpha >= 16u) {
                    for (int sx = lx + 1; sx <= rx - 1; ++sx) p[sy * W + sx] = fillCol;
                } else {
                    blendSpanFast(p + sy * W, lx + 1, rx - 1, flPack, flInv);
                }
                if (ry == 1 || ry == 2) {
                    const int hl = std::min(rx - 2, lx + 3);
                    const int hr = std::max(hl, rx - 3);
                    if (hl <= hr) blendSpanFast(p + sy * W, hl, hr, hiPack, hiInv);
                }
            }
        }
    }
}

static void drawQuietButton(uint16_t *p, bool quiet) {
    // Unified 25x25 (r=12) frosted storybook pebble badge at x=270, y=21 (exact 6px gaps across right group).
    const int x = 270, y = 21;
    const auto outline = rgb(44, 58, 92);
    const auto fill = quiet ? rgb(255, 246, 218) : rgb(52, 86, 124);
    drawFrostedCircleBadge(p, x, y, 12, outline, fill, quiet ? 13u : 14u, !quiet);
    if (quiet) {
        const auto sunCore = rgb(255, 178, 92);
        const auto sunRay = rgb(246, 145, 92);
        ellipse(p, x, y, 4, 4, sunCore);
        ellipse(p, x - 1, y - 1, 2, 2, rgb(255, 232, 160));
        for (int i = 0; i < 8; ++i) {
            const float a = i * 0.785398f;
            ellipse(p, x + lroundf(cosf(a) * 7.5f), y + lroundf(sinf(a) * 7.5f), 1, 1, sunRay);
        }
    } else {
        const auto moon = rgb(255, 232, 144);
        ellipse(p, x - 1, y, 6, 6, moon);
        ellipse(p, x + 4, y - 3, 5, 5, fill);
        // Tiny twinkling star beside the crescent.
        rect(p, x + 4, y - 4, 3, 1, rgb(255, 248, 214));
        rect(p, x + 5, y - 5, 1, 3, rgb(255, 248, 214));
        rect(p, x + 5, y + 3, 2, 2, rgb(216, 242, 248));
    }
}

static void drawGuideButton(uint16_t *p) {
    // Unified 25x25 pastel crayon mini storybook at x=301, y=21 (matching exact 25x25 icon grid & 6px right margin).
    const int x = 301, y = 21;
    blendEllipse(p, x, y + 3, 12, 10, rgb(24, 52, 74), 3);
    const auto outline = rgb(44, 58, 92);
    const auto cover = rgb(104, 198, 186);
    const auto page = rgb(255, 250, 232);
    const auto shadedPage = rgb(238, 224, 192);
    const auto ruling = rgb(146, 178, 174);
    for (int i = 0; i <= 12; ++i) {
        const int fold = (12 - i) * (12 - i) / 56;
        const int top = y - 10 + fold;
        rect(p, x - i, top - 2, 1, 23, outline);
        rect(p, x + i, top - 2, 1, 23, outline);
        if (i == 0 || i == 12) continue;
        if (i == 11) {
            rect(p, x - i, top - 1, 1, 21, cover);
            rect(p, x + i, top - 1, 1, 21, cover);
            continue;
        }
        rect(p, x - i, top, 1, 16, page);
        rect(p, x + i, top, 1, 16, page);
        rect(p, x - i, top + 16, 1, 2, shadedPage);
        rect(p, x + i, top + 16, 1, 2, shadedPage);
        rect(p, x - i, top + 18, 1, 2, cover);
        rect(p, x + i, top + 18, 1, 2, cover);
        if (i >= 3 && i <= 9) {
            rect(p, x + i, top + 5, 1, 1, ruling);
            rect(p, x + i, top + 9, 1, 1, ruling);
            if (i <= 7) rect(p, x + i, top + 13, 1, 1, ruling);
        }
    }
    // Cute tiny fish doodle on the left page!
    ellipse(p, x - 5, y - 1, 2, 2, rgb(246, 146, 114));
    triangle(p, {x - 7, y - 1}, {x - 9, y - 3}, {x - 9, y + 1}, rgb(246, 146, 114));
    rect(p, x - 4, y - 2, 1, 1, outline);
    // Coral ribbon bookmark on the right page.
    const auto bookmark = rgb(238, 118, 108);
    rect(p, x + 6, y - 11, 3, 7, bookmark);
    rect(p, x + 6, y - 4, 1, 1, bookmark);
    rect(p, x + 8, y - 4, 1, 1, bookmark);
}

static void drawSpeakerGlyph(uint16_t *p, int x, int y, bool muted, uint8_t vol,
                             uint16_t outline, uint16_t accent) {
    // Cute rounded speaker cone + live volume arcs or muted coral X.
    rect(p, x - 6, y - 3, 3, 6, outline);
    triangle(p, {x - 4, y - 3}, {x + 1, y - 6}, {x + 1, y + 6}, outline);
    triangle(p, {x - 4, y + 3}, {x + 1, y + 6}, {x + 1, y - 6}, outline);
    rect(p, x - 5, y - 2, 2, 4, accent);
    if (muted || vol == 0) {
        line(p, x + 3, y - 3, x + 7, y + 3, accent);
        line(p, x + 7, y - 3, x + 3, y + 3, accent);
    } else {
        rect(p, x + 4, y - 2, 1, 5, accent);
        rect(p, x + 3, y - 3, 1, 1, accent);
        rect(p, x + 3, y + 3, 1, 1, accent);
        if (vol >= 50) {
            rect(p, x + 7, y - 3, 1, 7, accent);
            rect(p, x + 6, y - 4, 1, 1, accent);
            rect(p, x + 6, y + 4, 1, 1, accent);
        }
    }
}

static void drawMuteButton(uint16_t *p, bool muted, uint8_t vol, bool active) {
    // Unified 25x25 (r=12) frosted storybook speaker pebble badge at x=239, y=21 (exact 6px gap to Quiet).
    const int x = 239, y = 21;
    const auto outline = rgb(44, 58, 92);
    const auto fill = active ? rgb(206, 246, 238)
                    : (muted || vol == 0) ? rgb(232, 240, 242) : rgb(255, 250, 232);
    const auto accent = (muted || vol == 0) ? rgb(234, 114, 108) : rgb(68, 158, 176);
    drawFrostedCircleBadge(p, x, y, 12, outline, fill, 13u, false);
    drawSpeakerGlyph(p, x, y, muted, vol, outline, accent);
}

static void drawAsciiChar(uint16_t *p, int x, int y, char ch, uint16_t color, int scale = 2) {
    // Crisp 5x7 pixel font for digits, A-Z (case-insensitive), and UI punctuation (., :, +, %, -, /, *, _, ?).
    static constexpr uint8_t digits[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, // 0
        {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // 1
        {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, // 2
        {0x0E,0x11,0x01,0x0E,0x01,0x11,0x0E}, // 3
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, // 4
        {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, // 5
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, // 6
        {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // 7
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, // 8
        {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, // 9
    };
    static constexpr uint8_t letters[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, // A
        {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, // B
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, // C
        {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, // D
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, // E
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, // F
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, // G
        {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, // H
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, // I
        {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, // J
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, // K
        {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, // L
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, // M
        {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, // N
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, // O
        {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, // P
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, // Q
        {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, // R
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, // S
        {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, // T
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, // U
        {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, // V
        {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, // W
        {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, // X
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, // Y
        {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, // Z
    };
    static constexpr uint8_t symDot[7]  = {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
    static constexpr uint8_t symColon[7]= {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00};
    static constexpr uint8_t symPlus[7] = {0x00,0x04,0x04,0x1F,0x04,0x04,0x00};
    static constexpr uint8_t symPct[7]  = {0x19,0x19,0x02,0x04,0x08,0x13,0x13};
    static constexpr uint8_t symDash[7] = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    static constexpr uint8_t symSlash[7]= {0x01,0x02,0x02,0x04,0x08,0x08,0x10};
    static constexpr uint8_t symDeg[7]  = {0x0C,0x12,0x12,0x0C,0x00,0x00,0x00};
    static constexpr uint8_t symUnder[7]= {0x00,0x00,0x00,0x00,0x00,0x00,0x1F};
    static constexpr uint8_t symQ[7]    = {0x0E,0x11,0x01,0x06,0x04,0x00,0x04};
    static constexpr uint8_t symTilde[7]= {0x00,0x00,0x08,0x15,0x02,0x00,0x00};
    static constexpr uint8_t symHash[7] = {0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A};
    const uint8_t *rows = nullptr;
    if (ch >= '0' && ch <= '9') rows = digits[ch - '0'];
    else if (ch >= 'A' && ch <= 'Z') rows = letters[ch - 'A'];
    else if (ch >= 'a' && ch <= 'z') rows = letters[ch - 'a'];
    else if (ch == '.') rows = symDot;
    else if (ch == ':') rows = symColon;
    else if (ch == '+') rows = symPlus;
    else if (ch == '%') rows = symPct;
    else if (ch == '-') rows = symDash;
    else if (ch == '/') rows = symSlash;
    else if (ch == '*') rows = symDeg; // degree sign '°'
    else if (ch == '_') rows = symUnder;
    else if (ch == '?') rows = symQ;
    else if (ch == '~') rows = symTilde;
    else if (ch == '#') rows = symHash;
    if (!rows) return;
    for (int r = 0; r < 7; ++r) {
        for (int c = 0; c < 5; ++c) {
            if (rows[r] & (16 >> c)) rect(p, x + c * scale, y + r * scale, scale, scale, color);
        }
    }
}

static int asciiTextWidth(const char *text, int scale = 1) {
    int w = 0;
    for (const char *it = text; *it; ++it) {
        if (*it == ' ') w += 3 * scale;
        else w += ((*it == '.' || *it == ':') ? 4 : (*it == '*' ? 5 : 6)) * scale;
    }
    return w > scale ? w - scale : w;
}

static void drawAsciiText(uint16_t *p, int x, int y, const char *text, uint16_t color, int scale = 2) {
    int cx = x;
    for (const char *it = text; *it; ++it) {
        if (*it == ' ') { cx += 3 * scale; continue; }
        drawAsciiChar(p, cx, y, *it, color, scale);
        cx += ((*it == '.' || *it == ':') ? 4 : (*it == '*' ? 5 : 6)) * scale;
    }
}

static void drawBrightnessButton(uint16_t *p, bool quiet, bool active) {
    // Unified 25x25 (r=12) frosted storybook brightness pebble icon at x=18, y=21 (exact 6px left margin).
    const int x = 18, y = 21;
    const auto outline = rgb(44, 58, 92);
    const auto bg = active ? (quiet ? rgb(194, 228, 248) : rgb(255, 236, 168)) : rgb(255, 250, 232);
    const auto coreCol = quiet ? rgb(124, 192, 238) : rgb(255, 192, 76);
    const auto rayCol = quiet ? rgb(86, 146, 198) : rgb(236, 148, 62);
    drawFrostedCircleBadge(p, x, y, 12, outline, bg, 13u, false);
    // Universal brightness dial: crisp symmetric half-sun circle + 8 pixel-exact rays.
    ellipse(p, x, y, 5, 5, outline);
    ellipse(p, x, y, 4, 4, coreCol);
    // Right half cream contrast for unmistakable brightness semantics (distinct from Day/Night sun).
    for (int dy = -3; dy <= 3; ++dy) {
        for (int dx = 1; dx <= 3; ++dx) {
            if (dx * dx + dy * dy <= 10) p[(y + dy) * W + (x + dx)] = rgb(255, 252, 238);
        }
    }
    // 4 cardinal + 4 diagonal crisp symmetric rays inside the r=10 pebble.
    rect(p, x, y - 8, 1, 2, rayCol);
    rect(p, x, y + 7, 1, 2, rayCol);
    rect(p, x - 8, y, 2, 1, rayCol);
    rect(p, x + 7, y, 2, 1, rayCol);
    p[(y - 6) * W + (x - 6)] = p[(y - 5) * W + (x - 5)] = rayCol;
    p[(y - 6) * W + (x + 6)] = p[(y - 5) * W + (x + 5)] = rayCol;
    p[(y + 6) * W + (x - 6)] = p[(y + 5) * W + (x - 5)] = rayCol;
    p[(y + 6) * W + (x + 6)] = p[(y + 5) * W + (x + 5)] = rayCol;
}

static void drawBatteryButton(uint16_t *p, const PowerStatus *power, float time) {
    // Unified 25x25 (r=12) frosted storybook battery/settings pebble badge at x=49, y=21 (exact 6px gap from Brightness).
    const int x = 49, y = 21;
    const auto outline = rgb(44, 58, 92);
    const bool low = power && power->lowBattery;
    const bool blinkAlert = low && fmodf(time * 2.2f, 1.0f) < 0.55f;
    const auto bg = blinkAlert ? rgb(255, 224, 218) : rgb(255, 250, 232);
    drawFrostedCircleBadge(p, x, y, 12, outline, bg, 13u, false);
    // Cute mini horizontal battery outline inside the pebble.
    const int bx = x - 8, by = y - 5;
    rect(p, bx, by, 14, 10, outline);
    rect(p, bx + 14, by + 3, 2, 4, outline);
    rect(p, bx + 1, by + 1, 12, 8, rgb(255, 252, 240));
    const int pct = (power && power->percent >= 0) ? int(power->percent) : 75;
    const int fillW = std::max(1, (pct * 10 + 50) / 100);
    const uint16_t fillCol = low ? rgb(236, 106, 98)
                           : pct <= 35 ? rgb(248, 198, 92)
                           : rgb(118, 214, 166);
    rect(p, bx + 2, by + 2, fillW, 6, fillCol);
    // Gentle flowing charging shimmer & pulsing lightning bolt when charging over USB!
    const bool charging = power && power->usbPowered && power->batteryPresent && pct < 99;
    if (charging && fillW >= 3) {
        const int waveX = bx + 2 + int(fmodf(time * 10.0f, float(fillW)));
        rect(p, waveX, by + 2, std::min(2, bx + 2 + fillW - waveX), 6, rgb(188, 250, 214));
    }
    if (power && power->usbPowered) {
        const bool bright = !charging || fmodf(time * 1.8f, 1.0f) < 0.65f;
        const uint16_t bolt = bright ? rgb(255, 244, 146) : rgb(248, 216, 108);
        rect(p, x - 1, y - 3, 2, 3, bolt);
        rect(p, x - 2, y, 4, 1, bolt);
        rect(p, x, y + 1, 2, 3, bolt);
    } else if (power && power->batteryPresent && pct < 30) {
        // Subtle tiny eco-leaf mint dot indicating smart battery power-saver is active!
        ellipse(p, x + 7, y + 6, 3, 3, rgb(39, 47, 78));
        ellipse(p, x + 7, y + 6, 2, 2, rgb(124, 226, 168));
    }
}

static void drawWeatherIcon(uint16_t *p, int cx, int cy, WeatherKind wk, bool night, uint16_t bgCol) {
    if (wk == WeatherKind::Unknown || cx < 5 || cx >= W - 5 || cy < 5 || cy >= H - 5) return;
    const uint16_t ink = rgb(39, 47, 78);
    if (wk == WeatherKind::Clear) {
        if (night) {
            ellipse(p, cx, cy, 3, 3, rgb(252, 224, 118));
            ellipse(p, cx + 2, cy - 1, 2, 2, bgCol);
        } else {
            const uint16_t ray = rgb(244, 162, 48);
            ellipse(p, cx, cy, 2, 2, rgb(255, 206, 68));
            p[(cy - 4) * W + cx] = ray;
            p[(cy + 4) * W + cx] = ray;
            p[cy * W + (cx - 4)] = ray;
            p[cy * W + (cx + 4)] = ray;
            p[(cy - 3) * W + (cx - 3)] = ray;
            p[(cy - 3) * W + (cx + 3)] = ray;
            p[(cy + 3) * W + (cx - 3)] = ray;
            p[(cy + 3) * W + (cx + 3)] = ray;
        }
    } else if (wk == WeatherKind::Cloudy) {
        const uint16_t cloud = rgb(250, 253, 255);
        ellipse(p, cx - 2, cy + 1, 3, 2, ink);
        ellipse(p, cx + 2, cy + 1, 3, 2, ink);
        ellipse(p, cx, cy - 1, 3, 2, ink);
        ellipse(p, cx - 2, cy + 1, 2, 1, cloud);
        ellipse(p, cx + 2, cy + 1, 2, 1, cloud);
        ellipse(p, cx, cy - 1, 2, 1, cloud);
        rect(p, cx - 2, cy, 5, 2, cloud);
    } else if (wk == WeatherKind::Rain) {
        const uint16_t cloud = rgb(214, 232, 244);
        const uint16_t drop = rgb(64, 164, 236);
        ellipse(p, cx - 2, cy - 1, 2, 2, ink);
        ellipse(p, cx + 2, cy - 1, 2, 2, ink);
        ellipse(p, cx, cy - 2, 3, 2, ink);
        rect(p, cx - 2, cy - 2, 5, 2, cloud);
        p[(cy + 2) * W + (cx - 2)] = drop;
        p[(cy + 3) * W + (cx - 3)] = drop;
        p[(cy + 2) * W + (cx + 1)] = drop;
        p[(cy + 3) * W + (cx + 0)] = drop;
    } else if (wk == WeatherKind::Snow) {
        const uint16_t flake = rgb(94, 186, 242);
        const uint16_t core = rgb(246, 252, 255);
        rect(p, cx - 3, cy, 7, 1, flake);
        rect(p, cx, cy - 3, 1, 7, flake);
        p[(cy - 2) * W + (cx - 2)] = flake;
        p[(cy - 2) * W + (cx + 2)] = flake;
        p[(cy + 2) * W + (cx - 2)] = flake;
        p[(cy + 2) * W + (cx + 2)] = flake;
        p[cy * W + cx] = core;
    } else if (wk == WeatherKind::Windy) {
        const uint16_t wind = rgb(62, 138, 178);
        const uint16_t hi = rgb(232, 250, 255);
        rect(p, cx - 3, cy - 2, 6, 1, wind);
        p[(cy - 3) * W + (cx + 2)] = wind;
        rect(p, cx - 4, cy, 8, 1, hi);
        rect(p, cx - 4, cy + 1, 7, 1, wind);
        p[(cy - 1) * W + (cx + 3)] = hi;
        rect(p, cx - 2, cy + 3, 5, 1, wind);
        p[(cy + 2) * W + (cx + 2)] = hi;
    }
}

static void drawBubbleClock(uint16_t *p, const Scene &scene, bool popupActive, bool pressed = false) {
    const bool pomo = scene.pomodoroActive();
    const bool isBreak = !pomo && scene.pomodoroInBreak();
    const bool hasTimer = pomo || isBreak;
    const int mins = scene.currentClockMinutes();
    if (!hasTimer && !scene.isBubbleClockShown()) return;
    const uint16_t ink = rgb(39, 47, 78);
    const bool nightBg = scene.isQuiet() && !popupActive && !pressed && !hasTimer;
    const uint16_t bg = pressed ? rgb(255, 232, 166)
                      : popupActive ? rgb(255, 240, 186)
                      : scene.isQuiet() ? rgb(46, 76, 114) : rgb(255, 250, 236);
    const uint16_t pillBg = pomo ? rgb(255, 247, 236) : isBreak ? rgb(238, 252, 244) : bg;
    const uint16_t textCol = nightBg ? rgb(232, 246, 252) : ink;
    const uint16_t subCol = nightBg ? rgb(164, 212, 232) : rgb(44, 112, 128);
    const int dy = pressed ? 1 : 0;
    const bool showTemp = scene.hasRealTemp();
    const WeatherKind wk = scene.liveWeatherKind();
    const bool hasWxIcon = showTemp && (wk != WeatherKind::Unknown);
    const auto date = scene.calendarDate();
    const bool deskClock = !scene.hudVisible() && scene.pureView() == PureViewMode::ClockOnly;

    const bool colonOn = fmodf(scene.time, 1.0f) < 0.72f;
    char timeBuf[16], tempBuf[16], dateBuf[16];
    if (mins >= 0) snprintf(timeBuf, sizeof(timeBuf), "%02d%c%02d", mins / 60, colonOn ? ':' : ' ', mins % 60);
    else snprintf(timeBuf, sizeof(timeBuf), "--:--");
    if (showTemp) snprintf(tempBuf, sizeof(tempBuf), "%d*", int(scene.realTemperatureC()));
    else tempBuf[0] = '\0';
    if (date.valid()) snprintf(dateBuf, sizeof(dateBuf), "%02u/%02u", unsigned(date.month), unsigned(date.day));
    else dateBuf[0] = '\0';

    const int timeW = mins >= 0 ? asciiTextWidth(timeBuf, 1) : int(guide_text::lblUncalibrated.w);
    const int tempW = showTemp ? asciiTextWidth(tempBuf, 1) : 0;
    const int dateW = date.valid() ? asciiTextWidth(dateBuf, 1) : 0;
    const int wxBlockW = showTemp ? ((hasWxIcon ? 11 : 0) + tempW) : 0;

    // Three harmonious top-center pill states:
    //  - State A (Normal):      [ 12:18 · ☀18° ] (or compact [ 12:18 ] when weather unsynced)
    //  - State B (Pomodoro):    Capsule-clipped Hourglass Sand Bar + [ 🍅24:35 · 12:18 ☀ ]
    //  - State C (Desk-Clock):  Expands cleanly centered at x=160 showing Date + Time + Weather (+ Sand Bar)!
    int pw = 66, ph = 24, py = 9 + dy, centerX = 144;
    if (deskClock) {
        ph = 26;
        py = 8 + dy;
        centerX = W / 2;
        if (hasTimer) {
            const int cw = 10 + 29 + 6 + timeW + (showTemp ? (6 + wxBlockW) : 0);
            pw = std::max(114, std::min(198, cw + 18));
        } else {
            const int cw = (dateW ? dateW + 7 : 0) + timeW + (showTemp ? (7 + wxBlockW) : 0);
            pw = std::max(76, std::min(190, cw + 18));
        }
    } else if (hasTimer) {
        centerX = 156;
        pw = hasWxIcon ? 112 : 98;
    } else if (showTemp) {
        centerX = 156;
        const int cw = timeW + 6 + wxBlockW;
        pw = std::max(94, std::min(118, cw + 16));
    } else {
        centerX = 144;
        pw = 66;
    }

    const int px = centerX - pw / 2;
    const int innerW = pw - 4;
    const int innerH = ph - 4;
    const int cr = innerH / 2 - 2;
    const uint16_t rimInk = rgb(44, 58, 92);
    drawFrostedPillCard(p, px, py, pw, ph, cr + 2, rimInk, pillBg, hasTimer ? 15u : (nightBg ? 12u : 13u), nightBg);

    if (hasTimer) {
        // Horizontal Hourglass Receding Sand Bar clipped strictly to the inner rounded capsule silhouette
        // (warm peach for Focus, serene pastel mint for automatic 5-min Sea-Break!)
        const float remainFrac = clampf(1.0f - (pomo ? scene.pomodoroProgress() : scene.pomodoroBreakProgress()), 0.0f, 1.0f);
        const int fillW = std::max(0, std::min(innerW, int(float(innerW) * remainFrac + 0.5f)));
        const uint16_t sandFill = pomo ? rgb(255, 212, 194) : rgb(188, 242, 214);
        const uint16_t sandEdge = pomo ? rgb(242, 134, 120) : rgb(78, 186, 136);
        const uint16_t railTrack = pomo ? rgb(244, 224, 212) : rgb(212, 240, 226);
        if (fillW > 0) {
            const int x0 = px + 2, y0 = py + 2;
            const int rightClip = x0 + fillW;
            for (int ry = 0; ry < innerH; ++ry) {
                const int sy = y0 + ry;
                if (sy < 0 || sy >= H) continue;
                int inset = 0;
                if (ry < cr) {
                    const int d = cr - ry;
                    inset = cr - int(sqrtf(float(std::max(0, cr * cr - d * d))) + 0.5f);
                } else if (ry >= innerH - cr) {
                    const int d = ry - (innerH - 1 - cr);
                    inset = cr - int(sqrtf(float(std::max(0, cr * cr - d * d))) + 0.5f);
                }
                const int lx = x0 + inset;
                const int rx = std::min(rightClip, x0 + innerW - inset);
                if (lx >= rx) continue;
                for (int sx = lx; sx < rx; ++sx) {
                    if (sx >= 0 && sx < W) p[sy * W + sx] = sandFill;
                }
                if (fillW >= 2 && fillW < innerW - 1) {
                    for (int e = 0; e < 2; ++e) {
                        const int ex = rightClip - 1 - e;
                        if (ex >= lx && ex < x0 + innerW - inset && ex >= 0 && ex < W) {
                            p[sy * W + ex] = sandEdge;
                        }
                    }
                }
            }
        }
        // Subtle 2px bottom sandglass rail for extra precision at the last few seconds!
        const int railY = py + ph - 5;
        rect(p, px + 8, railY, pw - 16, 2, railTrack);
        const int railFill = int(float(pw - 16) * remainFrac + 0.5f);
        if (railFill > 0) rect(p, px + 8, railY, railFill, 2, pomo ? rgb(236, 98, 92) : rgb(52, 172, 118));

        const uint16_t sec = pomo ? scene.pomodoroRemainingSec() : scene.pomodoroBreakRemainingSec();
        char pBuf[16], cBuf[16];
        snprintf(pBuf, sizeof(pBuf), "%02u:%02u", unsigned(sec / 60), unsigned(sec % 60));
        if (mins >= 0) snprintf(cBuf, sizeof(cBuf), "%02d:%02d", mins / 60, mins % 60);
        else snprintf(cBuf, sizeof(cBuf), "--:--");
        const int pW = asciiTextWidth(pBuf, 1);
        const int cW = asciiTextWidth(cBuf, 1);
        const int extraWx = deskClock ? (showTemp ? 6 + wxBlockW : 0) : (hasWxIcon ? 12 : 0);
        const int totalW = 10 + pW + 6 + cW + extraWx;
        int sx = px + 2 + std::max(2, (innerW - totalW) / 2);
        const int textY = py + (deskClock ? 8 : 7);
        // Cute tiny crayon tomato (Focus) or fresh mint leaf (5-min Sea-Break)!
        const int tx = sx + 3, ty = textY + 3;
        if (pomo) {
            ellipse(p, tx, ty, 3, 3, rgb(232, 86, 82));
            rect(p, tx - 1, ty - 4, 3, 2, rgb(88, 182, 114));
            drawAsciiText(p, sx + 10, textY, pBuf, rgb(172, 48, 48), 1);
        } else {
            ellipse(p, tx, ty, 3, 2, rgb(56, 174, 118));
            line(p, tx - 3, ty + 2, tx + 2, ty - 2, rgb(32, 128, 86));
            drawAsciiText(p, sx + 10, textY, pBuf, rgb(32, 126, 88), 1);
        }
        sx += 10 + pW;
        rect(p, sx + 2, textY + 3, 1, 2, rgb(146, 128, 124));
        sx += 6;
        drawAsciiText(p, sx, textY, cBuf, ink, 1);
        sx += cW;
        if (deskClock && showTemp) {
            rect(p, sx + 2, textY + 3, 1, 2, rgb(146, 128, 124));
            sx += 6;
            if (hasWxIcon) { drawWeatherIcon(p, sx + 4, textY + 3, wk, scene.isQuiet(), pillBg); sx += 11; }
            drawAsciiText(p, sx, textY, tempBuf, ink, 1);
        } else if (!deskClock && hasWxIcon) {
            drawWeatherIcon(p, sx + 7, textY + 3, wk, scene.isQuiet(), pillBg);
        }
    } else {
        const int textY = py + (ph - 7) / 2;
        const int totalW = (deskClock && dateW ? dateW + 7 : 0) + timeW + (showTemp ? (6 + wxBlockW) : 0);
        int sx = px + 2 + std::max(2, (innerW - totalW) / 2);
        if (deskClock && dateW) {
            drawAsciiText(p, sx, textY, dateBuf, subCol, 1);
            sx += dateW;
            rect(p, sx + 3, textY + 3, 1, 2, subCol);
            sx += 7;
        }
        if (mins >= 0) {
            drawAsciiText(p, sx, textY, timeBuf, textCol, 1);
        } else {
            drawLabel(p, sx, py + (ph - int(guide_text::lblUncalibrated.h)) / 2, guide_text::lblUncalibrated, subCol);
        }
        sx += timeW;
        if (showTemp) {
            rect(p, sx + 2, textY + 3, 1, 2, subCol);
            sx += 6;
            if (hasWxIcon) {
                drawWeatherIcon(p, sx + 4, textY + 3, wk, scene.isQuiet(), pillBg);
                sx += 11;
            }
            drawAsciiText(p, sx, textY, tempBuf, textCol, 1);
        }
    }
}

static void drawPomodoroPopup(uint16_t *p, const Scene &scene) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t peach = rgb(255, 214, 194);
    const uint16_t coral = rgb(252, 172, 164);
    const uint16_t mint = rgb(174, 236, 206);
    const uint16_t sky = rgb(188, 234, 244);
    const uint16_t aquaBar = rgb(214, 242, 246);
    const uint16_t tealSub = rgb(44, 112, 128);
    // Cute crayon pointer up to top-center hub pill!
    triangle(p, {152, 33}, {145, 41}, {159, 41}, ink);
    roundedCard(p, 76, 40, 168, 180, 10, ink);
    roundedCard(p, 78, 42, 164, 176, 8, cream);
    triangle(p, {152, 36}, {147, 43}, {157, 43}, cream);

    // Top live status strip: Date + Time + Real Weather & Temperature!
    roundedCard(p, 84, 46, 152, 19, 6, aquaBar);
    const int mins = scene.currentClockMinutes();
    const auto date = scene.calendarDate();
    char dtBuf[24];
    if (mins >= 0 && date.valid()) snprintf(dtBuf, sizeof(dtBuf), "%02u/%02u %02d:%02d", unsigned(date.month), unsigned(date.day), mins / 60, mins % 60);
    else if (mins >= 0) snprintf(dtBuf, sizeof(dtBuf), "%02d:%02d", mins / 60, mins % 60);
    else snprintf(dtBuf, sizeof(dtBuf), "--:--");
    drawAsciiText(p, 90, 52, dtBuf, ink, 1);

    if (scene.hasRealTemp()) {
        const WeatherKind wk = scene.liveWeatherKind();
        const auto &wxLbl = wk == WeatherKind::Clear ? guide_text::wxClear
                          : wk == WeatherKind::Cloudy ? guide_text::wxCloudy
                          : wk == WeatherKind::Rain ? guide_text::wxRain
                          : wk == WeatherKind::Snow ? guide_text::wxSnow
                          : wk == WeatherKind::Windy ? guide_text::wxWindy : guide_text::wxClear;
        char tBuf[8];
        snprintf(tBuf, sizeof(tBuf), "%d*", int(scene.realTemperatureC()));
        const int tW = asciiTextWidth(tBuf, 1);
        const int iconW = wk != WeatherKind::Unknown ? 11 : 0;
        const int rightW = iconW + tW + 3 + int(wxLbl.w);
        int rx = 232 - rightW;
        if (wk != WeatherKind::Unknown) {
            drawWeatherIcon(p, rx + 4, 55, wk, scene.isQuiet(), aquaBar);
            rx += 11;
        }
        drawAsciiText(p, rx, 52, tBuf, tealSub, 1);
        drawLabel(p, rx + tW + 3, 46 + (19 - int(wxLbl.h)) / 2, wxLbl, ink);
    } else {
        drawLabel(p, 232 - int(guide_text::wxUnset.w), 46 + (19 - int(guide_text::wxUnset.h)) / 2,
                  guide_text::wxUnset, tealSub);
    }

    // Row 1 (y=68..94): 3 tactile presets — Focus [15分][25分][45分] OR Tea/Short [3分][5分][10分]!
    const bool shortM = scene.shortTimerMode();
    const guide_text::Label *presets[3] = {
        shortM ? &guide_text::shortMin3 : &guide_text::pomoMin15,
        shortM ? &guide_text::shortMin5 : &guide_text::pomoMin25,
        shortM ? &guide_text::shortMin10 : &guide_text::pomoMin45
    };
    const uint16_t cols[3] = {shortM ? rgb(255, 240, 178) : rgb(196, 238, 242), mint, peach};
    for (int i = 0; i < 3; ++i) {
        const int bx = 84 + i * 52;
        roundedCard(p, bx, 68, 48, 26, 7, ink);
        roundedCard(p, bx + 2, 70, 44, 22, 5, cols[i]);
        drawLabel(p, bx + 2 + (44 - presets[i]->w) / 2, 70 + (22 - presets[i]->h) / 2, *presets[i], ink);
    }

    // Row 2 (y=100..125): [结束计时] when active OR [泡茶短时 / 番茄专注] mode toggle when idle + [纯净画框 / 退出纯净]
    const bool pureOn = scene.pureView() != PureViewMode::Off;
    const auto &pvLbl = pureOn ? guide_text::btnExitPure : guide_text::btnPureView;
    const bool anyTimerActive = scene.pomodoroActive() || scene.pomodoroInBreak();
    const auto &leftLbl = anyTimerActive ? guide_text::btnStopTimer
                        : (shortM ? guide_text::btnFocusMode : guide_text::btnShortMode);
    const uint16_t leftBg = anyTimerActive ? coral
                          : (shortM ? rgb(196, 238, 242) : rgb(255, 240, 186));
    roundedCard(p, 84, 100, 72, 25, 7, ink);
    roundedCard(p, 86, 102, 68, 21, 5, leftBg);
    drawLabel(p, 86 + (68 - leftLbl.w) / 2, 102 + (21 - leftLbl.h) / 2, leftLbl, ink);
    roundedCard(p, 164, 100, 72, 25, 7, ink);
    roundedCard(p, 166, 102, 68, 21, 5, pureOn ? peach : sky);
    drawLabel(p, 166 + (68 - pvLbl.w) / 2, 102 + (21 - pvLbl.h) / 2, pvLbl, ink);

    // Row 3 (y=131..156): [刷新天气] (left) + [手机配网] (right)
    roundedCard(p, 84, 131, 72, 25, 7, ink);
    roundedCard(p, 86, 133, 68, 21, 5, rgb(186, 232, 248));
    drawLabel(p, 86 + (68 - guide_text::btnRefreshWx.w) / 2, 133 + (21 - guide_text::btnRefreshWx.h) / 2,
              guide_text::btnRefreshWx, ink);
    roundedCard(p, 164, 131, 72, 25, 7, ink);
    roundedCard(p, 166, 133, 68, 21, 5, mint);
    drawLabel(p, 166 + (68 - guide_text::btnWifiPortal.w) / 2, 133 + (21 - guide_text::btnWifiPortal.h) / 2,
              guide_text::btnWifiPortal, ink);

    // Row 4 (y=162..187): [激光逗鱼] (left) + [呼吸放松] (right)
    roundedCard(p, 84, 162, 72, 25, 7, ink);
    roundedCard(p, 86, 164, 68, 21, 5, scene.laserActive() ? coral : rgb(255, 216, 224));
    drawLabel(p, 86 + (68 - guide_text::btnLaser.w) / 2, 164 + (21 - guide_text::btnLaser.h) / 2,
              guide_text::btnLaser, ink);
    roundedCard(p, 164, 162, 72, 25, 7, ink);
    roundedCard(p, 166, 164, 68, 21, 5, scene.breathingActive() ? mint : rgb(218, 226, 252));
    drawLabel(p, 166 + (68 - guide_text::btnBreath.w) / 2, 164 + (21 - guide_text::btnBreath.h) / 2,
              guide_text::btnBreath, ink);

    // Row 5 (y=191..214): One-Tap Instant Polaroid Snap into 12-photo permanent FFat album!
    roundedCard(p, 84, 191, 152, 23, 7, ink);
    roundedCard(p, 86, 193, 148, 19, 5, rgb(255, 238, 184));
    const int snapTotW = 14 + 4 + int(guide_text::btnInstantSnap.w);
    const int snapX = 86 + (148 - snapTotW) / 2;
    roundedCard(p, snapX, 198, 13, 9, 2, ink);
    roundedCard(p, snapX + 1, 199, 11, 7, 1, rgb(186, 234, 246));
    rect(p, snapX + 4, 196, 5, 2, ink);
    ellipse(p, snapX + 6, 202, 2, 2, ink);
    ellipse(p, snapX + 6, 202, 1, 1, cream);
    drawLabel(p, snapX + 17, 193 + (19 - int(guide_text::btnInstantSnap.h)) / 2,
              guide_text::btnInstantSnap, ink);
}

static void drawBrightnessPopup(uint16_t *p, const Scene &scene) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t card = rgb(255, 250, 236);
    const uint16_t trackBg = rgb(226, 235, 236);
    const uint16_t fill = scene.isQuiet() ? rgb(132, 196, 238) : rgb(255, 212, 104);
    // Small crayon pointer connecting visually up to the brightness button at x=18.
    triangle(p, {18, 34}, {11, 42}, {25, 42}, ink);
    roundedCard(p, 4, 40, 34, 164, 10, ink);
    roundedCard(p, 6, 42, 30, 160, 8, card);
    triangle(p, {18, 37}, {13, 43}, {23, 43}, card);
    // Vertical recessed capsule track (y=50..172, knob travel 54..168).
    const int tx = 15, ty = 50, tw = 12, th = 122;
    roundedCard(p, tx - 1, ty - 1, tw + 2, th + 2, 6, ink);
    roundedCard(p, tx, ty, tw, th, 5, trackBg);
    const float norm = scene.brightnessNormalized();
    const int fillH = std::max(8, int((th - 2) * norm + 0.5f));
    roundedCard(p, tx + 1, ty + th - 1 - fillH, tw - 2, fillH, 4, fill);
    const int knobY = int(168.0f - norm * 114.0f + 0.5f);
    ellipse(p, tx + tw / 2, knobY, 7, 7, ink);
    ellipse(p, tx + tw / 2, knobY, 5, 5, rgb(255, 253, 244));
    // Centered live percentage readout at bottom of popup.
    char buf[8];
    const int len = snprintf(buf, sizeof(buf), "%u%%", unsigned(scene.brightness()));
    const int textW = std::max(0, len * 6 - 1);
    drawAsciiText(p, 6 + (30 - textW) / 2, 184, buf, ink, 1);
}

static void drawVolumePopup(uint16_t *p, const Scene &scene) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t card = rgb(255, 250, 236);
    const uint16_t trackBg = rgb(226, 235, 236);
    const bool muted = scene.isMuted() || scene.volume() == 0;
    const uint16_t fill = muted ? rgb(198, 210, 214) : rgb(114, 212, 186);
    // Small crayon pointer connecting visually up to the speaker button at x=239.
    triangle(p, {239, 34}, {232, 42}, {246, 42}, ink);
    roundedCard(p, 216, 40, 46, 184, 10, ink);
    roundedCard(p, 218, 42, 42, 180, 8, card);
    triangle(p, {239, 37}, {234, 43}, {244, 43}, card);
    // Vertical volume capsule track (y=48..146, knob travel 52..142).
    const int tx = 233, ty = 48, tw = 12, th = 98;
    roundedCard(p, tx - 1, ty - 1, tw + 2, th + 2, 6, ink);
    roundedCard(p, tx, ty, tw, th, 5, trackBg);
    const float norm = scene.volumeNormalized();
    if (norm > 0.01f) {
        const int fillH = std::max(8, int((th - 2) * norm + 0.5f));
        roundedCard(p, tx + 1, ty + th - 1 - fillH, tw - 2, fillH, 4, fill);
    }
    const int knobY = int(142.0f - norm * 90.0f + 0.5f);
    ellipse(p, tx + tw / 2, knobY, 7, 7, ink);
    ellipse(p, tx + tw / 2, knobY, 5, 5, rgb(255, 253, 244));
    // Centered live volume percentage readout.
    char buf[8];
    const int len = snprintf(buf, sizeof(buf), "%u%%", unsigned(scene.volume()));
    const int textW = std::max(0, len * 6 - 1);
    drawAsciiText(p, 218 + (42 - textW) / 2, 151, buf, muted ? rgb(156, 166, 174) : ink, 1);
    // Dedicated 1-tap Mute / Unmute button!
    const int mx = 239, my = 174;
    const uint16_t mFill = muted ? rgb(252, 210, 204) : rgb(186, 238, 218);
    const uint16_t mAccent = muted ? rgb(224, 92, 86) : rgb(52, 144, 156);
    ellipse(p, mx, my, 11, 11, ink);
    ellipse(p, mx, my, 9, 9, mFill);
    drawSpeakerGlyph(p, mx, my, muted, scene.volume(), ink, mAccent);
    // Quick 1-tap Soundscape Switcher Pill right below Mute (暖流 / 雨夜 / 音盒 / 晶钵 / 无声)!
    const auto am = scene.ambientMode();
    const auto &amLbl = am == AmbientMode::OceanFlow ? guide_text::ambShortFlow
                      : am == AmbientMode::RainNight ? guide_text::ambShortRain
                      : am == AmbientMode::MusicBox ? guide_text::ambShortBox
                      : am == AmbientMode::CrystalBowl ? guide_text::ambShortBowl : guide_text::ambShortOff;
    const uint16_t amFill = am == AmbientMode::Off ? rgb(228, 236, 236)
                          : am == AmbientMode::OceanFlow ? rgb(174, 228, 238)
                          : am == AmbientMode::RainNight ? rgb(186, 210, 246)
                          : am == AmbientMode::CrystalBowl ? rgb(214, 222, 255) : rgb(255, 224, 178);
    roundedCard(p, 221, 192, 36, 24, 7, ink);
    roundedCard(p, 223, 194, 32, 20, 5, amFill);
    drawLabel(p, 223 + (32 - int(amLbl.w)) / 2, 194 + (20 - int(amLbl.h)) / 2, amLbl, ink);
}

void drawAquarium(uint16_t *pixels, const Scene &scene, const PowerStatus *power,
                  FishGuide::Popup activePopup, FishGuide::PressedBtn pressedBtn,
                  float pinchCharge, int pinchX, int pinchY, bool pinchActive) {
    scene.draw(pixels, false);
    // Crisp contracting warm-gold scatter-food charge ring (110..340ms), transitioning into gentle pinch-sprinkle shimmer!
    if ((pinchCharge > 0.01f || pinchActive) && activePopup == FishGuide::Popup::None &&
        pinchX >= 8 && pinchX < W - 8 && pinchY >= 34 && pinchY < H - 8) {
        const uint16_t gold = rgb(255, 214, 88);
        const uint16_t cream = rgb(255, 252, 232);
        const uint16_t ink = rgb(39, 47, 78);
        if (pinchActive) {
            const float pulse = 0.5f + 0.5f * sinf(scene.time * 12.0f);
            const int r = 7 + int(pulse * 3.0f);
            blendEllipse(pixels, pinchX, pinchY, r, r, gold, 5);
            for (int k = 0; k < 4; ++k) {
                const float ang = float(k) * 1.570796f + scene.time * 3.4f;
                const int sx = pinchX + int(cosf(ang) * (r + 1));
                const int sy = pinchY + int(sinf(ang) * (r + 1));
                if (sx >= 2 && sx < W - 2 && sy >= 26 && sy < H - 2) {
                    blendPixel(pixels[sy * W + sx], cream, 13);
                }
            }
        } else {
            const float pc = clampf(pinchCharge, 0.0f, 1.0f);
            const float rad = 20.0f - 14.0f * pc;
            const unsigned ringA = static_cast<unsigned>(10.0f + 6.0f * pc);
            for (int s = 0; s < 24; ++s) {
                const float ang = float(s) * 0.261799f + pc * 1.4f;
                const int rx = pinchX + int(cosf(ang) * rad + 0.5f);
                const int ry = pinchY + int(sinf(ang) * rad + 0.5f);
                if (rx >= 2 && rx < W - 2 && ry >= 26 && ry < H - 2) {
                    blendEllipse(pixels, rx, ry, 1, 1, (s & 1) ? gold : cream, ringA);
                }
            }
            for (int k = 0; k < 4; ++k) {
                const float ang = float(k) * 1.570796f + 0.4f + pc * 1.8f;
                const float dr = rad + 3.5f * (1.0f - pc);
                const int sx = pinchX + int(cosf(ang) * dr + 0.5f);
                const int sy = pinchY + int(sinf(ang) * dr + 0.5f);
                if (sx >= 2 && sx < W - 2 && sy >= 26 && sy < H - 2) {
                    blendEllipse(pixels, sx, sy, 2, 2, ink, ringA);
                    blendEllipse(pixels, sx, sy, 1, 1, gold, 15);
                }
            }
            blendEllipse(pixels, pinchX, pinchY, 2 + int(pc * 2.5f), 2 + int(pc * 2.5f), cream, static_cast<unsigned>(6 + pc * 7));
        }
    }
    // Keep left/right HUD hidden when opening the Pomodoro/PureView popup in Pure Viewing Mode!
    const bool showHud = scene.hudVisible()
        || activePopup == FishGuide::Popup::Brightness
        || activePopup == FishGuide::Popup::Volume;
    if (showHud) {
        drawBrightnessButton(pixels, scene.isQuiet(),
                             activePopup == FishGuide::Popup::Brightness || pressedBtn == FishGuide::PressedBtn::Bright);
        drawBatteryButton(pixels, power, scene.time);
        if (pressedBtn == FishGuide::PressedBtn::Battery) blendEllipse(pixels, 49, 21, 11, 11, rgb(255, 240, 172), 6);
        drawGuideButton(pixels);
        drawQuietButton(pixels, scene.isQuiet());
        if (pressedBtn == FishGuide::PressedBtn::Quiet) blendEllipse(pixels, 270, 21, 11, 11, rgb(255, 246, 206), 6);
        drawMuteButton(pixels, scene.isMuted(), scene.volume(),
                       activePopup == FishGuide::Popup::Volume || pressedBtn == FishGuide::PressedBtn::Sound);
    }
    if (scene.clockPillVisible() || activePopup == FishGuide::Popup::Pomodoro) {
        drawBubbleClock(pixels, scene, activePopup == FishGuide::Popup::Pomodoro,
                        pressedBtn == FishGuide::PressedBtn::Clock);
    }
    scene.drawHearts(pixels);
    if (activePopup == FishGuide::Popup::Brightness) drawBrightnessPopup(pixels, scene);
    else if (activePopup == FishGuide::Popup::Volume) drawVolumePopup(pixels, scene);
    else if (activePopup == FishGuide::Popup::Pomodoro) drawPomodoroPopup(pixels, scene);
    const auto bannerX = [&](int bw) {
        if (activePopup == FishGuide::Popup::Volume) return 54;
        if (activePopup == FishGuide::Popup::Brightness) return std::max(46, (W - bw) / 2);
        return (W - bw) / 2;
    };
    const int bannerY = (scene.pureView() == PureViewMode::BigClock && !showHud) ? 10 : 39;
    const bool hideForPomo = (activePopup == FishGuide::Popup::Pomodoro);
    if (scene.isAlarmRinging()) {
        // Gentle glowing Sunrise Wake-Up Bedside Alarm card (tap anywhere or flip board to dismiss!)
        const int bw = 186, bh = 46;
        const int bx = (W - bw) / 2, by = 42;
        const float pulse = 0.5f + 0.5f * fastSin(scene.time * 5.0f);
        const uint16_t rim = pulse > 0.5f ? rgb(242, 148, 72) : rgb(216, 118, 68);
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 12, rim);
        roundedCard(pixels, bx, by, bw, bh, 10, rgb(255, 246, 214));
        ellipse(pixels, bx + 18, by + 16, 7, 7, rgb(255, 188, 76));
        ellipse(pixels, bx + 17, by + 15, 4, 4, rgb(255, 240, 164));
        drawLabel(pixels, bx + 31, by + 6, guide_text::bannerAlarmWake, rgb(39, 47, 78));
        drawLabel(pixels, bx + (bw - int(guide_text::bannerAlarmHint.w)) / 2, by + 26,
                  guide_text::bannerAlarmHint, rgb(186, 88, 62));
    } else if (power && power->shutdownHold > 0.01f) {
        const int bw = 128, bh = 30;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 248, 224));
        drawLabel(pixels, bx + (bw - guide_text::holdShutdown.w) / 2, by + 2,
                  guide_text::holdShutdown, rgb(39, 47, 78));
        roundedCard(pixels, bx + 10, by + 20, bw - 20, 6, 3, rgb(218, 232, 232));
        const int fill = std::max(4, int((bw - 20) * clampf(power->shutdownHold, 0.0f, 1.0f)));
        roundedCard(pixels, bx + 10, by + 20, fill, 6, 3, rgb(242, 132, 118));
    } else if (hideForPomo) {
        // Keep the Clock/Pomodoro popup clean and unobstructed by floating scene banners!
    } else if (power && !power->usbPowered && power->batteryPresent && power->percent >= 0 && power->percent <= 12 &&
               fmodf(scene.time, 18.0f) < 7.0f) {
        // v11.0 Critical Low-Battery Urgent Banner (<=12% pure battery!)
        const int bw = guide_text::critBatWarn.w + 18, bh = 24;
        const int bx = bannerX(bw), by = 39;
        const bool blink = (int(scene.time * 4.0f) & 1) == 0;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(198, 42, 48));
        roundedCard(pixels, bx, by, bw, bh, 8, blink ? rgb(255, 224, 218) : rgb(255, 240, 226));
        drawLabel(pixels, bx + 9, by + (bh - guide_text::critBatWarn.h) / 2,
                  guide_text::critBatWarn, rgb(186, 36, 44));
    } else if (power && power->lowBattery && fmodf(scene.time, 30.0f) < 6.0f) {
        const int bw = guide_text::lowBatWarn.w + 18, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 234, 226));
        drawLabel(pixels, bx + 9, by + (bh - guide_text::lowBatWarn.h) / 2,
                  guide_text::lowBatWarn, rgb(186, 56, 54));
    } else if (scene.cacheClearedBannerActive()) {
        const auto &cLbl = guide_text::bannerCacheCleared;
        const int bw = cLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(212, 246, 232));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - cLbl.h) / 2, cLbl, rgb(39, 47, 78));
    } else if (scene.randomizeBannerActive()) {
        const auto &rLbl = guide_text::bannerRandomTank;
        const int bw = rLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 206));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - rLbl.h) / 2, rLbl, rgb(39, 47, 78));
    } else if (scene.dailyGoalBannerActive()) {
        const auto &dgLbl = guide_text::dailyGoalDoneBanner;
        const int bw = dgLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 198));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - dgLbl.h) / 2, dgLbl, rgb(39, 47, 78));
    } else if (scene.badgeBannerActive()) {
        const auto &bLbl = guide_text::badgeUnlockBanner;
        const int bw = bLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(196, 134, 34));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 194));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - bLbl.h) / 2, bLbl, rgb(39, 47, 78));
    } else if (scene.alarmWakeBannerActive()) {
        const auto &wLbl = guide_text::bannerAlarmWake;
        const int bw = wLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(232, 138, 64));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 206));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - wLbl.h) / 2, wLbl, rgb(39, 47, 78));
    } else if (scene.hideSeekBannerActive()) {
        const uint8_t hk = scene.hideSeekBannerKind();
        const auto &hLbl = hk == 0 ? guide_text::bannerHideStart
                         : hk == 1 ? guide_text::bannerHideFound
                         : hk == 2 ? guide_text::bannerHideWin : guide_text::bannerHideOver;
        const int bw = hLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, hk == 2 ? rgb(255, 244, 194) : rgb(216, 248, 238));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - hLbl.h) / 2, hLbl, rgb(39, 47, 78));
    } else if (scene.hideSeekActive()) {
        // Compact live Hide-and-Seek score & countdown pill: [★ 捉迷藏 2/4 · 14s]
        char hsTxt[20];
        snprintf(hsTxt, sizeof(hsTxt), "%u/%u %us", unsigned(scene.hideSeekFoundCount()),
                 unsigned(scene.hideSeekTotalCount()), unsigned(ceilf(scene.hideSeekRemainingSec())));
        const int tw = asciiTextWidth(hsTxt, 1);
        const int bw = int(guide_text::lblHideSeek.w) + tw + 30;
        const int bh = 22;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 9, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 7, rgb(255, 248, 224));
        drawStarBadge(pixels, bx + 10, by + 11, true);
        drawLabel(pixels, bx + 19, by + (bh - int(guide_text::lblHideSeek.h)) / 2, guide_text::lblHideSeek, rgb(39, 47, 78));
        drawAsciiText(pixels, bx + 24 + int(guide_text::lblHideSeek.w), by + 7, hsTxt, rgb(44, 112, 128), 1);
    } else if (scene.usbBannerActive()) {
        if (scene.usbBannerIsCharging()) {
            const auto &uLbl = guide_text::bannerUsbCharge;
            const int bw = uLbl.w + 26, bh = 24;
            const int bx = bannerX(bw), by = bannerY;
            roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
            roundedCard(pixels, bx, by, bw, bh, 8, rgb(206, 248, 224));
            drawStarBadge(pixels, bx + 11, by + 12, true);
            drawLabel(pixels, bx + 20, by + (bh - uLbl.h) / 2, uLbl, rgb(39, 47, 78));
        } else {
            char estTxt[12];
            const uint16_t em = scene.usbBannerEstMinutes();
            if (em >= 60) snprintf(estTxt, sizeof(estTxt), "~%u.%uh", unsigned(em / 60), unsigned((em % 60) / 6));
            else if (em > 0) snprintf(estTxt, sizeof(estTxt), "~%um", unsigned(em));
            else snprintf(estTxt, sizeof(estTxt), "...");
            const int tw = asciiTextWidth(estTxt, 1);
            const auto &bLbl = guide_text::bannerBatUnplug;
            const int bw = bLbl.w + tw + 24, bh = 24;
            const int bx = bannerX(bw), by = bannerY;
            roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
            roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 206));
            drawLabel(pixels, bx + 9, by + (bh - bLbl.h) / 2, bLbl, rgb(39, 47, 78));
            drawAsciiText(pixels, bx + 13 + int(bLbl.w), by + 8, estTxt, rgb(44, 112, 128), 1);
        }
    } else if (scene.snapSavedBannerActive()) {
        const auto &sLbl = guide_text::bannerSnapSaved;
        const int bw = sLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 204));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - sLbl.h) / 2, sLbl, rgb(39, 47, 78));
    } else if (scene.breakDoneBannerActive()) {
        const auto &bLbl = guide_text::bannerBreakDone;
        const int bw = bLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(206, 248, 226));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - bLbl.h) / 2, bLbl, rgb(39, 47, 78));
    } else if (scene.focusRewardBannerActive()) {
        const auto &fLbl = guide_text::bannerFocusReward;
        const int bw = fLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(216, 132, 42));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 194));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - fLbl.h) / 2, fLbl, rgb(39, 47, 78));
    } else if (scene.favGreetBannerActive()) {
        const auto &gLbl = guide_text::bannerFavGreet;
        const int bw = gLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 232, 238));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - gLbl.h) / 2, gLbl, rgb(39, 47, 78));
    } else if (scene.pearlMarbleBannerActive()) {
        const auto &pLbl = guide_text::bannerPearlMarble;
        const int bw = pLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(228, 248, 255));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - pLbl.h) / 2, pLbl, rgb(39, 47, 78));
    } else if (scene.chimeConcertBannerActive()) {
        const auto &cLbl = guide_text::bannerChimeConcert;
        const int bw = cLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 236, 246));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - cLbl.h) / 2, cLbl, rgb(39, 47, 78));
    } else if (scene.hourlyParadeBannerActive()) {
        const auto &pLbl = guide_text::bannerParade;
        const int bw = pLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 206));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - pLbl.h) / 2, pLbl, rgb(39, 47, 78));
    } else if (scene.currentWaveBannerActive()) {
        const auto &wLbl = guide_text::bannerCurrentWave;
        const int bw = wLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(208, 248, 252));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - wLbl.h) / 2, wLbl, rgb(39, 47, 78));
    } else if (scene.dailyFortuneBannerActive()) {
        static const guide_text::Label *const fortunes[8] = {
            &guide_text::fortune0, &guide_text::fortune1, &guide_text::fortune2, &guide_text::fortune3,
            &guide_text::fortune4, &guide_text::fortune5, &guide_text::fortune6, &guide_text::fortune7,
        };
        const auto &fLbl = *fortunes[scene.dailyFortuneIndex() % 8u];
        const int bw = fLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(176, 98, 72));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 249, 232));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - fLbl.h) / 2, fLbl, rgb(64, 48, 42));
    } else if (scene.paperBoatBannerActive()) {
        const auto &bLbl = guide_text::bannerPaperBoat;
        const int bw = bLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 248, 224));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - bLbl.h) / 2, bLbl, rgb(39, 47, 78));
    } else if (scene.snailBannerActive()) {
        const auto &sLbl = guide_text::bannerSnailClean;
        const int bw = sLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(212, 248, 232));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - sLbl.h) / 2, sLbl, rgb(39, 47, 78));
    } else if (scene.bestFriendsBannerActive()) {
        const auto &fLbl = guide_text::bannerBestFriends;
        const int bw = fLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 232, 238));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - fLbl.h) / 2, fLbl, rgb(39, 47, 78));
    } else if (scene.airBannerActive()) {
        const uint8_t am = scene.airBannerMode();
        const auto &aLbl = am == 0 ? guide_text::bannerAirOff
                         : am == 1 ? guide_text::bannerAirSoft : guide_text::bannerAirRich;
        const int bw = aLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, am == 0 ? rgb(228, 238, 240) : rgb(206, 246, 250));
        drawStarBadge(pixels, bx + 11, by + 12, am > 0);
        drawLabel(pixels, bx + 20, by + (bh - aLbl.h) / 2, aLbl, rgb(39, 47, 78));
    } else if (scene.studioSyncedBannerActive()) {
        const auto &sLbl = guide_text::studioSyncedBanner;
        const int bw = sLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(206, 246, 226));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - sLbl.h) / 2, sLbl, rgb(39, 47, 78));
    } else if (scene.backupRestoredBannerActive()) {
        const auto &rLbl = guide_text::backupRestoredBanner;
        const int bw = rLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 242, 206));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - rLbl.h) / 2, rLbl, rgb(39, 47, 78));
    } else if (scene.starWishBannerActive()) {
        const auto &wLbl = guide_text::starWishBanner;
        const int bw = wLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 204));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - wLbl.h) / 2, wLbl, rgb(39, 47, 78));
    } else if (scene.chestBannerActive()) {
        const auto &cLbl = guide_text::chestTreasureBanner;
        const int bw = cLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 198));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - cLbl.h) / 2, cLbl, rgb(39, 47, 78));
    } else if (scene.hermitBannerActive()) {
        const auto &hLbl = guide_text::hermitSwapBanner;
        const int bw = hLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 238, 244));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - hLbl.h) / 2, hLbl, rgb(39, 47, 78));
    } else if (scene.sandTreasureBannerActive()) {
        const auto &tLbl = guide_text::sandTreasureBanner;
        const int bw = tLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 206));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - tLbl.h) / 2, tLbl, rgb(44, 112, 128));
    } else if (scene.luckyPearlBannerActive()) {
        const auto &pLbl = scene.luckyPearlKind() == 0 ? guide_text::pearlFortune0
                         : scene.luckyPearlKind() == 1 ? guide_text::pearlFortune1
                         : scene.luckyPearlKind() == 2 ? guide_text::pearlFortune2 : guide_text::pearlFortune3;
        const int bw = pLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 242, 246));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - pLbl.h) / 2, pLbl, rgb(39, 47, 78));
    } else if (scene.hydrateDoneBannerActive()) {
        const int bw = guide_text::hydrateDone.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(206, 244, 250));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - guide_text::hydrateDone.h) / 2, guide_text::hydrateDone, rgb(39, 47, 78));
    } else if (scene.shortTimerDoneBannerActive()) {
        const int bw = guide_text::shortTimerDone.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 244, 206));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - guide_text::shortTimerDone.h) / 2, guide_text::shortTimerDone, rgb(39, 47, 78));
    } else if (scene.pomodoroDoneBannerActive()) {
        const int bw = guide_text::pomoDone.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 240, 224));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - guide_text::pomoDone.h) / 2, guide_text::pomoDone, rgb(39, 47, 78));
    } else if (scene.musicBannerActive()) {
        const int bw = guide_text::musicDone.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 246, 214));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - guide_text::musicDone.h) / 2, guide_text::musicDone, rgb(39, 47, 78));
    } else if (scene.mistCleanBannerActive()) {
        const int bw = guide_text::mistClean.w + 26, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(216, 248, 242));
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - guide_text::mistClean.h) / 2, guide_text::mistClean, rgb(39, 47, 78));
    } else if (scene.discoveryBannerActive()) {
        const int bw = guide_text::badgeNew.w + 24, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, rgb(255, 248, 218));
        drawStarBadge(pixels, bx + 10, by + 12, true);
        drawLabel(pixels, bx + 18, by + (bh - guide_text::badgeNew.h) / 2, guide_text::badgeNew, rgb(39, 47, 78));
    } else if (scene.activeSyncBanner() != SyncBanner::None) {
        const auto sb = scene.activeSyncBanner();
        const auto &lbl = sb == SyncBanner::SyncOk ? guide_text::syncOkBanner
                        : sb == SyncBanner::NeedWifi ? guide_text::syncNeedWifi : guide_text::syncFailBanner;
        const uint16_t bgCol = sb == SyncBanner::SyncOk ? rgb(210, 246, 224) : rgb(255, 236, 218);
        const int bw = lbl.w + 22, bh = 24;
        const int bx = bannerX(bw), by = 39;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        roundedCard(pixels, bx, by, bw, bh, 8, bgCol);
        drawLabel(pixels, bx + 11, by + (bh - lbl.h) / 2, lbl, rgb(39, 47, 78));
    } else if (scene.greetingBannerActive()) {
        const uint8_t gk = scene.greetingKind();
        const auto &gLbl = gk == 0 ? guide_text::greetMorning
                         : gk == 1 ? guide_text::greetNoon
                         : gk == 2 ? guide_text::greetEvening
                         : gk == 3 ? guide_text::greetNight
                         : gk == 4 ? guide_text::greetReunion
                         : gk == 5 ? guide_text::greetCold
                         : gk == 6 ? guide_text::greetRain
                         : gk == 7 ? guide_text::greetXmas : guide_text::greetNewYear;
        const int bw = gLbl.w + 26, bh = 24;
        const int bx = bannerX(bw), by = bannerY;
        roundedCard(pixels, bx - 2, by - 2, bw + 4, bh + 4, 10, rgb(39, 47, 78));
        const uint16_t gBg = (gk == 7 || gk == 8) ? rgb(255, 238, 224)
                           : (gk == 5 || gk == 6) ? rgb(228, 246, 254) : rgb(255, 250, 234);
        roundedCard(pixels, bx, by, bw, bh, 8, gBg);
        drawStarBadge(pixels, bx + 11, by + 12, true);
        drawLabel(pixels, bx + 20, by + (bh - gLbl.h) / 2, gLbl, rgb(39, 47, 78));
    }
}

void drawSettingsMenu(uint16_t *p, const Scene &scene, const PowerStatus &power,
                      uint8_t tab, int editClockMin,
                      uint8_t clearConfirmStage, float clearConfirmFrac) {
    if (!p) return;
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t bg = rgb(232, 245, 240);
    const uint16_t header = rgb(78, 148, 166);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t aqua = rgb(188, 234, 240);
    const uint16_t mint = rgb(164, 230, 194);
    const uint16_t peach = rgb(254, 198, 156);
    const uint16_t coral = rgb(240, 114, 106);
    const uint16_t tealSub = rgb(46, 114, 130);

    std::fill(p, p + W * H, bg);
    rect(p, 0, 0, W, 35, header);
    span(p, 35, 0, W, ink);
    // Back pill button.
    roundedCard(p, 10, 5, 41, 25, 8, ink);
    roundedCard(p, 12, 7, 37, 21, 6, cream);
    chevron(p, 26, 17, -1, ink);
    line(p, 22, 17, 38, 17, ink);
    // 3-Tab header pills: [鱼缸声画] [时间电源] [更多管理]
    const auto drawTab = [&](int tx, int tw, const guide_text::Label &lbl, bool active) {
        roundedCard(p, tx, 5, tw, 25, 8, ink);
        roundedCard(p, tx + 2, 7, tw - 4, 21, 6, active ? cream : rgb(106, 174, 188));
        drawLabel(p, tx + (tw - lbl.w) / 2, 7 + (21 - lbl.h) / 2, lbl, active ? ink : cream);
    };
    drawTab(58, 79, guide_text::tabBasic, tab == 0);
    drawTab(143, 79, guide_text::tabClock, tab == 1);
    drawTab(228, 80, guide_text::tabMore, tab == 2);

    const auto drawRow = [&](int y, const guide_text::Label &name, const guide_text::Label &val, uint16_t pillCol) {
        drawLabel(p, 24, y + 1, name, ink);
        roundedCard(p, 210, y, 84, 19, 7, ink);
        roundedCard(p, 212, y + 2, 80, 15, 5, pillCol);
        drawLabel(p, 212 + (80 - val.w) / 2, y + 2 + (15 - val.h) / 2, val, ink);
    };

    if (tab == 0) {
        // Card 1: Battery Voltage, Estimated Percentage & Power Source (with USB charging animation!)
        roundedCard(p, 10, 41, 300, 82, 12, ink);
        roundedCard(p, 12, 43, 296, 78, 10, aqua);

        const int gx = 204, gy = 54, gw = 84, gh = 34;
        roundedCard(p, gx, gy, gw, gh, 7, ink);
        roundedCard(p, gx + gw - 1, gy + 10, 7, 14, 3, ink);
        roundedCard(p, gx + 3, gy + 3, gw - 6, gh - 6, 5, cream);
        const int pct = power.percent >= 0 ? int(power.percent) : 0;
        const bool charging = power.usbPowered && power.batteryPresent && pct < 99;
        const uint16_t barCol = power.lowBattery ? coral : pct <= 35 ? rgb(248, 200, 96) : rgb(116, 214, 162);
        if (power.batteryPresent && pct > 0) {
            const int fillW = std::max(6, (gw - 10) * pct / 100);
            roundedCard(p, gx + 5, gy + 5, fillW, gh - 10, 4, barCol);
            if (charging && fillW >= 12) {
                const int waveX = gx + 5 + int(fmodf(scene.time * 42.0f, float(fillW - 6)));
                roundedCard(p, waveX, gy + 6, 6, gh - 12, 2, rgb(186, 248, 212));
            }
        }
        char pctText[12];
        if (power.batteryPresent && power.percent >= 0) snprintf(pctText, sizeof(pctText), "%d%%", pct);
        else snprintf(pctText, sizeof(pctText), "--%%");
        // Under the right battery gauge, show practical remaining-runtime estimate (pure battery) or USB FULL/CHG!
        char runText[16];
        if (!power.usbPowered && power.batteryPresent && pct > 0) {
            const uint16_t estMin = estimateBatteryMinutes(power.percent, float(scene.brightness()),
                                                           power.ecoMode || scene.isBatteryEcoActive());
            if (estMin >= 60) snprintf(runText, sizeof(runText), "~%u.%uh", unsigned(estMin / 60), unsigned((estMin % 60) / 6));
            else snprintf(runText, sizeof(runText), "~%um", unsigned(estMin));
        } else if (charging) {
            snprintf(runText, sizeof(runText), "CHG %d%%", pct);
        } else if (power.usbPowered && pct >= 99) {
            snprintf(runText, sizeof(runText), "FULL");
        } else {
            snprintf(runText, sizeof(runText), "%s", pctText);
        }
        const int rw = asciiTextWidth(runText, 1);
        drawAsciiText(p, gx + (gw - rw) / 2, gy + 43, runText, power.lowBattery ? coral : tealSub, 1);

        drawLabel(p, 22, 49, guide_text::lblBattery, tealSub);
        char voltText[16];
        if (power.voltage >= 0.1f) snprintf(voltText, sizeof(voltText), "%.2fV", power.voltage);
        else snprintf(voltText, sizeof(voltText), "--.-V");
        drawAsciiText(p, 96, 51, voltText, ink, 2);

        drawLabel(p, 22, 74, guide_text::lblPercent, tealSub);
        drawAsciiText(p, 96, 76, pctText, power.lowBattery ? coral : ink, 2);

        drawLabel(p, 22, 98, guide_text::lblSource, tealSub);
        const auto &srcLbl = !power.batteryPresent && !power.usbPowered ? guide_text::srcNoBat
                           : charging ? guide_text::srcCharging
                           : power.usbPowered ? guide_text::srcUsb : guide_text::srcBat;
        drawLabel(p, 96, 98, srcLbl, ink);
        if (scene.isBatteryEcoActive() || power.ecoMode) {
            const int ex = 96 + int(srcLbl.w) + 6;
            const int ew = int(guide_text::ecoSaveBadge.w) + 10;
            if (ex + ew < 200) {
                roundedCard(p, ex, 98, ew, 17, 6, ink);
                roundedCard(p, ex + 1, 99, ew - 2, 15, 5, mint);
                drawLabel(p, ex + 5, 99 + (15 - int(guide_text::ecoSaveBadge.h)) / 2, guide_text::ecoSaveBadge, ink);
            }
        }

        // Card 2 (Tab 0 鱼缸声画): 背景+套装 / 背景声景 / 纯净观赏 / 安静模式!
        roundedCard(p, 10, 126, 300, 93, 12, ink);
        roundedCard(p, 12, 128, 296, 89, 10, cream);
        const auto &thLbl = scene.theme() == TankTheme::Sakura ? guide_text::themeSakura
                          : scene.theme() == TankTheme::Aurora ? guide_text::themeAurora
                          : scene.theme() == TankTheme::Amber  ? guide_text::themeAmber
                          : guide_text::themeSunlit;
        const uint16_t thCol = scene.theme() == TankTheme::Sakura ? rgb(255, 208, 224)
                             : scene.theme() == TankTheme::Aurora ? rgb(164, 224, 246)
                             : scene.theme() == TankTheme::Amber  ? rgb(255, 210, 152)
                             : rgb(255, 236, 164);
        const auto pr = scene.currentEcoPreset();
        const auto &prLbl = pr == EcoPreset::Custom ? guide_text::presetCustom
                          : pr == EcoPreset::SakuraKoi ? guide_text::presetSakura
                          : pr == EcoPreset::AuroraIce ? guide_text::presetArctic
                          : pr == EcoPreset::AmberCafe ? guide_text::presetAmber
                          : guide_text::presetReef;
        const uint16_t prCol = pr == EcoPreset::Custom ? rgb(232, 238, 240)
                             : pr == EcoPreset::SakuraKoi ? rgb(255, 220, 232)
                             : pr == EcoPreset::AuroraIce ? rgb(186, 232, 250)
                             : pr == EcoPreset::AmberCafe ? rgb(255, 218, 168) : mint;
        drawLabel(p, 22, 132, guide_text::lblThemeShort, ink);
        roundedCard(p, 54, 131, 96, 19, 7, ink);
        roundedCard(p, 56, 133, 92, 15, 5, thCol);
        drawLabel(p, 56 + (92 - thLbl.w) / 2, 133 + (15 - thLbl.h) / 2, thLbl, ink);
        drawLabel(p, 162, 132, guide_text::lblPresetShort, ink);
        roundedCard(p, 194, 131, 102, 19, 7, ink);
        roundedCard(p, 196, 133, 98, 15, 5, prCol);
        drawLabel(p, 196 + (98 - prLbl.w) / 2, 133 + (15 - prLbl.h) / 2, prLbl, ink);

        const auto am = scene.ambientMode();
        const auto &ambLbl = am == AmbientMode::OceanFlow ? guide_text::ambFlow
                           : am == AmbientMode::RainNight ? guide_text::ambRain
                           : am == AmbientMode::MusicBox ? guide_text::ambBox
                           : am == AmbientMode::CrystalBowl ? guide_text::ambBowl : guide_text::optOff;
        const uint16_t ambCol = am == AmbientMode::Off ? rgb(228, 236, 236)
                              : am == AmbientMode::OceanFlow ? rgb(174, 228, 238)
                              : am == AmbientMode::RainNight ? rgb(186, 210, 246)
                              : am == AmbientMode::CrystalBowl ? rgb(214, 222, 255) : rgb(255, 224, 178);
        drawRow(152, guide_text::lblAmbient, ambLbl, ambCol);
        const auto pv = scene.pureView();
        const auto &pvLbl = pv == PureViewMode::ClockOnly ? guide_text::pvClock
                          : pv == PureViewMode::BigClock ? guide_text::pvBigClock
                          : pv == PureViewMode::FullClean ? guide_text::pvFull : guide_text::pvOff;
        const uint16_t pvCol = pv == PureViewMode::Off ? rgb(228, 236, 236)
                             : pv == PureViewMode::ClockOnly ? mint
                             : pv == PureViewMode::BigClock ? rgb(174, 228, 244) : peach;
        const auto cs = scene.bigClockStyle();
        const auto &csLbl = cs == BigClockStyle::FlipClock ? guide_text::clockFlip
                          : cs == BigClockStyle::MinimalAmber ? guide_text::clockMinimal
                          : cs == BigClockStyle::AnalogDial ? guide_text::clockAnalog : guide_text::clockClassic;
        const uint16_t csCol = cs == BigClockStyle::FlipClock ? rgb(255, 238, 192)
                             : cs == BigClockStyle::MinimalAmber ? rgb(252, 212, 168)
                             : cs == BigClockStyle::AnalogDial ? rgb(206, 246, 228) : rgb(198, 238, 246);
        drawLabel(p, 22, 174, guide_text::lblClockStyle, ink);
        roundedCard(p, 54, 173, 96, 19, 7, ink);
        roundedCard(p, 56, 175, 92, 15, 5, csCol);
        drawLabel(p, 56 + (92 - csLbl.w) / 2, 175 + (15 - csLbl.h) / 2, csLbl, ink);
        drawLabel(p, 162, 174, guide_text::lblPureView, ink);
        roundedCard(p, 210, 173, 86, 19, 7, ink);
        roundedCard(p, 212, 175, 82, 15, 5, pvCol);
        drawLabel(p, 212 + (82 - pvLbl.w) / 2, 175 + (15 - pvLbl.h) / 2, pvLbl, ink);
        drawRow(194, guide_text::lblQuiet, scene.isQuiet() ? guide_text::optOn : guide_text::optOff,
                scene.isQuiet() ? mint : rgb(228, 236, 236));
    } else if (tab == 1) {
        // Tab 1 (时间电源): Clock Calibration Card + Time/Sleep/Mist Settings!
        roundedCard(p, 10, 41, 300, 82, 12, ink);
        roundedCard(p, 12, 43, 296, 78, 10, aqua);
        drawLabel(p, 22, 50, guide_text::lblClockSet, tealSub);
        const int shownMin = editClockMin >= 0 ? (editClockMin % 1440)
                           : (scene.currentClockMinutes() >= 0 ? scene.currentClockMinutes() : 12 * 60);
        char clkBuf[16];
        snprintf(clkBuf, sizeof(clkBuf), "%02d:%02d", shownMin / 60, shownMin % 60);
        drawAsciiText(p, 88, 54, clkBuf, ink, 2);
        // Save Time & On-Demand Wi-Fi NTP/Weather Sync pills side-by-side!
        roundedCard(p, 196, 49, 48, 24, 8, ink);
        roundedCard(p, 198, 51, 44, 20, 6, mint);
        drawLabel(p, 198 + (44 - guide_text::btnSaveTime.w) / 2, 51 + (20 - guide_text::btnSaveTime.h) / 2,
                  guide_text::btnSaveTime, ink);
        roundedCard(p, 248, 49, 48, 24, 8, ink);
        roundedCard(p, 250, 51, 44, 20, 6, rgb(174, 228, 244));
        drawLabel(p, 250 + (44 - guide_text::btnSyncNet.w) / 2, 51 + (20 - guide_text::btnSyncNet.h) / 2,
                  guide_text::btnSyncNet, ink);
        // 4 generous tactile - / + buttons for Hours & Minutes!
        const auto drawStepBtn = [&](int bx, const char *sym, uint16_t fillCol) {
            roundedCard(p, bx, 86, 50, 26, 8, ink);
            roundedCard(p, bx + 2, 88, 46, 22, 6, fillCol);
            drawAsciiText(p, bx + 20, 92, sym, ink, 2);
        };
        drawStepBtn(26, "-", cream);
        drawStepBtn(84, "+", cream);
        drawStepBtn(178, "-", cream);
        drawStepBtn(236, "+", cream);
        drawAsciiText(p, 149, 95, ":", tealSub, 2);

        // Card 2 (4 crisp 2-column symmetric rows):
        // Row 0: 护眼调光 + 昼夜跟随 | Row 1: 整点报时 + 气泡时钟
        // Row 2: 日出闹钟 + 自动息屏 | Row 3: 玻璃水雾 + 喝水提醒
        roundedCard(p, 10, 126, 300, 93, 12, ink);
        roundedCard(p, 12, 128, 296, 89, 10, cream);
        // Row 0: Eye-Care Auto-Dim (left) + Follow-Time Day/Night (right)
        drawLabel(p, 22, 132, guide_text::lblDimShort, ink);
        roundedCard(p, 54, 131, 96, 19, 7, ink);
        roundedCard(p, 56, 133, 92, 15, 5, scene.isAutoDimEnabled() ? mint : rgb(228, 236, 236));
        const auto &dimLbl = scene.isAutoDimEnabled() ? guide_text::optOn : guide_text::optOff;
        drawLabel(p, 56 + (92 - dimLbl.w) / 2, 133 + (15 - dimLbl.h) / 2, dimLbl, ink);
        drawLabel(p, 162, 132, guide_text::lblDayShort, ink);
        const auto &autoLbl = !scene.isAutoDayNight() ? guide_text::optManual
                            : scene.isCurtainActive() ? guide_text::optCurtain : guide_text::optAuto;
        const uint16_t autoCol = !scene.isAutoDayNight() ? rgb(228, 236, 236)
                               : scene.isCurtainActive() ? rgb(255, 224, 166) : mint;
        roundedCard(p, 194, 131, 102, 19, 7, ink);
        roundedCard(p, 196, 133, 98, 15, 5, autoCol);
        drawLabel(p, 196 + (98 - autoLbl.w) / 2, 133 + (15 - autoLbl.h) / 2, autoLbl, ink);
        // Row 1: Daytime Hourly Wind-Chime (left) + Top Bubble Clock (right) paired cleanly!
        drawLabel(p, 22, 153, guide_text::lblChimeShort, ink);
        roundedCard(p, 54, 152, 96, 19, 7, ink);
        roundedCard(p, 56, 154, 92, 15, 5, scene.isHourlyChimeEnabled() ? rgb(255, 236, 186) : rgb(228, 236, 236));
        const auto &chLbl = scene.isHourlyChimeEnabled() ? guide_text::optOn : guide_text::optOff;
        drawLabel(p, 56 + (92 - chLbl.w) / 2, 154 + (15 - chLbl.h) / 2, chLbl, ink);
        drawLabel(p, 162, 153, guide_text::lblClockShort, ink);
        roundedCard(p, 194, 152, 102, 19, 7, ink);
        roundedCard(p, 196, 154, 98, 15, 5, scene.isBubbleClockShown() ? rgb(174, 228, 238) : rgb(228, 236, 236));
        const auto &clLbl = scene.isBubbleClockShown() ? guide_text::optOn : guide_text::optOff;
        drawLabel(p, 196 + (98 - clLbl.w) / 2, 154 + (15 - clLbl.h) / 2, clLbl, ink);
        // Row 2: Gentle Sunrise Wake-Up Alarm (left) + Auto Screen-Off (right)!
        drawLabel(p, 22, 174, guide_text::lblAlarmShort, ink);
        roundedCard(p, 54, 173, 96, 19, 7, ink);
        roundedCard(p, 56, 175, 92, 15, 5, scene.isAlarmEnabled() ? peach : rgb(228, 236, 236));
        if (scene.isAlarmEnabled()) {
            char alBuf[10];
            snprintf(alBuf, sizeof(alBuf), "%02u:%02u", unsigned(scene.alarmHourValue()), unsigned(scene.alarmMinuteValue()));
            const int aw = asciiTextWidth(alBuf, 1);
            drawAsciiText(p, 56 + (92 - aw) / 2, 179, alBuf, ink, 1);
        } else {
            drawLabel(p, 56 + (92 - guide_text::optOff.w) / 2, 175 + (15 - guide_text::optOff.h) / 2, guide_text::optOff, ink);
        }
        drawLabel(p, 162, 174, guide_text::lblSleepShort, ink);
        const uint8_t sleepM = scene.autoSleepMinutes();
        const auto &sleepLbl = sleepM == 5 ? guide_text::opt5m
                             : sleepM == 15 ? guide_text::opt15m
                             : sleepM == 30 ? guide_text::opt30m : guide_text::optAlways;
        roundedCard(p, 194, 173, 102, 19, 7, ink);
        roundedCard(p, 196, 175, 98, 15, 5, sleepM > 0 ? mint : rgb(228, 236, 236));
        drawLabel(p, 196 + (98 - sleepLbl.w) / 2, 175 + (15 - sleepLbl.h) / 2, sleepLbl, ink);
        // Row 3: Glass Mist & Hydrate Reminder paired side-by-side cleanly!
        drawLabel(p, 22, 195, guide_text::lblMistShort, ink);
        roundedCard(p, 54, 194, 96, 19, 7, ink);
        roundedCard(p, 56, 196, 92, 15, 5, scene.isGlassMistEnabled() ? rgb(174, 236, 224) : rgb(228, 236, 236));
        const auto &mLbl = scene.isGlassMistEnabled() ? guide_text::optOn : guide_text::optOff;
        drawLabel(p, 56 + (92 - mLbl.w) / 2, 196 + (15 - mLbl.h) / 2, mLbl, ink);
        drawLabel(p, 162, 195, guide_text::lblHydrateShort, ink);
        const uint8_t hydM = scene.hydrateMinutes();
        const auto &hLbl = hydM == 45 ? guide_text::opt45m : hydM == 60 ? guide_text::opt60m : guide_text::optOff;
        roundedCard(p, 194, 194, 102, 19, 7, ink);
        roundedCard(p, 196, 196, 98, 15, 5, hydM > 0 ? rgb(178, 232, 250) : rgb(228, 236, 236));
        drawLabel(p, 196 + (98 - hLbl.w) / 2, 196 + (15 - hLbl.h) / 2, hLbl, ink);
    } else {
        // Tab 2 (更多管理): Card 1 = Randomize Tank + Default Layout + Phone Studio; Card 2 = 3-Step Confirmed Soft Cache Clear!
        roundedCard(p, 10, 41, 300, 84, 12, ink);
        roundedCard(p, 12, 43, 296, 80, 10, aqua);
        drawLabel(p, 22, 48, guide_text::moreShuffleTitle, ink);
        // Upper-right compact [硬件状态] Geek Diagnostics Dashboard button (x=136..206, y=46..67)!
        roundedCard(p, 136, 46, 70, 21, 7, ink);
        roundedCard(p, 138, 48, 66, 17, 5, rgb(186, 234, 248));
        drawLabel(p, 138 + (66 - int(guide_text::btnSysDiag.w)) / 2,
                  48 + (17 - int(guide_text::btnSysDiag.h)) / 2, guide_text::btnSysDiag, ink);
        // Upper-right compact [手机小屋] Wireless Photo & Bottle Note button (x=212..300, y=46..67)!
        roundedCard(p, 212, 46, 88, 21, 7, ink);
        roundedCard(p, 214, 48, 84, 17, 5, peach);
        drawLabel(p, 214 + (84 - int(guide_text::btnPhoneLink.w)) / 2,
                  48 + (17 - int(guide_text::btnPhoneLink.h)) / 2, guide_text::btnPhoneLink, ink);
        drawLabel(p, 22, 69, guide_text::moreShuffleSub, tealSub);
        // Hero button: [★ 随机换鱼和环境] (x=20..204, y=86..115) + companion [默认造景] (x=212..300, y=86..115)
        roundedCard(p, 20, 86, 184, 29, 9, ink);
        roundedCard(p, 22, 88, 180, 25, 7, mint);
        const int rw = int(guide_text::btnRandomTank.w) + 14;
        const int rStart = 22 + (180 - rw) / 2;
        drawStarBadge(p, rStart + 4, 100, true);
        drawLabel(p, rStart + 14, 88 + (25 - int(guide_text::btnRandomTank.h)) / 2, guide_text::btnRandomTank, ink);

        roundedCard(p, 212, 86, 88, 29, 9, ink);
        roundedCard(p, 214, 88, 84, 25, 7, cream);
        drawLabel(p, 214 + (84 - int(guide_text::btnDefaultLayout.w)) / 2,
                  88 + (25 - int(guide_text::btnDefaultLayout.h)) / 2, guide_text::btnDefaultLayout, ink);

        // Card 2: Soft Cache Reset with 3-stage anti-misclick confirmation & shrinking timeout bar!
        const bool armed1 = clearConfirmStage == 1;
        const bool armed2 = clearConfirmStage >= 2;
        const uint16_t cardBorder = armed2 ? rgb(212, 46, 46) : armed1 ? rgb(218, 132, 34) : ink;
        const uint16_t cardBg = armed2 ? rgb(255, 232, 230) : armed1 ? rgb(255, 244, 220) : cream;
        roundedCard(p, 10, 131, 300, 88, 12, cardBorder);
        roundedCard(p, 12, 133, 296, 84, 10, cardBg);
        drawLabel(p, 22, 138, guide_text::moreResetTitle, armed2 ? rgb(192, 36, 42) : ink);
        // Right tag pill: [软重置]
        const int bw = int(guide_text::moreResetBadge.w) + 12;
        roundedCard(p, 300 - bw, 138, bw, 17, 6, ink);
        roundedCard(p, 301 - bw, 139, bw - 2, 15, 5, rgb(214, 240, 246));
        drawLabel(p, 300 - bw + 6, 139 + (15 - int(guide_text::moreResetBadge.h)) / 2, guide_text::moreResetBadge, tealSub);

        const auto &subLbl = armed2 ? guide_text::moreResetSub2
                           : armed1 ? guide_text::moreResetSub1 : guide_text::moreResetSub0;
        const uint16_t subCol = armed2 ? rgb(196, 38, 44) : armed1 ? rgb(186, 102, 18) : tealSub;
        drawLabel(p, 22, 159, subLbl, subCol);

        // 3-step progressive button (x=22..298, y=179..210)
        const auto &btnLbl = armed2 ? guide_text::btnClearCache2
                           : armed1 ? guide_text::btnClearCache1 : guide_text::btnClearCache0;
        const bool pulseRed = armed2 && ((int(scene.time * 4.0f) & 1) == 0);
        const uint16_t btnFill = armed2 ? (pulseRed ? rgb(232, 72, 72) : rgb(244, 104, 98))
                               : armed1 ? rgb(255, 206, 112) : rgb(254, 214, 206);
        const uint16_t btnTxt = armed2 ? rgb(255, 252, 244) : ink;
        roundedCard(p, 22, 179, 276, 31, 9, cardBorder);
        roundedCard(p, 24, 181, 272, 27, 7, btnFill);
        drawLabel(p, 24 + (272 - int(btnLbl.w)) / 2,
                  181 + (24 - int(btnLbl.h)) / 2, btnLbl, btnTxt);
        if (clearConfirmStage > 0 && clearConfirmFrac > 0.01f) {
            const int barW = std::max(6, int(252.0f * clampf(clearConfirmFrac, 0.0f, 1.0f) + 0.5f));
            rect(p, 34, 204, 252, 2, armed2 ? rgb(180, 44, 48) : rgb(216, 168, 92));
            rect(p, 34, 204, barW, 2, armed2 ? rgb(255, 242, 198) : rgb(208, 72, 62));
        }
    }

    // Bottom cozy hint.
    drawLabel(p, (W - guide_text::settingsHint.w) / 2, 222, guide_text::settingsHint, tealSub);
}

void drawShutdownAnimation(uint16_t *p, float progress, float time, const Scene *scene) {
    if (!p) return;
    progress = clampf(progress, 0.0f, 1.0f);
    // Gentle fade-to-sleep darkness over the final 35% of the animation.
    const float fade = progress > 0.65f ? clampf((1.0f - progress) / 0.35f, 0.0f, 1.0f) : 1.0f;
    const auto tint = [fade](int r, int g, int b) {
        return rgb(int(r * fade), int(g * fade), int(b * fade));
    };
    const uint16_t skyTop = tint(26, 44, 86);
    const uint16_t skyBot = tint(16, 28, 58);
    for (int y = 0; y < H; ++y) {
        const uint16_t rowCol = y < H / 2 ? skyTop : skyBot;
        std::fill(p + y * W, p + (y + 1) * W, rowCol);
    }
    // Twinkling pastel stars across the dreamy night sky!
    for (int i = 0; i < 18; ++i) {
        const int sx = (i * 59 + 19) % (W - 16) + 8;
        const int sy = (i * 41 + 17) % (H - 24) + 12;
        const float tw = 0.5f + 0.5f * sinf(time * 4.0f + i * 1.7f);
        const uint16_t starCol = tint(int(240 * tw + 15), int(232 * tw + 15), int(166 * tw + 20));
        rect(p, sx - 1, sy, 3, 1, starCol);
        rect(p, sx, sy - 1, 1, 3, starCol);
    }
    // Cozy sleeping cloud/bubble card in the center.
    const uint16_t ink = tint(39, 47, 78);
    const uint16_t cardBg = tint(46, 74, 118);
    const uint16_t moonCol = tint(255, 232, 138);
    const uint16_t cream = tint(255, 248, 224);
    const uint16_t mint = tint(174, 234, 214);
    roundedCard(p, 38, 34, 244, 172, 18, ink);
    roundedCard(p, 41, 37, 238, 166, 16, cardBg);
    // Warm golden crescent moon in upper-left of the sleep card.
    ellipse(p, 74, 70, 14, 14, moonCol);
    ellipse(p, 81, 65, 11, 11, cardBg);

    // Adorable smiling sleeping Coral Puffer (species 13) gently bobbing inside!
    uint8_t rMap[32], gMap[64], bMap[32];
    for (int i = 0; i < 32; ++i) { rMap[i] = uint8_t(i * fade + .5f); bMap[i] = uint8_t(i * fade + .5f); }
    for (int i = 0; i < 64; ++i) gMap[i] = uint8_t(i * fade + .5f);
    const int bob = int(sinf(time * 2.5f) * 3.0f);
    drawFish(p, 13, W / 2, 92 + bob, 1, 1.55f, time * 1.8f, false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
             rMap, gMap, bMap);

    // Floating dreamy z Z above the sleeping puffer.
    for (int z = 0; z < 2; ++z) {
        const float cyc = fmodf(progress * 1.4f + z * 0.45f, 1.0f);
        const int zx = W / 2 + 24 + z * 14 + int(sinf(cyc * 6.28f) * 3.0f);
        const int zy = 76 - int(cyc * 26.0f);
        const unsigned a = static_cast<unsigned>(clampf((1.0f - cyc) * 16.0f * fade, 0.0f, 16.0f));
        drawSleepZ(p, zx, zy, z == 1, a, 0.3f);
    }

    drawLabel(p, (W - guide_text::goodnightTitle.w) / 2, scene ? 124 : 132, guide_text::goodnightTitle, cream);
    drawLabel(p, (W - guide_text::goodnightSub.w) / 2, scene ? 154 : 166, guide_text::goodnightSub, mint);
    // v12.0 Warm Goodnight Daily Companion Recap pill!
    if (scene) {
        char recap[56];
        snprintf(recap, sizeof(recap), "DAY %u  %lu MEALS  %luM FOCUS",
                 unsigned(scene->companionDays), (unsigned long)scene->meals,
                 (unsigned long)scene->totalFocusMinutes);
        const int rw = asciiTextWidth(recap, 1);
        const int rx = (W - rw) / 2;
        roundedCard(p, rx - 8, 180, rw + 16, 15, 6, tint(34, 56, 94));
        drawAsciiText(p, rx, 184, recap, tint(255, 234, 168), 1);
    }
}

static void drawGuideCard(uint16_t *p, unsigned page, float time, int x,
                          const Scene *scene, float previewReact) {
    const auto *card = guide_text::cards[page];
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t aquaBg = rgb(174, 228, 238);
    const uint16_t aquaGlow = rgb(214, 245, 248);
    const uint16_t paper = rgb(255, 250, 236);
    const uint16_t tealSub = rgb(44, 112, 128);
    const bool inTank = scene && scene->isInTank(page);
    const uint8_t stars = scene ? scene->affectionStars(page) : 0;

    // Thick dark-navy crayon framed aqua showcase card (spacious y=38..136 for clearly labeled rows!).
    roundedCard(p, x + 10, 38, 300, 98, 12, ink);
    roundedCard(p, x + 12, 40, 296, 94, 10, aquaBg);
    ellipse(p, x + 236, 87, 58, 36, aquaGlow);
    for (int i = 0; i < 6; ++i) {
        const int bubbleX = x + 174 + i * 22;
        const int by = 124 - int(fmodf(time * 7 + i * 11, 68));
        drawBubble(p, bubbleX, by, 2 + (i % 2), 0.0f);
    }
    const float puffPreview = (isPuffer(page) && previewReact > 0.0f)
        ? clampf(previewReact * 0.9f, 0.0f, 1.0f) : 0.0f;
    const float hopPreview = previewReact > 1.15f ? (1.6f - previewReact) / 0.45f : 0.0f;
    const int prevY = 88 + int(sinf(time * 2.2f) * 2.5f);
    drawFish(p, page, x + 236, prevY, 1, 1.44f,
             time * (previewReact > 0 ? 6.5f : 3.0f), false, puffPreview,
             previewReact > 0 ? previewReact + 1.0f : 0.0f, 0.0f, 0.0f, hopPreview);
    if (stars >= 3 && scene) {
        const int hatOff = int(fish_sprites::sprites[page].displayHeight * 0.72f) + 5;
        drawFishHat(p, x + 236, std::max(44, prevY - hatOff), scene->speciesHat(page),
                    scene->currentHoliday() == HolidayKind::Christmas);
    }
    // Custom pet nickname ribbon tag neatly centered under the preview fish when assigned from Phone Studio 2.0!
    if (scene) {
        if (const auto *nick = scene->fishNicknameForSpecies(page)) {
            const int tw = nick->width > 0 ? int(nick->width) : asciiTextWidth(nick->asciiFallback, 1);
            const int nw = std::max(40, std::min(96, tw + 10));
            const int nx = x + 236 - nw / 2;
            const int ny = 117;
            roundedCard(p, nx - 1, ny - 1, nw + 2, 17, 6, ink);
            roundedCard(p, nx, ny, nw, 15, 5, rgb(255, 248, 222));
            if (nick->width > 0 && nick->height > 0) {
                const int stride = (int(nick->width) + 7) / 8;
                const int ox = nx + (nw - int(nick->width)) / 2;
                const int oy = ny + (15 - int(nick->height)) / 2;
                for (int r = 0; r < int(nick->height); ++r) {
                    const int yy = oy + r;
                    if (yy < 0 || yy >= H) continue;
                    const uint8_t *rb = nick->bits + r * stride;
                    for (int c = 0; c < int(nick->width); ++c) {
                        if (rb[c >> 3] & (0x80u >> (c & 7))) {
                            const int xx = ox + c;
                            if (xx >= 0 && xx < W) p[yy * W + xx] = ink;
                        }
                    }
                }
            } else if (nick->asciiFallback[0]) {
                drawAsciiText(p, nx + (nw - tw) / 2, ny + 4, nick->asciiFallback, ink, 1);
            }
        }
    }

    // Top-right [在缸中] stamp badge (shows golden pin-star when marked as Permanent Resident!).
    const bool pinned = scene && scene->isPinned(page);
    if (inTank) {
        const int starExtra = pinned ? 12 : 0;
        const int bw = guide_text::badgeInTank.w + 10 + starExtra;
        const int bx = x + 302 - bw;
        roundedCard(p, bx, 43, bw, 17, 6, ink);
        roundedCard(p, bx + 1, 44, bw - 2, 15, 5, pinned ? rgb(255, 232, 146) : rgb(172, 236, 202));
        if (pinned) drawStarBadge(p, bx + 8, 51, true);
        drawLabel(p, bx + 5 + starExtra, 44 + (15 - guide_text::badgeInTank.h) / 2, guide_text::badgeInTank, ink);
    }

    drawLabel(p, x + 22, 40, card[0], ink);
    drawLabel(p, x + 22, 65, card[1], tealSub);

    // Row 3: Explicit '亲密' label + 3 affection stars + miniature golden crown (or Santa hat in Christmas week) at 3★!
    drawLabel(p, x + 22, 81, guide_text::lblAffection, tealSub);
    for (int s = 0; s < 3; ++s) {
        drawStarBadge(p, x + 54 + s * 14, 88, s < stars);
    }
    if (stars >= 3) {
        const uint8_t hStyle = scene ? scene->speciesHat(page) : 0;
        const auto &hLbl = hStyle == 1 ? guide_text::hatBow
                         : hStyle == 2 ? guide_text::hatPirate
                         : hStyle == 3 ? guide_text::hatSprout
                         : hStyle == 4 ? guide_text::hatNone : guide_text::hatCrown;
        const uint16_t hFill = hStyle == 1 ? rgb(255, 214, 232)
                             : hStyle == 2 ? rgb(214, 224, 246)
                             : hStyle == 3 ? rgb(198, 242, 198)
                             : hStyle == 4 ? rgb(232, 238, 240) : rgb(255, 234, 156);
        roundedCard(p, x + 96, 79, 66, 17, 7, ink);
        roundedCard(p, x + 98, 80, 62, 15, 5, hFill);
        drawFishHat(p, x + 108, 88, hStyle, scene && scene->currentHoliday() == HolidayKind::Christmas);
        const int lx = (hStyle == 4) ? (x + 98 + (62 - int(hLbl.w)) / 2) : (x + 118);
        drawLabel(p, lx, 80 + (15 - int(hLbl.h)) / 2, hLbl, ink);
    }

    // Row 4: Explicit '饱腹' label + 3-pip color bar + short Chinese state ('饱饱'/'微饿'/'饿啦') when in tank!
    if (inTank && scene) {
        const float h = scene->speciesHunger(page);
        if (h >= 0.0f) {
            const int pips = h <= 0.30f ? 3 : h < 0.72f ? 2 : 1;
            const uint16_t pipCol = pips == 3 ? rgb(92, 206, 146)
                                  : pips == 2 ? rgb(246, 192, 74) : rgb(238, 108, 92);
            const uint16_t stCol = pips == 3 ? rgb(34, 128, 96)
                                 : pips == 2 ? rgb(172, 114, 24) : rgb(196, 66, 58);
            const auto &stLbl = pips == 3 ? guide_text::fullOk
                              : pips == 2 ? guide_text::fullMid : guide_text::fullLow;
            const uint16_t emptyCol = rgb(214, 228, 232);
            drawLabel(p, x + 22, 97, guide_text::lblFullness, tealSub);
            roundedCard(p, x + 50, 98, 40, 11, 4, ink);
            roundedCard(p, x + 52, 100, 36, 7, 3, paper);
            for (int b = 0; b < 3; ++b) {
                rect(p, x + 54 + b * 11, 101, 9, 5, b < pips ? pipCol : emptyCol);
            }
            drawLabel(p, x + 94, 97, stLbl, stCol);
        }
    }

    // Row 5: Interactive action pill (add / swap / remove) + [★ 已常驻 / 设常驻] Permanent Resident pin pill when in tank!
    const unsigned curCount = scene ? scene->fishCount() : N;
    const bool canRemove = inTank && curCount > MinFishCount;
    const uint16_t pillFill = canRemove ? rgb(246, 206, 224)
                            : inTank ? rgb(172, 234, 198)
                            : (curCount < N ? rgb(168, 236, 212) : rgb(254, 194, 152));
    const auto &btnLabel = canRemove ? guide_text::btnRemove
                         : inTank ? guide_text::btnInTank
                         : (curCount < N ? guide_text::btnInvite : guide_text::btnSwap);
    roundedCard(p, x + 18, 114, 78, 19, 8, ink);
    roundedCard(p, x + 20, 116, 74, 15, 6, pillFill);
    drawLabel(p, x + 20 + (74 - btnLabel.w) / 2, 116 + (15 - btnLabel.h) / 2, btnLabel, ink);
    if (inTank) {
        const auto &pinLbl = pinned ? guide_text::btnPinned : guide_text::btnPinSet;
        roundedCard(p, x + 100, 114, 62, 19, 8, pinned ? rgb(196, 134, 34) : ink);
        roundedCard(p, x + 102, 116, 58, 15, 6, pinned ? rgb(255, 226, 126) : rgb(228, 242, 244));
        if (pinned) {
            drawStarBadge(p, x + 109, 123, true);
            drawLabel(p, x + 116, 116 + (15 - pinLbl.h) / 2, pinLbl, ink);
        } else {
            drawLabel(p, x + 102 + (58 - pinLbl.w) / 2, 116 + (15 - pinLbl.h) / 2, pinLbl, tealSub);
        }
    }

    // Warm cream picture-book description card below (y=140..202) + live cozy mood pill when in tank!
    roundedCard(p, x + 10, 140, 300, 62, 11, ink);
    roundedCard(p, x + 12, 142, 296, 58, 9, paper);
    drawLabel(p, x + 24, 146, card[2], ink);
    drawLabel(p, x + 24, 168, card[3], ink);
    if (inTank && scene) {
        const uint8_t mc = scene->speciesMoodCode(page);
        const auto &mLbl = mc == 7 ? guide_text::moodParade
                         : mc == 6 ? guide_text::moodGlassPeek
                         : mc == 5 ? guide_text::moodHiding
                         : mc == 4 ? guide_text::moodSunbathe
                         : mc == 3 ? guide_text::moodBestie
                         : mc == 2 ? guide_text::moodSleepy
                         : mc == 1 ? guide_text::moodHungry : guide_text::moodHappyFull;
        const uint16_t mBg = mc == 6 ? rgb(255, 224, 236)
                           : mc == 5 ? rgb(206, 246, 220)
                           : mc == 7 ? rgb(214, 242, 255)
                           : mc == 3 ? rgb(255, 228, 236)
                           : mc == 4 ? rgb(255, 242, 198)
                           : mc == 2 ? rgb(222, 234, 250)
                           : mc == 1 ? rgb(255, 232, 214) : rgb(212, 246, 226);
        const int mw = int(mLbl.w) + 12;
        const int mx = x + 300 - mw;
        roundedCard(p, mx, 184, mw, 14, 5, mBg);
        drawLabel(p, mx + 6, 184 + (14 - int(mLbl.h)) / 2, mLbl, tealSub);
    }
}

static void drawMysteryCard(uint16_t *p, unsigned hiddenIndex, float time, int x, const Scene *scene) {
    const unsigned idx = hiddenIndex < HiddenSpeciesCount ? hiddenIndex : 0;
    const auto *card = guide_text::mysteryCards[idx];
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t sky = rgb(104, 132, 176);
    const uint16_t halo = rgb(128, 156, 200);
    const uint16_t shadow = rgb(78, 102, 146);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t starCol = rgb(255, 240, 178);

    roundedCard(p, x + 10, 40, 300, 94, 12, ink);
    roundedCard(p, x + 12, 42, 296, 90, 10, sky);
    ellipse(p, x + 228, 86, 52, 36, halo);
    for (int s = 0; s < 5; ++s) {
        const int sx = x + 174 + s * 26;
        const int sy = 56 + (s % 3) * 24 + int(sinf(time * 2.0f + s) * 2.0f);
        rect(p, sx - 1, sy, 3, 1, starCol);
        rect(p, sx, sy - 1, 1, 3, starCol);
    }
    ellipse(p, x + 228, 88, 25, 15, shadow);
    triangle(p, {x + 202, 88}, {x + 190, 78}, {x + 190, 98}, shadow);
    drawLabel(p, x + 228 - guide_text::mysteryMark.w / 2, 58, guide_text::mysteryMark, cream);
    drawLabel(p, x + 22, 46, card[0], cream);
    drawLabel(p, x + 22, 76, card[1], starCol);
    // Live gentle unlock progress pill so users see exactly how close they are!
    if (scene) {
        const guide_text::Label *l1 = &guide_text::progClam, *l2 = &guide_text::progBubble;
        char v1[12]{}, v2[12]{};
        if (idx == 0) {
            l1 = &guide_text::progClam;   snprintf(v1, sizeof(v1), "%u/2", std::min<unsigned>(2, scene->clamOpens));
            l2 = &guide_text::progBubble; snprintf(v2, sizeof(v2), "%u/4", std::min<unsigned>(4, scene->bubblesPopped));
        } else if (idx == 1) {
            l1 = &guide_text::progFeed;   snprintf(v1, sizeof(v1), "%u/5", std::min<unsigned>(5, scene->meals));
            l2 = &guide_text::progPet;    snprintf(v2, sizeof(v2), "%u/4", std::min<unsigned>(4, scene->pets));
        } else if (idx == 2) {
            l1 = &guide_text::progFocus;  snprintf(v1, sizeof(v1), "%u/1", std::min<unsigned>(1, scene->focusSessions));
            l2 = &guide_text::progCall;   snprintf(v2, sizeof(v2), "%u/3", std::min<unsigned>(3, scene->photoCalls));
        } else {
            l1 = &guide_text::progAurora; snprintf(v1, sizeof(v1), "%us", std::min<unsigned>(12, unsigned(scene->auroraVisitSeconds())));
            l2 = &guide_text::progNightPop; snprintf(v2, sizeof(v2), "%u/2", std::min<unsigned>(2, scene->nightBubblePopCount()));
        }
        roundedCard(p, x + 18, 99, 152, 23, 8, ink);
        roundedCard(p, x + 20, 101, 148, 19, 6, rgb(74, 100, 144));
        const int w1 = l1->w + 3 + asciiTextWidth(v1, 1);
        const int w2 = l2->w + 3 + asciiTextWidth(v2, 1);
        const int gap = 10;
        const int startX = x + 20 + std::max(4, (148 - (w1 + gap + w2)) / 2);
        drawLabel(p, startX, 101 + (19 - l1->h) / 2, *l1, cream);
        drawAsciiText(p, startX + l1->w + 3, 107, v1, starCol, 1);
        const int x2 = startX + w1 + gap;
        drawLabel(p, x2, 101 + (19 - l2->h) / 2, *l2, cream);
        drawAsciiText(p, x2 + l2->w + 3, 107, v2, starCol, 1);
    }

    roundedCard(p, x + 10, 138, 300, 65, 11, ink);
    roundedCard(p, x + 12, 140, 296, 61, 9, cream);
    drawLabel(p, x + 24, 146, card[2], ink);
    drawLabel(p, x + 24, 171, card[3], ink);
}

static void drawWonderScrapbookCard(uint16_t *p, float time, int x, const Scene *scene, int8_t selectedWonder) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t aqua = rgb(196, 236, 242);
    const uint16_t mint = rgb(168, 236, 206);
    const uint16_t litBg = rgb(255, 244, 206);
    const uint16_t dimBg = rgb(226, 236, 238);
    const uint16_t tealSub = rgb(44, 112, 128);
    const uint16_t dimInk = rgb(124, 146, 156);
    const uint16_t selBorder = rgb(236, 112, 102);

    roundedCard(p, x + 10, 40, 300, 163, 12, ink);
    roundedCard(p, x + 12, 42, 296, 159, 10, cream);

    const guide_text::Label *names[WonderKindCount] = {
        &guide_text::wNameWhale, &guide_text::wNameManta, &guide_text::wNameSub,
        &guide_text::wNameMermaid, &guide_text::wNameJellies, &guide_text::wNameBottle,
        &guide_text::wNameRainbow, &guide_text::wNameBlueTears, &guide_text::wonderLantern,
    };
    const guide_text::Label *clues[WonderKindCount] = {
        &guide_text::clueWhale, &guide_text::clueManta, &guide_text::clueSub,
        &guide_text::clueMermaid, &guide_text::clueJellies, &guide_text::clueBottle,
        &guide_text::clueRain, &guide_text::clueBlueTears, &guide_text::clueLantern,
    };
    const uint16_t badges[WonderKindCount] = {
        rgb(112, 174, 212), rgb(138, 166, 216), rgb(252, 206, 86),
        rgb(252, 172, 192), rgb(166, 228, 242), rgb(146, 218, 204),
        rgb(252, 184, 154), rgb(104, 232, 255), rgb(176, 158, 238),
    };
    const bool validSel = selectedWonder >= 0 && selectedWonder < WonderKindCount;
    const bool selSeen = validSel && scene && scene->wonderCounts[selectedWonder] > 0;

    // Clean 3x3 9-Wonder Scrapbook Grid (3 cols x 3 rows, each 92x38px)!
    unsigned totalLit = 0;
    for (int i = 0; i < WonderKindCount; ++i) {
        const unsigned cnt = scene ? scene->wonderCounts[i] : 0;
        if (cnt > 0) ++totalLit;
        const bool isSel = validSel && selectedWonder == i;
        const int col = i % 3, row = i / 3;
        const int bx = x + 18 + col * 96;
        const int by = 70 + row * 42;
        roundedCard(p, bx, by, 92, 38, 8, isSel ? selBorder : ink);
        roundedCard(p, bx + 2, by + 2, 88, 34, 6, isSel ? (cnt > 0 ? rgb(255, 234, 176) : rgb(246, 236, 232))
                                                        : (cnt > 0 ? litBg : dimBg));
        ellipse(p, bx + 12, by + 11, 5, 5, ink);
        ellipse(p, bx + 12, by + 11, 4, 4, cnt > 0 ? badges[i] : rgb(188, 200, 206));
        if (cnt > 0) rect(p, bx + 11, by + 10, 2, 2, rgb(255, 253, 238));
        drawLabel(p, bx + 21, by + 5, *names[i], cnt > 0 ? ink : dimInk);
        if (cnt > 0) {
            char cBuf[8];
            const int cl = snprintf(cBuf, sizeof(cBuf), "%u", cnt);
            const int cw = cl * 6;
            const int rx = bx + 84 - guide_text::wSeenUnit.w - cw - 2;
            drawAsciiText(p, rx, by + 23, cBuf, tealSub, 1);
            drawLabel(p, rx + cw + 1, by + 20, guide_text::wSeenUnit, tealSub);
        } else {
            drawLabel(p, bx + 84 - guide_text::wUnseen.w, by + 20, guide_text::wUnseen, dimInk);
        }
    }

    // Top strip: dynamic clue on left + glowing [★ 重温奇遇] replay button (or ★ X/8 summary pill) on top-right!
    const auto &subLbl = validSel ? *clues[selectedWonder] : guide_text::scrapHint;
    drawLabel(p, x + 20, 48, subLbl, validSel && !selSeen ? rgb(196, 82, 74) : tealSub);
    const int rx = x + 216, ry = 45, rw = 84, rh = 20;
    const uint16_t replayBorder = selSeen ? ((int(time * 3.0f) & 1) ? rgb(236, 134, 72) : rgb(42, 146, 118)) : ink;
    roundedCard(p, rx, ry, rw, rh, 7, replayBorder);
    roundedCard(p, rx + 2, ry + 2, rw - 4, rh - 4, 5, selSeen ? mint : aqua);
    if (selSeen) {
        const int lw = int(guide_text::btnReplay.w) + 12;
        const int ix = rx + 2 + (rw - 4 - lw) / 2;
        drawStarBadge(p, ix + 4, ry + 10, true);
        drawLabel(p, ix + 12, ry + 2 + (rh - 4 - int(guide_text::btnReplay.h)) / 2, guide_text::btnReplay, ink);
    } else {
        char sumBuf[12];
        snprintf(sumBuf, sizeof(sumBuf), "%u/%d", totalLit, WonderKindCount);
        const int tw = asciiTextWidth(sumBuf, 1) + 14;
        const int ix = rx + 2 + (rw - 4 - tw) / 2;
        drawStarBadge(p, ix + 4, ry + 10, totalLit > 0);
        drawAsciiText(p, ix + 14, ry + 7, sumBuf, ink, 1);
    }
}

static void drawCharmShelfCard(uint16_t *p, float time, int x, const Scene *scene) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t mint = rgb(168, 236, 206);
    const uint16_t dimBg = rgb(224, 234, 236);
    const uint16_t tealSub = rgb(44, 112, 128);
    const uint16_t dimInk = rgb(124, 146, 156);
    const uint8_t eq = scene ? scene->equippedCharm : 0;

    roundedCard(p, x + 10, 40, 300, 163, 12, ink);
    roundedCard(p, x + 12, 42, 296, 159, 10, cream);
    drawLabel(p, x + 20, 48, guide_text::charmTip, tealSub);
    // Top-right [不摆放] quick clear pill
    roundedCard(p, x + 224, 45, 76, 22, 8, ink);
    roundedCard(p, x + 226, 47, 72, 18, 6, eq == 0 ? mint : rgb(236, 242, 242));
    drawLabel(p, x + 226 + (72 - guide_text::charmNone.w) / 2,
              47 + (18 - guide_text::charmNone.h) / 2, guide_text::charmNone, ink);

    const guide_text::Label *names[SeabedCharmCount] = {
        &guide_text::charmStar, &guide_text::charmShell,
        &guide_text::charmClover, &guide_text::charmBottle,
    };
    const guide_text::Label *locks[SeabedCharmCount] = {
        &guide_text::charmLock0, &guide_text::charmLock1,
        &guide_text::charmLock2, &guide_text::charmLock3,
    };
    for (int i = 0; i < SeabedCharmCount; ++i) {
        const bool unlocked = scene && scene->isCharmUnlocked(uint8_t(i));
        const bool active = eq == uint8_t(i + 1);
        const int col = i % 2, row = i / 2;
        const int bx = x + 18 + col * 146;
        const int by = 78 + row * 56;
        roundedCard(p, bx, by, 136, 48, 10, active ? rgb(46, 146, 124) : ink);
        roundedCard(p, bx + 2, by + 2, 132, 44, 8, active ? mint : unlocked ? rgb(214, 244, 246) : dimBg);
        // Mini charm preview on left half of each shelf card!
        const int icx = bx + 26, icy = by + 24;
        ellipse(p, icx, icy, 15, 15, active ? rgb(240, 255, 246) : cream);
        if (unlocked) {
            if (i < 3) drawBottleCharm(p, icx, icy, uint8_t(i), 16, 2);
            else drawWonderSprite(p, wonder_sprites::bottle, icx, icy, false, 16, 0, 0, 0, 0, 0);
        } else {
            drawQuestionMark(p, icx, icy);
        }
        drawLabel(p, bx + 47, by + 8, *names[i], unlocked ? ink : dimInk);
        if (!unlocked) {
            // Accurate real per-charm unlock condition!
            drawLabel(p, bx + 47, by + 26, *locks[i], dimInk);
        } else if (active) {
            drawStarBadge(p, bx + 53, by + 32, true);
            drawLabel(p, bx + 62, by + 26, guide_text::charmPlaced, rgb(28, 114, 92));
        } else {
            drawLabel(p, bx + 47, by + 26, guide_text::charmTapPut, tealSub);
        }
    }
    (void)time;
}

static void drawArchiveCard(uint16_t *p, float time, int x, const Scene *scene) {
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t tealSub = rgb(44, 112, 128);
    roundedCard(p, x + 10, 40, 300, 163, 12, ink);
    roundedCard(p, x + 12, 42, 296, 159, 10, cream);

    unsigned unlockedFish = 0, seenWonders = 0;
    if (scene) {
        for (unsigned i = 0; i < TotalSpeciesCount; ++i) unlockedFish += scene->isUnlocked(i);
        for (int i = 0; i < WonderKindCount; ++i) seenWonders += (scene->wonderCounts[i] > 0);
    }
    const auto drawTile = [&](int col, int row, const guide_text::Label &lbl, const char *val,
                              const guide_text::Label *unit, uint16_t bgCol) {
        const int bx = x + 18 + col * 144;
        const int by = 44 + row * 22;
        roundedCard(p, bx, by, 138, 20, 6, ink);
        roundedCard(p, bx + 2, by + 2, 134, 16, 4, bgCol);
        drawLabel(p, bx + 8, by + 2 + (16 - int(lbl.h)) / 2, lbl, tealSub);
        const int uw = unit ? (unit->w + 2) : 0;
        const int vw = asciiTextWidth(val, 1);
        const int vx = bx + 130 - uw - vw;
        drawAsciiText(p, vx, by + 6, val, ink, 1);
        if (unit) drawLabel(p, vx + vw + 2, by + 2 + (16 - int(unit->h)) / 2, *unit, tealSub);
    };
    char bDays[12], bMeals[12], bFocus[24], bClean[12], bFish[12], bWond[12];
    snprintf(bDays, sizeof(bDays), "%u", scene ? unsigned(scene->companionDays) : 1u);
    snprintf(bMeals, sizeof(bMeals), "%lu", scene ? (unsigned long)scene->meals : 0ul);
    const bool hasFocusMins = scene && scene->totalFocusMinutes > 0;
    if (hasFocusMins) {
        if (scene->todayFocusCount > 0) snprintf(bFocus, sizeof(bFocus), "%u/%lum", unsigned(scene->todayFocusCount), (unsigned long)scene->totalFocusMinutes);
        else snprintf(bFocus, sizeof(bFocus), "%lu/%lum", (unsigned long)scene->focusSessions, (unsigned long)scene->totalFocusMinutes);
    } else {
        snprintf(bFocus, sizeof(bFocus), "%lu", scene ? (unsigned long)scene->focusSessions : 0ul);
    }
    snprintf(bClean, sizeof(bClean), "%lu", scene ? (unsigned long)scene->mistCleans : 0ul);
    snprintf(bFish, sizeof(bFish), "%u/%d", unlockedFish, TotalSpeciesCount);
    snprintf(bWond, sizeof(bWond), "%u/%d", seenWonders, WonderKindCount);

    drawTile(0, 0, guide_text::archDays, bDays, &guide_text::archDaysUnit, rgb(255, 242, 202));
    drawTile(1, 0, guide_text::archMeals, bMeals, &guide_text::archTimesUnit, rgb(214, 244, 246));
    drawTile(0, 1, guide_text::archFocus, bFocus, hasFocusMins ? nullptr : &guide_text::archTimesUnit, rgb(255, 228, 220));
    drawTile(1, 1, guide_text::archClean, bClean, &guide_text::archTimesUnit, rgb(206, 244, 224));
    drawTile(0, 2, guide_text::archFish, bFish, nullptr, rgb(230, 232, 252));
    drawTile(1, 2, guide_text::archWonder, bWond, nullptr, rgb(255, 238, 212));

    // Compact live Weather/Date + Wi-Fi/Tank Status bar (y=111..145, height 34px)
    const int wy = 111;
    roundedCard(p, x + 18, wy, 282, 34, 7, ink);
    roundedCard(p, x + 20, wy + 2, 278, 30, 5, rgb(206, 240, 248));
    drawLabel(p, x + 26, wy + 2, guide_text::archWeather, tealSub);
    if (scene && scene->hasRealTemp()) {
        const auto wk = scene->liveWeatherKind();
        const auto &wLbl = wk == WeatherKind::Clear ? guide_text::wClear
                         : wk == WeatherKind::Rain ? guide_text::wRain
                         : wk == WeatherKind::Snow ? guide_text::wSnow
                         : wk == WeatherKind::Windy ? guide_text::wWindy : guide_text::wCloudy;
        char tBuf[16];
        snprintf(tBuf, sizeof(tBuf), "%d*C", int(scene->realTemperatureC()));
        drawAsciiText(p, x + 84, wy + 5, tBuf, ink, 1);
        drawLabel(p, x + 90 + asciiTextWidth(tBuf, 1), wy + 2, wLbl, ink);
    } else {
        drawLabel(p, x + 84, wy + 2, guide_text::archNoWeather, rgb(118, 146, 156));
    }
    if (scene && scene->calendarDate().valid()) {
        const auto d = scene->calendarDate();
        char dBuf[16];
        snprintf(dBuf, sizeof(dBuf), "%02u/%02u", unsigned(d.month), unsigned(d.day));
        drawAsciiText(p, x + 258, wy + 5, dBuf, tealSub, 1);
    }
    span(p, wy + 17, x + 26, x + 292, rgb(166, 214, 224));
    drawLabel(p, x + 26, wy + 19, guide_text::archNet, tealSub);
    const char *ssid = scene ? scene->networkSsid() : "";
    if (ssid && ssid[0]) {
        char netBuf[24];
        char shortSsid[11]{};
        for (int k = 0; k < 10 && ssid[k]; ++k) shortSsid[k] = ssid[k];
        const int sm = scene->lastSyncMinutes();
        if (sm >= 0) snprintf(netBuf, sizeof(netBuf), "%s %02d:%02d", shortSsid, sm / 60, sm % 60);
        else snprintf(netBuf, sizeof(netBuf), "%s", shortSsid);
        drawAsciiText(p, x + 56, wy + 22, netBuf, ink, 1);
    } else {
        drawLabel(p, x + 56, wy + 19, guide_text::archUnsetWifi, rgb(118, 146, 156));
    }
    if (scene) {
        const bool hungry = scene->tankHasHungryFish();
        const auto &stLbl = hungry ? guide_text::archHungry : guide_text::archCozy;
        const uint16_t stCol = hungry ? rgb(198, 76, 68) : rgb(38, 128, 108);
        const int rx = x + 290 - stLbl.w;
        drawLabel(p, rx, wy + 19, stLbl, stCol);
        if (scene->crownedFishCount() > 0 && !hungry) {
            drawStarBadge(p, rx - 10, wy + 25, true);
        }
    }

    // Zero-Pressure "Daily 3 Little Things" cozy strip (y=148..171)!
    const int dy = 148;
    const uint8_t dMask = scene ? scene->dailyGoalMask() : 0;
    const bool allDone = (dMask & 0x07u) == 0x07u;
    roundedCard(p, x + 18, dy, 282, 23, 7, allDone ? rgb(196, 134, 34) : ink);
    roundedCard(p, x + 20, dy + 2, 278, 19, 5, allDone ? rgb(255, 244, 198) : rgb(246, 250, 244));
    drawLabel(p, x + 26, dy + 2 + (19 - int(guide_text::dailyGoalTitle.h)) / 2, guide_text::dailyGoalTitle, tealSub);
    const guide_text::Label *goalLbls[3] = {
        &guide_text::dailyGoalFeed, &guide_text::dailyGoalPlay, &guide_text::dailyGoalFocus
    };
    const uint8_t goalBits[3] = {Scene::DailyFeed, Scene::DailyPlay, Scene::DailyFocusOrClam};
    for (int g = 0; g < 3; ++g) {
        const bool done = (dMask & goalBits[g]) != 0;
        const int gx = x + 90 + g * 68;
        roundedCard(p, gx, dy + 3, 62, 17, 5, done ? rgb(46, 146, 118) : rgb(172, 198, 204));
        roundedCard(p, gx + 1, dy + 4, 60, 15, 4, done ? rgb(186, 242, 212) : rgb(232, 242, 244));
        drawStarBadge(p, gx + 10, dy + 11, done);
        drawLabel(p, gx + 19, dy + 4 + (15 - int(goalLbls[g]->h)) / 2, *goalLbls[g], done ? ink : rgb(118, 146, 156));
    }

    // 6 Illustrated Milestone Achievement Badges Ribbon (y=174..199)!
    const int my = 174;
    const uint8_t bMask = scene ? scene->milestoneBadgesMask() : 0;
    roundedCard(p, x + 18, my, 282, 25, 7, ink);
    roundedCard(p, x + 20, my + 2, 278, 21, 5, rgb(255, 248, 230));
    drawLabel(p, x + 25, my + 2 + (21 - int(guide_text::achTitle.h)) / 2, guide_text::achTitle, tealSub);
    const guide_text::Label *achLbls[Scene::MilestoneBadgeCount] = {
        &guide_text::achDays7, &guide_text::achFeed100, &guide_text::achStars3,
        &guide_text::achWonders6, &guide_text::achFocus5, &guide_text::achWish1
    };
    const uint16_t achCols[Scene::MilestoneBadgeCount] = {
        rgb(252, 204, 86), rgb(250, 148, 144), rgb(255, 222, 102),
        rgb(122, 216, 242), rgb(172, 232, 186), rgb(222, 178, 248)
    };
    for (int b = 0; b < Scene::MilestoneBadgeCount; ++b) {
        const bool lit = (bMask & (1u << b)) != 0;
        const int bx = x + 56 + b * 40;
        roundedCard(p, bx, my + 4, 38, 17, 6, lit ? rgb(196, 134, 34) : rgb(186, 202, 208));
        roundedCard(p, bx + 1, my + 5, 36, 15, 5, lit ? rgb(255, 242, 194) : rgb(232, 238, 240));
        ellipse(p, bx + 8, my + 12, 4, 4, lit ? ink : rgb(156, 172, 178));
        ellipse(p, bx + 8, my + 12, 3, 3, lit ? achCols[b] : rgb(206, 216, 220));
        if (lit) p[(my + 11) * W + bx + 7] = rgb(255, 254, 242);
        drawLabel(p, bx + 14, my + 5 + (15 - int(achLbls[b]->h)) / 2, *achLbls[b], lit ? ink : rgb(138, 154, 162));
    }
    (void)time;
}

void drawSyncingOverlay(uint16_t *p, float time) {
    if (!p) return;
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t teal = rgb(44, 112, 128);
    roundedCard(p, 52, 76, 216, 86, 14, ink);
    roundedCard(p, 54, 78, 212, 82, 12, cream);
    drawLabel(p, (W - guide_text::syncingTitle.w) / 2, 92, guide_text::syncingTitle, ink);
    drawLabel(p, (W - guide_text::syncingSub.w) / 2, 120, guide_text::syncingSub, teal);
    for (int i = 0; i < 3; ++i) {
        const bool lit = int(time * 3.0f) % 3 == i;
        ellipse(p, 142 + i * 18, 146, 4, 4, lit ? rgb(78, 174, 186) : rgb(212, 228, 230));
    }
}

static bool drawMiniQrCard(uint16_t *p, const char *payload, int cardX, int cardY, int cardSize) {
    if (!p || !payload || !payload[0]) return false;
    static char cachedText[64]{};
    static MiniQr cachedQr{};
    if (!cachedQr.valid() || std::strncmp(cachedText, payload, sizeof(cachedText) - 1) != 0) {
        if (!cachedQr.encode(payload)) return false;
        std::strncpy(cachedText, payload, sizeof(cachedText) - 1);
        cachedText[sizeof(cachedText) - 1] = '\0';
    }
    const int sz = cachedQr.size();
    const int modPx = (sz <= 21 && cardSize >= 104) ? 4 : 3;
    const int qrPx = sz * modPx;
    const int ox = cardX + (cardSize - qrPx) / 2;
    const int oy = cardY + (cardSize - qrPx) / 2;
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t white = rgb(255, 255, 255);
    const uint16_t black = rgb(0, 0, 0);
    // High-contrast crisp pure-white ISO quiet zone for instant phone camera scanning!
    roundedCard(p, cardX - 2, cardY - 2, cardSize + 4, cardSize + 4, 6, ink);
    roundedCard(p, cardX, cardY, cardSize, cardSize, 4, white);
    for (int r = 0; r < sz; ++r) {
        for (int c = 0; c < sz; ++c) {
            if (cachedQr.at(r, c)) {
                rect(p, ox + c * modPx, oy + r * modPx, modPx, modPx, black);
            }
        }
    }
    return true;
}

void drawWifiPortalOverlay(uint16_t *p, float time) {
    if (!p) return;
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t aqua = rgb(206, 242, 246);
    const uint16_t mint = rgb(194, 242, 216);
    const uint16_t teal = rgb(44, 112, 128);
    roundedCard(p, 10, 26, 300, 188, 14, ink);
    roundedCard(p, 12, 28, 296, 184, 12, cream);
    // Left column (x=18..182): Pulsing Wi-Fi icon + clear Chinese instructions
    const int lcx = 100;
    const int phase = int(time * 3.0f) % 3;
    ellipse(p, lcx, 54, 3, 3, rgb(64, 168, 186));
    for (int r = 1; r <= 2; ++r) {
        const uint16_t arcCol = (phase >= r) ? rgb(78, 184, 198) : rgb(204, 224, 228);
        const int rad = r * 6;
        for (int a = -4; a <= 4; ++a) {
            const float ang = -1.5708f + a * 0.19f;
            const int ax = lcx + int(cosf(ang) * rad);
            const int ay = 54 + int(sinf(ang) * rad);
            if (ax >= 0 && ax < W && ay >= 0 && ay < H) p[ay * W + ax] = arcCol;
        }
    }
    drawLabel(p, lcx - int(guide_text::portalTitle.w) / 2, 62, guide_text::portalTitle, ink);
    roundedCard(p, 20, 92, 160, 24, 8, aqua);
    drawLabel(p, 20 + (160 - int(guide_text::portalHint1.w)) / 2, 92 + (24 - int(guide_text::portalHint1.h)) / 2,
              guide_text::portalHint1, ink);
    roundedCard(p, 20, 122, 160, 24, 8, mint);
    drawLabel(p, 20 + (160 - int(guide_text::portalHint2.w)) / 2, 122 + (24 - int(guide_text::portalHint2.h)) / 2,
              guide_text::portalHint2, ink);
    drawLabel(p, lcx - int(guide_text::portalExit.w) / 2, 170, guide_text::portalExit, teal);

    // Right column (x=194..294): Crisp ISO-18004 Scannable Wi-Fi Join QR Code (4-module white quiet zone!)
    drawMiniQrCard(p, "WIFI:T:nopass;S:Aquarium-WiFi;;", 194, 48, 100);
    drawLabel(p, 194 + (100 - int(guide_text::qrWifiHint.w)) / 2, 158, guide_text::qrWifiHint, teal);
}

void drawPhoneStudioOverlay(uint16_t *p, float time, const char *urlText, const char *apHint) {
    if (!p) return;
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t aqua = rgb(206, 242, 246);
    const uint16_t mint = rgb(194, 242, 216);
    const uint16_t teal = rgb(44, 112, 128);
    roundedCard(p, 10, 26, 300, 188, 14, ink);
    roundedCard(p, 12, 28, 296, 184, 12, cream);
    const bool hasLiveIp = urlText && urlText[0] >= '0' && urlText[0] <= '9';
    if (!hasLiveIp) {
        // Connecting spinner layout (centered)
        const int phase = int(time * 3.0f) % 3;
        ellipse(p, W / 2, 58, 3, 3, rgb(64, 168, 186));
        for (int r = 1; r <= 2; ++r) {
            const uint16_t arcCol = (phase >= r) ? rgb(78, 184, 198) : rgb(204, 224, 228);
            const int rad = r * 6;
            for (int a = -4; a <= 4; ++a) {
                const float ang = -1.5708f + a * 0.19f;
                const int ax = W / 2 + int(cosf(ang) * rad);
                const int ay = 58 + int(sinf(ang) * rad);
                if (ax >= 0 && ax < W && ay >= 0 && ay < H) p[ay * W + ax] = arcCol;
            }
        }
        drawLabel(p, (W - int(guide_text::studioTitle.w)) / 2, 72, guide_text::studioTitle, ink);
        roundedCard(p, 54, 108, 212, 28, 8, mint);
        if (urlText && urlText[0]) {
            const int uw = asciiTextWidth(urlText, 2);
            drawAsciiText(p, (W - uw) / 2, 115, urlText, ink, 2);
        }
        if (apHint && apHint[0]) {
            drawAsciiText(p, (W - asciiTextWidth(apHint, 1)) / 2, 148, apHint, teal, 1);
        }
        drawLabel(p, (W - int(guide_text::studioExit.w)) / 2, 178, guide_text::studioExit, teal);
        return;
    }

    // Left column (x=18..182): Title, live IP pill, AP/LAN hint, and exit prompt
    const int lcx = 100;
    const int phase = int(time * 3.0f) % 3;
    ellipse(p, lcx, 50, 3, 3, rgb(64, 168, 186));
    for (int r = 1; r <= 2; ++r) {
        const uint16_t arcCol = (phase >= r) ? rgb(78, 184, 198) : rgb(204, 224, 228);
        const int rad = r * 6;
        for (int a = -4; a <= 4; ++a) {
            const float ang = -1.5708f + a * 0.19f;
            const int ax = lcx + int(cosf(ang) * rad);
            const int ay = 50 + int(sinf(ang) * rad);
            if (ax >= 0 && ax < W && ay >= 0 && ay < H) p[ay * W + ax] = arcCol;
        }
    }
    drawLabel(p, lcx - int(guide_text::studioTitle.w) / 2, 58, guide_text::studioTitle, ink);
    roundedCard(p, 18, 90, 164, 26, 8, mint);
    {
        const int sc = asciiTextWidth(urlText, 2) <= 152 ? 2 : 1;
        const int uw = asciiTextWidth(urlText, sc);
        drawAsciiText(p, 18 + (164 - uw) / 2, 90 + (26 - 7 * sc) / 2, urlText, ink, sc);
    }
    roundedCard(p, 18, 122, 164, 24, 8, aqua);
    if (apHint && apHint[0]) {
        // Trim cleanly if long AP hint string exceeds 25 chars
        char shortHint[28];
        std::snprintf(shortHint, sizeof(shortHint), "%.25s", apHint);
        const int aw = asciiTextWidth(shortHint, 1);
        drawAsciiText(p, 18 + std::max(4, (164 - aw) / 2), 131, shortHint, ink, 1);
    }
    drawLabel(p, lcx - int(guide_text::studioExit.w) / 2, 174, guide_text::studioExit, teal);

    // Right column (x=194..294): Real Scannable ISO-18004 QR Code for http://<IP> !
    char qrUrl[48];
    std::snprintf(qrUrl, sizeof(qrUrl), "http://%.36s", urlText);
    drawMiniQrCard(p, qrUrl, 194, 48, 100);
    drawLabel(p, 194 + (100 - int(guide_text::qrScanHint.w)) / 2, 158, guide_text::qrScanHint, teal);
}

static void drawGuidePage(uint16_t *p, unsigned page, float time, int x,
                          const Scene *scene, float previewReact, int8_t selectedWonder) {
    if (page == WonderScrapbookPage) { drawWonderScrapbookCard(p, time, x, scene, selectedWonder); return; }
    if (page == CharmShelfPage) { drawCharmShelfCard(p, time, x, scene); return; }
    if (page == ArchivePage) { drawArchiveCard(p, time, x, scene); return; }
    const int hSlot = hiddenSlotForSpecies(page);
    const bool unlocked = hSlot < 0 || (scene && scene->isUnlocked(page));
    if (unlocked) drawGuideCard(p, page, time, x, scene, previewReact);
    else drawMysteryCard(p, unsigned(hSlot), time, x, scene);
}

static unsigned wrapGuidePage(int page) {
    const int wrapped = (page % GuidePageCount + GuidePageCount) % GuidePageCount;
    return static_cast<unsigned>(wrapped);
}

void drawFishGuide(uint16_t *p, unsigned page, float time, float position,
                   const Scene *scene, float previewReact, int8_t selectedWonder,
                   uint8_t albumCount, bool gridOpen) {
    static_assert(sizeof(guide_text::cards) / sizeof(guide_text::cards[0]) == TotalSpeciesCount);
    if (page >= GuidePageCount) return;
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t bg = rgb(232, 245, 240);
    const uint16_t header = rgb(78, 148, 166);
    const uint16_t cream = rgb(255, 250, 236);
    const uint16_t muted = rgb(148, 186, 188);
    const uint16_t coral = rgb(242, 134, 118);
    const uint16_t amber = rgb(244, 188, 92);

    std::fill(p, p + W * H, bg);
    rect(p, 0, 0, W, 35, header);
    span(p, 35, 0, W, ink);
    roundedCard(p, 6, 5, 34, 25, 8, ink);
    roundedCard(p, 8, 7, 30, 21, 6, cream);
    chevron(p, 20, 17, -1, ink);
    line(p, 16, 17, 31, 17, ink);

    // v12.0 / v13.0 22-Fish One-Screen Quick-Jump Grid (6 cols x 4 rows + live collection progress pill!)
    if (gridOpen) {
        drawLabel(p, 44 + (200 - int(guide_text::guideGridTitle.w)) / 2,
                  7 + (21 - int(guide_text::guideGridTitle.h)) / 2, guide_text::guideGridTitle, cream);
        if (scene) {
            unsigned unlockedCnt = 0;
            for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
                if (scene->isUnlocked(sp)) ++unlockedCnt;
            }
            char progTxt[14];
            snprintf(progTxt, sizeof(progTxt), "%u/%d %u/%d",
                     unlockedCnt, TotalSpeciesCount, scene->fishCount(), N);
            const int pillX = 242, pillW = 72;
            roundedCard(p, pillX, 5, pillW, 25, 7, ink);
            roundedCard(p, pillX + 2, 7, pillW - 4, 21, 5, rgb(216, 248, 232));
            const int pw = asciiTextWidth(progTxt, 1);
            drawAsciiText(p, pillX + 2 + std::max(1, (pillW - 4 - pw) / 2), 14, progTxt, rgb(34, 118, 108), 1);
        }
        uint8_t idR[32], idG[64], idB[32];
        for (int i = 0; i < 32; ++i) { idR[i] = uint8_t(i); idB[i] = uint8_t(i); }
        for (int i = 0; i < 64; ++i) idG[i] = uint8_t(i);
        for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
            const int col = int(sp % 6u), row = int(sp / 6u);
            const int tx = 12 + col * 49;
            const int ty = 42 + row * 43;
            const int hSlot = hiddenSlotForSpecies(sp);
            const bool unlocked = hSlot < 0 || !scene || scene->isUnlocked(sp);
            const bool inTank = scene && scene->isInTank(sp);
            const bool pinned = scene && scene->isPinned(sp);
            const bool cur = (sp == page);
            const uint16_t tileFill = !unlocked ? rgb(206, 224, 232)
                                    : pinned ? rgb(255, 240, 186)
                                    : inTank ? rgb(202, 246, 224) : cream;
            roundedCard(p, tx, ty, 46, 39, 7, cur ? coral : ink);
            roundedCard(p, tx + 2, ty + 2, 42, 35, 5, tileFill);
            if (unlocked) {
                drawFish(p, sp, tx + 23, ty + 16, 1, 0.42f, time * 2.2f + float(sp) * 0.45f,
                         false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, idR, idG, idB);
            } else {
                drawAsciiText(p, tx + 18, ty + 8, "?", rgb(96, 128, 146), 2);
            }
            char numBuf[6];
            snprintf(numBuf, sizeof(numBuf), "#%u", sp + 1);
            drawAsciiText(p, tx + 4, ty + 28, numBuf, ink, 1);
            if (pinned) {
                ellipse(p, tx + 38, ty + 8, 3, 3, amber);
            } else if (inTank) {
                ellipse(p, tx + 38, ty + 8, 2, 2, rgb(42, 168, 126));
            }
        }
        drawLabel(p, (W - int(guide_text::guideGridHint.w)) / 2, 219, guide_text::guideGridHint, rgb(44, 112, 128));
        return;
    }

    const guide_text::Label *tabLbls[4] = {
        &guide_text::tabFish, &guide_text::tabWonder, &guide_text::tabCharm, &guide_text::tabArch
    };
    const int activeTab = page < TotalSpeciesCount ? 0
                        : page == WonderScrapbookPage ? 1
                        : page == CharmShelfPage ? 2 : 3;
    for (int t = 0; t < 4; ++t) {
        const int tx = 44 + t * 50;
        const bool isAct = (t == activeTab);
        roundedCard(p, tx, 5, 47, 25, 7, ink);
        roundedCard(p, tx + 2, 7, 43, 21, 5, isAct ? cream : rgb(104, 172, 188));
        drawLabel(p, tx + 2 + (43 - tabLbls[t]->w) / 2, 7 + (21 - tabLbls[t]->h) / 2,
                  *tabLbls[t], isAct ? ink : cream);
    }

    if (page == ArchivePage) {
        const int pillX = 246, pillW = 68;
        roundedCard(p, pillX, 5, pillW, 25, 7, ink);
        roundedCard(p, pillX + 2, 7, pillW - 4, 21, 5, rgb(255, 232, 202));
        rect(p, pillX + 8, 13, 12, 9, ink);
        rect(p, pillX + 9, 14, 10, 7, cream);
        rect(p, pillX + 11, 11, 5, 2, ink);
        ellipse(p, pillX + 14, 17, 2, 2, rgb(78, 158, 178));
        char aTxt[8];
        snprintf(aTxt, sizeof(aTxt), "%u/%d", unsigned(albumCount), PolaroidGalleryCap);
        drawAsciiText(p, pillX + 24, 14, aTxt, ink, 1);
    } else if (scene) {
        char cntText[8];
        const int cntLen = snprintf(cntText, sizeof(cntText), "%u/%d", scene->fishCount(), N);
        const int cntW = std::max(0, cntLen * 6 - 1);
        const int pillX = 246, pillW = 68;
        roundedCard(p, pillX, 5, pillW, 25, 7, ink);
        roundedCard(p, pillX + 2, 7, pillW - 4, 21, 5, rgb(216, 248, 232));
        const int innerW = int(guide_text::lblTankShort.w) + 3 + cntW + 7;
        const int ix = pillX + 2 + (pillW - 4 - innerW) / 2;
        drawLabel(p, ix, 7 + (21 - guide_text::lblTankShort.h) / 2, guide_text::lblTankShort, ink);
        drawAsciiText(p, ix + int(guide_text::lblTankShort.w) + 3, 14, cntText, rgb(34, 118, 108), 1);
        const int ax = ix + int(guide_text::lblTankShort.w) + 3 + cntW + 4;
        p[15 * W + ax - 1] = p[16 * W + ax] = p[17 * W + ax + 1] = p[18 * W + ax] = p[19 * W + ax - 1] = rgb(34, 118, 108);
    }

    const float cursor = position < -GuidePageCount ? float(page) : position;
    const int rawLeft = static_cast<int>(floorf(cursor));
    const unsigned left = wrapGuidePage(rawLeft);
    const float fraction = cursor - rawLeft;
    const int offset = -lroundf(fraction * W);
    drawGuidePage(p, left, time, offset, scene, left == page ? previewReact : 0.0f, selectedWonder);
    if (offset != 0) {
        const unsigned rightPage = wrapGuidePage(rawLeft + 1);
        drawGuidePage(p, rightPage, time, offset + W, scene, rightPage == page ? previewReact : 0.0f, selectedWonder);
    }

    // Bottom navigation pills, crisp real page number (e.g. "1/18"), & 18 color-coded page dots!
    roundedCard(p, 11, 206, 39, 26, 8, ink);
    roundedCard(p, 13, 208, 35, 22, 6, cream);
    roundedCard(p, W - 50, 206, 39, 26, 8, ink);
    roundedCard(p, W - 48, 208, 35, 22, 6, cream);
    chevron(p, 30, 219, -1, ink);
    chevron(p, W - 30, 219, 1, ink);
    char pgText[10];
    const int pgLen = snprintf(pgText, sizeof(pgText), "%u/%d", page + 1, GuidePageCount);
    const int pgW = std::max(0, pgLen * 6 - 1);
    const int totalRowW = int(guide_text::hint.w) + 12 + pgW + (page < TotalSpeciesCount ? 10 : 0);
    const int rowStart = (W - totalRowW) / 2;
    drawLabel(p, rowStart, 206, guide_text::hint, ink);
    const int pgX = rowStart + int(guide_text::hint.w) + 8;
    if (page < TotalSpeciesCount) {
        // Subtle tactile pill around page number ("3/25") hinting 1-tap opens the 22-fish quick-jump grid!
        roundedCard(p, pgX - 4, 207, pgW + 14, 16, 6, ink);
        roundedCard(p, pgX - 3, 208, pgW + 12, 14, 5, cream);
        drawAsciiText(p, pgX + 3, 212, pgText, rgb(44, 112, 128), 1);
    } else {
        drawAsciiText(p, pgX, 212, pgText, rgb(44, 112, 128), 1);
    }
    for (unsigned i = 0; i < GuidePageCount; ++i) {
        const int dotX = W / 2 - 84 + int(i) * 7;
        const bool active = i == page;
        const bool isWonder = i >= TotalSpeciesCount;
        const bool isMystery = i < TotalSpeciesCount && hiddenSlotForSpecies(i) >= 0;
        const uint16_t dotColor = active ? coral : isWonder ? amber : isMystery ? rgb(148, 146, 198) : muted;
        ellipse(p, dotX, 232, active ? 3 : 2, 2, active ? ink : dotColor);
        if (active) rect(p, dotX - 1, 231, 3, 2, coral);
    }
}

// v7.0 / v10.0 On-Device Cream Polaroid Growth Photo Album + Desk Slideshow Mode (12-photo permanent FFat!)
void drawPolaroidAlbum(uint16_t *p, const PolaroidAlbumView &view, float time) {
    if (!p) return;
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t bg = rgb(232, 245, 240);
    const uint16_t header = rgb(78, 148, 166);
    const uint16_t cream = rgb(255, 251, 240);
    const uint16_t teal = rgb(44, 112, 128);
    const uint16_t coral = rgb(246, 126, 118);

    std::fill(p, p + W * H, bg);

    // v10.0 Desk Polaroid Slideshow Mode: distraction-free oversized Polaroid frame + subtle live HH:MM mini clock!
    if (view.slideshow && view.count > 0 && view.pixels) {
        const int cardX = 28, cardY = 10, cardW = 264, cardH = 220;
        roundedCard(p, cardX + 4, cardY + 4, cardW, cardH, 12, rgb(188, 212, 212));
        roundedCard(p, cardX, cardY, cardW, cardH, 12, ink);
        roundedCard(p, cardX + 2, cardY + 2, cardW - 4, cardH - 4, 10, cream);

        const int vx = cardX + 8, vy = cardY + 8, vw = 248, vh = 172;
        rect(p, vx - 1, vy - 1, vw + 2, vh + 2, rgb(198, 212, 216));
        for (int dy = 0; dy < vh; ++dy) {
            const int srcY = (dy * H) / vh;
            const uint16_t *srcRow = view.pixels + srcY * W;
            uint16_t *dstRow = p + (vy + dy) * W + vx;
            for (int dx = 0; dx < vw; ++dx) {
                dstRow[dx] = srcRow[(dx * W) / vw];
            }
        }
        const int capY = vy + vh + 14;
        ellipse(p, vx + 4, capY + 2, 2, 2, coral);
        ellipse(p, vx + 8, capY + 2, 2, 2, coral);
        triangle(p, {vx + 2, capY + 3}, {vx + 10, capY + 3}, {vx + 6, capY + 8}, coral);
        char capBuf[28];
        if (view.meta.month >= 1 && view.meta.month <= 12 && view.meta.day >= 1 && view.meta.day <= 31) {
            snprintf(capBuf, sizeof(capBuf), "SNAP %02u/%02u #%u",
                     unsigned(view.meta.month), unsigned(view.meta.day), unsigned(view.meta.shotNum));
        } else {
            snprintf(capBuf, sizeof(capBuf), "AQUARIUM #%u", unsigned(view.meta.shotNum ? view.meta.shotNum : (view.index + 1)));
        }
        drawAsciiText(p, vx + 15, capY, capBuf, ink, 1);
        char rightBuf[24];
        if (view.clockMinutes >= 0) {
            const int m = view.clockMinutes % 1440;
            snprintf(rightBuf, sizeof(rightBuf), "%02d:%02d  %u/%u", m / 60, m % 60,
                     unsigned(view.index + 1), unsigned(view.count));
        } else {
            snprintf(rightBuf, sizeof(rightBuf), "SLIDE %u/%u", unsigned(view.index + 1), unsigned(view.count));
        }
        drawAsciiText(p, vx + vw - asciiTextWidth(rightBuf, 1), capY, rightBuf, teal, 1);
        return;
    }

    rect(p, 0, 0, W, 35, header);
    span(p, 35, 0, W, ink);
    roundedCard(p, 8, 5, 42, 25, 8, ink);
    roundedCard(p, 10, 7, 38, 21, 6, cream);
    chevron(p, 24, 17, -1, ink);
    line(p, 20, 17, 36, 17, ink);
    if (view.count > 0) {
        // Compact [▶ 轮播] Desk Slideshow toggle right next to Back button (x=56..106, y=5..30)!
        roundedCard(p, 56, 5, 50, 25, 8, ink);
        roundedCard(p, 58, 7, 46, 21, 6, rgb(255, 240, 186));
        triangle(p, {63, 13}, {63, 21}, {69, 17}, ink);
        drawLabel(p, 73, 7 + (21 - int(guide_text::btnSlideshow.h)) / 2, guide_text::btnSlideshow, ink);
    }
    const int titleX = view.count > 0
        ? (106 + (W - 64 - 106 - int(guide_text::albumTitle.w)) / 2)
        : (W - int(guide_text::albumTitle.w)) / 2;
    drawLabel(p, titleX, 7 + (21 - int(guide_text::albumTitle.h)) / 2,
              guide_text::albumTitle, cream);
    if (view.count > 0) {
        const auto &dLbl = view.confirmDelete ? guide_text::btnAlbumDelSure : guide_text::btnAlbumDel;
        roundedCard(p, W - 64, 5, 56, 25, 8, ink);
        roundedCard(p, W - 62, 7, 52, 21, 6, view.confirmDelete ? coral : rgb(255, 232, 224));
        drawLabel(p, W - 62 + (52 - int(dLbl.w)) / 2, 7 + (21 - int(dLbl.h)) / 2,
                  dLbl, view.confirmDelete ? cream : ink);
    }

    if (view.count == 0 || !view.pixels) {
        roundedCard(p, 36, 56, 248, 138, 14, ink);
        roundedCard(p, 38, 58, 244, 134, 12, cream);
        const int cx = W / 2, cy = 104 + int(fastSin(time * 2.2f) * 2.0f);
        roundedCard(p, cx - 24, cy - 14, 48, 32, 8, ink);
        roundedCard(p, cx - 22, cy - 12, 44, 28, 6, rgb(186, 232, 242));
        roundedCard(p, cx - 10, cy - 20, 20, 8, 4, ink);
        roundedCard(p, cx - 8, cy - 18, 16, 5, 3, rgb(255, 224, 164));
        ellipse(p, cx, cy + 2, 10, 10, ink);
        ellipse(p, cx, cy + 2, 8, 8, rgb(74, 138, 166));
        ellipse(p, cx - 3, cy - 1, 2, 2, cream);
        ellipse(p, cx + 14, cy - 6, 3, 3, coral);
        drawLabel(p, (W - int(guide_text::albumEmpty.w)) / 2, 152, guide_text::albumEmpty, teal);
        drawLabel(p, (W - int(guide_text::albumHint.w)) / 2, 224, guide_text::albumHint, teal);
        return;
    }

    const int cardX = 44, cardY = 38, cardW = 232, cardH = 171;
    roundedCard(p, cardX + 3, cardY + 3, cardW, cardH, 10, rgb(192, 214, 214));
    roundedCard(p, cardX, cardY, cardW, cardH, 10, ink);
    roundedCard(p, cardX + 2, cardY + 2, cardW - 4, cardH - 4, 8, cream);

    const int vx = cardX + 8, vy = cardY + 8, vw = 216, vh = 133;
    rect(p, vx - 1, vy - 1, vw + 2, vh + 2, rgb(198, 212, 216));
    for (int dy = 0; dy < vh; ++dy) {
        const int srcY = (dy * H) / vh;
        const uint16_t *srcRow = view.pixels + srcY * W;
        uint16_t *dstRow = p + (vy + dy) * W + vx;
        for (int dx = 0; dx < vw; ++dx) {
            dstRow[dx] = srcRow[(dx * W) / vw];
        }
    }

    const int capY = vy + vh + 11;
    ellipse(p, vx + 4, capY + 2, 2, 2, coral);
    ellipse(p, vx + 8, capY + 2, 2, 2, coral);
    triangle(p, {vx + 2, capY + 3}, {vx + 10, capY + 3}, {vx + 6, capY + 8}, coral);
    char capBuf[28];
    if (view.meta.month >= 1 && view.meta.month <= 12 && view.meta.day >= 1 && view.meta.day <= 31) {
        snprintf(capBuf, sizeof(capBuf), "SNAP %02u/%02u #%u",
                 unsigned(view.meta.month), unsigned(view.meta.day), unsigned(view.meta.shotNum));
    } else {
        snprintf(capBuf, sizeof(capBuf), "AQUARIUM #%u", unsigned(view.meta.shotNum ? view.meta.shotNum : (view.index + 1)));
    }
    drawAsciiText(p, vx + 15, capY, capBuf, ink, 1);
    char idxBuf[10];
    snprintf(idxBuf, sizeof(idxBuf), "%u/%u", unsigned(view.index + 1), unsigned(view.count));
    drawAsciiText(p, vx + vw - asciiTextWidth(idxBuf, 1), capY, idxBuf, teal, 1);

    if (view.count > 1) {
        roundedCard(p, 8, 108, 28, 34, 9, ink);
        roundedCard(p, 10, 110, 24, 30, 7, cream);
        chevron(p, 20, 125, -1, ink);
        roundedCard(p, W - 36, 108, 28, 34, 9, ink);
        roundedCard(p, W - 34, 110, 24, 30, 7, cream);
        chevron(p, W - 20, 125, 1, ink);
    }
    const int dotStep = view.count > 8 ? 8 : 10;
    const int dotStart = W / 2 - (int(view.count) * dotStep) / 2;
    for (uint8_t i = 0; i < view.count; ++i) {
        const bool cur = (i == view.index);
        ellipse(p, dotStart + i * dotStep + dotStep / 2, 215, cur ? 3 : 2, 2, cur ? coral : rgb(156, 188, 192));
    }
    drawLabel(p, (W - int(guide_text::albumHint.w)) / 2, 222, guide_text::albumHint, teal);
}

// v10.0 Geek Hardware Diagnostics Dashboard (tap anywhere to return cleanly to Settings!)
void drawDiagnosticsCard(uint16_t *p, const HardwareDiagView &diag, float time) {
    if (!p) return;
    const uint16_t ink = rgb(39, 47, 78);
    const uint16_t bg = rgb(232, 246, 244);
    const uint16_t header = rgb(62, 132, 152);
    const uint16_t cream = rgb(255, 251, 240);
    const uint16_t mint = rgb(206, 246, 228);
    const uint16_t peach = rgb(255, 232, 216);
    const uint16_t sky = rgb(208, 240, 252);
    const uint16_t gold = rgb(255, 244, 202);
    const uint16_t teal = rgb(44, 112, 128);
    const uint16_t okDot = ((int(time * 2.5f) & 1) == 0) ? rgb(86, 224, 148) : rgb(154, 246, 192);

    std::fill(p, p + W * H, bg);
    rect(p, 0, 0, W, 34, header);
    span(p, 34, 0, W, ink);
    ellipse(p, 22, 17, 5, 5, ink);
    ellipse(p, 22, 17, 3, 3, okDot);
    drawLabel(p, (W - int(guide_text::diagTitle.w)) / 2, 7 + (20 - int(guide_text::diagTitle.h)) / 2,
              guide_text::diagTitle, cream);

    const auto drawTile = [&](int x, int y, int w, int h, uint16_t fill, const char *hdr) {
        roundedCard(p, x, y, w, h, 10, ink);
        roundedCard(p, x + 2, y + 2, w - 4, h - 4, 8, fill);
        roundedCard(p, x + 6, y + 6, w - 12, 15, 5, cream);
        drawAsciiText(p, x + 11, y + 10, hdr, teal, 1);
    };

    char buf[48];
    // Tile 1 (Top-Left): Render Engine, Memory & v11.0 Live FPS Sparkline Graph!
    drawTile(12, 42, 144, 76, mint, "ENGINE / MEM");
    snprintf(buf, sizeof(buf), "%.1f FPS", double(diag.fps));
    drawAsciiText(p, 22, 64, buf, ink, 2);
    const unsigned psM = unsigned(diag.freePsramKb / 1024u);
    const unsigned psD = unsigned(((diag.freePsramKb % 1024u) * 10u) / 1024u);
    snprintf(buf, sizeof(buf), "R:%u S:%u %uK/%u.%uM",
             unsigned(diag.renderMs % 1000u), unsigned(diag.spiMs % 1000u),
             unsigned(diag.freeHeapKb % 10000u), psM % 100u, psD % 10u);
    drawAsciiText(p, 19, 81, buf, teal, 1);
    // Live scrolling FPS sparkline box (x=18..148, y=91..113) with 30 FPS dashed baseline!
    const int gx = 18, gy = 91, gw = 130, gh = 22;
    roundedCard(p, gx, gy, gw, gh, 4, ink);
    rect(p, gx + 1, gy + 1, gw - 2, gh - 2, rgb(238, 252, 248));
    // Dashed 30 FPS target line (range 10..42 FPS -> 30 FPS is at ~37.5% from top)
    const int ref30Y = gy + 2 + int(((42.0f - 30.0f) / 32.0f) * float(gh - 5));
    for (int dx = gx + 3; dx < gx + gw - 3; dx += 4) p[ref30Y * W + dx] = rgb(164, 212, 206);
    const int cnt = std::min<int>(diag.fpsHistCount, HardwareDiagView::FpsHistCap);
    if (cnt >= 2) {
        const uint16_t waveCol = rgb(28, 152, 138);
        const uint16_t fillCol = rgb(176, 236, 220);
        int prevX = -1, prevY = -1;
        for (int i = 0; i < cnt; ++i) {
            const int ringIdx = (int(diag.fpsHistHead) + HardwareDiagView::FpsHistCap - cnt + i) % HardwareDiagView::FpsHistCap;
            const float fv = clampf(float(diag.fpsHist[ringIdx]) * 0.5f, 10.0f, 42.0f);
            const int px = gx + 4 + (i * (gw - 8)) / (HardwareDiagView::FpsHistCap - 1);
            const int py = gy + 2 + int(((42.0f - fv) / 32.0f) * float(gh - 5));
            for (int fy = py + 1; fy < gy + gh - 1; ++fy) blendPixel(p[fy * W + px], fillCol, 7);
            if (prevX >= 0) {
                line(p, prevX, prevY, px, py, waveCol);
                line(p, prevX, std::max(gy + 1, prevY - 1), px, std::max(gy + 1, py - 1), waveCol);
            }
            prevX = px;
            prevY = py;
        }
        if (prevX >= 0) ellipse(p, prevX, prevY, 2, 2, rgb(238, 102, 86));
    } else {
        drawAsciiText(p, gx + 22, gy + 8, "SAMPLING FPS...", teal, 1);
    }

    // Tile 2 (Top-Right): Battery & Power
    drawTile(164, 42, 144, 76, peach, "POWER / BAT");
    if (diag.vbat > 0.5f && diag.batPct >= 0) {
        snprintf(buf, sizeof(buf), "%d%% %.1fV", int(diag.batPct), double(diag.vbat));
    } else if (diag.usbPowered) {
        snprintf(buf, sizeof(buf), "USB 5V");
    } else {
        snprintf(buf, sizeof(buf), "BAT N/A");
    }
    drawAsciiText(p, 174, 66, buf, ink, 2);
    snprintf(buf, sizeof(buf), "SRC:%s ECO:%s", diag.usbPowered ? "USB" : "BAT", diag.ecoMode ? "ON" : "OFF");
    drawAsciiText(p, 174, 88, buf, teal, 1);
    if (diag.usbPowered) {
        snprintf(buf, sizeof(buf), "RUN:USB STEADY");
    } else if (diag.estMinutes > 0) {
        snprintf(buf, sizeof(buf), "EST:~%uH%02uM", unsigned(diag.estMinutes / 60), unsigned(diag.estMinutes % 60));
    } else {
        snprintf(buf, sizeof(buf), "EST:MEASURING");
    }
    drawAsciiText(p, 174, 102, buf, ink, 1);

    // Tile 3 (Bottom-Left): Sensors & FFat Album
    drawTile(12, 126, 144, 74, sky, "SENSOR / FFAT");
    snprintf(buf, sizeof(buf), "IMU X:%+.2f", double(diag.tiltX));
    drawAsciiText(p, 20, 151, buf, ink, 1);
    snprintf(buf, sizeof(buf), "IMU Y:%+.2f", double(diag.tiltY));
    drawAsciiText(p, 20, 165, buf, ink, 1);
    snprintf(buf, sizeof(buf), "TP:%s ALB:%u/%d",
             diag.touchOk ? "OK" : "ERR", unsigned(diag.albumCount), PolaroidGalleryCap);
    drawAsciiText(p, 20, 181, buf, teal, 1);

    // Tile 4 (Bottom-Right): MCU & Wireless
    drawTile(164, 126, 144, 74, gold, "SYSTEM / NET");
    snprintf(buf, sizeof(buf), "ESP32-S3 240M");
    drawAsciiText(p, 174, 151, buf, ink, 1);
    snprintf(buf, sizeof(buf), "FW:V13.0 %s", diag.ffatReady ? "FS:OK" : "FS:--");
    drawAsciiText(p, 174, 166, buf, teal, 1);
    snprintf(buf, sizeof(buf), "WIFI:%.12s", diag.wifiSsid[0] ? diag.wifiSsid : "OFFLINE");
    drawAsciiText(p, 174, 181, buf, ink, 1);

    drawLabel(p, (W - int(guide_text::diagHint.w)) / 2, 212, guide_text::diagHint, teal);
}

}
