// Pocket Crayon Aquarium — Common math, constants, species metadata & shared scratch buffers
AQ_IRAM void fastCopyFrame(void *dst, const void *src, size_t nBytes) {
    if (!dst || !src || nBytes == 0u) return;
#if defined(ARDUINO) && defined(CONFIG_IDF_TARGET_ESP32S3)
    uint8_t *d = static_cast<uint8_t *>(dst);
    const uint8_t *s = static_cast<const uint8_t *>(src);
    if ((((uintptr_t(d) | uintptr_t(s)) & 15u) == 0u) && nBytes >= 64u) {
        size_t blocks = nBytes >> 6;
        while (blocks--) {
            __asm__ __volatile__(
                "ee.vld.128.ip q0, %[s], 16\n"
                "ee.vld.128.ip q1, %[s], 16\n"
                "ee.vld.128.ip q2, %[s], 16\n"
                "ee.vld.128.ip q3, %[s], 16\n"
                "ee.vst.128.ip q0, %[d], 16\n"
                "ee.vst.128.ip q1, %[d], 16\n"
                "ee.vst.128.ip q2, %[d], 16\n"
                "ee.vst.128.ip q3, %[d], 16\n"
                : [s] "+r"(s), [d] "+r"(d)
                :
                : "memory"
            );
        }
        const size_t rem = nBytes & 63u;
        if (rem) std::memcpy(d, s, rem);
        return;
    }
#endif
    std::memcpy(dst, src, nBytes);
}
static constexpr uint16_t rgb(int r,int g,int b){return static_cast<uint16_t>(((r>>3)<<11)|((g>>2)<<5)|(b>>3));}
static AQ_INLINE float clampf(float v,float a,float b){return v<a?a:v>b?b:v;}
// Unified mutually-exclusive render scratch buffer (replaces 5 separate static BSS arrays -> saves +1.2 KB DRAM!).
static int16_t sharedDrawScratch[W]{};
static Scene::DrawProfile *gDrawProf = nullptr;
// Ultra-fast continuous sine approximation (~0.001 max error, zero-wait IRAM resident -> 0 Flash I-Cache misses & 0 code bloat!).
static AQ_IRAM __attribute__((noinline)) float fastSin(float rad) {
    constexpr float TwoPi = 6.2831853f;
    constexpr float InvTwoPi = 0.15915494f;
    const float scaled = rad * InvTwoPi;
    int q = static_cast<int>(scaled);
    if (scaled < static_cast<float>(q)) --q;
    const float t = rad - static_cast<float>(q) * TwoPi;
    const float x = t - 3.14159265f;
    const float y = 1.27323954f * x - 0.40528473f * x * fabsf(x);
    return -(0.225f * (y * fabsf(y) - y) + y);
}
static AQ_INLINE float fastCos(float rad) { return fastSin(rad + 1.5707963f); }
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

struct SpeciesBreedMeta {
    aquarium::BreedingStyle style;
    aquarium::BabyFollowStyle follow;
    uint8_t weight; // 0 = non-breeding / non-parenting; higher = breeds & parents more frequently!
};

// Biological species-authentic breeding & parenting matrix across all 22 species:
// - Livebearer: Guppy (#5, highest fertility "百万鱼", can birth cheerful twins!)
// - PouchBirth: Seahorse (#10) & Ice Leafy Seadragon (#21) Dad brooding-pouch direct birth!
// - BubbleNest: Betta (#2) & Pearl Gourami (#4) shimmering floating water-surface bubble nest!
// - AnemoneOrCave: Clownfish (#3) warm orange anemone-base (or cave-lip) clutch + active fanning guard!
// - CaveEggs: Coral Octopus (#16 hanging pearl grapes) & Puffers (#6/#12/#13 low-freq cave doorway)!
// - GrassEggs: Goldfish (#0), Koi (#19), Angelfish (#8), Discus (#9 SideHug!), Axolotl (#15), Neon Tetra (#7 SchoolMate!)
// - None: Blue Tang (#1), Lionfish (#11), Starlight Jelly (#14), Baby Sea Turtle (#17), Yellow Boxfish (#18), Baby Beluga (#20)
constexpr SpeciesBreedMeta kSpeciesBreedMeta[aquarium::TotalSpeciesCount] = {
    {aquarium::BreedingStyle::GrassEggs,     aquarium::BabyFollowStyle::Trail,       80}, // 0: Goldfish
    {aquarium::BreedingStyle::None,          aquarium::BabyFollowStyle::None,         0}, // 1: Blue Tang
    {aquarium::BreedingStyle::BubbleNest,    aquarium::BabyFollowStyle::Trail,       90}, // 2: Betta
    {aquarium::BreedingStyle::AnemoneOrCave, aquarium::BabyFollowStyle::AnemoneStay, 95}, // 3: Clownfish
    {aquarium::BreedingStyle::BubbleNest,    aquarium::BabyFollowStyle::Trail,       82}, // 4: Pearl Gourami
    {aquarium::BreedingStyle::Livebearer,    aquarium::BabyFollowStyle::Trail,      100}, // 5: Guppy ("百万鱼")
    {aquarium::BreedingStyle::CaveEggs,      aquarium::BabyFollowStyle::Trail,       40}, // 6: Congo Puffer
    {aquarium::BreedingStyle::GrassEggs,     aquarium::BabyFollowStyle::SchoolMate,  36}, // 7: Neon Tetra
    {aquarium::BreedingStyle::GrassEggs,     aquarium::BabyFollowStyle::Trail,       90}, // 8: Angelfish
    {aquarium::BreedingStyle::GrassEggs,     aquarium::BabyFollowStyle::SideHug,     92}, // 9: Discus (flank-hugging!)
    {aquarium::BreedingStyle::PouchBirth,    aquarium::BabyFollowStyle::Trail,       95}, // 10: Seahorse (Dad pouch!)
    {aquarium::BreedingStyle::None,          aquarium::BabyFollowStyle::None,         0}, // 11: Lionfish
    {aquarium::BreedingStyle::CaveEggs,      aquarium::BabyFollowStyle::Trail,       35}, // 12: Golden Puffer
    {aquarium::BreedingStyle::CaveEggs,      aquarium::BabyFollowStyle::Trail,       38}, // 13: Coral Puffer
    {aquarium::BreedingStyle::None,          aquarium::BabyFollowStyle::None,         0}, // 14: Starlight Jellyfish
    {aquarium::BreedingStyle::GrassEggs,     aquarium::BabyFollowStyle::Trail,       52}, // 15: Sakura Axolotl
    {aquarium::BreedingStyle::CaveEggs,      aquarium::BabyFollowStyle::Trail,       48}, // 16: Coral Octopus
    {aquarium::BreedingStyle::None,          aquarium::BabyFollowStyle::None,         0}, // 17: Baby Sea Turtle
    {aquarium::BreedingStyle::None,          aquarium::BabyFollowStyle::None,         0}, // 18: Yellow Boxfish
    {aquarium::BreedingStyle::GrassEggs,     aquarium::BabyFollowStyle::Trail,       78}, // 19: Tancho Koi
    {aquarium::BreedingStyle::None,          aquarium::BabyFollowStyle::None,         0}, // 20: Smiling Baby Beluga
    {aquarium::BreedingStyle::PouchBirth,    aquarium::BabyFollowStyle::Trail,       60}, // 21: Ice Leafy Seadragon
};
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

// Unified Biomechanical Sea-Turtle Figure-8 Underwater Flight Kinematics (single source of truth
// shared by physics propulsion in scene_step.hpp, side/3-4 wing articulation in scene_world.hpp,
// and 360-deg front/rear/turntable rendering in fish_3d.hpp!).
struct TurtleFlightKinematics {
    float elev;       // Wing vertical elevation [-0.86 down .. +0.92 high catch]
    float sweep;      // Wing fore-aft sweep [-0.88 swept-back glide .. +0.96 forward catch]
    float spread;     // Lateral wingspan multiplier [0.46 tucked .. 1.00 full flight]
    float feather;    // Blade pitch feathering [0 broadside downstroke .. +0.88 edge-on upstroke]
    float tipFlex;    // Elastic elbow/wingtip lag [+ droop on upstroke, - lift bend on downstroke]
    float hindPitch;  // Trailing hind-flipper hydrofoil rudder angle [-up .. +down]
    float hindWave;   // Supple trailing-edge fluid wave on hind flippers
    float powerSurge; // Forward thrust impulse [0..1] locked to power downstroke
    float bodyLift;   // Vertical flight-glide bob [-0.32 .. +0.62] locked to wing downstroke
};

static inline float smootherStep01(float t) {
    t = clampf(t, 0.0f, 1.0f);
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

static inline TurtleFlightKinematics computeTurtleFlightKinematics(float phase, bool tucked, float napPose) {
    TurtleFlightKinematics k{};
    constexpr float TwoPi = 6.2831853f;
    constexpr float StrokeFreq = 0.65f; // ~3.0s serene real green-sea-turtle underwater flight + glide cadence
    const float rawC = phase * (StrokeFreq / TwoPi);
    int rawQ = static_cast<int>(rawC);
    if (rawC < static_cast<float>(rawQ)) --rawQ;
    const float c = rawC - static_cast<float>(rawQ);

    if (c < 0.32f) {
        // Phase A: Sleek Feathered Swept-Wing Recovery Upstroke (graceful soaring sea-turtle arch, zero stiff bunny ears!)
        const float t = smootherStep01(c / 0.32f);
        const float bell = fastSin(t * 3.1415926f);
        const float tElev = clampf(t + 0.14f * bell, 0.0f, 1.0f);
        const float tSweep = t * t * (1.30f - 0.30f * t);
        k.elev = -0.26f + (0.66f - (-0.26f)) * tElev;
        k.sweep = -0.78f + (0.24f - (-0.78f)) * tSweep;
        k.feather = 0.40f * (1.0f - t) + 0.82f * t + 0.20f * bell;
        k.tipFlex = 0.12f * (1.0f - t) + 0.28f * t + 0.20f * bell;
        k.powerSurge = 0.0f;
        k.bodyLift = 0.20f + (-0.22f - 0.20f) * t;
    } else if (c < 0.44f) {
        // Phase B: High Forward Catch & Smooth Pronation (serene soaring manta/turtle glide arch!)
        const float t = smootherStep01((c - 0.32f) / 0.12f);
        k.elev = 0.66f + (0.54f - 0.66f) * t;
        k.sweep = 0.24f + (0.52f - 0.24f) * t;
        k.feather = 0.82f + (-0.18f - 0.82f) * t;
        k.tipFlex = 0.28f + (-0.08f - 0.28f) * t;
        k.powerSurge = 0.24f * t;
        k.bodyLift = -0.22f + (-0.12f - (-0.22f)) * t;
    } else if (c < 0.76f) {
        // Phase C: Broadside Figure-8 Power Downstroke (sweeps smoothly outward-down then deep back below belly!)
        const float t = smootherStep01((c - 0.44f) / 0.32f);
        const float bell = fastSin(t * 3.1415926f);
        const float tDown = clampf(t + 0.16f * bell, 0.0f, 1.0f);
        const float tSweep = t * (0.46f + 0.54f * t);
        k.elev = 0.54f + (-0.82f - 0.54f) * tDown;
        k.sweep = 0.52f + (-0.82f - 0.52f) * tSweep;
        k.feather = -0.18f * (1.0f - t) - 0.10f * t - 0.20f * bell;
        k.tipFlex = -0.08f * (1.0f - t) - 0.24f * bell;
        k.powerSurge = clampf(0.24f * (1.0f - t) + 0.08f * t + 0.86f * bell, 0.0f, 1.0f);
        k.bodyLift = -0.12f + (0.54f - (-0.12f)) * t;
    } else {
        // Phase D: Serene Streamlined Underwater Glide (broad paddles swept gracefully back & low behind flanks!)
        const float t = smootherStep01((c - 0.76f) / 0.24f);
        const float bell = fastSin(t * 3.1415926f);
        k.elev = -0.82f + (-0.26f - (-0.82f)) * t;
        k.sweep = -0.82f + (-0.78f - (-0.82f)) * t;
        k.feather = -0.10f * (1.0f - t) + 0.40f * t + 0.14f * bell;
        k.tipFlex = 0.12f * t;
        k.powerSurge = 0.08f * (1.0f - t) * (1.0f - t);
        k.bodyLift = 0.54f + (0.20f - 0.54f) * t;
    }

    k.spread = 1.0f;
    // Paired symmetric trailing hydrofoil hind rudders counter-trimming gently with power downstroke
    k.hindPitch = 0.22f * k.powerSurge - 0.12f * fastSin((c - 0.18f) * TwoPi);
    k.hindWave = fastSin(c * TwoPi - 1.10f) * 0.22f;

    if (tucked) {
        k.elev = -0.22f;
        k.sweep = -0.68f;
        k.spread = 0.46f;
        k.feather = 0.24f;
        k.tipFlex = 0.10f;
        k.hindPitch = -0.22f;
        k.hindWave = 0.0f;
        k.powerSurge = 0.0f;
        k.bodyLift = 0.0f;
    } else if (napPose > 0.001f) {
        const float n = clampf(napPose * 0.90f, 0.0f, 0.92f);
        const float inv = 1.0f - n;
        k.elev = k.elev * inv + (-0.46f) * n;
        k.sweep = k.sweep * inv + (-0.60f) * n;
        k.spread = 1.0f * inv + 0.74f * n;
        k.feather = k.feather * inv + 0.22f * n;
        k.tipFlex = k.tipFlex * inv + 0.05f * n;
        k.hindPitch = k.hindPitch * inv + 0.08f * n;
        k.hindWave *= inv;
        k.powerSurge *= inv;
        k.bodyLift *= inv;
    }
    return k;
}

// Phase-locked real Moon/Crystal Jellyfish hydrodynamic pulsed-jet kinematics (shared by scene_step.hpp & fish_3d_special.hpp!)
struct JellyPulseKinematics {
    float bellWidth;     // Radial width delta [-0.18 contracted tulip .. +0.20 wide blossom parasol]
    float bellHeight;    // Vertical height delta [-0.14 wide parasol .. +0.16 sleek jet dome]
    float rimTuck;       // Bell margin curl [+0.34 tucked inward squeezing water .. -0.26 flared open petals]
    float skirtWave;     // Peristaltic margin traveling wave [-1..+1]
    float tentacleFlare; // Outer filament radial spread [0.56 sleek jet plume .. 1.26 wide blossom]
    float trailSweep;    // Streamline drag sweep opposite swim direction [0.14..1.00]
    float powerSurge;    // Forward/upward hydrodynamic propulsion impulse [0..1]
    float verticalLift;  // Vertical rise/drift bias [-0.32 gentle float .. +0.96 pulse surge]
    float glowPulse;     // Soft bioluminescent heart pulse locked to contraction [0..1]
};

static inline JellyPulseKinematics computeJellyPulseKinematics(float phase, float reaction, float napPose) {
    JellyPulseKinematics k{};
    constexpr float TwoPi = 6.2831853f;
    constexpr float PulseFreq = 0.88f; // ~2.6s hypnotic real jellyfish pulse-glide-bloom cadence
    const float rawC = phase * (PulseFreq / TwoPi);
    int rawQ = static_cast<int>(rawC);
    if (rawC < static_cast<float>(rawQ)) --rawQ;
    const float c = rawC - static_cast<float>(rawQ);

    if (c < 0.26f) {
        // Stage 1: Energetic Power Contraction (crown arches first, peristaltic wave tucks scalloped margin inward!)
        const float u = c * (1.0f / 0.26f);
        const float t = smootherStep01(u);
        const float tLag = smootherStep01(clampf((u - 0.16f) * (1.0f / 0.84f), 0.0f, 1.0f));
        const float bell = fastSin(t * 3.1415926f);
        k.bellWidth     =  0.20f + (-0.18f - 0.20f) * t;
        k.bellHeight    = -0.14f + ( 0.16f - (-0.14f)) * t;
        k.rimTuck       = -0.26f + ( 0.34f - (-0.26f)) * tLag;
        k.tentacleFlare =  1.24f + ( 0.56f - 1.24f) * tLag;
        k.trailSweep    =  0.14f + ( 1.00f - 0.14f) * t;
        k.powerSurge    = clampf(0.12f * t + 0.90f * bell, 0.0f, 1.0f);
        k.verticalLift  = -0.10f + 1.02f * bell + 0.48f * t;
        k.glowPulse     =  0.28f + 0.72f * t;
    } else if (c < 0.52f) {
        // Stage 2: Sleek Inertial Buoyant Glide (streams smoothly forward while bell begins soft relaxation)
        const float t = smootherStep01((c - 0.26f) * (1.0f / 0.26f));
        k.bellWidth     = -0.18f + (-0.02f - (-0.18f)) * t;
        k.bellHeight    =  0.16f + ( 0.02f - 0.16f) * t;
        k.rimTuck       =  0.34f + ( 0.02f - 0.34f) * t;
        k.tentacleFlare =  0.56f + ( 0.78f - 0.56f) * t;
        k.trailSweep    =  1.00f + ( 0.48f - 1.00f) * t;
        k.powerSurge    =  0.12f * (1.0f - t) + 0.52f * (1.0f - t) * (1.0f - t);
        k.verticalLift  =  0.38f * (1.0f - t) - 0.08f * t;
        k.glowPulse     =  1.00f + ( 0.46f - 1.00f) * t;
    } else if (c < 0.86f) {
        // Stage 3: Slow Graceful Parachute Recovery / Lotus Blossom (bell flares wide, silk ribbons billow softly!)
        const float t = smootherStep01((c - 0.52f) * (1.0f / 0.34f));
        const float bell = fastSin(t * 3.1415926f);
        k.bellWidth     = -0.02f + ( 0.20f - (-0.02f)) * t;
        k.bellHeight    =  0.02f + (-0.14f - 0.02f) * t;
        k.rimTuck       =  0.02f + (-0.26f - 0.02f) * t;
        k.tentacleFlare =  0.78f + ( 1.24f - 0.78f) * t + 0.05f * bell;
        k.trailSweep    =  0.48f + ( 0.14f - 0.48f) * t;
        k.powerSurge    =  0.0f;
        k.verticalLift  = -0.08f - 0.24f * bell - 0.02f * t;
        k.glowPulse     =  0.46f + ( 0.22f - 0.46f) * t;
    } else {
        // Stage 4: Serene Poised Full-Bloom Suspension (brief weightless blossom hover before next contraction)
        const float t = smootherStep01((c - 0.86f) * (1.0f / 0.14f));
        k.bellWidth     =  0.20f;
        k.bellHeight    = -0.14f;
        k.rimTuck       = -0.26f;
        k.tentacleFlare =  1.24f;
        k.trailSweep    =  0.14f;
        k.powerSurge    =  0.0f;
        k.verticalLift  = -0.10f;
        k.glowPulse     =  0.22f + 0.06f * t;
    }
    k.skirtWave = fastSin((c - 0.14f) * TwoPi);

    const float amp = (reaction > 0.15f ? 1.20f : 1.0f) * (1.0f - clampf(napPose, 0.0f, 1.0f) * 0.72f);
    k.bellWidth    *= amp;
    k.bellHeight   *= amp;
    k.rimTuck      *= amp;
    k.skirtWave    *= amp;
    k.tentacleFlare = 1.0f + (k.tentacleFlare - 1.0f) * amp;
    k.trailSweep   *= amp;
    k.powerSurge   *= amp;
    k.verticalLift *= amp;
    return k;
}

// Phase-locked real Coral Baby Octopus siphon-jet & 8-arm coordinated sinuous sculling kinematics!
struct OctoSwimKinematics {
    float mantleWidth;  // Gentle organic mantle breath/squeeze [-0.06 jet .. +0.07 inhale] (never skinny peanut!)
    float mantleHeight; // Gentle vertical sleekness [-0.04 inhale .. +0.06 jet]
    float armSpread;    // 8-arm radial spread [0.56 supple trailing plume .. 1.16 open radial bloom]
    float armSweep;     // Coordinated backward arm-pull & sinuous trailing sweep [0.04 hover .. 0.92 jet]
    float tipCurl;      // Spiral tip curl amplitude [0.52 flowing jet waves .. 1.04 coiled ringlets]
    float powerSurge;   // Siphon jet forward thrust [0..1]
    float verticalLift; // Buoyant jet hop/settle bias [-0.24 settle .. +0.84 jet rise]
};

static inline OctoSwimKinematics computeOctoSwimKinematics(float phase, float reaction, float napPose) {
    OctoSwimKinematics k{};
    constexpr float TwoPi = 6.2831853f;
    constexpr float SwimFreq = 0.94f; // ~2.5s playful cephalopod inhale-jet-glide cycle
    const float rawC = phase * (SwimFreq / TwoPi);
    int rawQ = static_cast<int>(rawC);
    if (rawC < static_cast<float>(rawQ)) --rawQ;
    const float c = rawC - static_cast<float>(rawQ);

    if (c < 0.34f) {
        // Stage 1: Mantle Inhale & Graceful Radial Arm Blossom
        const float t = smootherStep01(c * (1.0f / 0.34f));
        const float bell = fastSin(t * 3.1415926f);
        k.mantleWidth  =  0.00f + 0.07f * t;
        k.mantleHeight =  0.00f - 0.04f * t;
        k.armSpread    =  0.94f + (1.16f - 0.94f) * t;
        k.armSweep     =  0.20f + (0.04f - 0.20f) * t;
        k.tipCurl      =  0.90f + (1.04f - 0.90f) * t;
        k.powerSurge   =  0.0f;
        k.verticalLift = -0.10f - 0.16f * bell;
    } else if (c < 0.64f) {
        // Stage 2: Siphon Jet Squeeze & Sinuous Coordinated Trailing Plume (always supple & curved, NEVER stiff spikes!)
        const float u = (c - 0.34f) * (1.0f / 0.30f);
        const float t = smootherStep01(u);
        const float bell = fastSin(t * 3.1415926f);
        k.mantleWidth  =  0.07f + (-0.06f - 0.07f) * t;
        k.mantleHeight = -0.04f + ( 0.06f - (-0.04f)) * t;
        k.armSpread    =  1.16f + ( 0.56f - 1.16f) * t;
        k.armSweep     =  0.04f + ( 0.92f - 0.04f) * t;
        k.tipCurl      =  1.04f + ( 0.52f - 1.04f) * t;
        k.powerSurge   = clampf(0.18f * t + 0.86f * bell, 0.0f, 1.0f);
        k.verticalLift = -0.10f + 0.88f * bell + 0.30f * t;
    } else {
        // Stage 3: Weightless Glide & Playful Staggered Arm Unfurl
        const float t = smootherStep01((c - 0.64f) * (1.0f / 0.36f));
        k.mantleWidth  = -0.06f + ( 0.00f - (-0.06f)) * t;
        k.mantleHeight =  0.06f + ( 0.00f - 0.06f) * t;
        k.armSpread    =  0.56f + ( 0.94f - 0.56f) * t;
        k.armSweep     =  0.92f + ( 0.20f - 0.92f) * t;
        k.tipCurl      =  0.52f + ( 0.90f - 0.52f) * t;
        k.powerSurge   =  0.18f * (1.0f - t) + 0.42f * (1.0f - t) * (1.0f - t);
        k.verticalLift =  0.20f * (1.0f - t) - 0.10f * t;
    }

    const float nap = clampf(napPose, 0.0f, 1.0f);
    const float amp = (reaction > 0.15f ? 1.22f : 1.0f) * (1.0f - nap * 0.76f);
    k.mantleWidth  *= amp;
    k.mantleHeight *= amp;
    k.armSpread     = (1.0f - nap * 0.26f) * (0.90f + (k.armSpread - 0.90f) * amp);
    k.armSweep     *= amp;
    k.tipCurl       = 0.86f + (k.tipCurl - 0.86f) * amp + nap * 0.18f;
    k.powerSurge   *= amp;
    k.verticalLift *= amp;
    return k;
}

// Phase-locked Baby Beluga (#20) serene cetacean dorsoventral fluke stroke & long aquarium glide!
// Shared by scene_step.hpp (trajectory & pitch) and fish_3d.hpp (spine, fluke & paddle flippers)
// so propulsion, gentle buoyant lift, pitch, and tail/flipper posture stay 100% locked with ZERO fish side-wiggle!
struct BelugaSwimKinematics {
    float flukeBeat;    // Horizontal fluke dorsoventral offset [-0.82 downstroke .. +0.85 upstroke]
    float spineY;       // Subtle vertical cetacean spine arch [-0.45 .. +0.42]
    float pecWave;      // Calm stabilizing chest-flipper steering sweep [-0.30 .. +0.55]
    float powerSurge;   // Smooth forward propulsion pulse [0.08 glide .. 0.96 downstroke surge]
    float verticalLift; // Gentle buoyant undulation [-0.18 .. +0.42] (positive = gentle lift)
    float pitchBias;    // Phase-locked subtle whale head-leveling pitch [-0.042 .. +0.022 rad]
};

static inline BelugaSwimKinematics computeBelugaSwimKinematics(float phase, float reaction, float napPose) {
    BelugaSwimKinematics k{};
    constexpr float TwoPi = 6.2831853f;
    constexpr float SwimFreq = 0.62f; // ~3.4s unhurried, serene baby-beluga stroke -> long glide cadence
    const float rawC = phase * (SwimFreq / TwoPi);
    int rawQ = static_cast<int>(rawC);
    if (rawC < static_cast<float>(rawQ)) --rawQ;
    const float c = rawC - static_cast<float>(rawQ);

    if (c < 0.34f) {
        // Stage 1: Gentle Tail Upstroke Recovery (loading horizontal fluke cleanly while coasting)
        const float t = smootherStep01(c * (1.0f / 0.34f));
        k.flukeBeat    = -0.52f + ( 0.85f - (-0.52f)) * t;
        k.spineY       = -0.28f + ( 0.42f - (-0.28f)) * t;
        k.pecWave      =  0.42f + (-0.30f -  0.42f) * t;
        k.powerSurge   =  0.24f + ( 0.08f -  0.24f) * t;
        k.verticalLift =  0.04f + (-0.18f -  0.04f) * t;
        k.pitchBias    =  0.012f + (0.022f - 0.012f) * t;
    } else if (c < 0.64f) {
        // Stage 2: Smooth Cetacean Power Downstroke (graceful forward propulsion + poised slight nose-up lift!)
        const float u = (c - 0.34f) * (1.0f / 0.30f);
        const float t = smootherStep01(u);
        const float bell = fastSin(t * 3.1415926f);
        k.flukeBeat    =  0.85f + (-0.82f -  0.85f) * t;
        k.spineY       =  0.42f + (-0.45f -  0.42f) * t;
        k.pecWave      = -0.30f + ( 0.55f - (-0.30f)) * t;
        k.powerSurge   = clampf(0.20f * t + 0.82f * bell, 0.0f, 1.0f);
        k.verticalLift = -0.18f + ( 0.36f - (-0.18f)) * t + 0.14f * bell;
        k.pitchBias    =  0.022f + (-0.042f - 0.022f) * t;
    } else {
        // Stage 3: Long Serene Aquarium Glide (fluke & spine settle smoothly while coasting gracefully!)
        const float t = smootherStep01((c - 0.64f) * (1.0f / 0.36f));
        k.flukeBeat    = -0.82f + (-0.52f - (-0.82f)) * t;
        k.spineY       = -0.45f + (-0.28f - (-0.45f)) * t;
        k.pecWave      =  0.55f + ( 0.42f -  0.55f) * t;
        k.powerSurge   =  0.20f + 0.52f * (1.0f - t) * (1.0f - t) + 0.04f * t;
        k.verticalLift =  0.36f + ( 0.04f -  0.36f) * t;
        k.pitchBias    = -0.042f + ( 0.012f - (-0.042f)) * t;
    }
    const float amp = (reaction > 0.15f ? 1.18f : 1.0f) * (1.0f - clampf(napPose, 0.0f, 1.0f) * 0.72f);
    k.flukeBeat    *= amp;
    k.spineY       *= amp;
    k.pecWave      *= amp;
    k.powerSurge   *= amp;
    k.verticalLift *= amp;
    k.pitchBias    *= amp;
    return k;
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
    {rgb(246,250,255), rgb(186,216,238), rgb(255,212,216), 24,15, .68f, 88,  0.08f, 0.30f, 0.30f, 0.66f, 0.49f, 0.00f, 0.00f, 0.85f, 0.56f, rgb(248,250,246), 0.15f, 1.25f}, // 20 Baby Beluga (+22% plump serene hero whale calf!)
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
