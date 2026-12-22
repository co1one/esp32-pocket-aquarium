// Pocket Crayon Aquarium — Common math, constants, species metadata & shared scratch buffers
static constexpr uint16_t rgb(int r,int g,int b){return static_cast<uint16_t>(((r>>3)<<11)|((g>>2)<<5)|(b>>3));}
static float clampf(float v,float a,float b){return v<a?a:v>b?b:v;}
// Unified mutually-exclusive render scratch buffer (replaces 5 separate static BSS arrays -> saves +1.2 KB DRAM!).
static int16_t sharedDrawScratch[W]{};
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

// v33.0 Unified 3-Tier 3D Contoured Seabed Terrain Heightfield & Plan-A Free-Depth Grounding:
// - sandBackHorizonY(x): Far misty sand ridge (back-slope skyline, y ~ 194..209)
// - sandMidSlopeY(x):    Midground sculpted sand basin (y ~ 208..219) where kelp/cave/grass root
// - sandFrontLipY(x):    Foreground sunlit beach terrace crest (y ~ 221..227)
static inline int grassRootOffset(int patch) {
    return (patch >= 0 && patch < GrassCount) ? (Grass[patch].root - Grass[patch].restY) : 32;
}
static inline float sandBackHorizonY(float x) {
    const float nx = clampf(x * (1.0f / float(W)), 0.0f, 1.0f);
    const float u = (nx - 0.50f) * 2.0f; // -1..+1
    const float bowl = u * u * 11.0f;    // Cozy natural left/right sandbanks cradling center valley
    const float undul = fastSin(nx * 6.2831853f * 1.35f + 0.55f) * 2.4f;
    return clampf(206.0f - bowl + undul, 193.0f, 209.0f);
}
static inline float sandMidSlopeY(float x) {
    const float nx = clampf(x * (1.0f / float(W)), 0.0f, 1.0f);
    const float u = (nx - 0.50f) * 2.0f;
    const float bowl = u * u * 6.5f;
    const float undul = fastSin(nx * 6.2831853f * 1.15f + 1.40f) * 2.0f;
    return clampf(216.0f - bowl + undul, 207.5f, 219.0f);
}
static inline float sandFrontLipY(float x) {
    const float nx = clampf(x * (1.0f / float(W)), 0.0f, 1.0f);
    const float u = (nx - 0.50f) * 2.0f;
    const float bowl = u * u * 3.0f;
    const float undul = fastSin(nx * 6.2831853f * 1.60f - 0.60f) * 1.5f;
    return clampf(225.0f - bowl + undul, 221.0f, 227.0f);
}
// Plan A: Released in open water above sand -> settles smoothly down onto defaultLandY at x;
// released ANYWHERE inside the valid 3D sand band [minY..maxY] -> stays right at chosen depth!
static inline float planASeabedTargetY(float curY, float minY, float defaultLandY, float maxY) {
    if (curY < minY) return clampf(defaultLandY, minY, maxY);
    if (curY > maxY) return maxY;
    return curY;
}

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
constexpr Species species[TotalSpeciesCount] = {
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
// v26.1 Calibrated forehead-crown anchors (hatU, hatV in right-facing sprite coords) so Santa hats,
// crowns, bows, pirate hats & sprouts perch directly on every fish's HEAD instead of its back/body!
struct HatAnchor { float hatU, hatV; };
constexpr HatAnchor speciesHatAnchors[TotalSpeciesCount] = {
    {0.72f, 0.20f}, //  0 Goldfish
    {0.74f, 0.11f}, //  1 Blue Tang
    {0.75f, 0.29f}, //  2 Betta
    {0.77f, 0.22f}, //  3 Clownfish
    {0.75f, 0.21f}, //  4 Pearl Gourami
    {0.80f, 0.34f}, //  5 Guppy
    {0.72f, 0.21f}, //  6 Congo Puffer
    {0.77f, 0.28f}, //  7 Neon Tetra
    {0.74f, 0.27f}, //  8 Angelfish
    {0.71f, 0.14f}, //  9 Discus
    {0.62f, 0.07f}, // 10 Seahorse
    {0.74f, 0.22f}, // 11 Lionfish
    {0.71f, 0.16f}, // 12 Golden Puffer
    {0.72f, 0.19f}, // 13 Coral Puffer
    {0.50f, 0.05f}, // 14 Starlight Jelly
    {0.68f, 0.14f}, // 15 Sakura Axolotl
    {0.56f, 0.06f}, // 16 Coral Octopus
    {0.82f, 0.12f}, // 17 Sea Turtle
    {0.70f, 0.14f}, // 18 Yellow Boxfish
    {0.74f, 0.25f}, // 19 Tancho Koi
    {0.68f, 0.07f}, // 20 Baby Beluga
    {0.79f, 0.14f}, // 21 Ice Leafy Seadragon
};
}
